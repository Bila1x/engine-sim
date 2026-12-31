#include "../include/simulation_thread.h"

#include "../include/simulation_snapshot.h"
#include "../include/simulator.h"

#include <algorithm>
#include <chrono>
#include <utility>

#undef min
#undef max

void SimulationThread::start(
    Simulator *simulator,
    SnapshotPublisher *publisher,
    const SimulationControls &controls,
    bool paused,
    std::function<void()> feedAudio)
{
    stop();

    m_simulator = simulator;
    m_publisher = publisher;
    m_feedAudio = std::move(feedAudio);

    // Those of the previous engine may still be here
    m_controls = controls;
    m_paused = paused;
    m_pendingSteps = 0;

    m_run = true;
    m_thread = std::thread(&SimulationThread::run, this);
}

void SimulationThread::stop() {
    m_run = false;
    if (m_thread.joinable()) m_thread.join();
}

void SimulationThread::setControls(const SimulationControls &controls, bool paused) {
    std::lock_guard<std::mutex> lock(m_lock);
    m_controls = controls;
    m_paused = paused;
    if (!paused) m_pendingSteps = 0;
}

void SimulationThread::step() {
    std::lock_guard<std::mutex> lock(m_lock);
    ++m_pendingSteps;
}

void SimulationThread::run() {
    using Clock = std::chrono::steady_clock;
    constexpr double LongestTick = 1 / 30.0; // When it can't keep up, time slows down
    const Clock::duration tick =
        std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(Tick));

    Clock::time_point lastTick = Clock::now() - tick;
    Clock::time_point nextTick = Clock::now();
    while (m_run) {
        const Clock::time_point now = Clock::now();
        const double passed = std::chrono::duration<double>(now - lastTick).count();
        lastTick = now;

        SimulationControls controls;
        bool simulating;
        double dt = std::min(passed, LongestTick);
        {
            std::lock_guard<std::mutex> lock(m_lock);
            controls = m_controls;
            simulating = !m_paused;
            if (m_paused && m_pendingSteps > 0) {
                --m_pendingSteps;
                simulating = true;
                dt = Tick;
            }
        }

        controls.applyTo(m_simulator);
        if (simulating) simulate(dt);
        m_feedAudio();
        m_publisher->publish();

        // After a late tick, go on from now instead of catching up in a burst
        nextTick = std::max(nextTick + tick, Clock::now());
        std::this_thread::sleep_until(nextTick);
    }
}

void SimulationThread::simulate(double dt) {
    m_simulator->startFrame(dt);

    const auto start = std::chrono::steady_clock::now();
    const int steps = m_simulator->getFrameIterationCount();
    while (m_simulator->simulateStep()) {
        m_publisher->telemetry().sampleStep(m_simulator);
    }
    const std::chrono::duration<double> duration = std::chrono::steady_clock::now() - start;

    m_simulator->endFrame();

    if (steps > 0) m_publisher->telemetry().addTimePerTimestepSample(duration.count() / steps);
}
