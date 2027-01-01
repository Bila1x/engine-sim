#include "../include/transmission.h"

#include "../include/units.h"

#include <cmath>

Transmission::Transmission() {
    m_gear = -1;
    m_newGear = -1;
    m_gearCount = 0;
    m_gearRatios = nullptr;
    m_headDriveTeeth = 0;
    m_headDrivenTeeth = 0;
    m_whineGain = 1.0;
    m_maxClutchTorque = units::torque(1000.0, units::ft_lb);
    m_rotatingMass = nullptr;
    m_vehicle = nullptr;
    m_clutchPressure = 0.0;
}

Transmission::~Transmission() {
    if (m_gearRatios != nullptr) {
        delete[] m_gearRatios;
    }

    m_gearRatios = nullptr;
}

void Transmission::initialize(const Parameters &params) {
    delete[] m_gearRatios;
    m_gearCount = params.GearCount;
    m_maxClutchTorque = params.MaxClutchTorque;
    m_headDriveTeeth = params.HeadDriveTeeth;
    m_headDrivenTeeth = params.HeadDrivenTeeth;
    m_whineGain = params.WhineGain;

    m_gearRatios = new double[params.GearCount];
    memcpy(m_gearRatios, params.GearRatios, sizeof(double) * m_gearCount);

    m_gearDriveTeeth.assign(params.GearCount, 0);
    m_gearDrivenTeeth.assign(params.GearCount, 0);
    m_gearWhineGains.assign(params.GearCount, 1.0);
    for (int i = 0; i < params.GearCount; ++i) {
        if (params.GearDriveTeeth != nullptr) m_gearDriveTeeth[i] = params.GearDriveTeeth[i];
        if (params.GearDrivenTeeth != nullptr) m_gearDrivenTeeth[i] = params.GearDrivenTeeth[i];
        if (params.GearWhineGains != nullptr) m_gearWhineGains[i] = params.GearWhineGains[i];
    }
}

double Transmission::getGearRatio(int gear) const {
    if (gear < 0 || gear >= m_gearCount || m_gearRatios == nullptr) return 0.0;
    return m_gearRatios[gear];
}

int Transmission::getGearDriveTeeth(int gear) const {
    if (gear < 0 || gear >= static_cast<int>(m_gearDriveTeeth.size())) return 0;
    return m_gearDriveTeeth[gear];
}

int Transmission::getGearDrivenTeeth(int gear) const {
    if (gear < 0 || gear >= static_cast<int>(m_gearDrivenTeeth.size())) return 0;
    return m_gearDrivenTeeth[gear];
}

double Transmission::getGearWhineGain(int gear) const {
    if (gear < 0 || gear >= static_cast<int>(m_gearWhineGains.size())) return 1.0;
    return m_gearWhineGains[gear];
}

double Transmission::getClutchTorque() const {
    if (m_gear == -1 || m_rotatingMass == nullptr) return 0.0;
    return (m_rotatingMass->v_theta <= 0.0)
        ? -m_clutchConstraint.F_t[0][1]
        : m_clutchConstraint.F_t[0][1];
}

void Transmission::update(double dt) {
    if (m_gear == -1) {
        m_clutchConstraint.m_minTorque = 0;
        m_clutchConstraint.m_maxTorque = 0;
    }
    else {
        m_clutchConstraint.m_minTorque = -m_maxClutchTorque * m_clutchPressure;
        m_clutchConstraint.m_maxTorque = m_maxClutchTorque * m_clutchPressure;
    }
}

void Transmission::addToSystem(
    atg_scs::RigidBodySystem *system,
    atg_scs::RigidBody *rotatingMass,
    Vehicle *vehicle,
    Engine *engine)
{
    m_rotatingMass = rotatingMass;
    m_vehicle = vehicle;

    m_clutchConstraint.setBody1(&engine->getOutputCrankshaft()->m_body);
    m_clutchConstraint.setBody2(m_rotatingMass);

    system->addConstraint(&m_clutchConstraint);
}

void Transmission::changeGear(int newGear) {
    if (newGear < -1 || newGear >= m_gearCount) return;
    else if (newGear != -1) {
        const double m_car = m_vehicle->getMass();
        const double gear_ratio = m_gearRatios[newGear];
        const double diff_ratio = m_vehicle->getDiffRatio();
        const double tire_radius = m_vehicle->getTireRadius();
        const double f = tire_radius / (diff_ratio * gear_ratio);

        const double new_I = m_car * f * f;
        const double E_r =
            0.5 * m_rotatingMass->I * m_rotatingMass->v_theta * m_rotatingMass->v_theta;
        const double new_v_theta = m_rotatingMass->v_theta < 0
            ? -std::sqrt(E_r * 2 / new_I)
            : std::sqrt(E_r * 2 / new_I);

        m_rotatingMass->I = new_I;
        m_rotatingMass->p_x = m_rotatingMass->p_y = 0;
        m_rotatingMass->m = m_car;
        m_rotatingMass->v_theta = new_v_theta;
    }

    m_gear = newGear;
}
