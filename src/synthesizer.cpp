#include "../include/synthesizer.h"

#include "../include/cabin.h"
#include "../include/utilities.h"
#include "../include/delta.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#undef min
#undef max

Synthesizer::Synthesizer() {
    m_inputChannels = nullptr;
    m_inputChannelCount = 0;
    m_inputBufferSize = 0;
    m_inputWriteOffset = 0.0;
    m_inputSamplesRead = 0;
    m_latency = 0;

    m_audioBufferSize = 0;

    m_inputSampleRate = 0.0;
    m_audioSampleRate = 0.0;

    m_lastInputSampleOffset = 0.0;

    m_cabinMix = 0.0f;
    m_drivetrainTransferBuffer = nullptr;
    m_gearWhineMix = 0.0f;
    m_gearWhinePipeScale = 0.4286f;
    m_gearWhineScale = 0.0f;

    m_run = true;
    m_thread = nullptr;
    m_filters = nullptr;
}

Synthesizer::~Synthesizer() {
    assert(m_inputChannels == nullptr);
    assert(m_thread == nullptr);
    assert(m_filters == nullptr);
}

void Synthesizer::initialize(const Parameters &p) {
    m_inputChannelCount = p.inputChannelCount;
    m_inputBufferSize = p.inputBufferSize;
    m_inputWriteOffset = p.inputBufferSize;
    m_audioBufferSize = p.audioBufferSize;
    m_inputSampleRate = p.inputSampleRate;
    m_audioSampleRate = p.audioSampleRate;
    m_audioParameters = p.initialAudioParameters;

    m_inputSamplesRead = 0;

    m_inputWriteOffset = 0;
    m_processed = true;

    m_audioBuffer.initialize(p.audioBufferSize);
    m_drivetrainData.initialize(p.inputBufferSize);
    m_drivetrainTransferBuffer = new GearWhine::SampleInput[p.inputBufferSize];
    m_lastDrivetrainInput = GearWhine::SampleInput{};
    m_gearWhineMix = m_audioParameters.gearWhineEnabled
        ? std::max(0.0f, m_audioParameters.gearWhineVolume)
        : 0.0f;
    m_inputChannels = new InputChannel[p.inputChannelCount];
    for (int i = 0; i < p.inputChannelCount; ++i) {
        m_inputChannels[i].transferBuffer = new float[p.inputBufferSize];
        m_inputChannels[i].data.initialize(p.inputBufferSize);
    }

    m_filters = new ProcessingFilters[p.inputChannelCount];
    for (int i = 0; i < p.inputChannelCount; ++i) {
        m_filters[i].airNoiseRng.seed(static_cast<uint64_t>(i));

        m_filters[i].airNoiseLowPass.setCutoffFrequency(
            m_audioParameters.airNoiseFrequencyCutoff, m_audioSampleRate);

        m_filters[i].derivative.m_dt = 1 / m_audioSampleRate;

        m_filters[i].inputDcFilter.setCutoffFrequency(10.0);
        m_filters[i].inputDcFilter.m_dt = 1 / m_audioSampleRate;

        m_filters[i].jitterFilter.initialize(
            10,
            m_audioParameters.inputSampleNoiseFrequencyCutoff,
            m_audioSampleRate);

        m_filters[i].antialiasing.setCutoffFrequency(1900.0f, m_audioSampleRate);
    }

    m_levelingFilter.p_target = m_audioParameters.levelerTarget;
    m_levelingFilter.p_maxLevel = m_audioParameters.levelerMaxGain;
    m_levelingFilter.p_minLevel = m_audioParameters.levelerMinGain;
    m_antialiasing.setCutoffFrequency(m_audioSampleRate * 0.45f, m_audioSampleRate);

    const std::vector<float> cabin = cabinResponse(m_audioSampleRate);
    m_cabinFilter.initialize(static_cast<int>(cabin.size()));
    std::copy(cabin.begin(), cabin.end(), m_cabinFilter.getImpulseResponse());
    m_cabinMix = m_audioParameters.cabin;

    for (int i = 0; i < m_audioBufferSize; ++i) {
        m_audioBuffer.write(0);
    }
}

void Synthesizer::initializeImpulseResponse(
    const int16_t *impulseResponse,
    unsigned int samples,
    float volume,
    int index)
{
    unsigned int clippedLength = 0;
    for (unsigned int i = 0; i < samples; ++i) {
        if (std::abs(impulseResponse[i]) > 100) {
            clippedLength = i + 1;
        }
    }

    // The filter needs at least one sample, even if the response is silent
    const unsigned int sampleCount = std::clamp(clippedLength, 1U, 10000U);
    m_filters[index].convolution.initialize(sampleCount);
    double sumSq = 0.0;
    for (unsigned int i = 0; i < std::min(sampleCount, samples); ++i) {
        const float tap = volume * impulseResponse[i] / INT16_MAX;
        m_filters[index].convolution.getImpulseResponse()[i] = tap;
        sumSq += static_cast<double>(tap) * static_cast<double>(tap);
    }
    m_filters[index].irNorm = static_cast<float>(std::sqrt(sumSq));
}

void Synthesizer::initializeGearWhine(
    const GearWhine::Parameters &params,
    float exhaustPipeScale)
{
    std::lock_guard<std::mutex> lock(m_lock0);
    GearWhine::Parameters p = params;
    p.sampleRate = m_audioSampleRate;
    m_gearWhine.initialize(p);
    m_gearWhinePipeScale = (exhaustPipeScale > 1e-6f) ? exhaustPipeScale : 0.4286f;
    m_gearWhineMix = m_audioParameters.gearWhineEnabled
        ? std::max(0.0f, m_audioParameters.gearWhineVolume)
        : 0.0f;
}

void Synthesizer::startAudioRenderingThread() {
    m_run = true;
    m_thread = new std::thread(&Synthesizer::audioRenderingThread, this);
}

void Synthesizer::endAudioRenderingThread() {
    if (m_thread != nullptr) {
        {
            // Without the lock, the thread could check m_run just before this and then
            // wait for a notification that has already been sent
            std::lock_guard<std::mutex> lock(m_lock0);
            m_run = false;
        }

        endInputBlock();

        m_thread->join();
        delete m_thread;

        m_thread = nullptr;
    }
}

void Synthesizer::destroy() {
    m_audioBuffer.destroy();
    m_cabinFilter.destroy();
    m_drivetrainData.destroy();
    delete[] m_drivetrainTransferBuffer;
    m_drivetrainTransferBuffer = nullptr;

    for (int i = 0; i < m_inputChannelCount; ++i) {
        delete[] m_inputChannels[i].transferBuffer;
        m_inputChannels[i].data.destroy();
        m_filters[i].convolution.destroy();
    }

    delete[] m_inputChannels;
    delete[] m_filters;

    m_inputChannels = nullptr;
    m_filters = nullptr;

    m_inputChannelCount = 0;
}

int Synthesizer::readAudioOutput(int samples, int16_t *buffer) {
    std::lock_guard<std::mutex> lock(m_lock0);

    const int newDataLength = m_audioBuffer.size();
    if (newDataLength >= samples) {
        m_audioBuffer.readAndRemove(samples, buffer);
    }
    else {
        m_audioBuffer.readAndRemove(newDataLength, buffer);
        memset(
            buffer + newDataLength,
            0,
            sizeof(int16_t) * ((size_t)samples - newDataLength));
    }
    
    const int samplesConsumed = std::min(samples, newDataLength);

    return samplesConsumed;
}

void Synthesizer::waitProcessed() {
    {
        std::unique_lock<std::mutex> lk(m_lock0);
        m_cv0.wait(lk, [this] { return m_processed; });
    }
}

void Synthesizer::writeInput(
    const double *data,
    const GearWhine::SampleInput *drivetrain)
{
    std::lock_guard<std::mutex> lock(m_lock0); // The rendering thread reads the same buffers

    m_inputWriteOffset += (double)m_audioSampleRate / m_inputSampleRate;
    if (m_inputWriteOffset >= (double)m_inputBufferSize) {
        m_inputWriteOffset -= (double)m_inputBufferSize;
    }

    const double distance =
        inputDistance(m_inputWriteOffset, m_lastInputSampleOffset);
    int samplesWritten = 0;
    for (int i = 0; i < m_inputChannelCount; ++i) {
        RingBuffer<float> &buffer = m_inputChannels[i].data;
        const double lastInputSample = m_inputChannels[i].lastInputSample;
        const size_t baseIndex = buffer.writeIndex();
        double s =
            inputDistance(baseIndex, m_lastInputSampleOffset);
        int count = 0;
        for (; s <= distance; s += 1.0) {
            if (s >= m_inputBufferSize) s -= m_inputBufferSize;

            const double f = (distance > 0.0) ? (s / distance) : 1.0;
            const double sample = lastInputSample * (1 - f) + data[i] * f;

            buffer.write(m_filters[i].antialiasing.fast_f(static_cast<float>(sample)));
            ++count;
        }
        if (i == 0) samplesWritten = count;

        m_inputChannels[i].lastInputSample = data[i];
    }

    const GearWhine::SampleInput cur =
        (drivetrain != nullptr) ? *drivetrain : GearWhine::SampleInput{};
    const GearWhine::SampleInput prev = m_lastDrivetrainInput;
    for (int k = 0; k < samplesWritten; ++k) {
        const float f = (samplesWritten > 0)
            ? static_cast<float>(k + 1) / static_cast<float>(samplesWritten)
            : 1.0f;
        GearWhine::SampleInput interp = cur;
        interp.driveshaftHz = prev.driveshaftHz + (cur.driveshaftHz - prev.driveshaftHz) * f;
        interp.engineHz = prev.engineHz + (cur.engineHz - prev.engineHz) * f;
        interp.clutchTorqueNm = prev.clutchTorqueNm + (cur.clutchTorqueNm - prev.clutchTorqueNm) * f;
        interp.clutch = prev.clutch + (cur.clutch - prev.clutch) * f;
        interp.throttle = prev.throttle + (cur.throttle - prev.throttle) * f;
        m_drivetrainData.write(interp);
    }
    m_lastDrivetrainInput = cur;

    m_lastInputSampleOffset = m_inputWriteOffset;
}

void Synthesizer::endInputBlock() {
    std::unique_lock<std::mutex> lk(m_lock0);

    for (int i = 0; i < m_inputChannelCount; ++i) {
        m_inputChannels[i].data.removeBeginning(m_inputSamplesRead);
    }
    m_drivetrainData.removeBeginning(m_inputSamplesRead);

    if (m_inputChannelCount != 0) {
        m_latency = m_inputChannels[0].data.size();
    }
    
    m_inputSamplesRead = 0;
    m_processed = false;

    lk.unlock();
    m_cv0.notify_one();
}

void Synthesizer::audioRenderingThread() {
    while (m_run) {
        renderAudio();
    }
}

#undef max
void Synthesizer::renderAudio() {
    std::unique_lock<std::mutex> lk0(m_lock0);

    m_cv0.wait(lk0, [this] {
        const bool inputAvailable =
            m_inputChannels[0].data.size() > 0
            && m_audioBuffer.size() < 2000;
        return !m_run || (inputAvailable && !m_processed);
    });

    const int n = std::min(
        std::max(0, 2000 - (int)m_audioBuffer.size()),
        (int)m_inputChannels[0].data.size());

    for (int i = 0; i < m_inputChannelCount; ++i) {
        m_inputChannels[i].data.read(n, m_inputChannels[i].transferBuffer);
    }
    m_drivetrainData.read(n, m_drivetrainTransferBuffer);
    
    const AudioParameters params = m_audioParameters;
    m_inputSamplesRead = n;
    m_processed = true;

    lk0.unlock();

    applyFilterParameters(params);

    for (int i = 0; i < n; ++i) {
        const float signal = renderSample(i, params);

        // Other threads read this buffer and the leveler. One sample at a time, so that they
        // don't have to wait for the whole block.
        std::lock_guard<std::mutex> lock(m_lock0);
        m_audioBuffer.write(quantizeSample(signal, params));
    }

    m_cv0.notify_one();
}

int Synthesizer::availableInputSamples() const {
    std::lock_guard<std::mutex> lk0(m_lock0);
    if (m_inputChannelCount == 0) {
        return 0;
    }

    return static_cast<int>(m_inputChannels[0].data.size());
}

int Synthesizer::renderAudioFloat(float *output, int maxSamples) {
    if (output == nullptr) {
        return 0;
    }

    const InputBlock block = takeInput(maxSamples);
    renderInput(block, output);
    return block.samples;
}

Synthesizer::InputBlock Synthesizer::takeInput(int maxSamples) {
    InputBlock block;
    if (maxSamples <= 0 || m_inputChannelCount == 0) {
        return block;
    }

    {
        std::lock_guard<std::mutex> lk0(m_lock0);
        block.samples = std::min(
            maxSamples,
            std::min(m_inputBufferSize, static_cast<int>(m_inputChannels[0].data.size())));

        if (block.samples > 0) {
            for (int i = 0; i < m_inputChannelCount; ++i) {
                m_inputChannels[i].data.readAndRemove(block.samples, m_inputChannels[i].transferBuffer);
            }
            m_drivetrainData.readAndRemove(block.samples, m_drivetrainTransferBuffer);
        }

        block.parameters = m_audioParameters;
        m_processed = true;
    }

    m_cv0.notify_one();
    return block;
}

void Synthesizer::renderInput(const InputBlock &block, float *output) {
    if (block.samples <= 0) {
        return;
    }

    applyFilterParameters(block.parameters);
    for (int i = 0; i < block.samples; ++i) {
        output[i] = renderSample(i, block.parameters) * block.parameters.volume;
    }
}

double Synthesizer::getLatency() const {
    return (double)m_latency / m_audioSampleRate;
}

int Synthesizer::inputDelta(int s1, int s0) const {
    return (s1 < s0)
        ? m_inputBufferSize - s0 + s1
        : s1 - s0;
}

double Synthesizer::inputDistance(double s1, double s0) const {
    return (s1 < s0)
        ? (double)m_inputBufferSize - s0 + s1
        : s1 - s0;
}

void Synthesizer::setInputSampleRate(double sampleRate) {
    if (sampleRate != m_inputSampleRate) {
        std::lock_guard<std::mutex> lock(m_lock0);
        m_inputSampleRate = sampleRate;
    }
}

void Synthesizer::applyFilterParameters(const AudioParameters &params) {
    float avgIrNorm = 0.0f;
    for (int i = 0; i < m_inputChannelCount; ++i) {
        m_filters[i].airNoiseLowPass.setCutoffFrequency(
            static_cast<float>(params.airNoiseFrequencyCutoff), m_audioSampleRate);
        m_filters[i].jitterFilter.setJitterScale(params.inputSampleNoise);
        avgIrNorm += m_filters[i].irNorm;
    }
    if (m_inputChannelCount > 0) {
        avgIrNorm /= static_cast<float>(m_inputChannelCount);
    }
    if (avgIrNorm > 1e-6f) {
        // Follows the loudness of engines with other exhaust lengths, IR volumes or hf_gain
        const float hf = std::max(params.dF_F_mix, 0.002f);
        m_gearWhineScale = m_gearWhinePipeScale * avgIrNorm * hf;
    }
}

float Synthesizer::renderSample(int inputSample, const AudioParameters &params) {
    const float airNoise = params.airNoise;
    const float dF_F_mix = params.dF_F_mix;
    const float convAmount = params.convolution;

    float signal = 0;
    for (int i = 0; i < m_inputChannelCount; ++i) {
        const float jitteredSample =
            m_filters[i].jitterFilter.fast_f(m_inputChannels[i].transferBuffer[inputSample]);

        const float f_in = jitteredSample;
        const float f_dc = m_filters[i].inputDcFilter.fast_f(f_in);
        const float f = f_in - f_dc;
        const float f_p = m_filters[i].derivative.f(f_in);

        const float noise = m_filters[i].airNoiseRng.nextUnitSigned();
        const float r =
            m_filters[i].airNoiseLowPass.fast_f(noise);
        const float r_mixed =
            airNoise * r + (1 - airNoise);

        float v_in =
            f_p * dF_F_mix
            + f * r_mixed * (1 - dF_F_mix);
        if (std::fpclassify(v_in) == FP_SUBNORMAL) {
            v_in = 0;
        }

        const float v =
            convAmount * m_filters[i].convolution.f(v_in)
            + (1 - convAmount) * v_in;

        signal += v;
    }

    const float cabinStep = 20.0f / m_audioSampleRate; // Moves in or out in 50 ms
    m_cabinMix += std::clamp(params.cabin - m_cabinMix, -cabinStep, cabinStep);
    if (m_cabinMix > 0) {
        signal += m_cabinMix * (m_cabinFilter.f(signal) - signal);
    }
    else {
        m_cabinFilter.skip(signal);
    }

    const float targetWhine = params.gearWhineEnabled
        ? std::max(0.0f, params.gearWhineVolume)
        : 0.0f;
    const float whineStep = 25.0f / m_audioSampleRate; // 40 ms click-free crossfade
    m_gearWhineMix += std::clamp(targetWhine - m_gearWhineMix, -whineStep, whineStep);
    if (m_gearWhineMix > 0.0f && m_gearWhine.isInitialized()) {
        // Measured on the 2007 Mustang V6 at a steady speed (docs/simulator-notes.md): mild in the
        // cabin, nearly masked by the exhaust outside
        constexpr float OutsideWhine = 2.3e8f;
        constexpr float CabinWhine = 4.6e8f;
        const float level = OutsideWhine + m_cabinMix * (CabinWhine - OutsideWhine);
        signal += m_gearWhineMix * level * m_gearWhineScale
            * m_gearWhine.sample(m_drivetrainTransferBuffer[inputSample]);
    }

    return m_antialiasing.fast_f(signal);
}

int16_t Synthesizer::quantizeSample(float signal, const AudioParameters &params) {
    m_levelingFilter.p_target = params.levelerTarget;
    const float v_leveled = m_levelingFilter.f(signal) * params.volume;
    int r_int = std::lround(v_leveled);
    if (r_int > INT16_MAX) {
        r_int = INT16_MAX;
    }
    else if (r_int < INT16_MIN) {
        r_int = INT16_MIN;
    }

    return static_cast<int16_t>(r_int);
}

double Synthesizer::getLevelerGain() {
    std::lock_guard<std::mutex> lock(m_lock0);
    return m_levelingFilter.getAttenuation();
}

Synthesizer::AudioParameters Synthesizer::getAudioParameters() {
    std::lock_guard<std::mutex> lock(m_lock0);
    return m_audioParameters;
}

void Synthesizer::setAudioParameters(const AudioParameters &params) {
    std::lock_guard<std::mutex> lock(m_lock0);
    m_audioParameters = params;
}
