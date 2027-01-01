// Headless engine simulator: loads a .mr engine, then runs a dyno sweep and/or a
// scripted "scenario" and writes the resulting audio (WAV) and telemetry (CSV).
//
// A second thread renders each frame's sound while the main thread simulates the next. They
// meet once per frame, so output does not depend on how fast the machine is.

#include "../../include/constants.h"
#include "../../include/engine.h"
#include "../../include/simulator.h"
#include "../../include/transmission.h"
#include "../../include/units.h"
#include "../../include/vehicle.h"
#include "../../scripting/include/compiler.h"

#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

namespace fs = std::filesystem;

namespace {

constexpr int AudioRate = 44100;
constexpr double FrameTime = 1.0 / 200;

[[noreturn]] void fail(const std::string &message) {
    throw std::runtime_error(message);
}

std::string readText(const std::string &path) {
    std::ifstream file(path);
    return {std::istreambuf_iterator<char>(file), {}};
}

uint32_t le(const std::vector<uint8_t> &d, size_t at, int bytes) {
    uint32_t v = 0;
    for (int i = 0; i < bytes; ++i) v |= uint32_t(d.at(at + i)) << (8 * i);
    return v;
}

std::vector<int16_t> readWav(const std::string &path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) fail("can't open impulse response " + path);
    const std::vector<uint8_t> d{std::istreambuf_iterator<char>(file), {}};
    if (d.size() < 12 || memcmp(&d[0], "RIFF", 4) != 0 || memcmp(&d[8], "WAVE", 4) != 0) {
        fail(path + " is not a WAV file");
    }

    for (size_t at = 12; at + 8 <= d.size();) {
        const size_t size = le(d, at + 4, 4);
        const size_t body = at + 8;
        if (memcmp(&d[at], "fmt ", 4) == 0) {
            if (le(d, body, 2) != 1 || le(d, body + 2, 2) != 1
                || le(d, body + 4, 4) != AudioRate || le(d, body + 14, 2) != 16) {
                fail(path + " must be 16-bit mono 44.1 kHz PCM");
            }
        }
        else if (memcmp(&d[at], "data", 4) == 0) {
            const size_t count = std::min(size, d.size() - body) / 2;
            std::vector<int16_t> samples(count);
            memcpy(samples.data(), &d[body], count * 2);
            return samples;
        }

        at = body + size + (size & 1);
    }

    fail(path + " has no audio data");
}

void writeWav(const std::string &path, const std::vector<int16_t> &samples) {
    std::ofstream file(path, std::ios::binary);
    const auto put = [&](uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) file.put(char(v >> (8 * i)));
    };

    const uint32_t bytes = uint32_t(samples.size() * 2);
    file << "RIFF"; put(36 + bytes, 4);
    file << "WAVEfmt "; put(16, 4); put(1, 2); put(1, 2);
    put(AudioRate, 4); put(AudioRate * 2, 4); put(2, 2); put(16, 2);
    file << "data"; put(bytes, 4);
    file.write(reinterpret_cast<const char *>(samples.data()), bytes);
    if (!file) fail("can't write " + path);
}

// A script in the temporary directory, removed with this object.
class TemporaryScript {
public:
    explicit TemporaryScript(const std::string &source) {
        m_path = (fs::temp_directory_path() / "engine-sim-XXXXXX.mr").string();
        const int file = mkstemps(m_path.data(), 3);
        if (file < 0) fail("can't create " + m_path);
        close(file);
        std::ofstream(m_path) << source;
    }

    ~TemporaryScript() {
        std::error_code ignored;
        fs::remove(m_path, ignored);
    }

    const std::string &path() const { return m_path; }

private:
    std::string m_path;
};

// Renders one frame's sound at a time in the background, and appends it to `audio`.
class AudioThread {
public:
    AudioThread(Synthesizer &synth, std::vector<float> &audio)
        : m_synth(synth), m_audio(audio), m_thread([this] { run(); }) {}

    ~AudioThread() {
        {
            std::lock_guard<std::mutex> lock(m_lock);
            m_stop = true;
        }
        m_changed.notify_all();
        m_thread.join();
    }

    // Finishes the block before, then starts on all input written since.
    void start() {
        finish();
        // Taken here, not in the background: the simulator goes on writing input, and
        // chooses its number of steps by how much is waiting
        m_block = m_synth.takeInput(m_synth.availableInputSamples());
        m_samples.resize(m_block.samples);
        {
            std::lock_guard<std::mutex> lock(m_lock);
            m_busy = true;
        }
        m_changed.notify_all();
    }

    // Waits for the sound of the last start(), if it isn't in `audio` yet.
    void finish() {
        std::unique_lock<std::mutex> lock(m_lock);
        m_changed.wait(lock, [this] { return !m_busy; });
        m_audio.insert(m_audio.end(), m_samples.begin(), m_samples.end());
        m_samples.clear();
    }

private:
    void run() {
        std::unique_lock<std::mutex> lock(m_lock);
        while (true) {
            m_changed.wait(lock, [this] { return m_busy || m_stop; });
            if (!m_busy) return;

            lock.unlock();
            m_synth.renderInput(m_block, m_samples.data());
            lock.lock();
            m_busy = false;
            m_changed.notify_all();
        }
    }

    Synthesizer &m_synth;
    std::vector<float> &m_audio; // Only touched by the thread that calls finish()
    Synthesizer::InputBlock m_block; // This and the samples belong to the thread while busy
    std::vector<float> m_samples;
    std::mutex m_lock;
    std::condition_variable m_changed;
    bool m_busy = false, m_stop = false;
    std::thread m_thread; // Last, as it uses the others
};

class Session {
public:
    // The engine's `main` node is run through a generated wrapper, so any engine
    // file works without editing assets/main.mr.
    // Without `audio`, the (slow) impulse response is replaced by a single sample.
    Session(const std::string &enginePath, bool audio, bool cabin, double gearWhine) {
        if (!fs::is_regular_file(enginePath)) {
            fail("no such engine: " + enginePath
                + " (paths are relative to the repository root and must be inside it)");
        }
        const std::string engineFile = fs::absolute(enginePath).string();
        const TemporaryScript wrapper(
            "import \"engine_sim.mr\"\n"
            "import \"" + engineFile + "\"\n"
            "main()\n");

        es_script::Compiler compiler;
        compiler.initialize({(fs::path(REPOSITORY_ROOT) / "es").string()});
        std::ostringstream log;
        const bool compiled = compiler.compile(wrapper.path(), log);
        es_script::Compiler::Output output;
        if (compiled) output = compiler.execute(log);

        compiler.destroy();
        if (!compiled) {
            std::cerr << log.str();
            if (readText(engineFile).find("public node main") == std::string::npos) {
                fail(enginePath + " has no `public node main` that sets an engine, vehicle and transmission");
            }
            fail("engine script did not compile");
        }
        if (std::string problem = log.str(); !problem.empty()) {
            problem.pop_back(); // The line break
            fail(enginePath + ": " + problem);
        }

        m_engine = output.engine;
        m_vehicle = output.vehicle;
        m_transmission = output.transmission;
        if (m_engine == nullptr || m_vehicle == nullptr || m_transmission == nullptr) {
            fail("script must set an engine, a vehicle and a transmission");
        }

        m_simulator = m_engine->createSimulator(m_vehicle, m_transmission);
        m_engine->calculateDisplacement();
        m_simulator->setSimulationFrequency(int(m_engine->getSimulationFrequency()));

        Synthesizer &synth = m_simulator->synthesizer();
        Synthesizer::AudioParameters parameters = synth.getAudioParameters();
        parameters.inputSampleNoise = float(m_engine->getInitialJitter());
        parameters.airNoise = float(m_engine->getInitialNoise());
        parameters.dF_F_mix = float(m_engine->getInitialHighFrequencyGain());
        parameters.cabin = cabin ? 1.0f : 0.0f;
        parameters.gearWhineEnabled = gearWhine > 0.0;
        parameters.gearWhineVolume = float(std::max(0.0, gearWhine));
        synth.setAudioParameters(parameters);

        for (int i = 0; i < m_engine->getExhaustSystemCount(); ++i) {
            ImpulseResponse *ir = m_engine->getExhaustSystem(i)->getImpulseResponse();
            const std::vector<int16_t> samples =
                audio ? readWav(ir->getFilename()) : std::vector<int16_t>{INT16_MAX};
            synth.initializeImpulseResponse(
                samples.data(), unsigned(samples.size()), float(ir->getVolume()), i);
        }

        m_audioThread = std::make_unique<AudioThread>(synth, m_audio);
    }

    Engine *engine() const { return m_engine; }
    Vehicle *vehicle() const { return m_vehicle; }
    Transmission *transmission() const { return m_transmission; }
    Simulator *simulator() const { return m_simulator; }
    double time() const { return m_time; }

    // Simulates a frame. Its sound is in m_audio only after the next one, or finishAudio().
    void frame() {
        m_simulator->startFrame(FrameTime);
        const int steps = m_simulator->getFrameIterationCount();
        while (m_simulator->simulateStep()) {
            if (m_launchRpm > 0) m_transmission->setClutchPressure(launchPressure());
        }
        m_simulator->endFrame();
        m_time += steps * m_simulator->getTimestep();

        m_audioThread->start();
    }

    // Waits for the sound of the last frame and adds it to m_audio.
    void finishAudio() { m_audioThread->finish(); }

    // A centrifugal clutch: it bites harder the further the revs are above the launch
    // speed, so they settle where it passes on exactly the engine's torque, whatever the
    // car. Light engines need this at every step; once per frame, it oscillates.
    double launchPressure() const {
        const double band = 0.1 * units::toRpm(m_engine->getRedline());
        return std::clamp((m_engine->getRpm() - m_launchRpm) / band, 0.0, 1.0);
    }

    void clearAudio() {
        finishAudio();
        m_audio.clear();
    }

    // Unleveled float samples, bypassing the app's 16-bit leveler: master() sets the levels
    std::vector<float> m_audio;
    double m_launchRpm = 0; // 0 = not launching

private:
    Engine *m_engine = nullptr;
    Vehicle *m_vehicle = nullptr;
    Transmission *m_transmission = nullptr;
    Simulator *m_simulator = nullptr;
    double m_time = 0;
    std::unique_ptr<AudioThread> m_audioThread;
};

// Automatic level control, like a phone's, and peak normalization. It reacts only to sound
// that has already played: looking ahead made idle fade out before every rev.
// ratio 1 keeps the simulated dynamics, where idle is ~40 dB below full throttle.
std::vector<int16_t> master(const std::vector<float> &audio, double ratio) {
    constexpr int Block = AudioRate / 50;
    const double turnDown = 1 - std::exp(-0.020 / 0.050), recover = 1 - std::exp(-0.020 / 0.150);
    const int blocks = int(audio.size() / Block) + 1;

    std::vector<double> power(blocks), level(blocks);
    for (int b = 0; b < blocks; ++b) {
        const size_t end = std::min(audio.size(), size_t(b + 1) * Block);
        for (size_t i = size_t(b) * Block; i < end; ++i) power[b] += double(audio[i]) * audio[i] / Block;
    }

    const double loudest = *std::max_element(power.begin(), power.end()) + 1e-20;
    double heard = 0;
    for (int b = 0; b < blocks; ++b) {
        const double now = std::max(power[b], loudest * 1e-5); // Don't lift silence
        if (b == 0) heard = now;
        level[b] = 10 * std::log10(heard / loudest); // Of the blocks before this one
        heard += (now - heard) * (now > heard ? turnDown : recover);
    }

    std::vector<double> out(audio.size());
    double peak = 1e-20;
    for (size_t i = 0; i < audio.size(); ++i) {
        const int b = int(i / Block), before = std::max(0, b - 1);
        const double db = level[before] + (level[b] - level[before]) * (i % Block) / Block;
        out[i] = audio[i] * std::pow(10, -db * (1 - 1 / ratio) / 20);
        peak = std::max(peak, std::abs(out[i]));
    }

    std::vector<int16_t> samples(audio.size());
    for (size_t i = 0; i < out.size(); ++i) {
        samples[i] = int16_t(std::lround(out[i] / peak * 0.9 * INT16_MAX));
    }

    return samples;
}

// A value that moves linearly to its target.
struct Ramp {
    double value = 0, target = 0, rate = 0;

    void to(double t, double seconds) {
        target = t;
        if (seconds <= 0) value = t;
        else rate = std::abs(t - value) / seconds;
    }

    double step(double dt) {
        const double d = rate * dt;
        value = (std::abs(target - value) <= d) ? target : value + (target > value ? d : -d);
        return value;
    }
};

class Runner {
public:
    Runner(Session &session, const std::string &csvPath, double idleRpm)
        : m_session(session), m_csvPath(csvPath), m_redline(units::toRpm(session.engine()->getRedline()))
    {
        m_idleRpm = (idleRpm > 0) ? idleRpm : 0.12 * m_redline;
        // Faster than the starter can turn it, but below idle
        const double starterRpm = std::abs(units::toRpm(session.engine()->getStarterSpeed()));
        m_firedRpm = std::max(0.09 * m_redline, 1.15 * starterRpm);
        record();
    }

    ~Runner() {
        m_session.finishAudio();
        finishRow();
    }

    // Drops everything recorded so far, so that the WAV and CSV both start here.
    void record() {
        m_session.clearAudio();
        m_pendingRow.reset();
        m_recordStart = m_session.time();
        if (!m_csvPath.empty()) {
            // Closing first matters: rows still buffered would land in the new file
            if (m_csv.is_open()) m_csv.close();
            m_csv.open(m_csvPath);
            if (!m_csv) fail("can't write " + m_csvPath);
            m_csv << "time_s,rpm,throttle,map_kpa,speed_mph,gear,clutch,dyno_lbft,dyno_hp,peak_audio,should_run\n";
        }
    }

    void advance() {
        const double before = m_session.time();
        m_session.engine()->setSpeedControl(std::max(m_throttle.step(m_lastDt), idleAir()));
        if (m_session.m_launchRpm <= 0) m_session.transmission()->setClutchPressure(m_clutch.step(m_lastDt));
        Dynamometer &dyno = m_session.simulator()->m_dyno;
        dyno.m_rotationSpeed = units::rpm(m_dynoRpm.step(m_lastDt));

        m_session.frame();
        finishRow();
        m_lastDt = m_session.time() - before;

        m_rpmRate += (rpm() - m_lastRpm - m_rpmRate * m_lastDt) * std::min(1.0, m_lastDt / 0.05) / m_lastDt;
        m_lastRpm = rpm();

        if (!(rpm() < 1e5)) fail("simulation became unstable"); // Also catches NaN
        if (m_session.m_launchRpm > 0) {
            // Fully engaged for this long, it has stopped slipping: lock it
            m_clutch.to(m_session.transmission()->getClutchPressure(), 0);
            m_launchedFor = (m_clutch.value == 1) ? m_launchedFor + m_lastDt : 0;
            if (m_launchedFor > 0.3) m_session.m_launchRpm = 0;
        }

        if (rpm() > m_firedRpm && m_session.engine()->getIgnitionModule()->m_enabled) {
            m_running = m_shouldRun = true;
        }
        else if (m_running && rpm() < 100) {
            m_running = false;
            std::cerr << "warning: engine stalled at " << m_session.time() - m_recordStart << " s\n";
        }
        if (m_csv.is_open() && ++m_frames % 4 == 0) {
            m_csv << m_session.time() - m_recordStart << ',' << rpm() << ',' << m_throttle.value << ','
                << m_session.engine()->getManifoldPressure() / 1000 << ',' << mph() << ','
                << m_session.transmission()->getGear() + 1 << ',' << m_clutch.value << ','
                << torque() << ',' << power() << ',';
            m_pendingRow = PendingRow{m_session.m_audio.size(), m_shouldRun};
        }
    }

    void wait(double seconds) {
        const double end = m_session.time() + seconds;
        while (m_session.time() < end) advance();
    }

    double rpm() const { return m_session.engine()->getRpm(); }
    double mph() const { return m_session.vehicle()->getSpeed() / units::distance(1, units::mile) * 3600; }
    double torque() const {
        return m_session.simulator()->getFilteredDynoTorque() / units::torque(1, units::ft_lb);
    }
    double power() const { return m_session.simulator()->getDynoPower() / units::hp; }

    void ignition(bool on) {
        m_session.engine()->getIgnitionModule()->m_enabled = on;
        if (!on) m_running = m_shouldRun = false;
    }
    void starter(bool on) { m_session.simulator()->m_starterMotor.m_enabled = on; }
    void hold(double target, double seconds) {
        Dynamometer &dyno = m_session.simulator()->m_dyno;
        if (!dyno.m_enabled) m_dynoRpm.value = rpm();
        m_dynoRpm.to(target, seconds);
        dyno.m_enabled = dyno.m_hold = true;
    }
    void release() {
        m_session.simulator()->m_dyno.m_enabled = m_session.simulator()->m_dyno.m_hold = false;
    }

    void start() {
        ignition(true);
        starter(true);
        const double giveUp = m_session.time() + 30; // Big engines crank slowly
        // Crank until it has kept going for a full cycle: a single-cylinder engine's
        // first bang alone doesn't carry it through the next compression
        for (double fired = m_session.time(); m_session.time() < fired + 120 / m_firedRpm;) {
            if (m_session.time() > giveUp) fail("engine did not start");
            advance();
            if (rpm() < m_firedRpm) fired = m_session.time();
        }
        starter(false);
    }

    void run(const std::string &path) {
        if (!fs::is_regular_file(path)) fail("no such scenario: " + path);

        std::istringstream file(readText(path)); // All at once: it may be edited meanwhile
        std::string line;
        for (int n = 1; std::getline(file, line); ++n) {
            std::istringstream in(line.substr(0, line.find('#')));
            std::string command;
            if (!(in >> command)) continue;
            m_where = path + ":" + std::to_string(n) + ": ";
            try { execute(command, in); }
            catch (const std::exception &e) { fail(m_where + e.what()); }
        }
    }

    Ramp m_throttle, m_clutch, m_dynoRpm;

private:
    // A telemetry row that still lacks its peak_audio and should_run
    struct PendingRow {
        size_t audioStart;
        bool shouldRun;
    };

    // Ends the telemetry row of the frame before, now that its sound is in m_audio.
    void finishRow() {
        if (!m_pendingRow) return;
        float peak = 0;
        for (size_t i = m_pendingRow->audioStart; i < m_session.m_audio.size(); ++i) {
            peak = std::max(peak, std::abs(m_session.m_audio[i]));
        }
        m_csv << peak << ',' << m_pendingRow->shouldRun << '\n';
        m_pendingRow.reset();
    }

    // The simulator has no idle control, so engines tend to stall when the throttle
    // snaps shut. Like an ECU's idle-air valve, open up as the revs fall to idle.
    double idleAir() const {
        const double predicted = rpm() + 0.25 * std::min(0.0, m_rpmRate);
        return m_running ? 0.12 * std::clamp((m_idleRpm - predicted) / 250, 0.0, 1.0) : 0;
    }

    // Reads a number from 0 to `most`. An engine speed can be a percentage of redline
    // ("95%"). Without a `fallback`, the number is required.
    double number(std::istringstream &in, double fallback = -1, double most = 1e6, bool isRpm = false) const {
        std::string word;
        if (!(in >> word)) {
            if (fallback < 0) fail("a value is missing");
            return fallback;
        }

        size_t used = 0;
        double value = -1;
        try { value = std::stod(word, &used); }
        catch (const std::exception &) { /* void */ }
        if (isRpm && word.substr(used) == "%") {
            value *= m_redline / 100;
            ++used;
        }

        if (used != word.size()) fail("expected a number, not `" + word + "`");
        if (!(value >= 0 && value <= most)) {
            fail(word + " is outside 0 to " + std::to_string(int(most)));
        }

        return value;
    }

    double engineSpeed(std::istringstream &in) const { return number(in, -1, 1e6, true); }

    std::string oneOf(std::istringstream &in, const std::string &a, const std::string &b) const {
        std::string word;
        in >> word;
        if (word != a && word != b) fail("expected `" + a + "` or `" + b + "`, not `" + word + "`");
        return word;
    }

    void execute(const std::string &command, std::istringstream &in) {
        // Every command reads all its values, then checks that nothing follows them
        const auto end = [&] {
            std::string extra;
            if (in >> extra) fail("unexpected `" + extra + "`");
        };

        if (command == "start") { end(); start(); }
        else if (command == "release") { end(); release(); }
        else if (command == "record") { end(); record(); }
        else if (command == "ignition" || command == "starter") {
            const bool on = oneOf(in, "on", "off") == "on";
            end();
            command == "ignition" ? ignition(on) : starter(on);
        }
        else if (command == "wait") {
            const double seconds = number(in);
            end();
            wait(seconds);
        }
        else if (command == "throttle" || command == "clutch") {
            const double value = number(in, -1, 1), seconds = number(in, 0);
            end();
            if (command == "clutch") m_session.m_launchRpm = 0;
            (command == "clutch" ? m_clutch : m_throttle).to(value, seconds);
        }
        else if (command == "launch") {
            const double target = engineSpeed(in);
            end();
            if (target <= m_idleRpm) fail("the launch speed must be above idle");
            m_session.m_launchRpm = target;
            m_launchedFor = 0;
        }
        else if (command == "gear") {
            const double gear = number(in);
            end();
            m_session.transmission()->changeGear(int(gear) - 1);
            if (m_session.transmission()->getGear() + 1 != gear) fail("the transmission doesn't have this gear");
        }
        else if (command == "hold") {
            const double target = engineSpeed(in), seconds = number(in, 0);
            end();
            hold(target, seconds);
        }
        else if (command == "until") {
            const bool isRpm = oneOf(in, "rpm", "mph") == "rpm";
            const bool above = oneOf(in, "above", "below") == "above";
            const double value = isRpm ? engineSpeed(in) : number(in);
            const double timeout = number(in, 30);
            end();
            until(isRpm, above, value, timeout);
        }
        else fail("unknown command `" + command + "`");
    }

    void until(bool isRpm, bool above, double value, double timeout) {
        const auto now = [&] { return isRpm ? rpm() : mph(); };
        const auto reached = [&] { return above ? now() > value : now() < value; };
        if (reached()) {
            std::cerr << "warning: " << m_where << "already true at " << m_session.time() - m_recordStart
                << " s, so it did nothing (after a shift, let the clutch pull the revs down first)\n";
        }

        const double giveUp = m_session.time() + timeout;
        while (!reached()) {
            if (m_session.time() > giveUp) {
                std::cerr << "warning: " << m_where << "timed out at " << now() << (isRpm ? " rpm" : " mph")
                    << " before reaching " << value << '\n';
                break;
            }
            advance();
        }
    }

    Session &m_session;
    const std::string m_csvPath;
    const double m_redline;
    double m_idleRpm = 0, m_firedRpm = 0;
    double m_recordStart = 0;
    std::ofstream m_csv;
    double m_lastDt = FrameTime;
    double m_lastRpm = 0, m_rpmRate = 0;
    double m_launchedFor = 0;
    bool m_running = false;
    bool m_shouldRun = false; // Fired and not switched off, so silence is a fault
    long m_frames = 0;
    std::optional<PendingRow> m_pendingRow;
    std::string m_where; // File and line of the current command
};

void dynoSweep(Runner &runner, double from, double to, double step) {
    runner.start();
    runner.m_throttle.to(1.0, 0);
    printf("%6s %10s %8s\n", "rpm", "lb-ft", "hp");

    double bestTorque = 0, bestTorqueRpm = 0, bestPower = 0, bestPowerRpm = 0;
    for (double rpm = from; rpm <= to + 1; rpm += step) {
        runner.hold(rpm, 0.3);
        runner.wait(1.2);

        double torque = 0, power = 0;
        constexpr int Samples = 100;
        for (int i = 0; i < Samples; ++i) {
            runner.advance();
            torque += runner.torque() / Samples;
            power += runner.power() / Samples;
        }

        printf("%6.0f %10.1f %8.1f\n", runner.rpm(), torque, power);
        if (torque > bestTorque) { bestTorque = torque; bestTorqueRpm = rpm; }
        if (power > bestPower) { bestPower = power; bestPowerRpm = rpm; }
    }

    printf("peak: %.0f lb-ft @ %.0f rpm, %.0f hp @ %.0f rpm\n",
        bestTorque, bestTorqueRpm, bestPower, bestPowerRpm);
}

void printInfo(const Session &session) {
    Engine *engine = session.engine();
    CylinderHead *head = engine->getHead(0);
    CylinderBank *bank = engine->getCylinderBank(0);
    Piston *piston = engine->getPiston(0);
    const double deckClearance = bank->getDeckHeight() - engine->getCrankshaft(0)->getThrow()
        - engine->getConnectingRod(0)->getLength() - piston->getCompressionHeight();
    const double clearance = head->getCombustionChamberVolume()
        + deckClearance * constants::pi * bank->getBore() * bank->getBore() / 4;
    const double swept = engine->getDisplacement() / engine->getCylinderCount();

    printf("%s: %.2f L, %d cylinders, %.1f:1, redline %.0f rpm\n",
        engine->getName().c_str(),
        engine->getDisplacement() / units::volume(1, units::L),
        engine->getCylinderCount(),
        (swept + clearance) / clearance,
        units::toRpm(engine->getRedline()));
}

const char *Usage =
    "usage: engine-sim-headless ENGINE.mr [options]\n"
    "  --dyno FROM TO STEP   full-throttle torque/power sweep\n"
    "  --scenario FILE       run a scenario (see tools/headless/scenarios/README.md)\n"
    "  --wav FILE            write the audio\n"
    "  --csv FILE            write telemetry\n"
    "  --compress RATIO      level compression; 1 = none (default 2)\n"
    "  --cabin               listen from the driver's seat instead of outside\n"
    "  --gear-whine LEVEL    gear-whine volume multiplier; 0 = off (default 1)\n"
    "  --idle RPM            speed held by the idle controller (default 12% of redline)\n"
    "With no --dyno or --scenario, prints the engine's basic figures.\n";

} // namespace

int main(int argc, char **argv) {
    std::string engine, scenario, wav, csv;
    double dyno[3] = {0, 0, 0};
    double ratio = 2, idle = 0, gearWhine = 1.0;
    bool cabin = false;

    try {
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            const auto next = [&]() -> std::string {
                if (++i >= argc) fail(arg + " needs a value\n" + Usage);
                return argv[i];
            };

            if (arg == "--scenario") scenario = next();
            else if (arg == "--wav") wav = next();
            else if (arg == "--csv") csv = next();
            else if (arg == "--cabin") cabin = true;
            else if (arg == "--gear-whine") gearWhine = std::stod(next());
            else if (arg == "--compress") ratio = std::stod(next());
            else if (arg == "--idle") idle = std::stod(next());
            else if (arg == "--dyno") for (double &v : dyno) v = std::stod(next());
            else if (arg[0] != '-' && engine.empty()) engine = arg;
            else fail("unexpected argument " + arg + "\n" + Usage);
        }

        if (engine.empty()) fail(Usage);

        Session session(engine, !wav.empty(), cabin, gearWhine);
        printInfo(session);
        if (scenario.empty() && dyno[2] <= 0) return 0;

        Runner runner(session, csv, idle);
        if (dyno[2] > 0) dynoSweep(runner, dyno[0], dyno[1], dyno[2]);
        if (!scenario.empty()) runner.run(scenario);
        session.finishAudio();
        if (!wav.empty()) {
            if (session.m_audio.empty()) fail("nothing was recorded");
            writeWav(wav, master(session.m_audio, std::max(1.0, ratio)));
            printf("%s: %.1f s\n", wav.c_str(), session.m_audio.size() / double(AudioRate));
        }
    }
    catch (const std::exception &e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
