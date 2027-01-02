#include <gtest/gtest.h>

#include "../include/synthesizer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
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

namespace {

std::vector<int16_t> renderAirNoiseInt16(
    int channels,
    bool channel0Active,
    bool channel1Active,
    float airNoise,
    unsigned int globalSeed,
    int extraGlobalRandPerBlock)
{
    constexpr int Rate = 44100;
    constexpr int Block = 441;
    constexpr int Blocks = 8;

    Synthesizer::Parameters params;
    params.inputChannelCount = channels;
    params.audioSampleRate = params.inputSampleRate = Rate;
    params.inputBufferSize = 4 * Block;
    params.audioBufferSize = 4 * Block;
    params.initialAudioParameters.airNoise = airNoise;
    params.initialAudioParameters.inputSampleNoise = 0.0f;
    params.initialAudioParameters.dF_F_mix = 0.0f;
    params.initialAudioParameters.convolution = 0.0f;
    params.initialAudioParameters.levelerMinGain = params.initialAudioParameters.levelerMaxGain = 1.0f;

    Synthesizer synth;
    synth.initialize(params);
    const int16_t unitImpulse = INT16_MAX;
    for (int ch = 0; ch < channels; ++ch) {
        synth.initializeImpulseResponse(&unitImpulse, 1, 1.0f, ch);
    }

    std::vector<int16_t> discard(4 * Block);
    synth.readAudioOutput(4 * Block, discard.data());

    std::srand(globalSeed);
    std::vector<int16_t> output;
    output.reserve(Blocks * Block);
    std::vector<double> input(channels, 0.0);

    for (int b = 0; b < Blocks; ++b) {
        for (int r = 0; r < extraGlobalRandPerBlock; ++r) {
            (void)std::rand();
        }
        for (int j = 0; j < Block; ++j) {
            const int sampleIndex = b * Block + j;
            const double tone = 15000.0 * std::sin(2.0 * 3.14159265 * 200.0 * sampleIndex / Rate);
            if (channels > 0) input[0] = channel0Active ? tone : 0.0;
            if (channels > 1) input[1] = channel1Active ? tone : 0.0;
            synth.writeInput(input.data());
        }

        synth.endInputBlock();
        synth.renderAudio();
        const size_t offset = output.size();
        output.resize(offset + Block);
        output.resize(offset + synth.readAudioOutput(Block, output.data() + offset));
    }

    synth.destroy();
    return output;
}

} // namespace

TEST(SynthesizerTests, AirNoiseIsIndependentOfGlobalRand) {
    const std::vector<int16_t> runA = renderAirNoiseInt16(2, true, true, 1.0f, 1u, 0);
    const std::vector<int16_t> runB = renderAirNoiseInt16(2, true, true, 1.0f, 99999u, 7);
    const std::vector<int16_t> noiseFree = renderAirNoiseInt16(2, true, true, 0.0f, 1u, 0);

    ASSERT_FALSE(runA.empty());
    EXPECT_EQ(runA, runB);
    EXPECT_NE(runA, noiseFree);
}

TEST(SynthesizerTests, EachChannelUsesItsOwnAirNoiseLowPass) {
    const std::vector<int16_t> oneChannel = renderAirNoiseInt16(1, true, false, 1.0f, 1u, 0);
    const std::vector<int16_t> twoChannelsSecondSilent = renderAirNoiseInt16(2, true, false, 1.0f, 1u, 0);
    const std::vector<int16_t> twoChannelsFirstSilent = renderAirNoiseInt16(2, false, true, 1.0f, 1u, 0);
    const std::vector<int16_t> channel1NoiseFree = renderAirNoiseInt16(2, false, true, 0.0f, 1u, 0);

    ASSERT_FALSE(oneChannel.empty());
    EXPECT_EQ(oneChannel, twoChannelsSecondSilent);
    EXPECT_NE(twoChannelsFirstSilent, oneChannel);
    EXPECT_NE(twoChannelsFirstSilent, channel1NoiseFree);

    const bool channel1HasNonZeroSignal = std::any_of(
        twoChannelsFirstSilent.begin(),
        twoChannelsFirstSilent.end(),
        [](int16_t sample) { return sample != 0; });
    EXPECT_TRUE(channel1HasNonZeroSignal);
}

TEST(SynthesizerTests, FloatOutputPreservesDynamicRangeWithoutLevelingOrClipping) {
    constexpr int Rate = 44100;
    constexpr int Block = 441;

    const auto renderWithAmplitude = [&](double amplitude) {
        Synthesizer::Parameters params;
        params.inputChannelCount = 1;
        params.audioSampleRate = params.inputSampleRate = Rate;
        params.inputBufferSize = 4 * Block;
        params.audioBufferSize = 4 * Block;
        params.initialAudioParameters.airNoise = 0.0f;
        params.initialAudioParameters.inputSampleNoise = 0.0f;
        params.initialAudioParameters.dF_F_mix = 0.0f;
        params.initialAudioParameters.convolution = 0.0f;
        // Leave default leveler settings active to verify the float path bypasses them.

        Synthesizer synth;
        synth.initialize(params);
        const int16_t unitImpulse = INT16_MAX;
        synth.initializeImpulseResponse(&unitImpulse, 1, 1.0f, 0);

        std::vector<float> output;
        for (int b = 0; b < 4; ++b) {
            for (int j = 0; j < Block; ++j) {
                const int sampleIndex = b * Block + j;
                const double sample = amplitude * std::sin(2.0 * 3.14159265 * 200.0 * sampleIndex / Rate);
                synth.writeInput(&sample);
            }
            synth.endInputBlock();
            const int available = synth.availableInputSamples();
            EXPECT_GT(available, 0);
            const size_t offset = output.size();
            output.resize(offset + available);
            const int rendered = synth.renderAudioFloat(output.data() + offset, available);
            EXPECT_EQ(rendered, available);
        }

        synth.destroy();
        return output;
    };

    const std::vector<float> loud = renderWithAmplitude(100000.0);
    const std::vector<float> quiet = renderWithAmplitude(0.01);

    ASSERT_EQ(loud.size(), quiet.size());
    ASSERT_FALSE(loud.empty());

    float loudPeak = 0.0f;
    float quietPeak = 0.0f;
    for (float s : loud) loudPeak = std::max(loudPeak, std::abs(s));
    for (float s : quiet) quietPeak = std::max(quietPeak, std::abs(s));

    // Above INT16_MAX (32767) without clipping, and linear down to tiny amplitudes.
    EXPECT_GT(loudPeak, 80000.0f);
    EXPECT_GT(quietPeak, 0.008f);
    EXPECT_NEAR(loudPeak / quietPeak, 1.0e7f, 1.0e4f);
}

TEST(SynthesizerTests, FloatOutputMatchesUnleveledInt16AndSupportsChunkedReads) {
    constexpr int Rate = 44100;
    constexpr int Block = 441;

    const auto makeSynth = [&](Synthesizer &synth) {
        Synthesizer::Parameters params;
        params.inputChannelCount = 2;
        params.audioSampleRate = params.inputSampleRate = Rate;
        params.inputBufferSize = 4 * Block;
        params.audioBufferSize = 4 * Block;
        params.initialAudioParameters.airNoise = 1.0f;
        params.initialAudioParameters.inputSampleNoise = 0.0f;
        params.initialAudioParameters.dF_F_mix = 0.01f;
        params.initialAudioParameters.convolution = 0.0f;
        params.initialAudioParameters.volume = 0.75f;
        params.initialAudioParameters.levelerMinGain = params.initialAudioParameters.levelerMaxGain = 1.0f;
        synth.initialize(params);
        const int16_t unitImpulse = INT16_MAX;
        synth.initializeImpulseResponse(&unitImpulse, 1, 1.0f, 0);
        synth.initializeImpulseResponse(&unitImpulse, 1, 1.0f, 1);
    };

    Synthesizer intSynth, floatFullSynth, floatChunkSynth;
    makeSynth(intSynth);
    makeSynth(floatFullSynth);
    makeSynth(floatChunkSynth);

    std::vector<int16_t> discard(4 * Block);
    intSynth.readAudioOutput(4 * Block, discard.data());

    std::vector<int16_t> intOut;
    std::vector<float> floatFullOut;
    std::vector<float> floatChunkOut;

    for (int b = 0; b < 4; ++b) {
        for (int j = 0; j < Block; ++j) {
            const int sampleIndex = b * Block + j;
            const double input[2] = {
                400.0 * std::sin(2.0 * 3.14159265 * 180.0 * sampleIndex / Rate),
                300.0 * std::sin(2.0 * 3.14159265 * 260.0 * sampleIndex / Rate)
            };
            intSynth.writeInput(input);
            floatFullSynth.writeInput(input);
            floatChunkSynth.writeInput(input);
        }

        intSynth.endInputBlock();
        intSynth.renderAudio();
        const int intAvailable = static_cast<int>(intSynth.m_audioBuffer.size());
        const size_t intOffset = intOut.size();
        intOut.resize(intOffset + intAvailable);
        intOut.resize(intOffset + intSynth.readAudioOutput(intAvailable, intOut.data() + intOffset));

        floatFullSynth.endInputBlock();
        const int available = floatFullSynth.availableInputSamples();
        const size_t floatOffset = floatFullOut.size();
        floatFullOut.resize(floatOffset + available);
        ASSERT_EQ(floatFullSynth.renderAudioFloat(floatFullOut.data() + floatOffset, available), available);

        floatChunkSynth.endInputBlock();
        float chunk[17];
        while (int got = floatChunkSynth.renderAudioFloat(chunk, 17)) {
            floatChunkOut.insert(floatChunkOut.end(), chunk, chunk + got);
        }
        EXPECT_EQ(floatChunkSynth.availableInputSamples(), 0);
        EXPECT_EQ(floatChunkSynth.renderAudioFloat(chunk, 17), 0);
    }

    ASSERT_EQ(floatFullOut.size(), intOut.size());
    ASSERT_FALSE(floatFullOut.empty());
    EXPECT_EQ(floatChunkOut, floatFullOut);

    for (size_t i = 0; i < intOut.size(); ++i) {
        EXPECT_EQ(std::lround(floatFullOut[i]), static_cast<long>(intOut[i])) << "at sample " << i;
    }

    intSynth.destroy();
    floatFullSynth.destroy();
    floatChunkSynth.destroy();
}

// Rendering may overlap with writing the next block. The simulator chooses its number of steps by
// the latency, so that mustn't depend on how far the rendering is either.
TEST(SynthesizerTests, TakenInputRendersTheSameWhileMoreIsWritten) {
    constexpr int Rate = 44100;
    constexpr int Block = 441;
    constexpr int Blocks = 40;

    const auto render = [&](bool overlap, std::vector<double> &latencies) {
        Synthesizer::Parameters params;
        params.inputChannelCount = 2;
        params.audioSampleRate = params.inputSampleRate = Rate;
        params.inputBufferSize = 4 * Block; // Wraps around many times
        params.audioBufferSize = 4 * Block;

        Synthesizer synth;
        synth.initialize(params);
        const int16_t response[] = { INT16_MAX, 8000, -4000 };
        for (int i = 0; i < 2; ++i) synth.initializeImpulseResponse(response, 3, 1.0f, i);

        std::vector<float> output(Blocks * Block);
        size_t rendered = 0;
        std::thread renderer;
        for (int b = 0; b < Blocks; ++b) {
            for (int j = 0; j < Block; ++j) {
                const double t = double(b * Block + j) / Rate;
                const double input[2] = { 400 * std::sin(1100 * t), 300 * std::sin(1600 * t) };
                synth.writeInput(input);
            }
            synth.endInputBlock();
            latencies.push_back(synth.getLatency());

            if (renderer.joinable()) renderer.join();
            float *target = output.data() + rendered;
            const int space = static_cast<int>(output.size() - rendered);
            if (overlap) {
                const Synthesizer::InputBlock block = synth.takeInput(space);
                rendered += block.samples;
                renderer = std::thread([&synth, block, target] { synth.renderInput(block, target); });
            }
            else {
                rendered += synth.renderAudioFloat(target, space);
            }
        }

        if (renderer.joinable()) renderer.join();
        synth.destroy();
        output.resize(rendered);
        return output;
    };

    std::vector<double> latencies, overlappedLatencies;
    const std::vector<float> expected = render(false, latencies);
    const std::vector<float> overlapped = render(true, overlappedLatencies);

    ASSERT_GT(expected.size(), size_t((Blocks - 1) * Block));
    EXPECT_EQ(overlapped, expected);
    EXPECT_EQ(overlappedLatencies, latencies);
}

TEST(SynthesizerTests, GearWhineOffLeavesAudioBitIdentical) {
    constexpr int Rate = 44100;
    constexpr int Block = 441;

    const auto render = [](bool initGearWhine, bool enableGearWhine) {
        Synthesizer::Parameters params;
        params.inputChannelCount = 1;
        params.audioSampleRate = params.inputSampleRate = Rate;
        params.inputBufferSize = 4 * Block;
        params.audioBufferSize = 4 * Block;
        params.initialAudioParameters.gearWhineEnabled = enableGearWhine;
        params.initialAudioParameters.gearWhineVolume = 1.0f;

        Synthesizer synth;
        synth.initialize(params);
        const int16_t response[] = { INT16_MAX, 8000, -4000 };
        synth.initializeImpulseResponse(response, 3, 0.01f, 0);
        if (initGearWhine) {
            GearWhine::Parameters gw;
            gw.diffRatio = 3.31;
            gw.gearCount = 2;
            gw.gears[0].ratio = 3.75;
            gw.gears[1].ratio = 2.19;
            synth.initializeGearWhine(gw, 0.43f);
        }

        GearWhine::SampleInput dt;
        dt.driveshaftHz = 32.0f;
        dt.engineHz = 45.0f;
        dt.clutchTorqueNm = 180.0f;
        dt.clutch = 1.0f;
        dt.throttle = 0.5f;
        dt.gear = 1;

        std::vector<float> out;
        for (int b = 0; b < 6; ++b) {
            for (int j = 0; j < Block; ++j) {
                const double t = double(b * Block + j) / Rate;
                const double sample = 5000.0 * std::sin(1100.0 * t);
                synth.writeInput(&sample, &dt);
            }
            synth.endInputBlock();
            const int n = synth.availableInputSamples();
            const size_t off = out.size();
            out.resize(off + n);
            synth.renderAudioFloat(out.data() + off, n);
        }

        synth.destroy();
        return out;
    };

    const std::vector<float> baseline = render(false, false);
    const std::vector<float> whineOff = render(true, false);
    const std::vector<float> whineOn = render(true, true);

    ASSERT_FALSE(baseline.empty());
    EXPECT_EQ(whineOff, baseline);
    EXPECT_NE(whineOn, baseline);
}

TEST(SynthesizerTests, GearWhineIsLouderInTheCabin) {
    constexpr int Rate = 44100;
    constexpr int Block = 441;

    // Of the whine alone, as nothing comes out of the exhaust
    const auto level = [](float cabin, float volume) {
        Synthesizer::Parameters params;
        params.audioSampleRate = params.inputSampleRate = Rate;
        params.inputBufferSize = params.audioBufferSize = 4 * Block;
        params.initialAudioParameters.cabin = cabin;
        params.initialAudioParameters.gearWhineVolume = volume;

        Synthesizer synth;
        synth.initialize(params);
        const int16_t response[] = { INT16_MAX };
        synth.initializeImpulseResponse(response, 1, 0.01f, 0);
        GearWhine::Parameters gw;
        gw.gearCount = 1;
        gw.gears[0].ratio = 1.41;
        synth.initializeGearWhine(gw, 1.0f);

        GearWhine::SampleInput in;
        in.driveshaftHz = 32.0f;
        in.engineHz = 45.0f;
        in.clutchTorqueNm = 25.0f;
        in.clutch = 1.0f;
        in.gear = 0;

        double power = 0;
        std::vector<float> out(2 * Block);
        for (int b = 0; b < 100; ++b) {
            const double silence = 0;
            for (int j = 0; j < Block; ++j) synth.writeInput(&silence, &in);
            synth.endInputBlock();
            const int n = synth.renderAudioFloat(out.data(), 2 * Block);
            if (b < 50) continue;
            for (int j = 0; j < n; ++j) power += double(out[j]) * out[j] / (50 * Block);
        }

        synth.destroy();
        return 10 * std::log10(power);
    };

    const double outside = level(0, 1), cabin = level(1, 1);
    EXPECT_NEAR(cabin - outside, 6, 0.5);
    EXPECT_NEAR(level(1, 2) - cabin, 6, 0.5);
    // What the levels in docs/simulator-notes.md were measured with. Measure them again on a
    // change: the exhaust's loudness has to follow.
    EXPECT_NEAR(cabin, 80.6, 1.5);
}
