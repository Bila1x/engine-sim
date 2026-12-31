#ifndef ATG_ENGINE_SIM_TEST_LOADED_CAR_H
#define ATG_ENGINE_SIM_TEST_LOADED_CAR_H

#include <gtest/gtest.h>

#include "../include/car_list.h"
#include "../include/simulation_controls.h"
#include "../include/simulation_snapshot.h"
#include "../include/simulator.h"
#include "../scripting/include/compiler.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

inline constexpr const char *Mustang = ENGINE_SIM_TEST_ROOT "/cars/s197-mustang/v6.mr";
inline constexpr const char *Radial = ENGINE_SIM_TEST_ROOT "/assets/engines/atg-video-2/09_radial_9.mr";
inline constexpr const char *GmLs = ENGINE_SIM_TEST_ROOT "/assets/engines/atg-video-2/07_gm_ls.mr";

// A loaded car, as the app sets it up, but without sound
class Car {
    public:
        explicit Car(const std::string &script) {
            // Other tests may be loading a car in the same folder
            const std::string path =
                std::string(testing::UnitTest::GetInstance()->current_test_info()->name()) + ".mr";
            std::ofstream(path) << CarList::mainScript(script);

            es_script::Compiler compiler;
            compiler.initialize({ ENGINE_SIM_TEST_ROOT "/es" });
            std::ostringstream log;
            if (compiler.compile(path, log)) m_output = compiler.execute(log);
            compiler.destroy();
            std::remove(path.c_str());

            if (m_output.engine == nullptr) throw std::runtime_error(log.str());

            simulator = m_output.engine->createSimulator(m_output.vehicle, m_output.transmission);
            m_output.engine->calculateDisplacement();
        }

        ~Car() {
            simulator->releaseSimulation();
            delete simulator;
            delete m_output.vehicle;
            delete m_output.transmission;
            m_output.engine->destroy();
            delete m_output.engine;
        }

        void run(double seconds, SimulationTelemetry *telemetry = nullptr) {
            constexpr double Frame = 1 / 60.0;
            for (double t = 0; t < seconds; t += Frame) {
                simulator->startFrame(Frame);
                while (simulator->simulateStep()) {
                    if (telemetry != nullptr) telemetry->sampleStep(simulator);
                }
                simulator->endFrame();
            }
        }

        Engine *engine() const { return m_output.engine; }

        Simulator *simulator;

    private:
        es_script::Compiler::Output m_output;
};

inline SimulationControls cranking() {
    SimulationControls controls;
    controls.ignitionEnabled = true;
    controls.starterEnabled = true;
    controls.speedControl = 0.2;
    return controls;
}

#endif /* ATG_ENGINE_SIM_TEST_LOADED_CAR_H */
