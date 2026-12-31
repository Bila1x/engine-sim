#include <gtest/gtest.h>

#include "loaded_car.h"

#include "../include/simulation_thread.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

double secondsSince(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

// A car on its own thread, playing to a device that takes sound as fast as a real one
class RunningCar {
    public:
        explicit RunningCar(
            const char *script,
            const SimulationControls &controls = {},
            bool paused = false)
            : m_car(std::make_unique<Car>(script))
        {
            start(controls, paused);
        }

        ~RunningCar() { thread.stop(); }

        void replace(const char *script, const SimulationControls &controls, bool paused = false) {
            thread.stop();
            m_car.reset();
            m_car = std::make_unique<Car>(script);
            start(controls, paused);
        }

        // Draws until the condition holds, and returns whether it came to that
        bool drawUntil(const std::function<bool(const SimulationSnapshot &)> &condition) {
            const Clock::time_point start = Clock::now();
            while (secondsSince(start) < 20) {
                publisher.acquire();
                if (condition(publisher.latest())) return true;
                std::this_thread::sleep_for(std::chrono::milliseconds(3));
            }

            return false;
        }

        // Every change made before this has arrived in latest() after it
        bool waitForTicks() {
            const int enough = ticks + 3;
            const bool ticked = drawUntil([&](const SimulationSnapshot &) { return ticks >= enough; });
            publisher.acquire();
            return ticked;
        }

        SnapshotPublisher publisher;
        SimulationThread thread;

        std::atomic<int> ticks{ 0 };
        std::atomic<int> samplesPlayed{ 0 };
        std::atomic<double> secondsSimulated{ 0 };

    private:
        void start(const SimulationControls &controls, bool paused) {
            Simulator *simulator = m_car->simulator;
            const int16_t unfiltered = INT16_MAX;
            for (int i = 0; i < m_car->engine()->getExhaustSystemCount(); ++i) {
                simulator->synthesizer().initializeImpulseResponse(&unfiltered, 1, 1.0f, i);
            }

            simulator->startAudioRenderingThread();
            publisher.load(simulator);

            const Clock::time_point begin = Clock::now();
            int due = 0;
            thread.start(simulator, &publisher, controls, paused, [=]() mutable {
                const int newSamples = static_cast<int>(secondsSince(begin) * 44100) - due;
                due += newSamples;
                std::vector<int16_t> sound(newSamples);
                samplesPlayed += simulator->readAudioOutput(newSamples, sound.data());
                secondsSimulated = secondsSimulated + simulator->getFrameIterationCount() * simulator->getTimestep();
                ++ticks;
            });
        }

        std::unique_ptr<Car> m_car;
};

} /* namespace */

TEST(SimulationThreadTests, RunsWithTheControlsItIsGiven) {
    RunningCar car(Mustang);
    ASSERT_TRUE(car.waitForTicks());
    EXPECT_LT(car.publisher.latest().rpm, 1);

    car.thread.setControls(cranking(), false);
    EXPECT_TRUE(car.drawUntil([](const SimulationSnapshot &snapshot) { return snapshot.rpm > 50; }));
    EXPECT_TRUE(car.publisher.latest().starterEnabled);
    EXPECT_GT(car.publisher.latest().telemetry.intakeFlow.size(), 0);
    EXPECT_GT(car.publisher.latest().telemetry.timePerTimestep, 0);
}

// The point of the thread: a window that isn't drawing must not slow down the engine or its sound
TEST(SimulationThreadTests, KeepsUpWithTheClockWhileNothingIsDrawn) {
    RunningCar car(Mustang, cranking());
    ASSERT_TRUE(car.waitForTicks());

    // Other tests run at the same time and can hold it up, so one good second is enough
    double simulated = 0, played = 0, ticked = 0;
    for (int attempt = 0; attempt < 5; ++attempt) {
        const Clock::time_point start = Clock::now();
        const double simulatedBefore = car.secondsSimulated;
        const int samplesBefore = car.samplesPlayed;
        const int ticksBefore = car.ticks;
        std::this_thread::sleep_for(std::chrono::seconds(1));
        const double passed = secondsSince(start);
        simulated = (car.secondsSimulated - simulatedBefore) / passed;
        played = (car.samplesPlayed - samplesBefore) / 44100.0 / passed;
        ticked = (car.ticks - ticksBefore) * SimulationThread::Tick / passed;
        if (simulated > 0.85 && simulated < 1.15 && played > 0.9 && ticked < 1.1) return;
    }

    FAIL() << "Per second of real time, it simulated " << simulated << " s, played " << played
        << " s and ticked for " << ticked << " s";
}

TEST(SimulationThreadTests, StandsStillWhilePausedExceptForSteps) {
    RunningCar car(Mustang, cranking());
    ASSERT_TRUE(car.drawUntil([](const SimulationSnapshot &snapshot) { return snapshot.rpm > 50; }));

    SimulationControls controls = cranking();
    car.thread.setControls(controls, true);
    ASSERT_TRUE(car.waitForTicks());
    const double angle = car.publisher.latest().crankshafts[0].theta;

    // The controls still show, though they do nothing yet
    controls.gear = 1;
    car.thread.setControls(controls, true);
    ASSERT_TRUE(car.waitForTicks());
    EXPECT_EQ(car.publisher.latest().crankshafts[0].theta, angle);
    EXPECT_EQ(car.publisher.latest().gear, 1);

    car.thread.step();
    ASSERT_TRUE(car.waitForTicks());
    const double stepped = car.publisher.latest().crankshafts[0].theta;
    EXPECT_NE(stepped, angle);
    ASSERT_TRUE(car.waitForTicks());
    EXPECT_EQ(car.publisher.latest().crankshafts[0].theta, stepped); // Only one

    car.thread.setControls(controls, false);
    ASSERT_TRUE(car.waitForTicks());
    EXPECT_NE(car.publisher.latest().crankshafts[0].theta, stepped);
}

TEST(SimulationThreadTests, RunsVerySlowly) {
    SimulationControls controls = cranking();
    RunningCar car(Mustang, controls);
    ASSERT_TRUE(car.drawUntil([](const SimulationSnapshot &snapshot) { return snapshot.rpm > 50; }));

    controls.simulationSpeed = 1 / 1000.0;
    car.thread.setControls(controls, false);
    ASSERT_TRUE(car.waitForTicks());
    EXPECT_EQ(car.publisher.latest().simulationSpeed, 1 / 1000.0);

    // At 50 rpm and up, 0.2 s of real time would turn it by a radian or more
    const double angle = car.publisher.latest().crankshafts[0].theta;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    ASSERT_TRUE(car.waitForTicks());
    const double turned = std::abs(std::remainder(
        car.publisher.latest().crankshafts[0].theta - angle, 4 * constants::pi));
    EXPECT_LT(turned, 0.2);
}

// As the app does for Enter and the car list. What was set for the old car must not reach the new.
TEST(SimulationThreadTests, StartsAfreshWithAnotherCar) {
    RunningCar car(Mustang, cranking());
    ASSERT_TRUE(car.drawUntil([](const SimulationSnapshot &snapshot) { return snapshot.rpm > 50; }));

    car.replace(GmLs, SimulationControls());
    ASSERT_TRUE(car.waitForTicks());
    const SimulationSnapshot &snapshot = car.publisher.latest();
    EXPECT_EQ(snapshot.engine->cylinders.size(), 8u);
    EXPECT_FALSE(snapshot.ignitionEnabled);
    EXPECT_FALSE(snapshot.starterEnabled);
    EXPECT_LT(snapshot.rpm, 1);
}

TEST(SimulationThreadTests, StaysPausedAcrossCarSwitch) {
    RunningCar car(Mustang, cranking());
    ASSERT_TRUE(car.drawUntil([](const SimulationSnapshot &snapshot) { return snapshot.rpm > 50; }));

    car.replace(GmLs, cranking(), true);
    ASSERT_TRUE(car.waitForTicks());
    const double initialAngle = car.publisher.latest().crankshafts[0].theta;
    EXPECT_EQ(car.publisher.latest().engine->cylinders.size(), 8u);
    EXPECT_TRUE(car.publisher.latest().starterEnabled);

    ASSERT_TRUE(car.waitForTicks());
    EXPECT_EQ(car.publisher.latest().crankshafts[0].theta, initialAngle);

    car.thread.step();
    ASSERT_TRUE(car.waitForTicks());
    const double steppedAngle = car.publisher.latest().crankshafts[0].theta;
    EXPECT_NE(steppedAngle, initialAngle);
    ASSERT_TRUE(car.waitForTicks());
    EXPECT_EQ(car.publisher.latest().crankshafts[0].theta, steppedAngle);

    car.thread.setControls(cranking(), false);
    EXPECT_TRUE(car.drawUntil([](const SimulationSnapshot &snapshot) { return snapshot.rpm > 50; }));
}

// Hangs if it can miss the request to stop
TEST(SimulationThreadTests, AlwaysStops) {
    Car car(Mustang);
    SnapshotPublisher publisher;
    publisher.load(car.simulator);

    SimulationThread thread;
    thread.stop(); // Not started yet
    int ticks = 0;
    for (int i = 0; i < 100; ++i) {
        thread.start(car.simulator, &publisher, cranking(), false, [&] { ++ticks; });
        if (i % 2 == 0) std::this_thread::sleep_for(std::chrono::microseconds(100 * i));
        thread.stop();
        const int stopped = ticks;
        thread.stop();
        EXPECT_EQ(ticks, stopped);
    }
    EXPECT_GT(ticks, 0);
}
