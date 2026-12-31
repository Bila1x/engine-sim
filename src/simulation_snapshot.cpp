#include "../include/simulation_snapshot.h"

#include "../include/camshaft.h"
#include "../include/constants.h"
#include "../include/simulator.h"
#include "../include/units.h"

#include <cmath>
#include <utility>

EngineDescription::EngineDescription(Engine *engine, const Transmission &transmission) {
    name = engine->getName();
    displacement = engine->getDisplacement();
    redline = engine->getRedline();
    dynoMinSpeed = engine->getDynoMinSpeed();
    dynoMaxSpeed = engine->getDynoMaxSpeed();
    dynoHoldStep = engine->getDynoHoldStep();
    maxDepth = engine->getMaxDepth();
    gearCount = transmission.getGearCount();

    for (int i = 0; i < engine->getCrankshaftCount(); ++i) {
        ::Crankshaft *source = engine->getCrankshaft(i);
        Crankshaft crankshaft;
        crankshaft.crankThrow = source->getThrow();
        for (int j = 0; j < source->getRodJournalCount(); ++j) {
            crankshaft.rodJournalAngles.push_back(source->getRodJournalAngle(j));
        }

        crankshafts.push_back(crankshaft);
    }

    for (int i = 0; i < engine->getCylinderBankCount(); ++i) {
        const CylinderBank &geometry = *engine->getCylinderBank(i);
        const CylinderHead &head = *engine->getHead(i);
        banks.push_back({
            geometry,
            head.getCombustionChamberVolume() / geometry.boreSurfaceArea(),
            head.getFlipDisplay() });
    }

    for (int i = 0; i < engine->getCylinderCount(); ++i) {
        const Piston &piston = *engine->getPiston(i);
        ConnectingRod *rod = piston.getRod();

        Cylinder cylinder;
        cylinder.bank = piston.getCylinderBank()->getIndex();
        cylinder.indexInBank = piston.getCylinderIndex();
        cylinder.compressionHeight = piston.getCompressionHeight();
        cylinder.wristPinLocation = piston.getWristPinLocation();
        cylinder.journal = rod->getJournal();
        cylinder.layer = rod->getLayer();
        cylinder.crankThrow = rod->getCrankshaft()->getThrow();
        cylinder.bigEndLocal = rod->getBigEndLocal();
        cylinder.littleEndLocal = rod->getLittleEndLocal();
        cylinder.slaveThrow = rod->getSlaveThrow();
        for (int j = 0; j < rod->getRodJournalCount(); ++j) {
            Position position;
            rod->getRodJournalPositionLocal(j, &position.x, &position.y);
            cylinder.rodJournals.push_back(position);
        }

        cylinders.push_back(cylinder);
    }
}

int EngineDescription::foremostCylinder(int bank, int layer) const {
    int foremost = -1;
    for (int i = 0; i < static_cast<int>(cylinders.size()); ++i) {
        if (cylinders[i].bank != bank || cylinders[i].journal < layer) continue;
        if (foremost == -1 || cylinders[i].journal < cylinders[foremost].journal) foremost = i;
    }

    return foremost;
}

CamDescription::CamDescription(const Camshaft &camshaft) : baseRadius(camshaft.getBaseRadius()) {
    lobeProfile.initialize(*camshaft.getLobeProfile());
    for (int i = 0; i < camshaft.getLobeCount(); ++i) {
        lobeCenterlines.push_back(camshaft.getLobeCenterline(i));
    }
}

CamDescription::~CamDescription() {
    lobeProfile.destroy();
}

SimulationTelemetry::SimulationTelemetry() {
    constexpr int Points = 1024;
    constexpr double Cycle = 4 * constants::pi;
    constexpr double Flow = units::flow(10.0, units::scfm);
    constexpr double Lift = units::distance(10, units::thou);
    const double rootPressure = std::sqrt(units::pressure(1, units::psi));

    totalExhaustFlow = exhaustFlow = intakeFlow = ScopeTrace(Points, 0, Cycle, -Flow, Flow);
    cylinderMolecules = ScopeTrace(Points, 0, Cycle, -0.05, 0.2);
    exhaustValveLift = intakeValveLift = ScopeTrace(Points, 0, Cycle, -Lift, Lift);
    cylinderPressure = ScopeTrace(Points, 0, Cycle, -rootPressure, rootPressure);
    pressureVolume = ScopeTrace(Points, 0, units::volume(0.1, units::L), -rootPressure, rootPressure, true);
    audioWaveform = ScopeTrace(44100 / 50, 0, 44100 / 10, -1.5, 1.5);
}

void SimulationTelemetry::sampleStep(Simulator *simulator) {
    const Engine *engine = simulator->getEngine();
    maxRpm = std::fmax(maxRpm, units::toRpm(engine->getSpeed()));

    if (simulator->getCurrentIteration() % 2 != 0) return;

    CombustionChamber *chamber = engine->getChamber(0);
    Crankshaft *crankshaft = engine->getCrankshaft(0);
    const CylinderHead *head = chamber->getCylinderHead();
    const int cylinder = chamber->getPiston()->getCylinderIndex();
    const double timestep = simulator->getTimestep();
    const double pressure = chamber->m_system.pressure();

    double cycleAngle = crankshaft->getCycleAngle();
    if (!engine->isSpinningCw()) {
        cycleAngle = 4 * constants::pi - cycleAngle;
    }

    totalExhaustFlow.add(cycleAngle, simulator->getTotalExhaustFlow() / timestep);
    exhaustFlow.add(cycleAngle, chamber->getLastTimestepExhaustFlow() / timestep);
    intakeFlow.add(cycleAngle, chamber->getLastTimestepIntakeFlow() / timestep);
    cylinderMolecules.add(cycleAngle, chamber->m_system.n());
    exhaustValveLift.add(cycleAngle, head->exhaustValveLift(cylinder));
    intakeValveLift.add(cycleAngle, head->intakeValveLift(cylinder));
    cylinderPressure.add(
        crankshaft->getCycleAngle(constants::pi),
        std::sqrt(pressure + chamber->m_system.dynamicPressure(-1.0, 0.0)));
    pressureVolume.add(chamber->getVolume(), std::sqrt(pressure));

    ScopeTrace::shareRangeY(&intakeFlow, &exhaustFlow);
}

static void smooth(double *average, double sample) {
    constexpr double r = 0.95;
    *average = r * *average + (1 - r) * sample;
}

void SimulationTelemetry::addTimePerTimestepSample(double sample) {
    smooth(&timePerTimestep, sample);
}

void SimulationTelemetry::addAudioLatencySample(double sample) {
    smooth(&audioLatency, sample);
}

void SimulationTelemetry::addInputBufferUsageSample(double sample) {
    smooth(&inputBufferUsage, sample);
}

void SimulationSnapshot::Body::localToWorld(
    double localX,
    double localY,
    double *worldX,
    double *worldY) const
{
    const double cos_theta = std::cos(theta);
    const double sin_theta = std::sin(theta);

    *worldX = cos_theta * localX - sin_theta * localY + x;
    *worldY = sin_theta * localX + cos_theta * localY + y;
}

void SnapshotPublisher::load(Simulator *simulator) {
    m_simulator = simulator;
    m_engine = std::make_shared<EngineDescription>(simulator->getEngine(), *simulator->getTransmission());
    m_cams.clear(); // A new camshaft can have the address of an old one
    m_telemetry = SimulationTelemetry();
    m_acquired = true; // What is left of the previous engine

    publish();
    acquire();
}

bool SnapshotPublisher::acquire() {
    std::lock_guard<std::mutex> lock(m_lock);
    if (m_acquired) {
        // Drawn before, so only flames that still burn count again
        for (SimulationSnapshot::Cylinder &cylinder : m_snapshots[m_reading].cylinders) {
            cylinder.litSinceLastSnapshot = cylinder.lit;
        }

        return false;
    }

    std::swap(m_reading, m_newest);
    m_acquired = true;
    return true;
}

void SnapshotPublisher::publish() {
    const auto copy = [](const atg_scs::RigidBody &body) {
        return SimulationSnapshot::Body{ body.p_x, body.p_y, body.theta };
    };

    SimulationSnapshot &snapshot = m_snapshots[m_filling];
    Engine *engine = m_simulator->getEngine();

    snapshot.engine = m_engine;

    snapshot.crankshafts.resize(m_engine->crankshafts.size());
    for (size_t i = 0; i < snapshot.crankshafts.size(); ++i) {
        snapshot.crankshafts[i] = copy(engine->getCrankshaft(static_cast<int>(i))->m_body);
    }

    snapshot.cylinders.resize(m_engine->cylinders.size());
    for (size_t i = 0; i < snapshot.cylinders.size(); ++i) {
        SimulationSnapshot::Cylinder &cylinder = snapshot.cylinders[i];
        CombustionChamber *chamber = engine->getChamber(static_cast<int>(i));
        const Piston *piston = engine->getPiston(static_cast<int>(i));
        const int indexInBank = m_engine->cylinders[i].indexInBank;

        cylinder.piston = copy(piston->m_body);
        cylinder.connectingRod = copy(piston->getRod()->m_body);
        cylinder.pressure = chamber->m_system.pressure();
        cylinder.temperature = chamber->m_system.temperature();
        cylinder.lit = chamber->isLit();
        cylinder.litSinceLastSnapshot = chamber->popLitLastFrame() || cylinder.lit;
        cylinder.flameTravelX = chamber->m_flameEvent.travel_x;
        cylinder.flameTravelY = chamber->m_flameEvent.travel_y;
        cylinder.intakeValveLift = chamber->getCylinderHead()->intakeValveLift(indexInBank);
        cylinder.exhaustValveLift = chamber->getCylinderHead()->exhaustValveLift(indexInBank);
    }

    snapshot.heads.resize(m_engine->banks.size());
    for (size_t i = 0; i < snapshot.heads.size(); ++i) {
        SimulationSnapshot::Head &head = snapshot.heads[i];
        const Camshaft *intakeCam = engine->getHead(static_cast<int>(i))->getIntakeCamshaft();
        const Camshaft *exhaustCam = engine->getHead(static_cast<int>(i))->getExhaustCamshaft();

        head.intakeCam = describe(intakeCam);
        head.exhaustCam = describe(exhaustCam);
        head.intakeCamAngle = intakeCam->getAngle();
        head.exhaustCamAngle = exhaustCam->getAngle();
    }

    snapshot.rpm = engine->getRpm();
    snapshot.crankshaftVelocity = engine->getCrankshaft(0)->m_body.v_theta;
    snapshot.timingAdvance = engine->getIgnitionModule()->getTimingAdvance();
    snapshot.manifoldPressure = engine->getManifoldPressure();
    snapshot.intakeFlowRate = engine->getIntakeFlowRate();
    snapshot.intakeAfr = engine->getIntakeAfr();
    snapshot.exhaustO2 = engine->getExhaustO2();
    snapshot.throttlePlateAngle = engine->getThrottlePlateAngle();
    snapshot.speedControl = engine->getSpeedControl();
    snapshot.fuelConsumed = engine->getTotalVolumeFuelConsumed();

    snapshot.ignitionEnabled = engine->getIgnitionModule()->m_enabled;
    snapshot.starterEnabled = m_simulator->m_starterMotor.m_enabled;

    snapshot.dynoEnabled = m_simulator->m_dyno.m_enabled;
    snapshot.dynoHold = m_simulator->m_dyno.m_hold;
    snapshot.dynoSpeed = m_simulator->m_dyno.m_rotationSpeed;
    snapshot.dynoTorque = m_simulator->getFilteredDynoTorque();
    snapshot.dynoPower = m_simulator->getDynoPower();

    snapshot.vehicleSpeed = m_simulator->getVehicle()->getSpeed();
    snapshot.travelledDistance = m_simulator->getVehicle()->getTravelledDistance();
    snapshot.gear = m_simulator->getTransmission()->getGear();
    snapshot.clutchPressure = m_simulator->getTransmission()->getClutchPressure();

    snapshot.simulationFrequency = m_simulator->getSimulationFrequency();
    snapshot.simulationSpeed = m_simulator->getSimulationSpeed();

    snapshot.audio = m_simulator->synthesizer().getAudioParameters();
    snapshot.levelerGain = m_simulator->synthesizer().getLevelerGain();

    snapshot.telemetry = m_telemetry;

    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_acquired) {
        // Nobody will see the one that this replaces, so pass on its flames
        const SimulationSnapshot &missed = m_snapshots[m_newest];
        for (size_t i = 0; i < snapshot.cylinders.size(); ++i) {
            snapshot.cylinders[i].litSinceLastSnapshot |= missed.cylinders[i].litSinceLastSnapshot;
        }
    }

    std::swap(m_filling, m_newest);
    m_acquired = false;
}

std::shared_ptr<const CamDescription> SnapshotPublisher::describe(const Camshaft *camshaft) {
    std::shared_ptr<const CamDescription> &cam = m_cams[camshaft];
    if (cam == nullptr) cam = std::make_shared<CamDescription>(*camshaft);

    return cam;
}
