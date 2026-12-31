#ifndef ATG_ENGINE_SIM_SIMULATION_SNAPSHOT_H
#define ATG_ENGINE_SIM_SIMULATION_SNAPSHOT_H

#include "cylinder_bank.h"
#include "function.h"
#include "scope_trace.h"
#include "synthesizer.h"

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class Camshaft;
class Engine;
class Simulator;
class Transmission;

// What never changes while an engine is loaded
struct EngineDescription {
    struct Position {
        double x, y;
    };

    struct Crankshaft {
        double crankThrow;
        std::vector<double> rodJournalAngles;
    };

    struct Bank {
        CylinderBank geometry;
        double chamberHeight;
        bool flipDisplay;
    };

    struct Cylinder {
        int bank;
        int indexInBank;

        double compressionHeight;
        double wristPinLocation;

        int journal;
        int layer;
        double crankThrow;
        double bigEndLocal;
        double littleEndLocal;
        double slaveThrow;
        std::vector<Position> rodJournals; // Of the slave rods, in the rod's own coordinates
    };

    EngineDescription() = default;
    EngineDescription(Engine *engine, const Transmission &transmission);

    // The cylinder of a bank to draw when the layers before this one are hidden, or -1
    int foremostCylinder(int bank, int layer) const;

    std::string name;
    double displacement = 0;
    double redline = 0;
    double dynoMinSpeed = 0;
    double dynoMaxSpeed = 0;
    double dynoHoldStep = 0;
    int maxDepth = 0;
    int gearCount = 0;

    std::vector<Crankshaft> crankshafts;
    std::vector<Bank> banks;
    std::vector<Cylinder> cylinders;
};

// The shape of a camshaft. Its profile is a copy, so it outlives the engine.
struct CamDescription {
    explicit CamDescription(const Camshaft &camshaft);
    ~CamDescription();

    CamDescription(const CamDescription &) = delete;
    CamDescription &operator=(const CamDescription &) = delete;

    double baseRadius;
    Function lobeProfile;
    std::vector<double> lobeCenterlines;
};

// What is measured while simulating, over many steps
struct SimulationTelemetry {
    SimulationTelemetry();

    void sampleStep(Simulator *simulator);
    void addTimePerTimestepSample(double sample);
    void addAudioLatencySample(double sample);
    void addInputBufferUsageSample(double sample);

    ScopeTrace totalExhaustFlow;
    ScopeTrace exhaustFlow;
    ScopeTrace intakeFlow;
    ScopeTrace cylinderMolecules;
    ScopeTrace exhaustValveLift;
    ScopeTrace intakeValveLift;
    ScopeTrace cylinderPressure;
    ScopeTrace pressureVolume;
    ScopeTrace audioWaveform;

    double maxRpm = 0;

    double timePerTimestep = 0;
    double audioLatency = 0;
    double inputBufferUsage = 0;
};

// All the UI knows about the simulation. It holds copies only, so drawing it is safe whatever
// happens to the simulator and its engine.
struct SimulationSnapshot {
    struct Body {
        double x = 0;
        double y = 0;
        double theta = 0;

        void localToWorld(double localX, double localY, double *worldX, double *worldY) const;
    };

    struct Cylinder {
        Body piston;
        Body connectingRod;

        double pressure = 0;
        double temperature = 0;

        bool lit = false;
        bool litSinceLastSnapshot = false;
        double flameTravelX = 0;
        double flameTravelY = 0;

        double intakeValveLift = 0;
        double exhaustValveLift = 0;
    };

    // Which camshafts are in use can change while running (VTEC)
    struct Head {
        std::shared_ptr<const CamDescription> intakeCam;
        std::shared_ptr<const CamDescription> exhaustCam;
        double intakeCamAngle = 0;
        double exhaustCamAngle = 0;
    };

    std::shared_ptr<const EngineDescription> engine = std::make_shared<EngineDescription>();

    std::vector<Body> crankshafts;
    std::vector<Cylinder> cylinders;
    std::vector<Head> heads; // One per bank

    double rpm = 0;
    double crankshaftVelocity = 0; // Signed, unlike the rpm
    double timingAdvance = 0;
    double manifoldPressure = 0;
    double intakeFlowRate = 0;
    double intakeAfr = 0;
    double exhaustO2 = 0;
    double throttlePlateAngle = 0;
    double speedControl = 0;
    double fuelConsumed = 0; // Volume

    bool ignitionEnabled = false;
    bool starterEnabled = false;

    bool dynoEnabled = false;
    bool dynoHold = false;
    double dynoSpeed = 0;
    double dynoTorque = 0;
    double dynoPower = 0;

    double vehicleSpeed = 0;
    double travelledDistance = 0;
    int gear = -1;
    double clutchPressure = 0;

    int simulationFrequency = 0;
    double simulationSpeed = 1;

    Synthesizer::AudioParameters audio;
    double levelerGain = 0;

    SimulationTelemetry telemetry;
};

// Hands snapshots from the thread that simulates to the one that draws. Neither waits for the
// other: one snapshot is being filled, one is being read, and the third is the newest complete one.
class SnapshotPublisher {
    public:
        // Forgets the previous engine, which may already be gone, and shows the new one. Neither
        // thread may use the publisher meanwhile.
        void load(Simulator *simulator);

        // For the thread that simulates
        void publish();
        SimulationTelemetry &telemetry() { return m_telemetry; }

        // For the thread that draws, once per frame. The latest snapshot stays the same until the
        // next acquire(), which returns whether there was a newer one.
        bool acquire();
        const SimulationSnapshot &latest() const { return m_snapshots[m_reading]; }

    private:
        std::shared_ptr<const CamDescription> describe(const Camshaft *camshaft);

        Simulator *m_simulator = nullptr;
        std::shared_ptr<const EngineDescription> m_engine;
        std::map<const Camshaft *, std::shared_ptr<const CamDescription>> m_cams;
        SimulationTelemetry m_telemetry;

        SimulationSnapshot m_snapshots[3];
        int m_filling = 0;
        int m_reading = 1;

        std::mutex m_lock; // For the two below
        int m_newest = 2;
        bool m_acquired = true; // Whether the newest one has been
};

#endif /* ATG_ENGINE_SIM_SIMULATION_SNAPSHOT_H */
