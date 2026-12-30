#include <gtest/gtest.h>

#include "../include/synthesizer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <new>
#include <vector>

using namespace std::chrono_literals;

void setupStandardSynthesizer(Synthesizer &synth) {
    Synthesizer::Parameters params;
    params.audioBufferSize = 512 * 16;
    params.audioSampleRate = 16;
    params.inputBufferSize = 256;
    params.inputChannelCount = 8;
    params.inputSampleRate = 32;

    Synthesizer::AudioParameters audioParams;
    audioParams.airNoise = 0.0;
    audioParams.inputSampleNoise = 0.0;
    audioParams.levelerMaxGain = 1.0;
    audioParams.levelerMinGain = 1.0;
    audioParams.dF_F_mix = 0.0;
    params.initialAudioParameters = audioParams;

    synth.initialize(params);
}

void setupSynchronizedSynthesizer(Synthesizer &synth) {
    Synthesizer::Parameters params;
    params.audioBufferSize = 512 * 16;
    params.audioSampleRate = 32;
    params.inputBufferSize = 1024;
    params.inputChannelCount = 8;
    params.inputSampleRate = 32;

    Synthesizer::AudioParameters audioParams;
    audioParams.airNoise = 0.0;
    audioParams.inputSampleNoise = 0.0;
    audioParams.levelerMaxGain = 1.0;
    audioParams.levelerMinGain = 1.0;
    audioParams.dF_F_mix = 0.0;
    params.initialAudioParameters = audioParams;

    synth.initialize(params);
}

TEST(SynthesizerTests, SynthesizerSanityCheck) {
    Synthesizer synth;
    setupStandardSynthesizer(synth);
    synth.destroy();
}

// The simulator asks for the latency before any audio is rendered. Left to whatever the memory
// held, it made recordings of the same engine differ between builds.
TEST(SynthesizerTests, LatencyStartsAtZero) {
    alignas(Synthesizer) unsigned char memory[sizeof(Synthesizer)];
    std::fill(std::begin(memory), std::end(memory), 0x55);

    Synthesizer *synth = new (memory) Synthesizer;
    setupStandardSynthesizer(*synth);
    EXPECT_EQ(synth->getLatency(), 0.0);

    synth->destroy();
    synth->~Synthesizer();
}

/*
TEST(SynthesizerTests, SynthesizerConversionTest) {
    Synthesizer synth;
    setupStandardSynthesizer(synth);

    EXPECT_NEAR(synth.inputSampleToTimeOffset(0.0), 0.0, 1E-6);
    EXPECT_NEAR(synth.inputSampleToTimeOffset(1.0), 1 / 32.0, 1E-6);

    EXPECT_NEAR(synth.audioSampleToTimeOffset(0), -0.5, 1E-6);

    synth.destroy();
}

TEST(SynthesizerTests, SynthesizerTrimTest) {
    Synthesizer synth;
    setupStandardSynthesizer(synth);

    const double timeOffset0 = synth.audioSampleToTimeOffset(0);

    synth.trimInput(0.5, false);

    const double timeOffset1 = synth.audioSampleToTimeOffset(8);

    EXPECT_NEAR(timeOffset1, timeOffset0, 1E-6);

    synth.destroy();
}

TEST(SynthesizerTests, SynthesizerSampleTest) {
    Synthesizer synth;
    setupStandardSynthesizer(synth);

    for (int i = 0; i < 1024; ++i) {
        const double v = (double)i;
        const double data[] = { v, v, v, v, v, v, v, v };
        synth.writeInput(data);
    }

    const double end_t = 1023 / 32.0;

    const double v0 = synth.sampleInput(end_t, 0);
    const double v1 = synth.sampleInput(end_t - 1 / 64.0, 0);

    EXPECT_NEAR(v0, 1023.0, 1E-6);
    EXPECT_NEAR(v1, 1022.5, 1E-6);

    synth.trimInput(0.5);

    const double v0_trim = synth.sampleInput(end_t, 0);
    const double v1_trim = synth.sampleInput(end_t - 1 / 64.0, 0);

    EXPECT_NEAR(v0, v0_trim, 1E-6);
    EXPECT_NEAR(v1, v1_trim, 1E-6);

    synth.destroy();
}
*/

TEST(SynthesizerTests, SynthesizerSystemTestSingleThread) {
    constexpr int inputSamples = 64;
    constexpr int outputSamples = 63;

    Synthesizer synth;
    setupSynchronizedSynthesizer(synth);

    int16_t *output = new int16_t[outputSamples];
    int totalSamples = 0;

    for (int i = 0; i < inputSamples;) {
        for (int j = 0; j < 16; ++j, ++i) {
            const double v = (double)i;
            const double data[] = { v, v, v, v, v, v, v, v };
            synth.writeInput(data);
        }

        synth.endInputBlock();
        synth.renderAudio();

        totalSamples += synth.readAudioOutput(16, output + totalSamples);
        int a = 0;
    }

    const int rem = synth.readAudioOutput(outputSamples - totalSamples, output + totalSamples);

    EXPECT_EQ(rem, outputSamples - totalSamples);

    for (int i = 0; i < 16; ++i) {
        EXPECT_EQ(output[i], 0);
    }

    for (int i = 16; i < outputSamples; ++i) {
        EXPECT_EQ(output[i], (i - 16) * 10 * 8);
    }

    synth.destroy();
    delete[] output;
}

TEST(SynthesizerTests, SynthesizerSystemTest) {
    constexpr int inputSamples = 1024;
    constexpr int outputSamples = 1023;

    Synthesizer synth;
    setupSynchronizedSynthesizer(synth);
    synth.startAudioRenderingThread();

    int16_t *output = new int16_t[outputSamples];
    int totalSamples = 0;

    for (int i = 0; i < inputSamples;) {
        for (int j = 0; j < 16; ++j, ++i) {
            const double v = (double)i;
            const double data[] = { v, v, v, v, v, v, v, v };
            synth.writeInput(data);
        }

        const int samplesReturned = synth.readAudioOutput(8, output + totalSamples);
        totalSamples += samplesReturned;
    }

    synth.endInputBlock();
    synth.waitProcessed();

    const int rem = synth.readAudioOutput(outputSamples - totalSamples, output + totalSamples);
    EXPECT_EQ(rem, outputSamples - totalSamples);

    for (int i = 0; i < 16; ++i) {
        EXPECT_EQ(output[i], 0);
    }

    for (int i = 16; i < outputSamples; ++i) {
        EXPECT_EQ(output[i], std::min(32767, (i - 16) * 10 * 8));
    }

    synth.endAudioRenderingThread();
    synth.destroy();

    delete[] output;
}

TEST(SynthesizerTests, SilentImpulseResponseRendersSilence) {
    Synthesizer synth;
    setupStandardSynthesizer(synth);

    const int16_t silence[] = { 0, 0, 0 };
    const double input[8] = { 1, 1, 1, 1, 1, 1, 1, 1 };
    for (int i = 0; i < 8; ++i) synth.initializeImpulseResponse(silence, 3, 1.0f, i);

    int16_t discarded[512 * 16];
    synth.readAudioOutput(512 * 16, discarded);
    for (int i = 0; i < 16; ++i) synth.writeInput(input);
    synth.endInputBlock();
    synth.renderAudio();

    int16_t output[4] = { 1, 1, 1, 1 };
    EXPECT_EQ(synth.readAudioOutput(4, output), 4);
    for (int16_t sample : output) EXPECT_EQ(sample, 0);

    synth.destroy();
}

// Hangs if the rendering thread can miss the notification to stop
TEST(SynthesizerTests, RenderingThreadAlwaysStops) {
    Synthesizer synth;
    setupStandardSynthesizer(synth);
    for (int i = 0; i < 20000; ++i) {
        synth.startAudioRenderingThread();
        synth.endAudioRenderingThread();
    }
    synth.destroy();
}

// Plays a tone, moving into the cabin or out of it at `moveAt`
std::vector<int16_t> renderTone(double frequency, bool startInCabin, bool endInCabin, double seconds, double moveAt) {
    constexpr int Rate = 44100;
    constexpr int Block = 441;

    Synthesizer::Parameters params;
    params.audioSampleRate = params.inputSampleRate = Rate;
    params.audioBufferSize = 4 * Block;
    params.initialAudioParameters.airNoise = 0.0f;
    params.initialAudioParameters.inputSampleNoise = 0.0f;
    params.initialAudioParameters.levelerMinGain = params.initialAudioParameters.levelerMaxGain = 1.0f;
    params.initialAudioParameters.dF_F_mix = 0.0f;

    Synthesizer synth;
    synth.initialize(params);
    const int16_t unfiltered = INT16_MAX;
    synth.initializeImpulseResponse(&unfiltered, 1, 1.0f, 0);

    std::vector<int16_t> output(4 * Block);
    synth.readAudioOutput(4 * Block, output.data());
    output.clear();
    for (int i = 0; i < seconds * Rate;) {
        Synthesizer::AudioParameters audio = synth.getAudioParameters();
        audio.cabin = (i < moveAt * Rate ? startInCabin : endInCabin) ? 1.0f : 0.0f;
        synth.setAudioParameters(audio);
        for (int j = 0; j < Block; ++j, ++i) {
            const double sample = 3000 * std::sin(2 * 3.14159265 * frequency * i / Rate);
            synth.writeInput(&sample);
        }

        synth.endInputBlock();
        synth.renderAudio();
        const size_t size = output.size();
        output.resize(size + Block);
        output.resize(size + synth.readAudioOutput(Block, output.data() + size));
    }

    synth.destroy();
    return output;
}

// Level in the cabin relative to outside, in dB, averaged between two frequencies
double cabinGain(double from, double to) {
    double power[2] = { 0, 0 };
    for (int i = 0; i < 12; ++i) {
        for (bool cabin : { false, true }) {
            const std::vector<int16_t> tone = renderTone(from + (to - from) * i / 11, cabin, cabin, 0.5, 0);
            for (size_t k = tone.size() / 2; k < tone.size(); ++k) power[cabin] += double(tone[k]) * tone[k];
        }
    }

    return 10 * std::log10(power[1] / power[0]);
}

// Expected: the average of 411 copies of one small hatchback, relative to 50-200 Hz, from Fig. 2
// of Hills et al. 2008, https://doi.org/10.1016/j.jsv.2008.09.029. Even those copies differ by
// about 5 dB.
TEST(SynthesizerTests, CabinDullsTheSoundLikeARealCar) {
    EXPECT_NEAR(cabinGain(50, 200), 0, 3);
    EXPECT_NEAR(cabinGain(250, 500), -7.5, 4);
    EXPECT_NEAR(cabinGain(600, 1600), -19.5, 5);
}

TEST(SynthesizerTests, MovingIntoTheCabinAndOutDoesNotClick) {
    const auto roughest = [](const std::vector<int16_t> &audio, size_t from) {
        int most = 0;
        for (size_t i = from; i + 1 < audio.size(); ++i) {
            most = std::max(most, std::abs(audio[i + 1] - 2 * audio[i] + audio[i - 1]));
        }
        return most;
    };

    // Moves at several points of the wave, as a jump may not show at all of them
    for (double frequency : { 197.0, 211.0, 230.0, 247.0 }) {
        const std::vector<int16_t> outside = renderTone(frequency, false, false, 1, 0);
        const std::vector<int16_t> cabin = renderTone(frequency, true, true, 1, 0);
        const int usual = std::max(roughest(outside, 22050), roughest(cabin, 22050));
        for (bool inwards : { true, false }) {
            const std::vector<int16_t> moving = renderTone(frequency, !inwards, inwards, 1, 0.6);
            EXPECT_LE(roughest(moving, 22050), usual + 10);

            // Right after the 50 ms fade, it sounds as if it had always been there
            const std::vector<int16_t> &settled = inwards ? cabin : outside;
            for (size_t i = 28700; i < moving.size(); ++i) ASSERT_NEAR(moving[i], settled[i], 2);
        }
    }
}
