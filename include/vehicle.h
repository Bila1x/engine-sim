#ifndef ATG_ENGINE_SIM_VEHICLE_H
#define ATG_ENGINE_SIM_VEHICLE_H

#include "scs.h"

class Vehicle {
    public:
        struct Parameters {
            double mass = 0.0;
            double dragCoefficient = 0.0;
            double crossSectionArea = 0.0;
            double diffRatio = 0.0;
            double tireRadius = 0.0;
            double rollingResistance = 0.0;
            int diffPinionTeeth = 0;
            int diffRingTeeth = 0;
            double axleWhineGain = 1.0;
        };

    public:
        Vehicle();
        ~Vehicle();

        void initialize(const Parameters &params);
        void update(double dt);
        void addToSystem(atg_scs::RigidBodySystem *system, atg_scs::RigidBody *rotatingMass);
        inline double getMass() const { return m_mass; }
        inline double getRollingResistance() const { return m_rollingResistance; }
        inline double getDragCoefficient() const { return m_dragCoefficient; }
        inline double getCrossSectionArea() const { return m_crossSectionArea; }
        inline double getDiffRatio() const { return m_diffRatio; }
        inline double getTireRadius() const { return m_tireRadius; }
        inline int getDiffPinionTeeth() const { return m_diffPinionTeeth; }
        inline int getDiffRingTeeth() const { return m_diffRingTeeth; }
        inline double getAxleWhineGain() const { return m_axleWhineGain; }
        double getSpeed() const;
        double getDriveshaftSpeed() const;
        inline double getTravelledDistance() const { return m_travelledDistance; }
        inline void resetTravelledDistance() { m_travelledDistance = 0; }
        double linearForceToVirtualTorque(double force) const;

    protected:
        atg_scs::RigidBody *m_rotatingMass;

        double m_mass;
        double m_dragCoefficient;
        double m_crossSectionArea;
        double m_diffRatio;
        double m_tireRadius;
        double m_travelledDistance;
        double m_rollingResistance;
        int m_diffPinionTeeth;
        int m_diffRingTeeth;
        double m_axleWhineGain;
};

#endif /* ATG_ENGINE_SIM_VEHICLE_H */
