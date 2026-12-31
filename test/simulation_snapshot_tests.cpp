#include <gtest/gtest.h>

#include "loaded_car.h"

#include "../include/simulation_controls.h"
#include "../include/simulation_snapshot.h"

#include <cmath>
#include <memory>
#include <string>

TEST(ScopeTraceTests, KeepsTheLastPointsOldestFirst) {
    ScopeTrace trace(3, 0, 10, 0, 10);
    EXPECT_EQ(trace.size(), 0);

    for (int i = 1; i <= 5; ++i) trace.add(i, 2 * i);

    ASSERT_EQ(trace.size(), 3);
    EXPECT_EQ(trace[0].x, 3);
    EXPECT_EQ(trace[0].y, 6);
    EXPECT_EQ(trace[2].x, 5);
    EXPECT_EQ(trace[2].y, 10);
}

TEST(ScopeTraceTests, GrowsItsRangeWithATenthToSpare) {
    ScopeTrace fixedX(8, 0, 10, -1, 1);
    fixedX.add(100, 20);
    fixedX.add(-100, -30);
    EXPECT_EQ(fixedX.xMin, 0);
    EXPECT_EQ(fixedX.xMax, 10);
    EXPECT_DOUBLE_EQ(fixedX.yMin, -33);
    EXPECT_DOUBLE_EQ(fixedX.yMax, 22);

    ScopeTrace growingX(8, 0, 10, -1, 1, true);
    growingX.add(100, 0);
    EXPECT_DOUBLE_EQ(growingX.xMax, 110);
}

TEST(ScopeTraceTests, SharesTheWiderLimitsOfTwoRanges) {
    ScopeTrace a(8, 0, 10, -1, 5);
    ScopeTrace b(8, 0, 10, -3, 2);
    ScopeTrace::shareRangeY(&a, &b);

    EXPECT_EQ(a.yMin, -3);
    EXPECT_EQ(b.yMin, -3);
    EXPECT_EQ(a.yMax, 5);
    EXPECT_EQ(b.yMax, 5);
}

TEST(SimulationControlsTests, ReachTheSimulatorOnlyWhenApplied) {
    Car car(Mustang);

    SimulationControls controls;
    controls.speedControl = 0.4;
    controls.clutchPressure = 0.7;
    controls.gear = 2;
    controls.ignitionEnabled = true;
    controls.starterEnabled = true;
    controls.dynoEnabled = true;
    controls.dynoHold = true;
    controls.dynoSpeed = 123.0;
    controls.simulationSpeed = 0.1;
    controls.simulationFrequency = 12000;
    controls.audio.volume = 0.3f;
    controls.audio.cabin = 1.0f;

    SnapshotPublisher publisher;
    publisher.load(car.simulator);
    EXPECT_EQ(publisher.latest().gear, -1);
    EXPECT_FALSE(publisher.latest().ignitionEnabled);

    controls.applyTo(car.simulator);
    publisher.publish();
    publisher.acquire();

    const SimulationSnapshot &snapshot = publisher.latest();
    EXPECT_EQ(snapshot.speedControl, 0.4);
    EXPECT_EQ(snapshot.clutchPressure, 0.7);
    EXPECT_EQ(snapshot.gear, 2);
    EXPECT_TRUE(snapshot.ignitionEnabled);
    EXPECT_TRUE(snapshot.starterEnabled);
    EXPECT_TRUE(snapshot.dynoEnabled);
    EXPECT_TRUE(snapshot.dynoHold);
    EXPECT_EQ(snapshot.dynoSpeed, 123.0);
    EXPECT_EQ(snapshot.simulationSpeed, 0.1);
    EXPECT_EQ(snapshot.simulationFrequency, 12000);
    EXPECT_EQ(snapshot.audio.volume, 0.3f);
    EXPECT_EQ(snapshot.audio.cabin, 1.0f);
}

TEST(SimulationSnapshotTests, DescribesTheEngine) {
    Car car(Mustang);
    SnapshotPublisher publisher;
    publisher.load(car.simulator);

    const EngineDescription &engine = *publisher.latest().engine;
    EXPECT_EQ(engine.name, "Ford 4.0L SOHC V6 (2007 Mustang)");
    EXPECT_NEAR(units::convert(engine.displacement, units::L), 4.0, 0.05);
    EXPECT_EQ(engine.gearCount, 5);
    EXPECT_EQ(engine.banks.size(), 2u);
    ASSERT_EQ(engine.cylinders.size(), 6u);
    EXPECT_EQ(publisher.latest().cylinders.size(), 6u);
    EXPECT_EQ(publisher.latest().heads.size(), 2u);

    for (const EngineDescription::Cylinder &cylinder : engine.cylinders) {
        EXPECT_EQ(cylinder.rodJournals.size(), 0u); // No slave rods
        EXPECT_GT(cylinder.crankThrow, 0);
    }
}

// The other rods of a radial engine turn on the master rod, not on the crankshaft
TEST(SimulationSnapshotTests, DescribesSlaveRods) {
    Car car(Radial);
    SnapshotPublisher publisher;
    publisher.load(car.simulator);

    const EngineDescription &engine = *publisher.latest().engine;
    ASSERT_EQ(engine.cylinders.size(), 9u);

    int masterRods = 0;
    for (const EngineDescription::Cylinder &cylinder : engine.cylinders) {
        EXPECT_EQ(cylinder.layer, 0);
        if (cylinder.rodJournals.empty()) continue;

        ++masterRods;
        EXPECT_EQ(cylinder.rodJournals.size(), 9u); // Its script has one more than it uses
        EXPECT_GT(cylinder.slaveThrow, 0);
    }
    EXPECT_EQ(masterRods, 1);
}

// Hiding layers must bring the next cylinder of the same bank to the front
TEST(SimulationSnapshotTests, FindsTheForemostCylinderOfABank) {
    EngineDescription engine;
    const int bankAndJournal[][2] = { { 0, 2 }, { 1, 0 }, { 0, 1 }, { 1, 3 } };
    for (const auto &[bank, journal] : bankAndJournal) {
        EngineDescription::Cylinder cylinder{};
        cylinder.bank = bank;
        cylinder.journal = journal;
        engine.cylinders.push_back(cylinder);
    }

    EXPECT_EQ(engine.foremostCylinder(0, 0), 2);
    EXPECT_EQ(engine.foremostCylinder(0, 2), 0);
    EXPECT_EQ(engine.foremostCylinder(1, 1), 3);
    EXPECT_EQ(engine.foremostCylinder(0, 3), -1);
}

TEST(SimulationSnapshotTests, HoldsTheStateAtTheTimeOfPublishing) {
    Car car(Mustang);
    SnapshotPublisher publisher;
    publisher.load(car.simulator);
    cranking().applyTo(car.simulator);
    car.run(0.3);
    for (int i = 0; i < 100 && car.engine()->getHead(1)->intakeValveLift(0) <= 0; ++i) car.run(0.01);
    publisher.publish();
    publisher.acquire();

    const SimulationSnapshot &snapshot = publisher.latest();
    const double angle = car.engine()->getCrankshaft(0)->m_body.theta;
    const double pistonY = car.engine()->getPiston(3)->m_body.p_y;
    const double pressure = car.engine()->getChamber(3)->m_system.pressure();
    const double rpm = car.engine()->getRpm();
    const double lift = car.engine()->getHead(1)->intakeValveLift(0);
    EXPECT_GT(rpm, 50);
    ASSERT_GT(lift, 0);

    car.run(0.1);
    ASSERT_NE(car.engine()->getCrankshaft(0)->m_body.theta, angle);

    EXPECT_EQ(snapshot.crankshafts[0].theta, angle);
    EXPECT_EQ(snapshot.cylinders[3].piston.y, pistonY);
    EXPECT_EQ(snapshot.cylinders[3].pressure, pressure);
    EXPECT_EQ(snapshot.cylinders[3].intakeValveLift, lift); // The first cylinder of the second bank
    EXPECT_EQ(snapshot.rpm, rpm);

    // However many follow, the reader's stays as it is until it takes another
    for (int i = 0; i < 4; ++i) {
        publisher.publish();
        EXPECT_EQ(snapshot.crankshafts[0].theta, angle);
    }

    EXPECT_TRUE(publisher.acquire());
    EXPECT_EQ(publisher.latest().crankshafts[0].theta, car.engine()->getCrankshaft(0)->m_body.theta);
    EXPECT_FALSE(publisher.acquire()); // Nothing newer
    EXPECT_EQ(publisher.latest().crankshafts[0].theta, car.engine()->getCrankshaft(0)->m_body.theta);
}

TEST(SimulationSnapshotTests, PlacesPointsOfABodyInTheWorld) {
    SimulationSnapshot::Body body;
    body.x = 10;
    body.y = 20;
    body.theta = constants::pi / 2;

    double x, y;
    body.localToWorld(3, 1, &x, &y);
    EXPECT_NEAR(x, 9, 1e-9);
    EXPECT_NEAR(y, 23, 1e-9);
}

// A flame can come and go between two frames, or in a snapshot that the UI was too slow to take.
// The ignition lights must still show it, once.
TEST(SimulationSnapshotTests, ReportsAFlameThatWentOutBeforeTheReaderLooked) {
    Car car(Mustang);
    SnapshotPublisher publisher;
    publisher.load(car.simulator);
    cranking().applyTo(car.simulator);

    CombustionChamber *chamber = car.engine()->getChamber(0);
    for (int i = 0; i < 300 && !chamber->isLit(); ++i) car.run(0.01);
    ASSERT_TRUE(chamber->isLit());
    for (int i = 0; i < 300 && chamber->isLit(); ++i) car.run(0.01);
    ASSERT_FALSE(chamber->isLit());

    for (int i = 0; i < 3; ++i) publisher.publish();
    publisher.acquire();
    EXPECT_FALSE(publisher.latest().cylinders[0].lit);
    EXPECT_TRUE(publisher.latest().cylinders[0].litSinceLastSnapshot);

    // A fast display draws the same snapshot again
    publisher.acquire();
    EXPECT_FALSE(publisher.latest().cylinders[0].litSinceLastSnapshot);

    publisher.publish();
    publisher.acquire();
    EXPECT_FALSE(publisher.latest().cylinders[0].litSinceLastSnapshot);
}

// In slow motion a flame burns across many frames, and a fast display draws each snapshot more than
// once. The ignition lights must not flicker.
TEST(SimulationSnapshotTests, KeepsReportingAFlameThatStillBurns) {
    Car car(Mustang);
    SnapshotPublisher publisher;
    publisher.load(car.simulator);
    cranking().applyTo(car.simulator);

    CombustionChamber *chamber = car.engine()->getChamber(0);
    for (int i = 0; i < 300 && !chamber->isLit(); ++i) car.run(0.01);
    ASSERT_TRUE(chamber->isLit());

    publisher.publish();
    EXPECT_TRUE(publisher.acquire());
    EXPECT_TRUE(publisher.latest().cylinders[0].litSinceLastSnapshot);
    EXPECT_FALSE(publisher.acquire()); // The same one again
    EXPECT_TRUE(publisher.latest().cylinders[0].litSinceLastSnapshot);
}

TEST(SimulationSnapshotTests, TracesEverySecondStep) {
    Car car(Mustang);
    SnapshotPublisher publisher;
    publisher.load(car.simulator);
    cranking().applyTo(car.simulator);

    car.simulator->startFrame(1 / 60.0);
    const int steps = car.simulator->getFrameIterationCount();
    while (car.simulator->simulateStep()) publisher.telemetry().sampleStep(car.simulator);
    car.simulator->endFrame();
    EXPECT_EQ(publisher.latest().telemetry.intakeFlow.size(), 0); // Not published yet

    publisher.publish();
    publisher.acquire();
    const SimulationTelemetry &telemetry = publisher.latest().telemetry;
    ASSERT_GT(steps, 100);
    EXPECT_EQ(telemetry.intakeFlow.size(), steps / 2);
    EXPECT_EQ(telemetry.pressureVolume.size(), steps / 2);
    EXPECT_GT(telemetry.maxRpm, 0);
    EXPECT_GE(telemetry.maxRpm, publisher.latest().rpm);
}

// Picking another car frees the engine that the last snapshot was taken of
TEST(SimulationSnapshotTests, SurvivesLoadingAnotherCar) {
    SnapshotPublisher publisher;

    auto mustang = std::make_unique<Car>(Mustang);
    publisher.load(mustang->simulator);
    cranking().applyTo(mustang->simulator);
    mustang->run(0.1, &publisher.telemetry());
    publisher.telemetry().addAudioLatencySample(1.0);
    publisher.publish();
    publisher.acquire();

    const std::shared_ptr<const EngineDescription> oldEngine = publisher.latest().engine;
    const std::shared_ptr<const CamDescription> oldCam = publisher.latest().heads[0].intakeCam;
    Function *lobeProfile = mustang->engine()->getHead(0)->getIntakeCamshaft()->getLobeProfile();
    const double lift = lobeProfile->sampleTriangle(0);
    ASSERT_GT(lift, 0);
    mustang.reset();
    lobeProfile->destroy(); // The engine leaks it

    EXPECT_EQ(publisher.latest().engine->cylinders.size(), 6u);

    Car ls(GmLs);
    publisher.load(ls.simulator);
    const SimulationSnapshot &snapshot = publisher.latest();
    EXPECT_NE(snapshot.engine->name, oldEngine->name);
    EXPECT_EQ(snapshot.engine->cylinders.size(), 8u);
    EXPECT_EQ(snapshot.cylinders.size(), 8u);
    EXPECT_FALSE(snapshot.ignitionEnabled);
    EXPECT_EQ(snapshot.telemetry.intakeFlow.size(), 0);
    EXPECT_EQ(snapshot.telemetry.maxRpm, 0);
    EXPECT_EQ(snapshot.telemetry.audioLatency, 0);

    EXPECT_EQ(oldEngine->cylinders.size(), 6u);
    EXPECT_EQ(oldCam->lobeProfile.sampleTriangle(0), lift);
}

TEST(SimulationSnapshotTests, KeepsIntakeFlowRateOnFramesWithoutSteps) {
    Car car(Mustang);
    SnapshotPublisher publisher;
    publisher.load(car.simulator);

    // Zero-step frame when the flow rate is still 0 (catches 0 / 0 -> NaN)
    const double defaultLatency = car.simulator->getTargetSynthesizerLatency();
    car.simulator->setTargetSynthesizerLatency(0.0);
    car.simulator->startFrame(0.0);
    ASSERT_EQ(car.simulator->simulationSteps(), 0);
    car.simulator->endFrame();
    publisher.publish();
    publisher.acquire();
    EXPECT_TRUE(std::isfinite(publisher.latest().intakeFlowRate));
    EXPECT_DOUBLE_EQ(publisher.latest().intakeFlowRate, 0.0);
    car.simulator->setTargetSynthesizerLatency(defaultLatency);

    // Zero-step frame after frames with steps in slow motion (catches flowRate / 0 -> inf)
    cranking().applyTo(car.simulator);
    car.run(0.15);
    publisher.publish();
    publisher.acquire();
    const double flowRate = publisher.latest().intakeFlowRate;
    ASSERT_TRUE(std::isfinite(flowRate));
    ASSERT_NE(flowRate, 0.0);

    car.simulator->setSimulationSpeed(1 / 1000.0);
    car.simulator->startFrame(1 / 60.0);
    ASSERT_EQ(car.simulator->simulationSteps(), 0);
    while (car.simulator->simulateStep()) {}
    car.simulator->endFrame();

    publisher.publish();
    publisher.acquire();
    EXPECT_TRUE(std::isfinite(car.engine()->getIntakeFlowRate()));
    EXPECT_DOUBLE_EQ(car.engine()->getIntakeFlowRate(), flowRate);
    EXPECT_TRUE(std::isfinite(publisher.latest().intakeFlowRate));
    EXPECT_DOUBLE_EQ(publisher.latest().intakeFlowRate, flowRate);
}
