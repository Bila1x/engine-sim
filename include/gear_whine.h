#ifndef ATG_ENGINE_SIM_GEAR_WHINE_H
#define ATG_ENGINE_SIM_GEAR_WHINE_H

#include <cstdint>

class GearWhine {
    public:
        static constexpr int MaxGears = 16;

        struct GearSpec {
            double ratio = 0.0;
            int driveTeeth = 0;  // countershaft teeth (0 = direct drive if ratio~1, else auto-infer)
            int drivenTeeth = 0; // mainshaft teeth (0 = direct drive if ratio~1, else auto-infer)
            float whineGain = 1.0f;
        };

        struct Parameters {
            float sampleRate = 44100.0f;
            int headDriveTeeth = 0;   // input drive gear (0 = default 26)
            int headDrivenTeeth = 0;  // countershaft head gear (0 = default 43)
            float gearboxGain = 1.0f;
            double diffRatio = 3.31;
            int diffPinionTeeth = 0;  // 0 = infer coprime from diffRatio
            int diffRingTeeth = 0;    // 0 = infer coprime from diffRatio
            float axleGain = 1.0f;
            int cylinderCount = 6;    // four-stroke: each fires once in two turns
            int gearCount = 0;
            GearSpec gears[MaxGears];
        };

        struct SampleInput {
            float driveshaftHz = 0.0f;   // wheel_Hz * diffRatio (>= 0)
            float engineHz = 0.0f;       // |rpm| / 60 (>= 0)
            float clutchTorqueNm = 0.0f; // signed input torque (+drive, -coast)
            float clutch = 0.0f;         // 0..1
            float throttle = 0.0f;       // 0..1
            int gear = -1;               // -1 = neutral, 0..gearCount-1 = forward gear
        };

    public:
        GearWhine();
        void initialize(const Parameters &params);
        void reset();
        bool isInitialized() const { return m_initialized; }
        float getFiringsPerTurn() const { return m_firingsPerTurn; }

        float sample(const SampleInput &in);

        static void inferAxleTeeth(double diffRatio, int &pinion, int &ring);
        static void inferGearTeeth(double gearRatio, int headDrive, int headDriven,
                                   int &csTeeth, int &msTeeth);

    private:
        static constexpr int MaxToothTable = 128;
        static constexpr int GearboxStages = 9;
        static constexpr int AxleStages = 8;

        struct SplitMix64 {
            uint64_t state = 0;

            void seed(uint64_t value);
            uint64_t next();
            float nextUnitFloat();
            float nextUnitSigned();
            float nextTriangularUnitVar();
            float nextGaussian();
        };

        struct Biquad {
            float b0 = 1.0f;
            float b1 = 0.0f;
            float b2 = 0.0f;
            float a1 = 0.0f;
            float a2 = 0.0f;
            float z1 = 0.0f;
            float z2 = 0.0f;

            void reset() {
                z1 = 0.0f;
                z2 = 0.0f;
            }

            float process(float x);
        };

        struct OnePoleNoise {
            float alpha = 0.0f;
            float gain = 0.0f;
            float y = 0.0f;

            void configure(float cutoffHz, float sampleRate);
            void reset() { y = 0.0f; }
            float process(float unitWhite);
        };

        struct MeshVoice {
            int zA = 0;
            int zB = 0;
            double ratioAB = 0.0;
            float weight = 0.0f;
            float tRef = 250.0f;
            float tCross = 16.0f;
            float driveHarm[3] = { 1.0f, 0.22f, 0.06f };
            float coastHarm[3] = { 0.72f, 0.42f, 0.12f };
            float coastGain = 0.68f;
            float unloadedFloor = 0.008f;
            float loadExp = 0.62f;
            float speedExp = 0.48f;
            float fMinRad = 110.0f;
            float torsAmDepth = 0.0f;
            float torsPmDepth = 0.0f;
            float frictionRatio = 0.16f;

            float cosPsiA1 = 1.0f;
            float sinPsiA1 = 0.0f;
            float cosPsiA2 = 1.0f;
            float sinPsiA2 = 0.0f;
            float cosPsiB1 = 1.0f;
            float sinPsiB1 = 0.0f;
            float cosPsiB2 = 1.0f;
            float sinPsiB2 = 0.0f;

            float toothAmA[MaxToothTable] = {};
            float toothAmB[MaxToothTable] = {};
            float toothPmA[MaxToothTable] = {};
            float toothPmB[MaxToothTable] = {};

            uint64_t runtimeSeed = 0;

            double turnA = 0.0;
            double turnB = 0.0;
            float flank = 0.0f;    // Side that last carried a load: 1 = drive, -1 = coast, 0 = none yet
            float floating = 0.0f; // Seconds since a side carried a load
            float lashEnv = 0.0f;  // Of the burst when the load crosses to the other side

            SplitMix64 rng;
            OnePoleNoise jitterAm;
            OnePoleNoise jitterPm;
            Biquad slideBp;
            Biquad lashBp;
        };

        struct SpeedGear {
            double ratio = 0.0;
            bool isDirect = false;
            MeshVoice voice;
        };

        void configureVoice(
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
            uint64_t seed);

        void resetVoice(MeshVoice &voice);

        float synthesizeVoice(
            MeshVoice &voice,
            float shaftHzA,
            float torqueNm,
            float activeGate,
            float torsGate,
            float sinFire,
            float fireWave);

        void configureHousingFilters();

    private:
        bool m_initialized = false;
        float m_sampleRate = 44100.0f;
        double m_invSampleRate = 1.0 / 44100.0;

        float m_gearboxGain = 1.0f;
        float m_axleGain = 1.0f;
        bool m_axleEnabled = false;
        int m_gearCount = 0;
        float m_firingsPerTurn = 3.0f;

        // 1-pole smoothing coefficients
        float m_alpha14ms = 0.0f;
        float m_alpha20ms = 0.0f;
        float m_alpha24ms = 0.0f;
        float m_alpha25ms = 0.0f;
        float m_alpha30ms = 0.0f;
        float m_alpha32ms = 0.0f;

        // Smoothed kinematic / torque state
        float m_coupled = 0.0f;
        float m_fIn = 0.0f;
        float m_shiftReengage = 0.0f;
        float m_tauIn = 0.0f;
        float m_tauDs = 0.0f;
        float m_clutchLocked = 0.0f;
        float m_gearWeight[MaxGears] = {};
        double m_phiFire = 0.0;

        // Mesh voices
        MeshVoice m_headVoice;
        SpeedGear m_speedGears[MaxGears];
        MeshVoice m_axleVoice;

        // Bearing / oil-churn whir
        SplitMix64 m_whirRng;
        Biquad m_gbWhirBp;
        Biquad m_axWhirBp;

        // Housing + tunnel / underbody muffling cascades
        Biquad m_gearboxFilter[GearboxStages];
        Biquad m_axleFilter[AxleStages];
        Biquad m_safetyLpf;
};

#endif /* ATG_ENGINE_SIM_GEAR_WHINE_H */
