#ifndef ATG_ENGINE_SIM_ENGINE_NODE_H
#define ATG_ENGINE_SIM_ENGINE_NODE_H

#include "object_reference_node.h"

#include "crankshaft_node.h"
#include "cylinder_bank_node.h"
#include "ignition_module_node.h"
#include "engine_context.h"
#include "fuel_node.h"
#include "throttle_nodes.h"

#include "engine_sim.h"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace es_script {

    class EngineNode : public ObjectReferenceNode<EngineNode> {
    public:
        EngineNode() { /* void */ }
        virtual ~EngineNode() { /* void */ }

        // The calls that the script lacks for a complete engine, or an empty string.
        // buildEngine() and the simulator crash without them.
        std::string findMissingCalls() const {
            std::vector<std::string> missing;
            if (m_crankshafts.empty()) missing.push_back("`add_crankshaft`");
            if (m_ignitionModule == nullptr) missing.push_back("`add_ignition_module`");

            if (m_cylinderBanks.empty()) missing.push_back("`add_cylinder_bank`");
            else if (m_ignitionModule != nullptr && !hasEveryBankOf(*m_ignitionModule)) {
                missing.push_back("`add_cylinder_bank` for a bank that the ignition module fires");
            }

            const int bankCount = (int)m_cylinderBanks.size();
            for (int i = 0; i < bankCount; ++i) {
                const CylinderBankNode *bank = m_cylinderBanks[i];
                const std::string bankName =
                    "cylinder bank " + std::to_string(i + 1) + " of " + std::to_string(bankCount);
                if (bank->getCylinderHead() == nullptr) {
                    missing.push_back("`set_cylinder_head` for " + bankName);
                }

                // Without a crankshaft, that is the problem to report
                const int n = m_crankshafts.empty() ? 0 : bank->getCylinderCount();
                for (int j = 0; j < n; ++j) {
                    if (!isAttached(*bank->getCylinder(j).rodJournal)) {
                        missing.push_back(
                            "`add_rod_journal` for cylinder " + std::to_string(j + 1) + " of " + bankName);
                    }
                }
            }

            std::string calls;
            for (const std::string &call : missing) {
                calls += (calls.empty() ? "" : ", ") + call;
            }

            return calls;
        }

        void buildEngine(Engine *engine) {
            int cylinderCount = 0;
            for (const CylinderBankNode *bank : m_cylinderBanks) {
                cylinderCount += bank->getCylinderCount();
            }

            // In the order that the cylinders name them. An exhaust's index picks its noise, so it
            // must not depend on where the nodes are in memory.
            std::vector<ExhaustSystemNode *> exhaustSystems;
            std::vector<IntakeNode *> intakes;
            for (const CylinderBankNode *bank : m_cylinderBanks) {
                const int n = bank->getCylinderCount();
                for (int i = 0; i < n; ++i) {
                    addOnce(exhaustSystems, bank->getCylinder(i).exhaust);
                    addOnce(intakes, bank->getCylinder(i).intake);
                }
            }

            EngineContext context;
            context.setEngine(engine);

            Engine::Parameters parameters = m_parameters;
            parameters.crankshaftCount = (int)m_crankshafts.size();
            parameters.cylinderBanks = (int)m_cylinderBanks.size();
            parameters.cylinderCount = cylinderCount;
            parameters.exhaustSystemCount = (int)exhaustSystems.size();
            parameters.intakeCount = (int)intakes.size();
            parameters.throttle = m_throttle->generate();
            engine->initialize(parameters);

            {
                int i = 0;
                for (ExhaustSystemNode *exhaust : exhaustSystems) {
                    context.addExhaust(
                        exhaust, engine->getExhaustSystem(i++));
                }
            }

            {
                int i = 0;
                for (IntakeNode *intake : intakes) {
                    context.addIntake(
                        intake, engine->getIntake(i++));
                }
            }

            {
                int i = 0;
                for (const CylinderBankNode *bank : m_cylinderBanks) {
                    context.addHead(bank->getCylinderHead(), engine->getHead(i++));
                }
            }

            for (int i = 0; i < parameters.crankshaftCount; ++i) {
                m_crankshafts[i]->generate(engine->getCrankshaft(i), &context);
            }

            for (int i = 0; i < parameters.cylinderBanks; ++i) {
                m_cylinderBanks[i]->indexSlaveJournals(&context);
            }

            int cylinderIndex = 0;
            for (int i = 0; i < parameters.cylinderBanks; ++i) {
                m_cylinderBanks[i]->generate(
                    i,
                    cylinderIndex,
                    engine->getCylinderBank(i),
                    engine->getCrankshaft(0),
                    engine,
                    &context);
                cylinderIndex += m_cylinderBanks[i]->getCylinderCount();
            }

            for (int i = 0; i < parameters.cylinderBanks; ++i) {
                m_cylinderBanks[i]->connectRodAssemblies(&context);
            }

            m_ignitionModule->generate(engine, &context);
            
            Function *meanPistonSpeedToTurbulence = new Function;
            meanPistonSpeedToTurbulence->initialize(30, 1);
            for (int i = 0; i < 30; ++i) {
                const double s = (double)i;
                meanPistonSpeedToTurbulence->addSample(s, s * 0.5);
            }

            Fuel *fuel = engine->getFuel();
            m_fuel->generate(fuel, &context);

            CombustionChamber::Parameters ccParams;
            ccParams.CrankcasePressure = units::pressure(1.0, units::atm);
            ccParams.fuel = fuel;
            ccParams.StartingPressure = units::pressure(1.0, units::atm);
            ccParams.StartingTemperature = units::celcius(25.0);
            ccParams.MeanPistonSpeedToTurbulence = meanPistonSpeedToTurbulence;

            for (int i = 0; i < engine->getCylinderCount(); ++i) {
                ccParams.piston = engine->getPiston(i);
                ccParams.Head = engine->getHead(ccParams.piston->getCylinderBank()->getIndex());
                engine->getChamber(i)->initialize(ccParams);
            }
        }

        void addCrankshaft(CrankshaftNode *crankshaft) {
            m_crankshafts.push_back(crankshaft);
        }

        void addCylinderBank(CylinderBankNode *bank) {
            m_cylinderBanks.push_back(bank);
        }

        int getIgnitionModuleCount() const {
            return m_ignitionModule == nullptr
                ? 0
                : 1;
        }

        void addIgnitionModule(IgnitionModuleNode *ignitionModule) {
            m_ignitionModule = ignitionModule;
        }

    protected:
        template <typename T_Node>
        static void addOnce(std::vector<T_Node *> &nodes, T_Node *node) {
            if (std::find(nodes.begin(), nodes.end(), node) == nodes.end()) {
                nodes.push_back(node);
            }
        }

        bool hasEveryBankOf(const IgnitionModuleNode &ignitionModule) const {
            for (const IgnitionModuleNode::Post &post : ignitionModule.getPosts()) {
                for (const IgnitionWireNode::Connection &connection : post.wire->getConnections()) {
                    if (std::find(m_cylinderBanks.begin(), m_cylinderBanks.end(), connection.first)
                        == m_cylinderBanks.end())
                    {
                        return false;
                    }
                }
            }

            return true;
        }

        // To one of this engine's crankshafts, or to a master rod
        bool isAttached(const RodJournalNode &journal) const {
            return journal.getRod() != nullptr
                || std::find(m_crankshafts.begin(), m_crankshafts.end(), journal.getCrankshaft())
                    != m_crankshafts.end();
        }

        virtual void registerInputs() {
            addInput("name", &m_parameters.name);
            addInput("starter_torque", &m_parameters.starterTorque);
            addInput("starter_speed", &m_parameters.starterSpeed);
            addInput("dyno_min_speed", &m_parameters.dynoMinSpeed);
            addInput("dyno_max_speed", &m_parameters.dynoMaxSpeed);
            addInput("dyno_hold_step", &m_parameters.dynoHoldStep);
            addInput("redline", &m_parameters.redline);
            addInput("fuel", &m_fuel, InputTarget::Type::Object);
            addInput("throttle", &m_throttle, InputTarget::Type::Object);
            addInput("simulation_frequency", &m_parameters.initialSimulationFrequency);
            addInput("hf_gain", &m_parameters.initialHighFrequencyGain);
            addInput("jitter", &m_parameters.initialJitter);
            addInput("noise", &m_parameters.initialNoise);

            ObjectReferenceNode<EngineNode>::registerInputs();
        }

        virtual void _evaluate() {
            setOutput(this);

            // Read inputs
            readAllInputs();
        }

        ThrottleNode *m_throttle = nullptr;
        IgnitionModuleNode *m_ignitionModule = nullptr;
        FuelNode *m_fuel = nullptr;

        Engine::Parameters m_parameters;
        std::vector<CrankshaftNode *> m_crankshafts;
        std::vector<CylinderBankNode *> m_cylinderBanks;
    };

} /* namespace es_script */

#endif /* ATG_ENGINE_SIM_ENGINE_NODE_H */
