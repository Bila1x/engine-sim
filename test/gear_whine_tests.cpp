#include <gtest/gtest.h>

#include "../include/gear_whine.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace {

constexpr double Pi = 3.14159265358979323846;

int gcdInt(int a, int b) {
    a = (a < 0) ? -a : a;
    b = (b < 0) ? -b : b;
    while (b != 0) {
        const int t = a % b;
        a = b;
        b = t;
    }
    return a;
}

// Standard 2007 Mustang V6 drivetrain: T-5 5-speed + 3.31 Ford 7.5" axle
GearWhine::Parameters makeMustangT5Params(float sampleRate = 44100.0f) {
    GearWhine::Parameters p;
    p.sampleRate = sampleRate;
    p.headDriveTeeth = 26;
    p.headDrivenTeeth = 43;
    p.gearboxGain = 1.0f;
    p.diffRatio = 3.31;
    p.diffPinionTeeth = 13;
    p.diffRingTeeth = 43;
    p.axleGain = 1.0f;
    p.gearCount = 5;

    p.gears[0] = { 3.75, 15, 34, 1.0f };
    p.gears[1] = { 2.19, 28, 37, 1.0f };
    p.gears[2] = { 1.41, 34, 29, 1.0f };
    p.gears[3] = { 1.00, 0, 0, 1.0f };   // 4th: direct drive
    p.gears[4] = { 0.72, 53, 23, 1.0f };
    return p;
}

// Goertzel DFT magnitude at an arbitrary target frequency with Hann window
double goertzelMagnitude(const std::vector<float> &samples, double targetHz, double sampleRate) {
    const size_t n = samples.size();
    if (n == 0) return 0.0;

    const double w = 2.0 * Pi * targetHz / sampleRate;
    const double coeff = 2.0 * std::cos(w);
    double s1 = 0.0;
    double s2 = 0.0;

    for (size_t i = 0; i < n; ++i) {
        const double hann = 0.5 * (1.0 - std::cos(2.0 * Pi * static_cast<double>(i) / static_cast<double>(n)));
        const double s0 = static_cast<double>(samples[i]) * hann + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }

    const double re = s1 - s2 * std::cos(w);
    const double im = s2 * std::sin(w);
    return std::sqrt(re * re + im * im) / (0.25 * static_cast<double>(n));
}

double computeRms(const std::vector<float> &samples) {
    if (samples.empty()) return 0.0;
    double sumSq = 0.0;
    for (float x : samples) {
        sumSq += static_cast<double>(x) * static_cast<double>(x);
    }
    return std::sqrt(sumSq / static_cast<double>(samples.size()));
}

std::vector<float> renderSteady(
    GearWhine &gw,
    const GearWhine::SampleInput &in,
    int warmupSamples,
    int captureSamples)
{
    for (int i = 0; i < warmupSamples; ++i) {
        (void)gw.sample(in);
    }
    std::vector<float> out;
    out.reserve(static_cast<size_t>(captureSamples));
    for (int i = 0; i < captureSamples; ++i) {
        out.push_back(gw.sample(in));
    }
    return out;
}

} /* namespace */

TEST(GearWhineTests, UninitializedReturnsZero) {
    GearWhine gw;
    EXPECT_FALSE(gw.isInitialized());

    GearWhine::SampleInput in;
    in.driveshaftHz = 30.0f;
    in.engineHz = 50.0f;
    in.clutchTorqueNm = 150.0f;
    in.clutch = 1.0f;
    in.throttle = 0.5f;
    in.gear = 2;

    EXPECT_EQ(gw.sample(in), 0.0f);

    gw.initialize(makeMustangT5Params());
    EXPECT_TRUE(gw.isInitialized());
}

TEST(GearWhineTests, StandstillOutputsExactZero) {
    GearWhine gw;
    gw.initialize(makeMustangT5Params());

    // Standstill in neutral, clutch open, engine idling
    GearWhine::SampleInput neutralIdle;
    neutralIdle.driveshaftHz = 0.0f;
    neutralIdle.engineHz = 13.0f;
    neutralIdle.clutchTorqueNm = 0.0f;
    neutralIdle.clutch = 0.0f;
    neutralIdle.throttle = 0.0f;
    neutralIdle.gear = -1;

    for (int i = 0; i < 4410; ++i) {
        EXPECT_EQ(gw.sample(neutralIdle), 0.0f);
    }

    // Standstill in 1st gear with clutch open
    GearWhine::SampleInput firstStandstill = neutralIdle;
    firstStandstill.gear = 0;
    for (int i = 0; i < 4410; ++i) {
        EXPECT_EQ(gw.sample(firstStandstill), 0.0f);
    }
}

TEST(GearWhineTests, ToothInferenceAxle) {
    int pinion = 0;
    int ring = 0;

    // 3.31 Ford 7.5" -> exact 13 / 43
    GearWhine::inferAxleTeeth(3.31, pinion, ring);
    EXPECT_EQ(pinion, 13);
    EXPECT_EQ(ring, 43);

    // Other real-world axle ratios + integer fallback (3.00)
    const double ratios[] = { 3.08, 3.27, 3.55, 3.73, 4.10, 3.00 };
    for (double ratio : ratios) {
        GearWhine::inferAxleTeeth(ratio, pinion, ring);
        EXPECT_GE(pinion, 10);
        EXPECT_LE(pinion, 15);
        EXPECT_GT(ring, 0);
        EXPECT_EQ(gcdInt(pinion, ring), 1);
        EXPECT_NEAR(static_cast<double>(ring) / static_cast<double>(pinion), ratio, 0.1);
    }

    // Invalid non-positive ratio
    GearWhine::inferAxleTeeth(0.0, pinion, ring);
    EXPECT_EQ(pinion, 0);
    EXPECT_EQ(ring, 0);
}

TEST(GearWhineTests, ToothInferenceGear) {
    int cs = -1;
    int ms = -1;

    // Direct drive around 1.00 (|ratio - 1.0| < 0.03)
    GearWhine::inferGearTeeth(1.00, 26, 43, cs, ms);
    EXPECT_EQ(cs, 0);
    EXPECT_EQ(ms, 0);

    GearWhine::inferGearTeeth(1.02, 26, 43, cs, ms);
    EXPECT_EQ(cs, 0);
    EXPECT_EQ(ms, 0);

    GearWhine::inferGearTeeth(0.98, 26, 43, cs, ms);
    EXPECT_EQ(cs, 0);
    EXPECT_EQ(ms, 0);

    // Non-direct ratios should yield coprime pairs near cs + ms ~= 62 matching gear ratio
    const double ratios[] = { 3.75, 2.19, 1.41, 0.72 };
    for (double ratio : ratios) {
        GearWhine::inferGearTeeth(ratio, 26, 43, cs, ms);
        EXPECT_GE(cs, 14);
        EXPECT_GE(ms, 18);
        EXPECT_EQ(gcdInt(cs, ms), 1);

        const double achieved = (43.0 / 26.0) * (static_cast<double>(ms) / static_cast<double>(cs));
        EXPECT_NEAR(achieved, ratio, 0.03 * ratio);
        EXPECT_NEAR(cs + ms, 62, 16);
    }
}

TEST(GearWhineTests, DistinctGearFrequencies) {
    constexpr float SampleRate = 44100.0f;
    GearWhine::Parameters params = makeMustangT5Params(SampleRate);
    params.axleGain = 0.0f; // Isolate gearbox speed-gear frequencies

    const float fDs = 25.0f; // Hz
    // Expected speed-gear GMF = fDs * z_ms:
    // 1st (34T): 850 Hz, 2nd (37T): 925 Hz, 3rd (29T): 725 Hz
    const double expectedHz[3] = { 25.0 * 34.0, 25.0 * 37.0, 25.0 * 29.0 };
    const double ratios[3] = { 3.75, 2.19, 1.41 };

    for (int g = 0; g < 3; ++g) {
        GearWhine gw;
        gw.initialize(params);

        GearWhine::SampleInput in;
        in.driveshaftHz = fDs;
        in.engineHz = static_cast<float>(fDs * ratios[g]);
        in.clutchTorqueNm = 160.0f;
        in.clutch = 1.0f;
        in.throttle = 0.5f;
        in.gear = g;

        const std::vector<float> buf = renderSteady(gw, in, 8820, 16384);
        const double magOwn = goertzelMagnitude(buf, expectedHz[g], SampleRate);
        EXPECT_GT(magOwn, 0.05) << "Expected clear GMF peak for gear " << (g + 1);

        for (int other = 0; other < 3; ++other) {
            if (other == g) continue;
            const double magOther = goertzelMagnitude(buf, expectedHz[other], SampleRate);
            EXPECT_GT(magOwn, magOther * 4.0)
                << "Gear " << (g + 1) << " peak at " << expectedHz[g]
                << " Hz should dominate over gear " << (other + 1)
                << " frequency " << expectedHz[other] << " Hz";
        }
    }
}

TEST(GearWhineTests, UnloadedShiftDropExceeds15dB) {
    constexpr float SampleRate = 44100.0f;
    GearWhine gw;
    gw.initialize(makeMustangT5Params(SampleRate));

    // Loaded steady pull in 2nd gear
    GearWhine::SampleInput loaded;
    loaded.driveshaftHz = 32.0f;
    loaded.engineHz = 32.0f * 2.19f;
    loaded.clutchTorqueNm = 200.0f;
    loaded.clutch = 1.0f;
    loaded.throttle = 0.7f;
    loaded.gear = 1;

    const std::vector<float> loadedBuf = renderSteady(gw, loaded, 13230, 8820);
    const double loadedRms = computeRms(loadedBuf);
    ASSERT_GT(loadedRms, 0.05);

    // Clutch pressed and unloaded during shift (allow ~180 ms for envelopes to settle)
    GearWhine::SampleInput unloaded = loaded;
    unloaded.clutchTorqueNm = 0.0f;
    unloaded.clutch = 0.0f;
    unloaded.throttle = 0.0f;
    unloaded.gear = -1;

    const std::vector<float> unloadedBuf = renderSteady(gw, unloaded, 8820, 8820);
    const double unloadedRms = computeRms(unloadedBuf);

    const double dropDb = 20.0 * std::log10((loadedRms + 1e-12) / (unloadedRms + 1e-12));
    EXPECT_GT(dropDb, 15.0) << "Unloaded shift drop was only " << dropDb << " dB";
}

TEST(GearWhineTests, DriveVsCoastAudibilityAndHarmonicShift) {
    constexpr float SampleRate = 44100.0f;
    // Isolate rear axle to measure pure 1x and 2x GMF harmonic balance cleanly
    // At fDs = 30 Hz and 13T pinion: 1x = 390 Hz, 2x = 780 Hz (both cleanly in midband)
    GearWhine::Parameters params = makeMustangT5Params(SampleRate);
    params.gearboxGain = 0.0f;

    GearWhine::SampleInput driveIn;
    driveIn.driveshaftHz = 30.0f;
    driveIn.engineHz = 30.0f * 1.41f;
    driveIn.clutchTorqueNm = 180.0f;
    driveIn.clutch = 1.0f;
    driveIn.throttle = 0.6f;
    driveIn.gear = 2;

    GearWhine::SampleInput coastIn = driveIn;
    coastIn.clutchTorqueNm = -140.0f;
    coastIn.throttle = 0.0f;

    GearWhine gwDrive;
    gwDrive.initialize(params);
    const std::vector<float> driveBuf = renderSteady(gwDrive, driveIn, 13230, 16384);

    GearWhine gwCoast;
    gwCoast.initialize(params);
    const std::vector<float> coastBuf = renderSteady(gwCoast, coastIn, 13230, 16384);

    const double driveRms = computeRms(driveBuf);
    const double coastRms = computeRms(coastBuf);
    EXPECT_GT(driveRms, 0.05);
    EXPECT_GT(coastRms, 0.04);

    const double f1 = 30.0 * 13.0; // 390 Hz
    const double f2 = 2.0 * f1;    // 780 Hz

    const double driveH1 = goertzelMagnitude(driveBuf, f1, SampleRate);
    const double driveH2 = goertzelMagnitude(driveBuf, f2, SampleRate);
    const double coastH1 = goertzelMagnitude(coastBuf, f1, SampleRate);
    const double coastH2 = goertzelMagnitude(coastBuf, f2, SampleRate);

    ASSERT_GT(driveH1, 1e-4);
    ASSERT_GT(coastH1, 1e-4);

    const double driveRatio = driveH2 / driveH1;
    const double coastRatio = coastH2 / coastH1;
    EXPECT_GT(coastRatio, driveRatio * 1.5)
        << "Coast should emphasize 2nd harmonic relative to 1st (drive H2/H1="
        << driveRatio << ", coast H2/H1=" << coastRatio << ")";
}

TEST(GearWhineTests, FourthDirectDriveGearboxQuieterThanThird) {
    constexpr float SampleRate = 44100.0f;

    // 1. Gearbox isolated: 4th direct drive must be substantially quieter than 3rd
    GearWhine::Parameters gbOnly = makeMustangT5Params(SampleRate);
    gbOnly.axleGain = 0.0f;

    GearWhine::SampleInput thirdIn;
    thirdIn.driveshaftHz = 40.0f;
    thirdIn.engineHz = 40.0f * 1.41f;
    thirdIn.clutchTorqueNm = 160.0f;
    thirdIn.clutch = 1.0f;
    thirdIn.throttle = 0.5f;
    thirdIn.gear = 2; // 3rd gear (1.41)

    GearWhine::SampleInput fourthIn = thirdIn;
    fourthIn.engineHz = 40.0f * 1.00f;
    fourthIn.gear = 3; // 4th gear (1.00 direct drive)

    GearWhine gw3;
    gw3.initialize(gbOnly);
    const double rms3 = computeRms(renderSteady(gw3, thirdIn, 13230, 8820));

    GearWhine gw4;
    gw4.initialize(gbOnly);
    const double rms4 = computeRms(renderSteady(gw4, fourthIn, 13230, 8820));

    const double diffDb = 20.0 * std::log10((rms3 + 1e-12) / (rms4 + 1e-12));
    EXPECT_GT(diffDb, 12.0)
        << "4th direct-drive gearbox should be much quieter than 3rd (diff=" << diffDb << " dB)";

    // 2. Full drivetrain in 4th still produces clear rear-axle tone at 40 * 13 = 520 Hz
    GearWhine gwFull;
    gwFull.initialize(makeMustangT5Params(SampleRate));
    const std::vector<float> full4Buf = renderSteady(gwFull, fourthIn, 13230, 16384);
    const double axlePeak = goertzelMagnitude(full4Buf, 40.0 * 13.0, SampleRate);
    EXPECT_GT(axlePeak, 0.05);
}

TEST(GearWhineTests, FiniteBoundedAcrossShiftsAndDeterministicOnReset) {
    constexpr float SampleRate = 44100.0f;
    GearWhine::Parameters params = makeMustangT5Params(SampleRate);

    auto runScenario = [&](GearWhine &gw) {
        std::vector<float> out;
        const int totalSamples = static_cast<int>(SampleRate * 1.6f); // 1.6 s multi-shift sweep
        out.reserve(static_cast<size_t>(totalSamples));

        for (int i = 0; i < totalSamples; ++i) {
            const float t = static_cast<float>(i) / SampleRate;
            GearWhine::SampleInput in;

            if (t < 0.10f) {
                // Standstill neutral
                in.driveshaftHz = 0.0f;
                in.engineHz = 14.0f;
                in.clutchTorqueNm = 0.0f;
                in.clutch = 0.0f;
                in.throttle = 0.0f;
                in.gear = -1;
            }
            else if (t < 0.45f) {
                // 1st gear pull
                in.driveshaftHz = 5.0f + 40.0f * (t - 0.10f);
                in.engineHz = in.driveshaftHz * 3.75f;
                in.clutchTorqueNm = 260.0f;
                in.clutch = 1.0f;
                in.throttle = 0.9f;
                in.gear = 0;
            }
            else if (t < 0.55f) {
                // 1-2 shift unloaded
                in.driveshaftHz = 19.0f;
                in.engineHz = 55.0f;
                in.clutchTorqueNm = 0.0f;
                in.clutch = 0.0f;
                in.throttle = 0.0f;
                in.gear = -1;
            }
            else if (t < 0.70f) {
                // Zero-throttle clutch reengagement into 2nd (triggers shift shock damping)
                in.driveshaftHz = 19.0f;
                in.engineHz = 52.0f; // slight slip vs 19 * 2.19 = 41.6 Hz
                in.clutchTorqueNm = 220.0f;
                in.clutch = 1.0f;
                in.throttle = 0.0f;
                in.gear = 1;
            }
            else if (t < 1.05f) {
                // 2nd -> 3rd -> 4th -> 5th quick shifts under load
                in.driveshaftHz = 28.0f + 25.0f * (t - 0.70f);
                if (t < 0.80f) {
                    in.gear = 1;
                    in.engineHz = in.driveshaftHz * 2.19f;
                }
                else if (t < 0.90f) {
                    in.gear = 2;
                    in.engineHz = in.driveshaftHz * 1.41f;
                }
                else if (t < 0.98f) {
                    in.gear = 3;
                    in.engineHz = in.driveshaftHz * 1.00f;
                }
                else {
                    in.gear = 4;
                    in.engineHz = in.driveshaftHz * 0.72f;
                }
                in.clutchTorqueNm = 180.0f;
                in.clutch = 1.0f;
                in.throttle = 0.6f;
            }
            else if (t < 1.35f) {
                // Overrun coast torque reversal (triggers backlash nudge)
                in.driveshaftHz = 36.0f - 20.0f * (t - 1.05f);
                in.engineHz = in.driveshaftHz * 1.41f;
                in.clutchTorqueNm = -150.0f;
                in.clutch = 1.0f;
                in.throttle = 0.0f;
                in.gear = 2;
            }
            else {
                // Stop back to neutral
                in.driveshaftHz = 0.0f;
                in.engineHz = 13.0f;
                in.clutchTorqueNm = 0.0f;
                in.clutch = 0.0f;
                in.throttle = 0.0f;
                in.gear = -1;
            }

            const float y = gw.sample(in);
            EXPECT_TRUE(std::isfinite(y)) << "Non-finite output at sample " << i;
            EXPECT_LT(std::abs(y), 20.0f) << "Unbounded output " << y << " at sample " << i;
            out.push_back(y);
        }
        return out;
    };

    GearWhine gw;
    gw.initialize(params);
    const std::vector<float> pass1 = runScenario(gw);

    // Feed bad NaN/Inf inputs before reset to verify resilience
    GearWhine::SampleInput bad;
    bad.driveshaftHz = std::numeric_limits<float>::quiet_NaN();
    bad.engineHz = std::numeric_limits<float>::infinity();
    bad.clutchTorqueNm = -std::numeric_limits<float>::infinity();
    bad.clutch = std::numeric_limits<float>::quiet_NaN();
    bad.throttle = std::numeric_limits<float>::quiet_NaN();
    bad.gear = 99;
    EXPECT_TRUE(std::isfinite(gw.sample(bad)));

    // Reset must restore bit-for-bit identical deterministic output
    gw.reset();
    const std::vector<float> pass2 = runScenario(gw);
    ASSERT_EQ(pass1.size(), pass2.size());
    for (size_t i = 0; i < pass1.size(); ++i) {
        EXPECT_EQ(pass1[i], pass2[i]) << "Mismatch after reset at sample " << i;
    }
}

TEST(GearWhineTests, HeadGearSoundsAtInputShaftTimesItsTeeth) {
    constexpr float SampleRate = 44100.0f;
    GearWhine::Parameters params = makeMustangT5Params(SampleRate);
    params.axleGain = 0.0f;

    // 5th: the head gear's 40 * 0.72 * 26 = 749 Hz is far from the speed gear's 40 * 23 = 920 Hz
    GearWhine::SampleInput in;
    in.driveshaftHz = 40.0f;
    in.engineHz = 40.0f * 0.72f;
    in.clutchTorqueNm = 120.0f;
    in.clutch = 1.0f;
    in.throttle = 0.4f;
    in.gear = 4;

    GearWhine gw;
    gw.initialize(params);
    const std::vector<float> buf = renderSteady(gw, in, 13230, 32768);
    const double head = goertzelMagnitude(buf, 40.0 * 0.72 * 26.0, SampleRate);
    for (double other : { 40.0 * 26.0, 40.0 * 0.72 * 43.0, 700.0, 800.0 }) {
        EXPECT_GT(head, 4.0 * goertzelMagnitude(buf, other, SampleRate)) << other << " Hz";
    }
}

TEST(GearWhineTests, FiringRippleFollowsTheCylinderCount) {
    constexpr float SampleRate = 44100.0f;
    constexpr double Driveshaft = 40.0;
    constexpr double Engine = Driveshaft * 1.41;
    constexpr double Mesh = Driveshaft * 29.0;

    GearWhine::SampleInput in;
    in.driveshaftHz = static_cast<float>(Driveshaft);
    in.engineHz = static_cast<float>(Engine);
    in.clutchTorqueNm = 200.0f;
    in.clutch = 1.0f;
    in.throttle = 0.6f;
    in.gear = 2;

    // Strength of the sidebands `order` times the engine speed away from the gear's tone
    const auto sideband = [&](int cylinders, int order) {
        GearWhine::Parameters params = makeMustangT5Params(SampleRate);
        params.axleGain = 0.0f;
        params.cylinderCount = cylinders;
        GearWhine gw;
        gw.initialize(params);
        EXPECT_FLOAT_EQ(gw.getFiringsPerTurn(), 0.5f * cylinders);
        const std::vector<float> buf = renderSteady(gw, in, 13230, 1 << 17);
        return goertzelMagnitude(buf, Mesh - order * Engine, SampleRate);
    };

    for (int cylinders : { 4, 6, 8 }) {
        const double own = sideband(cylinders, cylinders / 2);
        for (int other : { 4, 6, 8 }) {
            if (other == cylinders) continue;
            EXPECT_GT(own, 2.0 * sideband(other, cylinders / 2))
                << cylinders << " cylinders against " << other;
        }
    }
}

namespace {

// Level every 10 ms of an axle turning so slowly that its tones hardly get through the housing,
// so that the noise of the backlash stands out
template <typename Torque>
std::vector<double> crawlingAxleLevels(double seconds, Torque torque) {
    constexpr float SampleRate = 44100.0f;
    constexpr int Window = 441;
    GearWhine::Parameters params = makeMustangT5Params(SampleRate);
    params.gearboxGain = 0.0f;
    GearWhine gw;
    gw.initialize(params);

    GearWhine::SampleInput in;
    in.driveshaftHz = 3.0f;
    in.engineHz = 3.0f * 3.75f;
    in.clutch = 1.0f;
    in.throttle = 0.1f;
    in.gear = 0;

    std::vector<double> levels;
    std::vector<float> window;
    for (int i = 0; i < static_cast<int>(seconds * SampleRate); ++i) {
        in.clutchTorqueNm = static_cast<float>(torque(i / static_cast<double>(SampleRate)));
        window.push_back(gw.sample(in));
        if (window.size() == Window) {
            levels.push_back(computeRms(window));
            window.clear();
        }
    }
    return levels;
}

constexpr double KnockLevel = 0.012; // A knock peaks near 0.04, and the rest stays below 0.01

} /* namespace */

TEST(GearWhineTests, TorqueRippleMakesNoBacklashNoise) {
    // A V6 at 750 rpm in gear: the torque of each firing swings far to both sides
    for (double mean : { -4.0, 0.0, 4.0 }) {
        const std::vector<double> levels = crawlingAxleLevels(2.0, [&](double t) {
            return mean + 20.0 * std::sin(2.0 * Pi * 37.5 * t);
        });
        for (size_t i = 0; i < levels.size(); ++i) {
            EXPECT_LT(levels[i], KnockLevel) << "mean " << mean << " Nm, " << i * 10 << " ms";
        }
    }
}

TEST(GearWhineTests, EachRealReversalKnocksOnceAndBriefly) {
    // Off the throttle at 0.5 s, on again at 1 s, and off at 1.5 s
    const std::vector<double> levels = crawlingAxleLevels(2.0, [](double t) {
        return (t < 0.5 || (t >= 1.0 && t < 1.5)) ? 30.0 : -30.0;
    });

    int knocks = 0;
    for (size_t i = 1; i < levels.size(); ++i) {
        if (levels[i] > KnockLevel && levels[i - 1] <= KnockLevel) ++knocks;
    }
    EXPECT_EQ(knocks, 3);
    for (size_t start : { 50, 100, 150 }) {
        EXPECT_GT(*std::max_element(levels.begin() + start, levels.begin() + start + 15), KnockLevel);
        EXPECT_LT(*std::max_element(levels.begin() + start + 15, levels.begin() + start + 50), KnockLevel);
    }

    // Drifting from one side to the other over 4 s, as at idle in gear
    for (double level : crawlingAxleLevels(4.0, [](double t) { return 15.0 * (t - 2.0); })) {
        EXPECT_LT(level, KnockLevel);
    }
}

TEST(GearWhineTests, OnlyUpshiftsAreDamped) {
    GearWhine::SampleInput in;
    in.driveshaftHz = 35.0f;
    in.clutch = 1.0f;
    in.gear = 2;

    const auto level = [&](float torque, float throttle, float slip) {
        in.clutchTorqueNm = torque;
        in.throttle = throttle;
        in.engineHz = 35.0f * 1.41f * (1.0f + slip);
        GearWhine gw;
        gw.initialize(makeMustangT5Params());
        return 20.0 * std::log10(computeRms(renderSteady(gw, in, 13230, 22050)));
    };

    // Engine braking, with the input shaft lagging behind the engine or ahead of it
    EXPECT_NEAR(level(-80.0f, 0.0f, 0.06f), level(-80.0f, 0.0f, 0.0f), 0.5);
    EXPECT_NEAR(level(-80.0f, 0.0f, -0.06f), level(-80.0f, 0.0f, 0.0f), 0.5);
    // The clutch pulling a fast engine down to the next gear
    EXPECT_LT(level(200.0f, 0.0f, 0.3f), level(200.0f, 0.5f, 0.3f) - 3.0);
}
