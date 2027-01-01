#ifndef ATG_ENGINE_SIM_ENGINE_SYNTHESIZER_H
#define ATG_ENGINE_SIM_ENGINE_SYNTHESIZER_H

#include "convolution_filter.h"
#include "gear_whine.h"
#include "leveling_filter.h"
#include "derivative_filter.h"
#include "low_pass_filter.h"
#include "jitter_filter.h"
#include "ring_buffer.h"
#include "butterworth_low_pass_filter.h"

#include <cinttypes>
#include <cstdint>
#include <thread>
#include <mutex>
#include <atomic>
#include <condition_variable>

class Synthesizer {
    public:
        struct AudioParameters {
            float volume = 1.0f;
            float convolution = 1.0f;
            float dF_F_mix = 0.01f;
            float inputSampleNoise = 0.5f;
            float inputSampleNoiseFrequencyCutoff = 10000.0f;
            float airNoise = 1.0f;
            float airNoiseFrequencyCutoff = 2000.0f;
            float cabin = 0.0f; // 0 = heard from outside, 1 = from the driver's seat
            bool gearWhineEnabled = true;
            float gearWhineVolume = 1.0f;
            float levelerTarget = 30000.0f;
            float levelerMaxGain = 1.9f;
            float levelerMinGain = 0.00001f;
        };

        struct Parameters {
            int inputChannelCount = 1;
            int inputBufferSize = 1024;
            int audioBufferSize = 44100;
            float inputSampleRate = 10000;
            float audioSampleRate = 44100;
            AudioParameters initialAudioParameters;
        };

        struct InputChannel {
            RingBuffer<float> data;
            float *transferBuffer = nullptr;
            double lastInputSample = 0.0f;
        };

        struct InputBlock {
            int samples = 0;
            AudioParameters parameters; // As they were when the input was taken
        };

        // SplitMix64. One per channel, so the noise depends on neither rand() nor thread timing
        struct ChannelRng {
            uint64_t state = 0;

            void seed(uint64_t value) {
                state = value;
                state = next();
            }

            uint64_t next() {
                uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
                z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
                z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
                return z ^ (z >> 31);
            }

            float nextUnitSigned() {
                constexpr float scale = 1.0f / static_cast<float>(1u << 23);
                return static_cast<float>(next() >> 40) * scale - 1.0f;
            }
        };

        struct ProcessingFilters {
            ConvolutionFilter convolution;
            DerivativeFilter derivative;
            JitterFilter jitterFilter;
            ButterworthLowPassFilter<float> airNoiseLowPass;
            LowPassFilter inputDcFilter;
            ButterworthLowPassFilter<double> antialiasing;
            ChannelRng airNoiseRng;
            float irNorm = 0.0f;
        };

    public:
        Synthesizer();
        ~Synthesizer();

        void initialize(const Parameters &p);
        void initializeImpulseResponse(
            const int16_t *impulseResponse,
            unsigned int samples,
            float volume,
            int index);
        void initializeGearWhine(
            const GearWhine::Parameters &params,
            float exhaustPipeScale);
        void startAudioRenderingThread();
        void endAudioRenderingThread();
        void destroy();

        int readAudioOutput(int samples, int16_t *buffer);

        void writeInput(
            const double *data,
            const GearWhine::SampleInput *drivetrain = nullptr);
        void endInputBlock();

        void waitProcessed();

        void audioRenderingThread();
        void renderAudio();

        // Unleveled samples, straight to the caller. Use either these or renderAudio() and its
        // thread on a synthesizer, never both: they track the input they have read differently.
        int availableInputSamples() const;
        int renderAudioFloat(float *output, int maxSamples);

        // The two halves of renderAudioFloat(), to render on another thread. Take input on the
        // thread that writes it, and only once the block taken before is rendered: they share
        // one buffer. More input may be written meanwhile.
        InputBlock takeInput(int maxSamples);
        void renderInput(const InputBlock &block, float *output);

        double getLatency() const;

        int inputDelta(int s1, int s0) const;
        double inputDistance(double s1, double s0) const;

        void setInputSampleRate(double sampleRate);
        double getInputSampleRate() const { return m_inputSampleRate; }

        void applyFilterParameters(const AudioParameters &params);
        float renderSample(int inputOffset, const AudioParameters &params);
        int16_t quantizeSample(float signal, const AudioParameters &params);

        double getLevelerGain();
        AudioParameters getAudioParameters();
        void setAudioParameters(const AudioParameters &params);

    //protected:
        ButterworthLowPassFilter<float> m_antialiasing;
        LevelingFilter m_levelingFilter;
        ConvolutionFilter m_cabinFilter;
        float m_cabinMix; // Follows AudioParameters::cabin without clicking
        GearWhine m_gearWhine;
        RingBuffer<GearWhine::SampleInput> m_drivetrainData;
        GearWhine::SampleInput *m_drivetrainTransferBuffer;
        GearWhine::SampleInput m_lastDrivetrainInput;
        float m_gearWhineMix;
        float m_gearWhinePipeScale;
        float m_gearWhineScale;
        InputChannel *m_inputChannels;
        AudioParameters m_audioParameters;
        int m_inputChannelCount;
        int m_inputBufferSize;
        int m_inputSamplesRead;
        int m_latency;
        double m_inputWriteOffset;
        double m_lastInputSampleOffset;

        RingBuffer<int16_t> m_audioBuffer;
        int m_audioBufferSize;

        float m_inputSampleRate;
        float m_audioSampleRate;

        std::thread *m_thread;
        std::atomic<bool> m_run;
        bool m_processed;

        mutable std::mutex m_lock0;
        std::condition_variable m_cv0;

        ProcessingFilters *m_filters;
};

#endif /* ATG_ENGINE_SIM_ENGINE_SYNTHESIZER_H */
