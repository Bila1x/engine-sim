#ifndef ATG_ENGINE_SIM_TRANSMISSION_H
#define ATG_ENGINE_SIM_TRANSMISSION_H

#include "vehicle.h"
#include "engine.h"
#include "scs.h"

#include <vector>

class Transmission {
    public:
        struct Parameters {
            int GearCount = 0;
            const double *GearRatios = nullptr;
            const int *GearDriveTeeth = nullptr;
            const int *GearDrivenTeeth = nullptr;
            const double *GearWhineGains = nullptr;
            int HeadDriveTeeth = 0;
            int HeadDrivenTeeth = 0;
            double WhineGain = 1.0;
            double MaxClutchTorque = 0.0;
        };

    public:
        Transmission();
        ~Transmission();

        void initialize(const Parameters &params);
        void update(double dt);
        void addToSystem(
            atg_scs::RigidBodySystem *system,
            atg_scs::RigidBody *rotatingMass,
            Vehicle *vehicle,
            Engine *engine);
        void changeGear(int newGear);
        inline int getGear() const { return m_gear; }
        inline int getGearCount() const { return m_gearCount; }
        double getGearRatio(int gear) const;
        int getGearDriveTeeth(int gear) const;
        int getGearDrivenTeeth(int gear) const;
        double getGearWhineGain(int gear) const;
        inline int getHeadDriveTeeth() const { return m_headDriveTeeth; }
        inline int getHeadDrivenTeeth() const { return m_headDrivenTeeth; }
        inline double getWhineGain() const { return m_whineGain; }
        double getClutchTorque() const;
        inline void setClutchPressure(double pressure) { m_clutchPressure = pressure; }
        inline double getClutchPressure() const { return m_clutchPressure; }

    protected:
        atg_scs::ClutchConstraint m_clutchConstraint;
        atg_scs::RigidBody *m_rotatingMass;
        Vehicle *m_vehicle;

        int m_gear;
        int m_newGear;
        int m_gearCount;
        double *m_gearRatios;
        std::vector<int> m_gearDriveTeeth;
        std::vector<int> m_gearDrivenTeeth;
        std::vector<double> m_gearWhineGains;
        int m_headDriveTeeth;
        int m_headDrivenTeeth;
        double m_whineGain;
        double m_maxClutchTorque;
        double m_clutchPressure;
};

#endif /* ATG_ENGINE_SIM_TRANSMISSION_H */
