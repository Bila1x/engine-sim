#ifndef ATG_ENGINE_SIM_TRANSMISSION_NODE_H
#define ATG_ENGINE_SIM_TRANSMISSION_NODE_H

#include "object_reference_node.h"

#include "engine_sim.h"

#include <vector>

namespace es_script {

    class TransmissionNode : public ObjectReferenceNode<TransmissionNode> {
    public:
        TransmissionNode() { /* void */ }
        virtual ~TransmissionNode() { /* void */ }

        void generate(Transmission *transmission) const {
            Transmission::Parameters parameters = m_parameters;
            parameters.GearCount = static_cast<int>(m_gears.size());
            parameters.GearRatios = m_gears.data();
            parameters.GearDriveTeeth = m_driveTeeth.data();
            parameters.GearDrivenTeeth = m_drivenTeeth.data();
            parameters.GearWhineGains = m_whineGains.data();

            transmission->initialize(parameters);
        }

        void addGear(double ratio, int driveTeeth = 0, int drivenTeeth = 0, double whineGain = 1.0) {
            m_gears.push_back(ratio);
            m_driveTeeth.push_back(driveTeeth);
            m_drivenTeeth.push_back(drivenTeeth);
            m_whineGains.push_back(whineGain);
        }

    protected:
        virtual void registerInputs() {
            addInput("max_clutch_torque", &m_parameters.MaxClutchTorque);
            addInput("head_drive_teeth", &m_parameters.HeadDriveTeeth);
            addInput("head_driven_teeth", &m_parameters.HeadDrivenTeeth);
            addInput("whine_gain", &m_parameters.WhineGain);

            ObjectReferenceNode<TransmissionNode>::registerInputs();
        }

        virtual void _evaluate() {
            setOutput(this);

            // Read inputs
            readAllInputs();
        }

        Transmission::Parameters m_parameters;
        std::vector<double> m_gears;
        std::vector<int> m_driveTeeth;
        std::vector<int> m_drivenTeeth;
        std::vector<double> m_whineGains;
    };

} /* namespace es_script */

#endif /* ATG_ENGINE_SIM_TRANSMISSION_NODE_H */
