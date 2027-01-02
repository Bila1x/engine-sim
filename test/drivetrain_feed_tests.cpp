#include <gtest/gtest.h>

#include "loaded_car.h"

#include "../include/constants.h"
#include "../include/cycle_average.h"
#include "../include/units.h"

#include <algorithm>
#include <cmath>

// What the simulator tells the gear whine about the drivetrain

namespace {

constexpr const char *Jz = ENGINE_SIM_TEST_ROOT "/assets/engines/atg-video-2/03_2jz.mr";

struct Feed {
    double seconds = 0; // Simulated, which isn't quite the time asked for
    double torque = 0; // Means, in Nm and Hz
    double driveshaft = 0;
    double engine = 0;
    double lowest = 1e9; // Torque
    double highest = -1e9;
};

// `atClutch` gets the highest torque at any one step
Feed drive(Car &car, double seconds, double *atClutch = nullptr) {
    constexpr double Frame = 1 / 60.0;
    Feed feed;
    int steps = 0;
    for (double t = 0; t < seconds; t += Frame) {
        car.simulator->startFrame(Frame);
        while (car.simulator->simulateStep()) {
            const GearWhine::SampleInput &in = car.simulator->synthesizer().m_lastDrivetrainInput;
            feed.torque += in.clutchTorqueNm;
            feed.driveshaft += in.driveshaftHz;
            feed.engine += in.engineHz;
            feed.lowest = std::min<double>(feed.lowest, in.clutchTorqueNm);
            feed.highest = std::max<double>(feed.highest, in.clutchTorqueNm);
            if (atClutch != nullptr) {
                *atClutch = std::max(*atClutch, car.simulator->getTransmission()->getClutchTorque());
            }
            ++steps;
        }
        car.simulator->endFrame();
    }

    feed.seconds = steps * car.simulator->getTimestep();
    feed.torque /= steps;
    feed.driveshaft /= steps;
    feed.engine /= steps;
    return feed;
}

// In gear with the clutch in, the dyno bringing engine and car up to `rpm`. The engine has to be
// turning already: from a standstill, the dyno can turn it backwards.
void hold(Car &car, int gear, double rpm, double throttle) {
    SimulationControls controls;
    controls.ignitionEnabled = throttle > 0;
    controls.speedControl = throttle;
    controls.clutchPressure = 1;
    controls.gear = gear;
    controls.dynoEnabled = controls.dynoHold = true;
    controls.dynoSpeed = units::rpm(rpm);
    controls.applyTo(car.simulator);
}

// At the clutch, from the forces on the car: what it takes to keep it accelerating
double torqueFromMotion(Car &car, int gear, double speed, double acceleration) {
    const Vehicle &vehicle = *car.simulator->getVehicle();
    const double airDensity = units::AirMolecularMass * units::pressure(1.0, units::atm)
        / (constants::R * units::celcius(25.0));
    const double drag = 0.5 * airDensity * speed * speed
        * vehicle.getDragCoefficient() * vehicle.getCrossSectionArea();
    const double force = vehicle.getMass() * acceleration + vehicle.getRollingResistance() + drag;
    return force * vehicle.getTireRadius()
        / (vehicle.getDiffRatio() * car.simulator->getTransmission()->getGearRatio(gear));
}

} /* namespace */

TEST(CycleAverageTests, TakesOutTheRippleWithinACycle) {
    CycleAverage average;
    constexpr double Cycle = 4 * constants::pi;
    constexpr int Steps = 1000;
    const auto turn = [&](double mean, int i) {
        const double angle = Cycle * (i % Steps) / Steps;
        average.add(mean + 100 * std::sin(3 * angle) + 30 * std::sin(0.5 * angle), angle);
    };

    for (int i = 0; i < 2 * Steps; ++i) turn(20, i);
    for (int i = 0; i < Steps; ++i) {
        turn(20, i);
        EXPECT_NEAR(average.get(), 20, 2);
    }

    // And follows a change within one cycle
    for (int i = 0; i < Steps; ++i) turn(-50, i);
    EXPECT_NEAR(average.get(), -50, 2);
}

TEST(DrivetrainFeedTests, KnowsTheNumberOfCylinders) {
    Car v6(Mustang), v8(GmLs);
    EXPECT_FLOAT_EQ(v6.simulator->synthesizer().m_gearWhine.getFiringsPerTurn(), 3);
    EXPECT_FLOAT_EQ(v8.simulator->synthesizer().m_gearWhine.getFiringsPerTurn(), 4);
}

TEST(DrivetrainFeedTests, SteadySpeedUnderTheDyno) {
    Car car(Mustang);
    cranking().applyTo(car.simulator);
    car.run(1);
    // The dyno pushes the car up to speed. That isn't the engine's work, so it stays silent.
    hold(car, 2, 2700, 0.25);
    drive(car, 1);
    EXPECT_LT(drive(car, 0.5).highest, 150);

    drive(car, 6);
    const Feed feed = drive(car, 1);
    const double ratio = car.simulator->getTransmission()->getGearRatio(2);
    const double speed = car.simulator->getVehicle()->getSpeed();
    const double wheel = speed / (2 * constants::pi * car.simulator->getVehicle()->getTireRadius());
    EXPECT_NEAR(feed.engine, 45, 0.5);
    EXPECT_NEAR(feed.driveshaft, feed.engine / ratio, 0.3);
    EXPECT_NEAR(feed.driveshaft, wheel * car.simulator->getVehicle()->getDiffRatio(), 0.1);

    // The road load, without the ripple of the firings
    const double expected = torqueFromMotion(car, 2, speed, 0);
    EXPECT_NEAR(feed.torque, expected, 0.1 * expected);
    EXPECT_LT(feed.highest - feed.lowest, 0.3 * expected);

    // In slow motion the exhaust sounds lower, and so must the gears
    car.simulator->setSimulationSpeed(0.1);
    const Feed slow = drive(car, 1);
    EXPECT_NEAR(slow.engine, 0.1 * feed.engine, 0.05);
    EXPECT_NEAR(slow.driveshaft, 0.1 * feed.driveshaft, 0.05);
}

TEST(DrivetrainFeedTests, FiringsDoNotReverseTheTorqueAtLowRevs) {
    // Coasting down in gear, the engine brakes the car, but each firing pushes for a moment
    const struct { const char *script; double rpm; } cars[] = { { Mustang, 1050 }, { Jz, 1250 } };
    for (const auto &[script, rpm] : cars) {
        Car car(script);
        cranking().applyTo(car.simulator);
        car.run(1);
        hold(car, 0, 1600, 0);
        drive(car, 2);

        SimulationControls coasting;
        coasting.ignitionEnabled = true;
        coasting.clutchPressure = 1;
        coasting.gear = 0;
        coasting.applyTo(car.simulator);
        while (car.engine()->getRpm() > rpm) drive(car, 0.05);

        double highest = -1e9;
        const Feed feed = drive(car, 0.3, &highest);
        EXPECT_GT(highest, 0) << script;
        EXPECT_LT(feed.highest, 0) << script;
    }
}

TEST(DrivetrainFeedTests, EngineBrakingIsNegative) {
    Car car(Mustang);
    cranking().applyTo(car.simulator);
    car.run(1);
    hold(car, 0, 3000, 0);
    drive(car, 3);

    SimulationControls coasting;
    coasting.clutchPressure = 1;
    coasting.gear = 0;
    coasting.applyTo(car.simulator);
    drive(car, 0.5);

    const double before = car.simulator->getVehicle()->getSpeed();
    const Feed feed = drive(car, 0.5);
    const double after = car.simulator->getVehicle()->getSpeed();
    ASSERT_LT(after, before);

    const double expected = torqueFromMotion(car, 0, (before + after) / 2, (after - before) / feed.seconds);
    ASSERT_LT(expected, -5);
    EXPECT_NEAR(feed.torque, expected, 0.15 * std::abs(expected));
}
