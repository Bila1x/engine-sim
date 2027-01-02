#include "../include/gear_whine.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace {

constexpr double Pi = 3.14159265358979323846;
constexpr double TwoPi = 6.28318530717958647692;
constexpr float PiF = 3.14159265358979323846f;
constexpr float TwoPiF = 6.28318530717958647692f;
constexpr float InvTwoPiF = 1.0f / TwoPiF;

// Harmonic phase offsets matching mockup.py v2: (0.0, 0.45, 1.15)
constexpr float CosH2 = 0.9004471023526769f; // cos(0.45)
constexpr float SinH2 = 0.4349655341112302f; // sin(0.45)
constexpr float CosH3 = 0.4084874448204777f; // cos(1.15)
constexpr float SinH3 = 0.9127639402605211f; // sin(1.15)

// Engine firing 2nd harmonic phase offset: 0.6 rad
constexpr float CosFire2 = 0.8253356149096783f; // cos(0.6)
constexpr float SinFire2 = 0.5646424733950354f; // sin(0.6)

constexpr float Sqrt1p5 = 1.2247448713915890f; // sqrt(1.5) for unit-variance triangular noise
constexpr float DenormalThreshold = 1e-24f;
constexpr float FlankLoaded = 0.46f; // tanh(0.5): half of tCross
constexpr float HardKnock = 0.1f; // Seconds to cross the backlash. Slower is softer

inline int gcdInt(int a, int b) {
    a = (a < 0) ? -a : a;
    b = (b < 0) ? -b : b;
    while (b != 0) {
        const int t = a % b;
        a = b;
        b = t;
    }
    return a;
}

inline float clampFloat(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

inline float alphaFromTau(float tauSeconds, float sampleRate) {
    if (tauSeconds <= 0.0f || sampleRate <= 0.0f) return 1.0f;
    return 1.0f - std::exp(-1.0f / (sampleRate * tauSeconds));
}

inline float smoothToothLookup(double turn, int z, const float *table, int tableLimit) {
    if (z <= 0) return 0.0f;
    const double pos = turn * static_cast<double>(z);
    int i0 = static_cast<int>(pos);
    if (i0 < 0) i0 = 0;
    if (i0 >= z) i0 = z - 1;
    const int i1 = (i0 + 1 == z) ? 0 : (i0 + 1);
    const float frac = static_cast<float>(pos - static_cast<double>(i0));
    const float s = frac * frac * (3.0f - 2.0f * frac);
    const float v0 = table[i0 % tableLimit];
    const float v1 = table[i1 % tableLimit];
    return v0 + s * (v1 - v0);
}

struct BiquadCoeffs {
    float b0 = 1.0f;
    float b1 = 0.0f;
    float b2 = 0.0f;
    float a1 = 0.0f;
    float a2 = 0.0f;
};

BiquadCoeffs makeIdentityBiquad() {
    return BiquadCoeffs{ 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
}

BiquadCoeffs makeLpfBiquad(float fcHz, float q, float sampleRate) {
    const float maxFc = 0.45f * sampleRate;
    if (fcHz >= maxFc || fcHz <= 0.0f) return makeIdentityBiquad();
    const double w0 = TwoPi * static_cast<double>(fcHz) / static_cast<double>(sampleRate);
    const double c = std::cos(w0);
    const double s = std::sin(w0);
    const double alpha = s / (2.0 * static_cast<double>(q));
    const double invA0 = 1.0 / (1.0 + alpha);
    const double b1 = 1.0 - c;
    const double b0 = 0.5 * b1;
    return BiquadCoeffs{
        static_cast<float>(b0 * invA0),
        static_cast<float>(b1 * invA0),
        static_cast<float>(b0 * invA0),
        static_cast<float>((-2.0 * c) * invA0),
        static_cast<float>((1.0 - alpha) * invA0)
    };
}

BiquadCoeffs makeHpfBiquad(float fcHz, float q, float sampleRate) {
    const float maxFc = 0.45f * sampleRate;
    const float clampedFc = clampFloat(fcHz, 1.0f, maxFc);
    const double w0 = TwoPi * static_cast<double>(clampedFc) / static_cast<double>(sampleRate);
    const double c = std::cos(w0);
    const double s = std::sin(w0);
    const double alpha = s / (2.0 * static_cast<double>(q));
    const double invA0 = 1.0 / (1.0 + alpha);
    const double b0 = 0.5 * (1.0 + c);
    return BiquadCoeffs{
        static_cast<float>(b0 * invA0),
        static_cast<float>(-(1.0 + c) * invA0),
        static_cast<float>(b0 * invA0),
        static_cast<float>((-2.0 * c) * invA0),
        static_cast<float>((1.0 - alpha) * invA0)
    };
}

BiquadCoeffs makeHighShelfBiquad(float fcHz, float gainDb, float sampleRate) {
    const float maxFc = 0.45f * sampleRate;
    if (fcHz >= maxFc || fcHz <= 0.0f) return makeIdentityBiquad();
    const double A = std::pow(10.0, static_cast<double>(gainDb) / 40.0);
    const double w0 = TwoPi * static_cast<double>(fcHz) / static_cast<double>(sampleRate);
    const double c = std::cos(w0);
    const double s = std::sin(w0);
    const double alpha = 0.5 * s * std::sqrt(2.0); // shelf slope S = 1
    const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;

    const double b0 = A * ((A + 1.0) + (A - 1.0) * c + twoSqrtAAlpha);
    const double b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * c);
    const double b2 = A * ((A + 1.0) + (A - 1.0) * c - twoSqrtAAlpha);
    const double a0 = (A + 1.0) - (A - 1.0) * c + twoSqrtAAlpha;
    const double a1 = 2.0 * ((A - 1.0) - (A + 1.0) * c);
    const double a2 = (A + 1.0) - (A - 1.0) * c - twoSqrtAAlpha;
    const double invA0 = 1.0 / a0;
    return BiquadCoeffs{
        static_cast<float>(b0 * invA0),
        static_cast<float>(b1 * invA0),
        static_cast<float>(b2 * invA0),
        static_cast<float>(a1 * invA0),
        static_cast<float>(a2 * invA0)
    };
}

BiquadCoeffs makePeakingBiquad(float fcHz, float q, float gainDb, float sampleRate) {
    const float maxFc = 0.45f * sampleRate;
    if (fcHz >= maxFc || fcHz <= 0.0f) return makeIdentityBiquad();
    const double A = std::pow(10.0, static_cast<double>(gainDb) / 40.0);
    const double w0 = TwoPi * static_cast<double>(fcHz) / static_cast<double>(sampleRate);
    const double c = std::cos(w0);
    const double s = std::sin(w0);
    const double alpha = s / (2.0 * static_cast<double>(q));

    const double b0 = 1.0 + alpha * A;
    const double b1 = -2.0 * c;
    const double b2 = 1.0 - alpha * A;
    const double a0 = 1.0 + alpha / A;
    const double a1 = -2.0 * c;
    const double a2 = 1.0 - alpha / A;
    const double invA0 = 1.0 / a0;
    return BiquadCoeffs{
        static_cast<float>(b0 * invA0),
        static_cast<float>(b1 * invA0),
        static_cast<float>(b2 * invA0),
        static_cast<float>(a1 * invA0),
        static_cast<float>(a2 * invA0)
    };
}

std::complex<double> evalBiquadResponse(const BiquadCoeffs &bq, double freqHz, double sampleRate) {
    const double w = TwoPi * freqHz / sampleRate;
    const std::complex<double> z1(std::cos(w), -std::sin(w));
    const std::complex<double> z2 = z1 * z1;
    const std::complex<double> num =
        static_cast<double>(bq.b0) + static_cast<double>(bq.b1) * z1 + static_cast<double>(bq.b2) * z2;
    const std::complex<double> den =
        1.0 + static_cast<double>(bq.a1) * z1 + static_cast<double>(bq.a2) * z2;
    return num / den;
}

BiquadCoeffs makeUnitRmsBandpass(float fLoHz, float fHiHz, float sampleRate) {
    const float maxF = 0.45f * sampleRate;
    const float lo = clampFloat(fLoHz, 10.0f, maxF * 0.5f);
    const float hi = clampFloat(fHiHz, lo + 20.0f, maxF);
    const float f0 = std::sqrt(lo * hi);
    const float q = f0 / (hi - lo);

    const double w0 = TwoPi * static_cast<double>(f0) / static_cast<double>(sampleRate);
    const double c = std::cos(w0);
    const double s = std::sin(w0);
    const double alpha = s / (2.0 * static_cast<double>(q));
    const double invA0 = 1.0 / (1.0 + alpha);

    BiquadCoeffs bq{
        static_cast<float>(alpha * invA0),
        0.0f,
        static_cast<float>(-alpha * invA0),
        static_cast<float>((-2.0 * c) * invA0),
        static_cast<float>((1.0 - alpha) * invA0)
    };

    // Normalize via Parseval integral so unit-variance white noise yields unit RMS output
    constexpr int NumBins = 512;
    double powerSum = 0.0;
    const double nyquist = 0.5 * static_cast<double>(sampleRate);
    for (int i = 0; i < NumBins; ++i) {
        const double f = (static_cast<double>(i) + 0.5) * (nyquist / static_cast<double>(NumBins));
        const std::complex<double> h = evalBiquadResponse(bq, f, static_cast<double>(sampleRate));
        powerSum += std::norm(h);
    }
    const double rms = std::sqrt(powerSum / static_cast<double>(NumBins));
    if (rms > 1e-12) {
        const float scale = static_cast<float>(1.0 / rms);
        bq.b0 *= scale;
        bq.b1 *= scale;
        bq.b2 *= scale;
    }
    return bq;
}

} /* namespace */

// --- SplitMix64 ---

void GearWhine::SplitMix64::seed(uint64_t value) {
    state = value;
    state = next();
}

uint64_t GearWhine::SplitMix64::next() {
    uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

float GearWhine::SplitMix64::nextUnitFloat() {
    constexpr float scale = 1.0f / static_cast<float>(1u << 24);
    return static_cast<float>(next() >> 40) * scale;
}

float GearWhine::SplitMix64::nextUnitSigned() {
    constexpr float scale = 1.0f / static_cast<float>(1u << 23);
    return static_cast<float>(next() >> 40) * scale - 1.0f;
}

float GearWhine::SplitMix64::nextTriangularUnitVar() {
    return Sqrt1p5 * (nextUnitSigned() + nextUnitSigned());
}

float GearWhine::SplitMix64::nextGaussian() {
    const float u1 = std::max(1e-7f, nextUnitFloat());
    const float u2 = nextUnitFloat();
    return std::sqrt(-2.0f * std::log(u1)) * std::cos(TwoPiF * u2);
}

// --- Biquad ---

float GearWhine::Biquad::process(float x) {
    const float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    if (std::abs(z1) < DenormalThreshold) z1 = 0.0f;
    if (std::abs(z2) < DenormalThreshold) z2 = 0.0f;
    return y;
}

// --- OnePoleNoise ---

void GearWhine::OnePoleNoise::configure(float cutoffHz, float sampleRate) {
    const float clamped = clampFloat(cutoffHz, 0.5f, 0.45f * sampleRate);
    alpha = 1.0f - std::exp(-TwoPiF * clamped / sampleRate);
    gain = std::sqrt((2.0f - alpha) / std::max(alpha, 1e-7f));
    y = 0.0f;
}

float GearWhine::OnePoleNoise::process(float unitWhite) {
    y += alpha * (gain * unitWhite - y);
    if (std::abs(y) < DenormalThreshold) y = 0.0f;
    return y;
}

// --- Static tooth inference ---

void GearWhine::inferAxleTeeth(double diffRatio, int &pinion, int &ring) {
    if (!std::isfinite(diffRatio) || diffRatio <= 0.0) {
        pinion = 0;
        ring = 0;
        return;
    }

    int bestP = 0;
    int bestR = 0;
    double bestErr = 1e30;

    // First pass: check exact rounded ring count for pinion in 10..15 requiring coprime
    for (int p = 10; p <= 15; ++p) {
        const int r = static_cast<int>(std::lround(diffRatio * static_cast<double>(p)));
        if (r >= 1 && gcdInt(p, r) == 1) {
            const double err = std::abs(static_cast<double>(r) / static_cast<double>(p) - diffRatio);
            if (err < bestErr) {
                bestErr = err;
                bestP = p;
                bestR = r;
            }
        }
    }

    // Fallback for integer ratios (e.g. 3.00, 4.00) where round(ratio*p) shares factor p
    if (bestP == 0) {
        for (int p = 10; p <= 15; ++p) {
            const int r0 = static_cast<int>(std::lround(diffRatio * static_cast<double>(p)));
            for (int delta = -1; delta <= 1; delta += 2) {
                const int r = r0 + delta;
                if (r >= 1 && gcdInt(p, r) == 1) {
                    const double err =
                        std::abs(static_cast<double>(r) / static_cast<double>(p) - diffRatio);
                    if (err < bestErr) {
                        bestErr = err;
                        bestP = p;
                        bestR = r;
                    }
                }
            }
        }
    }

    pinion = bestP;
    ring = bestR;
}

void GearWhine::inferGearTeeth(
    double gearRatio,
    int headDrive,
    int headDriven,
    int &csTeeth,
    int &msTeeth)
{
    if (!std::isfinite(gearRatio) || gearRatio <= 0.0 || std::abs(gearRatio - 1.0) < 0.03) {
        csTeeth = 0;
        msTeeth = 0;
        return;
    }

    if (headDrive <= 0 || headDriven <= 0) {
        headDrive = 26;
        headDriven = 43;
    }

    const double target = gearRatio * static_cast<double>(headDrive) / static_cast<double>(headDriven);

    int bestCs = 0;
    int bestMs = 0;
    double bestCost = 1e30;

    for (int cs = 14; cs <= 80; ++cs) {
        const int msCenter = static_cast<int>(std::lround(target * static_cast<double>(cs)));
        for (int delta = -1; delta <= 1; ++delta) {
            const int ms = msCenter + delta;
            if (ms < 18 || ms > 96) continue;
            if (gcdInt(cs, ms) != 1) continue;

            const double achieved = static_cast<double>(ms) / static_cast<double>(cs);
            const double relErr = std::abs(achieved - target) / std::max(target, 1e-6);
            const double sumErr = std::abs(static_cast<double>(cs + ms) - 62.0) / 62.0;
            const double cost = relErr + 0.04 * sumErr;
            if (cost < bestCost) {
                bestCost = cost;
                bestCs = cs;
                bestMs = ms;
            }
        }
    }

    csTeeth = bestCs;
    msTeeth = bestMs;
}

// --- GearWhine lifecycle ---

GearWhine::GearWhine() = default;

void GearWhine::configureVoice(
    MeshVoice &voice,
    int zA,
    int zB,
    float weight,
    float tRef,
    float tCross,
    const float driveHarm[3],
    const float coastHarm[3],
    float coastGain,
    float loadExp,
    float speedExp,
    float fMinRad,
    float torsAmDepth,
    float torsPmDepth,
    float frictionRatio,
    uint64_t seed)
{
    voice.zA = zA;
    voice.zB = zB;
    voice.ratioAB = (zB > 0) ? (static_cast<double>(zA) / static_cast<double>(zB)) : 0.0;
    voice.weight = weight;
    voice.tRef = tRef;
    voice.tCross = tCross;
    for (int i = 0; i < 3; ++i) {
        voice.driveHarm[i] = driveHarm[i];
        voice.coastHarm[i] = coastHarm[i];
    }
    voice.coastGain = coastGain;
    voice.unloadedFloor = 0.008f;
    voice.loadExp = loadExp;
    voice.speedExp = speedExp;
    voice.fMinRad = fMinRad;
    voice.torsAmDepth = torsAmDepth;
    voice.torsPmDepth = torsPmDepth;
    voice.frictionRatio = frictionRatio;

    // Deterministic geometry generation (separate from runtime noise seed)
    SplitMix64 geomRng;
    geomRng.seed(seed * 0x517cc1b727220a95ULL + 1ULL);

    const float psiA1 = TwoPiF * geomRng.nextUnitFloat();
    const float psiA2 = TwoPiF * geomRng.nextUnitFloat();
    const float psiB1 = TwoPiF * geomRng.nextUnitFloat();
    const float psiB2 = TwoPiF * geomRng.nextUnitFloat();
    voice.cosPsiA1 = std::cos(psiA1);
    voice.sinPsiA1 = std::sin(psiA1);
    voice.cosPsiA2 = std::cos(psiA2);
    voice.sinPsiA2 = std::sin(psiA2);
    voice.cosPsiB1 = std::cos(psiB1);
    voice.sinPsiB1 = std::sin(psiB1);
    voice.cosPsiB2 = std::cos(psiB2);
    voice.sinPsiB2 = std::sin(psiB2);

    auto fillZeroMean = [&](float *table, int count, float sigma) {
        const int n = std::min(count, MaxToothTable);
        if (n <= 0) return;
        float mean = 0.0f;
        for (int i = 0; i < n; ++i) {
            table[i] = sigma * geomRng.nextGaussian();
            mean += table[i];
        }
        mean /= static_cast<float>(n);
        for (int i = 0; i < n; ++i) {
            table[i] -= mean;
        }
    };

    fillZeroMean(voice.toothAmA, zA, 0.060f);
    fillZeroMean(voice.toothAmB, zB, 0.055f);
    fillZeroMean(voice.toothPmA, zA, 0.045f);
    fillZeroMean(voice.toothPmB, zB, 0.040f);

    voice.runtimeSeed = seed * 0x9e3779b97f4a7c15ULL + 0x123456789abcdefULL;

    voice.jitterAm.configure(28.0f, m_sampleRate);
    voice.jitterPm.configure(24.0f, m_sampleRate);

    const BiquadCoeffs slide = makeUnitRmsBandpass(300.0f, 2600.0f, m_sampleRate);
    voice.slideBp.b0 = slide.b0;
    voice.slideBp.b1 = slide.b1;
    voice.slideBp.b2 = slide.b2;
    voice.slideBp.a1 = slide.a1;
    voice.slideBp.a2 = slide.a2;

    const BiquadCoeffs lash = makeUnitRmsBandpass(140.0f, 950.0f, m_sampleRate);
    voice.lashBp.b0 = lash.b0;
    voice.lashBp.b1 = lash.b1;
    voice.lashBp.b2 = lash.b2;
    voice.lashBp.a1 = lash.a1;
    voice.lashBp.a2 = lash.a2;

    resetVoice(voice);
}

void GearWhine::resetVoice(MeshVoice &voice) {
    voice.turnA = 0.0;
    voice.turnB = 0.0;
    voice.flank = 0.0f;
    voice.floating = 0.0f;
    voice.lashEnv = 0.0f;
    voice.rng.seed(voice.runtimeSeed);
    voice.jitterAm.reset();
    voice.jitterPm.reset();
    voice.slideBp.reset();
    voice.lashBp.reset();
}

void GearWhine::configureHousingFilters() {
    auto applyCascade = [&](Biquad *dst, const BiquadCoeffs *src, int count, bool normalizeMidband) {
        double gainScale = 1.0;
        if (normalizeMidband) {
            // Normalize cascade to unit RMS gain over 400-1600 Hz (matching mockup.py v2)
            constexpr int NumPoints = 241; // 5 Hz steps from 400 to 1600 Hz
            double powerSum = 0.0;
            const double sr = static_cast<double>(m_sampleRate);
            const double fMax = std::min(1600.0, 0.45 * sr);
            const double fMin = std::min(400.0, 0.25 * sr);
            for (int i = 0; i < NumPoints; ++i) {
                const double t = static_cast<double>(i) / static_cast<double>(NumPoints - 1);
                const double f = fMin + t * (fMax - fMin);
                std::complex<double> h(1.0, 0.0);
                for (int s = 0; s < count; ++s) {
                    h *= evalBiquadResponse(src[s], f, sr);
                }
                powerSum += std::norm(h);
            }
            const double rms = std::sqrt(powerSum / static_cast<double>(NumPoints));
            if (rms > 1e-12) {
                gainScale = 1.0 / rms;
            }
        }

        for (int s = 0; s < count; ++s) {
            const float scale = (s == 0) ? static_cast<float>(gainScale) : 1.0f;
            dst[s].b0 = src[s].b0 * scale;
            dst[s].b1 = src[s].b1 * scale;
            dst[s].b2 = src[s].b2 * scale;
            dst[s].a1 = src[s].a1;
            dst[s].a2 = src[s].a2;
            dst[s].reset();
        }
    };

    // Gearbox: 2nd-order HPF 170 Hz, LPF 1350 Hz, HShelf 2400 Hz / -6 dB, 6 modal peaks
    constexpr float ButterworthQ = 0.70710678f;
    const BiquadCoeffs gbCoeffs[GearboxStages] = {
        makeHpfBiquad(170.0f, ButterworthQ, m_sampleRate),
        makeLpfBiquad(1350.0f, ButterworthQ, m_sampleRate),
        makeHighShelfBiquad(2400.0f, -6.0f, m_sampleRate),
        makePeakingBiquad(310.0f, 9.0f, 3.8f, m_sampleRate),
        makePeakingBiquad(445.0f, 10.5f, 4.4f, m_sampleRate),
        makePeakingBiquad(600.0f, 11.5f, 4.7f, m_sampleRate),
        makePeakingBiquad(785.0f, 12.5f, 4.9f, m_sampleRate),
        makePeakingBiquad(990.0f, 13.5f, 5.0f, m_sampleRate),
        makePeakingBiquad(1240.0f, 14.0f, 4.8f, m_sampleRate),
    };
    applyCascade(m_gearboxFilter, gbCoeffs, GearboxStages, true);

    // Axle: 2nd-order HPF 135 Hz, LPF 1050 Hz, HShelf 1900 Hz / -6 dB, 5 modal peaks
    const BiquadCoeffs axCoeffs[AxleStages] = {
        makeHpfBiquad(135.0f, ButterworthQ, m_sampleRate),
        makeLpfBiquad(1050.0f, ButterworthQ, m_sampleRate),
        makeHighShelfBiquad(1900.0f, -6.0f, m_sampleRate),
        makePeakingBiquad(235.0f, 8.0f, 4.0f, m_sampleRate),
        makePeakingBiquad(355.0f, 10.0f, 4.6f, m_sampleRate),
        makePeakingBiquad(515.0f, 12.0f, 5.4f, m_sampleRate),
        makePeakingBiquad(655.0f, 13.0f, 5.5f, m_sampleRate),
        makePeakingBiquad(845.0f, 12.0f, 4.6f, m_sampleRate),
    };
    applyCascade(m_axleFilter, axCoeffs, AxleStages, true);

    // Final 2nd-order safety LPF at 6000 Hz
    const BiquadCoeffs safety = makeLpfBiquad(6000.0f, ButterworthQ, m_sampleRate);
    m_safetyLpf.b0 = safety.b0;
    m_safetyLpf.b1 = safety.b1;
    m_safetyLpf.b2 = safety.b2;
    m_safetyLpf.a1 = safety.a1;
    m_safetyLpf.a2 = safety.a2;
    m_safetyLpf.reset();

    // Bearing / oil-churn whir bandpass filters
    const BiquadCoeffs gbWhir = makeUnitRmsBandpass(260.0f, 2200.0f, m_sampleRate);
    m_gbWhirBp.b0 = gbWhir.b0;
    m_gbWhirBp.b1 = gbWhir.b1;
    m_gbWhirBp.b2 = gbWhir.b2;
    m_gbWhirBp.a1 = gbWhir.a1;
    m_gbWhirBp.a2 = gbWhir.a2;
    m_gbWhirBp.reset();

    const BiquadCoeffs axWhir = makeUnitRmsBandpass(200.0f, 1600.0f, m_sampleRate);
    m_axWhirBp.b0 = axWhir.b0;
    m_axWhirBp.b1 = axWhir.b1;
    m_axWhirBp.b2 = axWhir.b2;
    m_axWhirBp.a1 = axWhir.a1;
    m_axWhirBp.a2 = axWhir.a2;
    m_axWhirBp.reset();
}

void GearWhine::initialize(const Parameters &params) {
    m_sampleRate = (std::isfinite(params.sampleRate) && params.sampleRate >= 1000.0f)
        ? params.sampleRate
        : 44100.0f;
    m_invSampleRate = 1.0 / static_cast<double>(m_sampleRate);

    m_gearboxGain = (std::isfinite(params.gearboxGain) && params.gearboxGain > 0.0f)
        ? params.gearboxGain
        : 0.0f;
    m_axleGain = (std::isfinite(params.axleGain) && params.axleGain > 0.0f)
        ? params.axleGain
        : 0.0f;

    m_firingsPerTurn = 0.5f * static_cast<float>(std::max(0, params.cylinderCount));

    m_alpha14ms = alphaFromTau(0.014f, m_sampleRate);
    m_alpha20ms = alphaFromTau(0.020f, m_sampleRate);
    m_alpha24ms = alphaFromTau(0.024f, m_sampleRate);
    m_alpha25ms = alphaFromTau(0.025f, m_sampleRate);
    m_alpha30ms = alphaFromTau(0.030f, m_sampleRate);
    m_alpha32ms = alphaFromTau(0.032f, m_sampleRate);

    // Head mesh defaults to 26 / 43 when either tooth count <= 0
    int headDrive = params.headDriveTeeth;
    int headDriven = params.headDrivenTeeth;
    if (headDrive <= 0 || headDriven <= 0) {
        headDrive = 26;
        headDriven = 43;
    }

    const float headDriveHarm[3] = { 1.0f, 0.22f, 0.06f };
    const float headCoastHarm[3] = { 0.72f, 0.42f, 0.12f };
    configureVoice(
        m_headVoice,
        headDrive,
        headDriven,
        0.72f,
        250.0f,
        16.0f,
        headDriveHarm,
        headCoastHarm,
        0.68f,
        0.62f,
        0.48f,
        130.0f,
        0.14f,
        0.038f,
        0.16f,
        10ULL);

    // Forward speed gears
    m_gearCount = std::max(0, std::min(params.gearCount, MaxGears));
    for (int g = 0; g < m_gearCount; ++g) {
        const GearSpec &spec = params.gears[g];
        SpeedGear &dst = m_speedGears[g];
        dst.ratio = (std::isfinite(spec.ratio) && spec.ratio > 0.0) ? spec.ratio : 0.0;

        int csTeeth = spec.driveTeeth;
        int msTeeth = spec.drivenTeeth;
        if (csTeeth <= 0 || msTeeth <= 0) {
            inferGearTeeth(dst.ratio, headDrive, headDriven, csTeeth, msTeeth);
        }

        if (csTeeth <= 0 || msTeeth <= 0 || dst.ratio <= 0.0) {
            dst.isDirect = true;
            dst.voice.zA = 0;
            dst.voice.zB = 0;
            dst.voice.weight = 0.0f;
            continue;
        }

        dst.isDirect = false;

        // Tangential force weight from (z_cs + z_ms) / z_cs matching mockup.py v2:
        // 15/34 -> ~1.45, 28/37 -> ~1.08, 34/29 -> ~0.90, 53/23 -> ~0.74
        const float toothSumRatio =
            static_cast<float>(csTeeth + msTeeth) / static_cast<float>(csTeeth);
        const float baseWeight = clampFloat(0.185f + 0.387f * toothSumRatio, 0.65f, 1.65f);
        const float whineGain = (std::isfinite(spec.whineGain) && spec.whineGain > 0.0f)
            ? spec.whineGain
            : 0.0f;
        const float weight = baseWeight * whineGain;

        // Coarser lower gears are slightly richer in 2nd/3rd harmonics
        const float coarseness = clampFloat((baseWeight - 0.74f) / (1.45f - 0.74f), 0.0f, 1.0f);
        const float driveHarm[3] = {
            1.0f,
            0.18f + 0.12f * coarseness,
            0.05f + 0.05f * coarseness
        };
        const float coastHarm[3] = {
            0.70f + 0.04f * coarseness,
            0.36f + 0.12f * coarseness,
            0.10f + 0.06f * coarseness
        };
        const float coastGain = 0.66f + 0.04f * coarseness;

        // Speed gear is driven at mainshaft speed (driveshaftHz) with z_a = z_ms, z_b = z_cs
        configureVoice(
            dst.voice,
            msTeeth,
            csTeeth,
            weight,
            250.0f,
            16.0f,
            driveHarm,
            coastHarm,
            coastGain,
            0.62f,
            0.48f,
            100.0f,
            0.15f,
            0.042f,
            0.18f,
            static_cast<uint64_t>(11 + g));
    }

    // Rear axle hypoid mesh
    int diffPinion = params.diffPinionTeeth;
    int diffRing = params.diffRingTeeth;
    if (diffPinion <= 0 || diffRing <= 0) {
        inferAxleTeeth(params.diffRatio, diffPinion, diffRing);
    }

    if (diffPinion > 0 && diffRing > 0) {
        m_axleEnabled = true;
        const float axleDriveHarm[3] = { 1.0f, 0.28f, 0.07f };
        const float axleCoastHarm[3] = { 0.78f, 0.52f, 0.14f };
        configureVoice(
            m_axleVoice,
            diffPinion,
            diffRing,
            1.25f,
            550.0f,
            30.0f,
            axleDriveHarm,
            axleCoastHarm,
            0.95f,
            0.58f,
            0.62f,
            135.0f,
            0.04f,
            0.012f,
            0.14f,
            20ULL);
    }
    else {
        m_axleEnabled = false;
    }

    configureHousingFilters();
    reset();
    m_initialized = true;
}

void GearWhine::reset() {
    m_coupled = 0.0f;
    m_fIn = 0.0f;
    m_shiftReengage = 0.0f;
    m_tauIn = 0.0f;
    m_tauDs = 0.0f;
    m_clutchLocked = 0.0f;
    m_phiFire = 0.0;
    for (int g = 0; g < MaxGears; ++g) {
        m_gearWeight[g] = 0.0f;
    }

    resetVoice(m_headVoice);
    for (int g = 0; g < m_gearCount; ++g) {
        if (!m_speedGears[g].isDirect) {
            resetVoice(m_speedGears[g].voice);
        }
    }
    if (m_axleEnabled) {
        resetVoice(m_axleVoice);
    }

    m_whirRng.seed(777ULL * 0x9e3779b97f4a7c15ULL + 0xfeedfaceULL);
    m_gbWhirBp.reset();
    m_axWhirBp.reset();

    for (int s = 0; s < GearboxStages; ++s) {
        m_gearboxFilter[s].reset();
    }
    for (int s = 0; s < AxleStages; ++s) {
        m_axleFilter[s].reset();
    }
    m_safetyLpf.reset();
}

float GearWhine::synthesizeVoice(
    MeshVoice &voice,
    float shaftHzA,
    float torqueNm,
    float activeGate,
    float torsGate,
    float sinFire,
    float fireWave)
{
    if (voice.zA <= 0 || voice.zB <= 0 || voice.weight <= 0.0f) {
        return 0.0f;
    }

    const float fGmf = std::max(0.0f, shaftHzA * static_cast<float>(voice.zA));

    // Integrate shaft angles continuously in wrapped turns [0, 1)
    if (shaftHzA > 0.0f) {
        const double dTurnA = static_cast<double>(shaftHzA) * m_invSampleRate;
        voice.turnA += dTurnA;
        if (voice.turnA >= 1.0) {
            voice.turnA -= std::floor(voice.turnA);
        }
        voice.turnB += dTurnA * voice.ratioAB;
        if (voice.turnB >= 1.0) {
            voice.turnB -= std::floor(voice.turnB);
        }
    }

    // Signed torque side for drive/coast transition
    const float side = std::tanh(torqueNm / voice.tCross);

    // The teeth cross their backlash once per reversal, and only when the other flank really
    // takes a load. Following the torque itself turns its ripple at low revs into constant noise.
    // Drifting across slowly, as at idle in gear, they hardly knock.
    if (std::abs(side) > FlankLoaded) {
        const float flank = (side > 0.0f) ? 1.0f : -1.0f;
        if (voice.flank == -flank) voice.lashEnv = HardKnock / std::max(HardKnock, voice.floating);
        voice.flank = flank;
        voice.floating = 0.0f;
    }
    else {
        voice.floating += static_cast<float>(m_invSampleRate);
    }
    const float lashEnv = voice.lashEnv;
    voice.lashEnv = (lashEnv > 1e-4f) ? (lashEnv - m_alpha20ms * lashEnv) : 0.0f;

    const float stopGate = clampFloat((fGmf - 1.5f) * (1.0f / 16.0f), 0.0f, 1.0f);
    if (stopGate <= 0.0f || activeGate <= 0.0f) {
        // Still drain lash filter smoothly to exact zero if it had residual energy
        const float lashOut = (voice.lashBp.z1 != 0.0f || voice.lashBp.z2 != 0.0f)
            ? (0.030f * voice.weight * voice.lashBp.process(0.0f))
            : 0.0f;
        return lashOut;
    }

    // Mesh phase [0, 2*pi)
    const double meshTurns = voice.turnA * static_cast<double>(voice.zA);
    const float phiMesh =
        TwoPiF * static_cast<float>(meshTurns - std::floor(meshTurns));

    // 1x/2x shaft runout via 1 sin/cos pair per shaft
    const float thetaA = TwoPiF * static_cast<float>(voice.turnA);
    const float cosA = std::cos(thetaA);
    const float sinA = std::sin(thetaA);
    const float cos2A = 2.0f * cosA * cosA - 1.0f;
    const float sin2A = 2.0f * sinA * cosA;
    const float eccA = 0.080f * (cosA * voice.cosPsiA1 - sinA * voice.sinPsiA1)
        + 0.032f * (cos2A * voice.cosPsiA2 - sin2A * voice.sinPsiA2);

    const float thetaB = TwoPiF * static_cast<float>(voice.turnB);
    const float cosB = std::cos(thetaB);
    const float sinB = std::sin(thetaB);
    const float cos2B = 2.0f * cosB * cosB - 1.0f;
    const float sin2B = 2.0f * sinB * cosB;
    const float eccB = 0.070f * (cosB * voice.cosPsiB1 - sinB * voice.sinPsiB1)
        + 0.028f * (cos2B * voice.cosPsiB2 - sin2B * voice.sinPsiB2);

    // Smoothstep per-tooth micro-profile lookup
    const float microAm =
        smoothToothLookup(voice.turnA, voice.zA, voice.toothAmA, MaxToothTable)
        + smoothToothLookup(voice.turnB, voice.zB, voice.toothAmB, MaxToothTable);
    const float microPm =
        smoothToothLookup(voice.turnA, voice.zA, voice.toothPmA, MaxToothTable)
        + smoothToothLookup(voice.turnB, voice.zB, voice.toothPmB, MaxToothTable);

    // Oil-film / bearing micro-wander (~26 Hz bandwidth)
    const float jitterAm = 0.085f * voice.jitterAm.process(voice.rng.nextTriangularUnitVar());
    const float jitterPm = 0.060f * voice.jitterPm.process(voice.rng.nextTriangularUnitVar());

    const float amMod = clampFloat(1.0f + eccA + eccB + microAm + jitterAm, 0.35f, 1.85f);
    const float pmMod = 0.55f * (eccA - eccB) + microPm + jitterPm;

    const float driveW = 0.5f * (1.0f + side);
    const float coastW = 0.5f * (1.0f - side);

    // Engine firing-order torsional ripple
    float torsAm = 1.0f;
    float torsPm = 0.0f;
    if (torsGate > 0.0f && (voice.torsAmDepth > 0.0f || voice.torsPmDepth > 0.0f)) {
        const float rpmFactor = clampFloat(1.0f - (fGmf * (1.0f / 2800.0f)) * 0.40f, 0.45f, 1.15f);
        const float fireDriveBias = 0.20f + 0.80f * driveW;
        const float modScale = torsGate * rpmFactor * fireDriveBias;
        torsAm = 1.0f + voice.torsAmDepth * modScale * fireWave;
        torsPm = voice.torsPmDepth * modScale * sinFire;
    }

    // Load & speed envelopes
    const float u = std::abs(torqueNm) / voice.tRef;
    const float uLoad = (u > 0.0f) ? std::pow(u, voice.loadExp) : 0.0f;
    const float flankScale = driveW + coastW * voice.coastGain;
    const float lashDip = 1.0f - 0.30f * (1.0f - side * side);
    const float loadEnv =
        voice.unloadedFloor * lashDip + (1.0f - voice.unloadedFloor) * flankScale * uLoad;

    const float radHp = fGmf / std::sqrt(fGmf * fGmf + voice.fMinRad * voice.fMinRad);
    const float speedEnv = radHp * std::pow(std::max(fGmf, 1.0f) * 0.001f, voice.speedExp);

    const float baseEnv = voice.weight * activeGate * stopGate * speedEnv * loadEnv * amMod * torsAm;

    // 3 harmonics via trig recurrences (1 sin/cos pair for phiTotal)
    float phiTotal = phiMesh + pmMod + torsPm;
    phiTotal -= TwoPiF * std::floor(phiTotal * InvTwoPiF);

    const float s1 = std::sin(phiTotal);
    const float c1 = std::cos(phiTotal);
    const float s2 = 2.0f * s1 * c1;
    const float c2 = 2.0f * c1 * c1 - 1.0f;
    const float s3 = s2 * c1 + c2 * s1;
    const float c3 = c2 * c1 - s2 * s1;

    const float sinH1 = s1;
    const float sinH2 = s2 * CosH2 + c2 * SinH2;
    const float sinH3 = s3 * CosH3 + c3 * SinH3;

    const float loadBloom = clampFloat(u, 0.0f, 1.3f);
    const float nyquistLimit = 0.48f * m_sampleRate;

    auto harmonicAmp = [&](int kIdx, float fk) -> float {
        if (fk >= nyquistLimit) return 0.0f;
        const float r = fk * (1.0f / 4500.0f);
        const float r2 = r * r;
        const float hfFade = 1.0f / (1.0f + r2 * r2);
        const float bloom = 1.0f + static_cast<float>(kIdx) * 0.18f * loadBloom;
        return (driveW * voice.driveHarm[kIdx] + coastW * voice.coastHarm[kIdx]) * bloom * hfFade;
    };

    const float h1 = harmonicAmp(0, fGmf);
    const float h2 = harmonicAmp(1, 2.0f * fGmf);
    const float h3 = harmonicAmp(2, 3.0f * fGmf);
    const float tonal = baseEnv * (h1 * sinH1 + h2 * sinH2 + h3 * sinH3);

    // Tooth-sliding friction whir modulated by 1 + 0.30*sin(phi)
    const float slideNoise = voice.slideBp.process(voice.rng.nextTriangularUnitVar());
    const float meshRough = 1.0f + 0.30f * s1;
    const float uFric = (u > 0.0f) ? std::pow(u, 0.65f) : 0.0f;
    const float friction = voice.frictionRatio * voice.weight * activeGate * stopGate * speedEnv
        * (0.04f + 0.96f * uFric) * meshRough * slideNoise;

    // Subtle band-limited knock as the teeth cross their backlash
    const float lashRaw = lashEnv * activeGate * stopGate;
    const float lashIn = (lashRaw > 0.0f) ? (lashRaw * voice.rng.nextTriangularUnitVar()) : 0.0f;
    const float lash = 0.030f * voice.weight * voice.lashBp.process(lashIn);

    return tonal + friction + lash;
}

float GearWhine::sample(const SampleInput &in) {
    if (!m_initialized) {
        return 0.0f;
    }

    const float fDs = (std::isfinite(in.driveshaftHz) && in.driveshaftHz > 0.0f)
        ? in.driveshaftHz
        : 0.0f;
    const float fEng = (std::isfinite(in.engineHz) && in.engineHz > 0.0f)
        ? in.engineHz
        : 0.0f;
    const float clutch = std::isfinite(in.clutch) ? clampFloat(in.clutch, 0.0f, 1.0f) : 0.0f;
    const float throttle = std::isfinite(in.throttle) ? clampFloat(in.throttle, 0.0f, 1.0f) : 0.0f;
    const float rawTorque = std::isfinite(in.clutchTorqueNm) ? in.clutchTorqueNm : 0.0f;
    const int gear = (in.gear >= 0 && in.gear < m_gearCount) ? in.gear : -1;
    const bool inGear = (gear >= 0);

    // Smooth clutch coupling gate (14 ms)
    const float coupledTarget = (inGear && clutch > 0.05f) ? 1.0f : 0.0f;
    m_coupled += m_alpha14ms * (coupledTarget - m_coupled);
    if (m_coupled < 1e-7f && coupledTarget == 0.0f) m_coupled = 0.0f;

    // Smooth per-gear engagement weights (20 ms synchronizer crossfade)
    float effectiveRatio = 0.0f;
    float csActive = 0.0f;
    for (int g = 0; g < m_gearCount; ++g) {
        const float target = (gear == g) ? 1.0f : 0.0f;
        m_gearWeight[g] += m_alpha20ms * (target - m_gearWeight[g]);
        if (m_gearWeight[g] < 1e-7f && target == 0.0f) {
            m_gearWeight[g] = 0.0f;
        }
        effectiveRatio += m_gearWeight[g] * static_cast<float>(m_speedGears[g].ratio);
        if (!m_speedGears[g].isDirect) {
            csActive += m_gearWeight[g];
        }
    }

    // Input shaft speed (24 ms smoother)
    const float fInTarget = inGear
        ? (fDs * static_cast<float>(m_speedGears[gear].ratio))
        : (fEng * clutch);
    m_fIn += m_alpha24ms * (fInTarget - m_fIn);
    if (m_fIn < 1e-7f && fInTarget == 0.0f) m_fIn = 0.0f;

    // Damps the shock of an upshift: the clutch bites on a closed throttle while the engine still
    // turns faster than the next gear wants. Engine braking isn't that, and stays as it is.
    const float slip = (fEng - m_fIn) / std::max(fEng, 5.0f);
    const float slipRatio = std::abs(slip);
    const float shiftReengageTarget =
        (throttle < 0.03f && fDs > 5.0f && slip > 0.04f && rawTorque > 0.0f) ? 1.0f : 0.0f;
    m_shiftReengage += m_alpha25ms * (shiftReengageTarget - m_shiftReengage);
    if (m_shiftReengage < 1e-7f && shiftReengageTarget == 0.0f) m_shiftReengage = 0.0f;
    const float shiftDamp = 1.0f - 0.65f * m_shiftReengage;

    // Smooth torque low-pass (32 ms)
    const float coupledTorque = rawTorque * m_coupled * shiftDamp;
    m_tauIn += m_alpha32ms * (coupledTorque - m_tauIn);
    if (std::abs(m_tauIn) < 1e-7f && coupledTorque == 0.0f) m_tauIn = 0.0f;

    const float dsTorqueTarget = coupledTorque * effectiveRatio;
    m_tauDs += m_alpha32ms * (dsTorqueTarget - m_tauDs);
    if (std::abs(m_tauDs) < 1e-7f && dsTorqueTarget == 0.0f) m_tauDs = 0.0f;

    // Clutch locked gate (30 ms)
    const float clutchLockedTarget =
        (inGear && clutch > 0.85f && slipRatio < 0.08f) ? 1.0f : 0.0f;
    m_clutchLocked += m_alpha30ms * (clutchLockedTarget - m_clutchLocked);
    if (m_clutchLocked < 1e-7f && clutchLockedTarget == 0.0f) m_clutchLocked = 0.0f;

    // Engine firing phase (integrated from engineHz)
    if (fEng > 0.0f) {
        m_phiFire += m_firingsPerTurn * TwoPi * static_cast<double>(fEng) * m_invSampleRate;
        if (m_phiFire >= TwoPi) {
            m_phiFire -= TwoPi * std::floor(m_phiFire / TwoPi);
        }
    }
    const float phiFireF = static_cast<float>(m_phiFire);
    const float sinFire = std::sin(phiFireF);
    const float cosFire = std::cos(phiFireF);
    const float c2Fire = 2.0f * cosFire * cosFire - 1.0f;
    const float s2Fire = 2.0f * sinFire * cosFire;
    const float fireWave = cosFire + 0.30f * (c2Fire * CosFire2 - s2Fire * SinFire2);

    // --- 1. Gearbox excitation ---
    float gbExc = 0.0f;
    if (m_gearboxGain > 0.0f) {
        // 1a. Constant-mesh head gear (input drive -> countershaft head)
        const float headTorque = m_tauIn * csActive;
        const float headTorsGate =
            m_clutchLocked * clampFloat(std::abs(headTorque) * (1.0f / 70.0f), 0.0f, 1.0f);
        gbExc += synthesizeVoice(
            m_headVoice, m_fIn, headTorque, 1.0f, headTorsGate, sinFire, fireWave);

        // 1b. Active speed gears (only compute when gearWeight[g] > 1e-4f)
        const float speedTorsGate =
            m_clutchLocked * clampFloat(std::abs(m_tauIn) * (1.0f / 70.0f), 0.0f, 1.0f);
        for (int g = 0; g < m_gearCount; ++g) {
            SpeedGear &sg = m_speedGears[g];
            if (sg.isDirect) continue;
            const float wg = m_gearWeight[g];
            if (wg > 1e-4f) {
                gbExc += synthesizeVoice(
                    sg.voice, fDs, m_tauIn, wg, speedTorsGate, sinFire, fireWave);
            }
            else if (sg.voice.flank != 0.0f) {
                sg.voice.flank = 0.0f;
                sg.voice.lashEnv = 0.0f;
                sg.voice.lashBp.reset();
            }
        }

        // 1c. Subtle gearbox bearing / oil-churn whir
        const float stopGb = clampFloat((m_fIn + fDs - 0.5f) * 0.25f, 0.0f, 1.0f);
        if (stopGb > 0.0f) {
            const float spinGb = clampFloat((m_fIn + fDs) * (1.0f / 90.0f), 0.0f, 1.5f);
            const float uGb = std::abs(m_tauIn) * (1.0f / 250.0f);
            const float gbWhirNoise = m_gbWhirBp.process(m_whirRng.nextTriangularUnitVar());
            gbExc += 0.09f * stopGb * std::pow(spinGb, 0.85f)
                * (0.05f + 0.95f * ((uGb > 0.0f) ? std::pow(uGb, 0.65f) : 0.0f)) * gbWhirNoise;
        }
    }

    // --- 2. Rear axle excitation ---
    float axExc = 0.0f;
    if (m_axleEnabled && m_axleGain > 0.0f) {
        const float axTorsGate =
            m_clutchLocked * clampFloat(std::abs(m_tauDs) * (1.0f / 180.0f), 0.0f, 1.0f);
        axExc += synthesizeVoice(
            m_axleVoice, fDs, m_tauDs, 1.0f, axTorsGate, sinFire, fireWave);

        const float stopAx = clampFloat((fDs - 0.3f) * (1.0f / 3.0f), 0.0f, 1.0f);
        if (stopAx > 0.0f) {
            const float spinAx = clampFloat(fDs * (1.0f / 60.0f), 0.0f, 1.5f);
            const float uAx = std::abs(m_tauDs) * (1.0f / 550.0f);
            const float axWhirNoise = m_axWhirBp.process(m_whirRng.nextTriangularUnitVar());
            axExc += 0.06f * stopAx * std::pow(spinAx, 0.85f)
                * (0.05f + 0.95f * ((uAx > 0.0f) ? std::pow(uAx, 0.65f) : 0.0f)) * axWhirNoise;
        }
    }

    // --- 3. Minimum-phase housing + tunnel/underbody muffling cascades ---
    float gbOut = 0.0f;
    if (m_gearboxGain > 0.0f) {
        gbOut = gbExc;
        for (int s = 0; s < GearboxStages; ++s) {
            gbOut = m_gearboxFilter[s].process(gbOut);
        }
        gbOut *= m_gearboxGain;
    }

    float axOut = 0.0f;
    if (m_axleEnabled && m_axleGain > 0.0f) {
        axOut = axExc;
        for (int s = 0; s < AxleStages; ++s) {
            axOut = m_axleFilter[s].process(axOut);
        }
        axOut *= m_axleGain;
    }

    const float total = m_safetyLpf.process(gbOut + axOut);
    return std::isfinite(total) ? total : 0.0f;
}
