#include <gtest/gtest.h>

#include "../include/combustion_chamber.h"
#include "../include/cylinder_bank.h"
#include "loaded_car.h"

#include <cmath>
#include <vector>

namespace {

struct Chamber : CombustionChamber {
    using CombustionChamber::pulseStrength;
};

} /* namespace */

// `pulse_variation` is the spread of the flow around its mean, `pulse_eddy_length` how far the gas
// moves before the flow has changed
TEST(CombustionChamberTests, PulsesVaryAsMuchAsAsked) {
    constexpr double variation = 0.02;
    constexpr double eddyLength = units::distance(4.0, units::cm);
    constexpr int stepsPerEddy = 10;

    // Choked flow, so the gas moves at the speed of sound
    Chamber chamber;
    chamber.m_system.initialize(units::pressure(3.0, units::atm), units::volume(500.0, units::cc), units::celcius(600.0));
    chamber.m_exhaustRunnerAndPrimary.initialize(units::pressure(1.0, units::atm), units::volume(100.0, units::cc), units::celcius(600.0));
    const double dt = eddyLength / chamber.m_system.c() / stepsPerEddy;

    std::vector<double> strength(500000);
    double mean = 0;
    for (double &s : strength) {
        s = chamber.pulseStrength(dt, variation, eddyLength);
        mean += s / strength.size();
    }

    double variance = 0, covariance = 0;
    for (size_t i = 0; i < strength.size() - stepsPerEddy; ++i) {
        variance += (strength[i] - mean) * (strength[i] - mean);
        covariance += (strength[i] - mean) * (strength[i + stepsPerEddy] - mean);
    }

    EXPECT_NEAR(mean, 1.0, 0.001);
    EXPECT_NEAR(std::sqrt(variance / strength.size()), variation, 0.05 * variation);
    EXPECT_NEAR(covariance / variance, 2 / std::exp(1.0), 0.03); // Smoothed once, it would be 1 / e
}

TEST(CombustionChamberTests, FlowUsesTheVolumeOfTheLastUpdate) {
    Car car(Mustang);
    cranking().applyTo(car.simulator);
    car.run(0.05);

    // With both valves shut, only the walls and the flame change the cylinder's gas
    CombustionChamber *chamber = nullptr;
    for (int i = 0; i < car.engine()->getCylinderCount() && chamber == nullptr; ++i) {
        CombustionChamber *candidate = car.engine()->getChamber(i);
        const CylinderHead *head = candidate->getCylinderHead();
        const int cylinder = candidate->getPiston()->getCylinderIndex();
        if (head->intakeFlowRate(cylinder) == 0 && head->exhaustFlowRate(cylinder) == 0) chamber = candidate;
    }
    ASSERT_NE(chamber, nullptr);

    const double initialVolume = chamber->getVolume();
    EXPECT_NEAR(chamber->m_system.volume(), initialVolume, 1e-12);

    // Moving the piston immediately changes getVolume() before update() is called
    Piston *piston = chamber->getPiston();
    CylinderBank *bank = chamber->getCylinderHead()->getCylinderBank();
    piston->m_body.p_x += 0.005 * bank->getDx();
    piston->m_body.p_y += 0.005 * bank->getDy();

    const double movedVolume = chamber->getVolume();
    EXPECT_NE(movedVolume, initialVolume);

    chamber->update(1.0 / 10000.0);
    EXPECT_NEAR(chamber->m_system.volume(), movedVolume, 1e-12);

    // The walls cool the gas over the area around the moved piston. At the crankcase's pressure,
    // next to nothing leaks past it
    constexpr double dt = 1.0 / 80000.0;
    const double temperature = units::celcius(1000.0);
    chamber->m_lit = false;
    chamber->m_system.initialize(units::pressure(1.0, units::atm), movedVolume, temperature);
    const double energy = chamber->m_system.kineticEnergy();
    chamber->flow(dt);

    const double crossSection = bank->boreSurfaceArea();
    const double wallArea = movedVolume / crossSection * constants::pi * bank->getBore() + 2 * crossSection;
    const double heatLoss = (temperature - units::celcius(90.0)) * wallArea * 100 * dt;
    EXPECT_NEAR(energy - chamber->m_system.kineticEnergy(), heatLoss, 0.01 * heatLoss);

    // The flame expands with the same volume
    chamber->m_lit = true;
    chamber->m_flameEvent.lastVolume = initialVolume;
    chamber->flow(dt);
    EXPECT_DOUBLE_EQ(chamber->m_flameEvent.lastVolume, movedVolume);
}
