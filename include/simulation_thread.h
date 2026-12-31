#ifndef ATG_ENGINE_SIM_SIMULATION_THREAD_H
#define ATG_ENGINE_SIM_SIMULATION_THREAD_H

#include "simulation_controls.h"

#include <atomic>
#include <functional>
#include <mutex>
#include <thread>

class Simulator;
class SnapshotPublisher;

// Simulates in real time on a thread of its own, however long drawing takes. From start() to
// stop(), the simulator and its engine belong to that thread: use only this class and the
// publisher's reading side.
class SimulationThread {
    public:
        // Time from one tick to the next. Each simulates what has passed and publishes a snapshot.
        static constexpr double Tick = 1 / 60.0;

        SimulationThread() = default;
        ~SimulationThread() { stop(); }

        // `feedAudio` runs on the new thread in every tick, paused or not
        void start(
            Simulator *simulator,
            SnapshotPublisher *publisher,
            const SimulationControls &controls,
            bool paused,
            std::function<void()> feedAudio);
        void stop();

        // From the next tick on
        void setControls(const SimulationControls &controls, bool paused);

        // Simulates one tick while paused
        void step();

    private:
        void run();
        void simulate(double dt);

        Simulator *m_simulator = nullptr;
        SnapshotPublisher *m_publisher = nullptr;
        std::function<void()> m_feedAudio;

        std::mutex m_lock; // For the three below
        SimulationControls m_controls;
        bool m_paused = false;
        int m_pendingSteps = 0;

        std::atomic<bool> m_run{ false };
        std::thread m_thread;
};

#endif /* ATG_ENGINE_SIM_SIMULATION_THREAD_H */
