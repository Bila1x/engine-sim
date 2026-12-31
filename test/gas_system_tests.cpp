#include <gtest/gtest.h>

#include "../include/gas_system.h"
#include "../include/units.h"
#include "../include/csv_io.h"

#include <sstream>

TEST(GasSystemTests, GasSystemSanity) {
    GasSystem system;
    system.initialize(0.0, 0.0, 0.0);
}

TEST(GasSystemTests, AdiabaticEnergyConservation) {
    constexpr double pistonArea = units::area(1.0, units::cm2);
    constexpr double vesselHeight = units::distance(1.0, units::cm);
    const double compression = vesselHeight * 0.5;
    const int steps = 10000;

    GasSystem system;
    system.initialize(
        units::pressure(1.0, units::atm),
        units::volume(1.0, units::cc),
        units::celcius(25.0)
    );

    const double initialSystemEnergy = system.kineticEnergy();
    const double initialMolecules = system.n();

    double W = 0.0;
    double currentPistonHeight = vesselHeight;
    for (int i = 1; i <= steps; ++i) {
        const double newPistonHeight = vesselHeight - (compression / steps) * i;
        const double dH = (currentPistonHeight - newPistonHeight);
        const double F = system.pressure() * pistonArea;
        W += F * dH;

        system.changeVolume((newPistonHeight - currentPistonHeight) * pistonArea);

        currentPistonHeight = newPistonHeight;
    }

    const double finalSystemEnergy = system.kineticEnergy();
    const double finalMolecules = system.n();

    EXPECT_NEAR(finalMolecules, initialMolecules, 1E-6);
    EXPECT_NEAR(finalSystemEnergy - initialSystemEnergy, W, 1E-4);
}

TEST(GasSystemTests, PressureEqualizationEnergyConservation) {
    GasSystem system1, system2;
    system1.initialize(
        units::pressure(1.0, units::atm),
        units::volume(1000.0, units::cc),
        units::celcius(25.0)
    );

    system2.initialize(
        units::pressure(2.0, units::atm),
        units::volume(1000.0, units::cc),
        units::celcius(25.0)
    );

    const double initialSystemEnergy = system1.totalEnergy() + system2.totalEnergy();
    const double initialMolecules = system1.n() + system2.n();

    GasSystem::FlowParameters params;
    params.k_flow = 0.000001;
    params.crossSectionArea_0 = 1.0;
    params.crossSectionArea_1 = 1.0;
    params.direction_x = 1.0;
    params.direction_y = 0.0;
    params.dt = 1.0;
    params.system_0 = &system1;
    params.system_1 = &system2;

    const double dt = 1 / 100.0;
    const int steps = 1000;
    for (int i = 1; i <= steps; ++i) {
        GasSystem::flow(params);
    }

    const double finalSystemEnergy = system1.totalEnergy() + system2.totalEnergy();
    const double finalMolecules = system1.n() + system2.n();

    const double p0 = system1.pressure();
    const double p1 = system2.pressure();

    EXPECT_NEAR(finalMolecules, initialMolecules, 1E-6);
    EXPECT_NEAR(finalSystemEnergy, initialSystemEnergy, 1E-4);
}

TEST(GasSystemTests, PressureEquilibriumMaxFlow) {
    GasSystem system1, system2;
    system1.initialize(
        units::pressure(1.0, units::atm),
        units::volume(1.0, units::cc),
        units::celcius(2500.0)
    );

    system2.initialize(
        units::pressure(2.0, units::atm),
        units::volume(1.0, units::cc),
        units::celcius(25.0)
    );

    const double maxFlowIn = system1.pressureEquilibriumMaxFlow(&system2);

    system1.loseN(maxFlowIn, system1.kineticEnergyPerMol());
    system2.gainN(maxFlowIn, system1.kineticEnergyPerMol(), system1.mix());

    EXPECT_NEAR(system1.pressure(), system2.pressure(), 1E-6);

    system1.changePressure(units::pressure(100.0, units::atm));

    const double maxFlowOut = system1.pressureEquilibriumMaxFlow(&system2);

    system1.loseN(maxFlowIn, system1.kineticEnergyPerMol());
    system2.gainN(maxFlowIn, system1.kineticEnergyPerMol(), system1.mix());

    EXPECT_NEAR(system1.pressure(), system2.pressure(), 1E-6);
}

TEST(GasSystemTests, PressureEquilibriumMaxFlowInfinite) {
    GasSystem system1;
    system1.initialize(
        units::pressure(1.0, units::atm),
        units::volume(1.0, units::cc),
        units::celcius(25.0)
    );

    constexpr double P_env = units::pressure(2.0, units::atm);
    constexpr double T_env = units::celcius(25.0);

    const double maxFlow = system1.pressureEquilibriumMaxFlow(P_env, T_env);
    const double E_k_per_mol = GasSystem::kineticEnergyPerMol(T_env, system1.degreesOfFreedom());

    system1.gainN(maxFlow, E_k_per_mol);

    EXPECT_NEAR(system1.pressure(), P_env, 1E-6);
}

TEST(GasSystemTests, PressureEquilibriumMaxFlowInfiniteOverpressure) {
    GasSystem system1;
    system1.initialize(
        units::pressure(100.0, units::atm),
        units::volume(1.0, units::m3),
        units::celcius(2500.0)
    );

    constexpr double P_env = units::pressure(2.0, units::atm);
    constexpr double T_env = units::celcius(25.0);

    const double maxFlow = system1.pressureEquilibriumMaxFlow(P_env, T_env);

    system1.loseN(maxFlow, GasSystem::kineticEnergyPerMol(T_env, 5));

    EXPECT_NEAR(system1.pressure(), P_env, 1E-6);
}

TEST(GasSystemTests, FlowVariableVolume) {
    GasSystem system1;
    system1.initialize(
        units::pressure(100.0, units::atm),
        units::volume(1.0, units::m3),
        units::celcius(25.0)
    );

    constexpr double P_env = units::pressure(2.0, units::atm);
    constexpr double T_env = units::celcius(25.0);

    const double maxFlow = system1.pressureEquilibriumMaxFlow(P_env, T_env);

    constexpr double dV = units::volume(1000000.0, units::cc) / 100;
    for (int i = 0; i < 100; ++i) {
        const double flowRate0 = system1.flow(0.01, 1/60.0, units::pressure(0.1, units::atm), units::celcius(25.0));
        const double flowRate1 = system1.flow(0.01, 1 / 60.0, units::pressure(0.2, units::atm), units::celcius(25.0));
        system1.changeVolume(-dV);
        system1.changeTemperature(100);

        std::cerr << flowRate0 << ", " << flowRate1 << "\n";
    }
}

TEST(GasSystemTests, PowerStrokeTest) {
    GasSystem system1;
    system1.initialize(
        units::pressure(100.0, units::atm),
        units::volume(1.0, units::m3),
        units::celcius(2000.0)
    );

    constexpr double dV = units::volume(1000000.0, units::cc) / 100;
    for (int i = 0; i < 100; ++i) {
        const double flowRate0 = system1.flow(1.0, 1 / 60.0, units::pressure(1.0, units::atm), units::celcius(25.0));
        std::cerr << i << ", " << flowRate0 << ", " << system1.pressure() << "\n";
    }
}

TEST(GasSystemTests, IntakeStrokeTest) {
    atg_csv::CsvData csv;
    csv.initialize();
    csv.m_columns = 3;

    GasSystem system1, system2;
    system1.initialize(
        units::pressure(1.0, units::atm),
        units::volume(1000.0, units::m3),
        units::celcius(25.0)
    );
    system2.initialize(
        units::pressure(1.0, units::atm),
        units::volume(1.0, units::m3),
        units::celcius(25.0)
    );

    csv.write("t");
    csv.write("n");
    csv.write("theoretical");

    constexpr double dV = units::volume(4.0, units::m3);
    constexpr double dt = 0.01;
    system2.changeVolume(dV * dt * 100);
    for (int i = 0; i < 100; ++i) {
        GasSystem::FlowParameters flowParams;
        flowParams.crossSectionArea_0 = 1.0;
        flowParams.crossSectionArea_1 = 1.0;
        flowParams.direction_x = 1.0;
        flowParams.direction_y = 0.0;
        flowParams.dt = dt;
        flowParams.k_flow = GasSystem::k_carb(100000.0);
        flowParams.system_0 = &system1;
        flowParams.system_1 = &system2;

        GasSystem::flow(flowParams);
        //system2.changeVolume(dV * dt);
        //system2.changeTemperature(units::celcius(25.0) - system2.temperature());

        csv.write(std::to_string(i * dt).c_str());
        csv.write(std::to_string(system2.n()).c_str());
        csv.write(std::to_string(
            units::pressure(1.0, units::atm) * system2.volume()
            / (constants::R * units::celcius(25.0))).c_str());
    }

    csv.m_rows = 100 + 1;
    csv.writeCsv("intake_stroke.csv");
    csv.destroy();
}

TEST(GasSystemTests, FlowLimit) {
    GasSystem system1;
    system1.initialize(
        units::pressure(100.0, units::atm),
        units::volume(1.0, units::m3),
        units::celcius(2000.0)
    );

    constexpr double P_env = units::pressure(1.0, units::atm);
    constexpr double T_env = units::celcius(25.0);
    const double maxFlow = system1.pressureEquilibriumMaxFlow(P_env, T_env);

    system1.flow(15.0, 10.0, P_env, T_env);

    EXPECT_NEAR(system1.pressure(), P_env, 1E-6);
}

TEST(GasSystemTests, IdealGasLaw) {
    GasSystem system1;
    system1.initialize(
        units::pressure(100.0, units::atm),
        units::volume(1.0, units::m3),
        units::celcius(2000.0)
    );

    const double PV = system1.pressure() * system1.volume();
    const double nRT = system1.n() * constants::R * system1.temperature();

    EXPECT_NEAR(PV, nRT, 1E-6);
}

TEST(GasSystemTests, CompositionSanityCheck) {
    GasSystem::Mix a, b;
    a.p_fuel = 1.0;
    a.p_inert = 1.0;
    a.p_o2 = 1.0;

    b.p_fuel = 0.0;
    b.p_inert = 0.0;
    b.p_o2 = 0.0;

    GasSystem system1;
    system1.initialize(
        units::pressure(100.0, units::atm),
        units::volume(100.0, units::m3),
        units::celcius(2000.0),
        a
    );

    GasSystem system2;
    system2.initialize(
        units::pressure(1.0, units::atm),
        units::volume(1.0, units::m3),
        units::celcius(2000.0),
        b
    );

    const double PV = system1.pressure() * system1.volume();
    const double nRT = system1.n() * constants::R * system1.temperature();

    GasSystem::FlowParameters params;
    params.k_flow = 1.0;
    params.crossSectionArea_0 = 1.0;
    params.crossSectionArea_1 = 1.0;
    params.direction_x = 1.0;
    params.direction_y = 0.0;
    params.dt = 1 / 60.0;
    params.system_0 = &system1;
    params.system_1 = &system2;

    for (int i = 0; i < 200; ++i) {
        const double flowRate = GasSystem::flow(params);
        std::cerr << i << ", " << flowRate << ", " << system1.pressure() << "\n";
    }

    EXPECT_NEAR(system2.mix().p_fuel, 1.0, 2E-2);
    EXPECT_NEAR(system2.mix().p_inert, 1.0, 2E-2);
    EXPECT_NEAR(system2.mix().p_o2, 1.0, 2E-2);
}

TEST(GasSystemTests, ChokedFlowTest) {
    GasSystem system1;
    system1.initialize(
        units::pressure(2.5, units::atm),
        units::volume(1.0, units::m3),
        units::celcius(2000.0)
    );

    const double flow_k = GasSystem::flowConstant(
        units::flow(400, units::scfm),
        units::pressure(2.5, units::atm),
        units::pressure(1.5, units::atm),
        units::celcius(2000.0),
        GasSystem::heatCapacityRatio(5)
    );

    const double chokedFlow =
        system1.flowRate(
            flow_k,
            system1.pressure(),
            units::pressure(1.0, units::atm),
            system1.temperature(),
            units::celcius(25),
            GasSystem::heatCapacityRatio(5),
            GasSystem::chokedFlowLimit(5),
            GasSystem::chokedFlowRate(5));
    const double noncriticalFlow =
        system1.flowRate(
            flow_k,
            system1.pressure(),
            units::pressure(2.0, units::atm),
            system1.temperature(),
            units::celcius(25),
            GasSystem::heatCapacityRatio(5),
            GasSystem::chokedFlowLimit(5),
            GasSystem::chokedFlowRate(5));

    const double chokedFlowScfm = units::convert(chokedFlow, units::scfm);
    const double noncriticalFlowScfm = units::convert(noncriticalFlow, units::scfm);
}

TEST(GasSystemTests, CfmConversions) {
    constexpr double standardPressure = units::pressure(1.0, units::atm);
    constexpr double standardTemp = units::celcius(25.0);
    constexpr double airDensity =
        units::AirMolecularMass * (standardPressure * units::volume(1.0, units::m3))
        / (constants::R * standardTemp);

    const double flow_28 = GasSystem::k_28inH2O(300);
    
    const double flowRate = GasSystem::flowRate(
        flow_28,
        units::pressure(1.0, units::atm),
        units::pressure(1.0, units::atm) - units::pressure(41.0, units::inH2O),
        units::celcius(25.0),
        units::celcius(25.0),
        GasSystem::heatCapacityRatio(5),
        GasSystem::chokedFlowLimit(5),
        GasSystem::chokedFlowRate(5));

    const double flowRateCfm = units::convert(flowRate, units::scfm);
}

TEST(GasSystemTests, FlowRateConstant) {
    const double flow_k = GasSystem::flowConstant(
        units::flow(400, units::scfm),
        units::pressure(2.5, units::atm),
        units::pressure(0.5, units::atm),
        units::celcius(2000.0),
        GasSystem::heatCapacityRatio(5)
    );

    const double flowRate =
        GasSystem::flowRate(
            flow_k,
            units::pressure(2.5, units::atm),
            units::pressure(2.5 - 0.5, units::atm),
            units::celcius(2000.0),
            units::celcius(25),
            GasSystem::heatCapacityRatio(5),
            GasSystem::chokedFlowLimit(5),
            GasSystem::chokedFlowRate(5));

    EXPECT_NEAR(flowRate, units::flow(400, units::scfm), 1E-6);
}

TEST(GasSystemTests, GasVelocityReducesStaticPressure) {
    atg_csv::CsvData csv;
    csv.initialize();
    csv.m_columns = 6;

    GasSystem system1, system2;
    system1.initialize(
        units::pressure(15, units::psi),
        units::volume(300, units::cc),
        units::celcius(25.0)
    );
    system1.setGeometry(units::distance(10, units::cm), units::distance(10, units::cm), 1.0, 0.0);

    system2.initialize(
        units::pressure(2, units::psi),
        units::volume(1.0, units::L),
        units::celcius(25.0)
    );
    system2.setGeometry(units::distance(10, units::cm), units::distance(2, units::cm), 1.0, 0.0);

    const double initialSystemEnergy = system1.totalEnergy() + system2.totalEnergy();
    const double initialMolecules = system1.n() + system2.n();

    GasSystem::FlowParameters params;
    params.k_flow = GasSystem::k_28inH2O(500.0) * 1.0;
    params.crossSectionArea_0 = 50.0 * units::cm * units::cm;
    params.crossSectionArea_1 = 4.0 * units::cm * units::cm;
    params.direction_x = 1.0;
    params.direction_y = 0.0;
    params.dt = 1 / 10000.0;
    params.system_0 = &system1;
    params.system_1 = &system2;

    csv.write("time");
    csv.write("P_0");
    csv.write("P_1");
    csv.write("v_0");
    csv.write("v_1");
    csv.write("total_energy");

    const int steps = 1000;
    for (int i = 1; i <= steps; ++i) {
        const double staticPressure =
            system2.pressure() + system2.dynamicPressure(0.0, 1.0);
        const double totalPressure =
            system2.pressure() + system2.dynamicPressure(1.0, 0.0);

        const double systemEnergy = system1.totalEnergy() + system2.totalEnergy();
        const double velocity_x_0 = system1.velocity_x();
        const double velocity_x_1 = system2.velocity_x();

        const double P_0 = system1.pressure();
        const double P_1 = system2.pressure() + system2.dynamicPressure(-1.0, 0.0);

        GasSystem::flow(params);
        system1.updateVelocity(params.dt);
        system2.updateVelocity(params.dt);

        //system1.dissipateVelocity(params.dt, 0.01);
        //system2.dissipateVelocity(params.dt, 0.01);

        ++csv.m_rows;
        csv.write(std::to_string(i * params.dt).c_str());
        csv.write(std::to_string(P_0).c_str());
        csv.write(std::to_string(P_1).c_str());
        csv.write(std::to_string(velocity_x_0).c_str());
        csv.write(std::to_string(velocity_x_1).c_str());
        csv.write(std::to_string(systemEnergy).c_str());
    }

    const double finalSystemEnergy = system1.totalEnergy() + system2.totalEnergy();
    const double finalMolecules = system1.n() + system2.n();

    const double p0 = system1.pressure();
    const double p1 = system2.pressure();

    EXPECT_NEAR(finalMolecules, initialMolecules, 1E-6);
    EXPECT_NEAR(finalSystemEnergy, initialSystemEnergy, 1E-4);

    csv.writeCsv("gas_system_test_output.csv", nullptr, '\t');
    csv.destroy();
}

TEST(GasSystemTests, GasVelocityProducesScavengingEffect) {
    atg_csv::CsvData csv;
    csv.initialize();
    csv.m_columns = 7;

    constexpr double cylinderArea =
        constants::pi * units::distance(2.0, units::inch) * units::distance(2.0, units::inch);
    constexpr double tubeArea =
        constants::pi * units::distance(1.75 / 2, units::inch) * units::distance(1.75 / 2, units::inch);

    GasSystem system1, system2, atmosphere;
    system1.initialize(
        units::pressure(1000, units::psi),
        units::volume(1000, units::cc),
        units::celcius(1000.0)
    );
    system1.setGeometry(
        units::distance(10.0, units::cm),
        units::distance(1.0, units::cm),
        1.0,
        0.0);

    system2.initialize(
        units::pressure(15, units::psi),
        tubeArea * units::distance(50.0, units::inch),
        units::celcius(25.0)
    );
    system2.setGeometry(
        units::distance(50.0, units::inch),
        std::sqrt(tubeArea),
        1.0,
        0.0);

    atmosphere.initialize(
        units::pressure(15, units::psi),
        units::volume(10000, units::m3),
        units::celcius(25.0)
    );

    const double initialSystemEnergy =
        system1.totalEnergy()
        + system2.totalEnergy()
        + atmosphere.totalEnergy();
    const double initialMolecules = system1.n() + system2.n();

    const double atmosphereArea =
        1000.0;

    GasSystem::FlowParameters params;
    params.k_flow = GasSystem::k_28inH2O(230.0) * 1.0;        
    params.direction_x = 1.0;
    params.direction_y = 0.0;
    params.dt = 1 / (16 * 4000.0);
    params.system_0 = &system1;
    params.system_1 = &system2;

    csv.write("iteration");
    csv.write("time");
    csv.write("static_cylinder_pressure");
    csv.write("exhaust_pressure");
    csv.write("v_0");
    csv.write("v_1");
    csv.write("exhaust_static_pressure");

    const int steps = 10000;
    for (int i = 1; i <= steps; ++i) {
        const double staticPressure =
            system2.pressure() + system2.dynamicPressure(0.0, 1.0);
        const double totalPressure =
            system2.pressure() + system2.dynamicPressure(1.0, 0.0);

        const double systemEnergy0 =
            system1.totalEnergy()
            + system2.totalEnergy()
            + atmosphere.totalEnergy();
        const double velocity_x_0 = system1.velocity_x();
        const double velocity_x_1 = system2.velocity_x();

        const double P_0 = system1.pressure();
        const double P_1 = system2.pressure() + system2.dynamicPressure(1.0, 0.0);
        const double exhaustStaticPressure = system2.pressure();

        if (system1.volume() > units::volume(118.0, units::cc)) {
            system1.changeVolume(-units::volume(200000.0, units::cc) * params.dt);
        }
        else {
            system1.setVolume(units::volume(118.0, units::cc));
        }

        params.system_0 = &system1;
        params.system_1 = &system2;
        params.crossSectionArea_0 = cylinderArea;
        params.crossSectionArea_1 = tubeArea;
        params.k_flow = GasSystem::k_28inH2O(230.0);
        GasSystem::flow(params);

        const double systemEnergy1 =
            system1.totalEnergy()
            + system2.totalEnergy()
            + atmosphere.totalEnergy();

        params.system_0 = &system2;
        params.system_1 = &atmosphere;
        params.crossSectionArea_0 = tubeArea;
        params.crossSectionArea_1 = atmosphereArea;
        params.k_flow = GasSystem::k_carb(1000);
        GasSystem::flow(params);

        const double systemEnergy2 =
            system1.totalEnergy()
            + system2.totalEnergy()
            + atmosphere.totalEnergy();

        system1.updateVelocity(params.dt);
        system2.updateVelocity(params.dt);
        system1.dissipateExcessVelocity();
        system2.dissipateExcessVelocity();

        ++csv.m_rows;
        csv.write(std::to_string(i).c_str());
        csv.write(std::to_string(i * params.dt).c_str());
        csv.write(std::to_string(P_0).c_str());
        csv.write(std::to_string(P_1).c_str());
        csv.write(std::to_string(velocity_x_0).c_str());
        csv.write(std::to_string(velocity_x_1).c_str());
        csv.write(std::to_string(exhaustStaticPressure).c_str());
    }

    csv.writeCsv("gas_system_test_output.csv", nullptr, '\t');
    csv.destroy();
}

TEST(GasSystemTests, GasVelocityProducesRamEffect) {
    atg_csv::CsvData csv;
    csv.initialize();
    csv.m_columns = 9;

    constexpr double cylinderArea =
        constants::pi * units::distance(2.0, units::inch) * units::distance(2.0, units::inch);
    constexpr double runnerArea =
        constants::pi * units::distance(0.5, units::inch) * units::distance(0.5, units::inch);

    GasSystem cylinder, runner, atmosphere;
    cylinder.initialize(
        units::pressure(1.0, units::atm),
        units::volume(118, units::cc),
        units::celcius(25.0)
    );
    cylinder.setGeometry(
        units::distance(10.0, units::cm),
        units::distance(1.0, units::cm),
        1.0,
        0.0);

    runner.initialize(
        units::pressure(1.0, units::atm),
        units::volume(320, units::cc),
        units::celcius(25.0)
    );
    runner.setGeometry(
        units::distance(5.0, units::inch),
        std::sqrt(runnerArea),
        1.0,
        0.0);

    atmosphere.initialize(
        units::pressure(1.0, units::atm),
        units::volume(10000, units::m3),
        units::celcius(25.0)
    );

    const double initialSystemEnergy =
        cylinder.totalEnergy()
        + runner.totalEnergy()
        + atmosphere.totalEnergy();
    const double initialMolecules = cylinder.n() + runner.n();

    const double atmosphereArea =
        1000.0;

    GasSystem::FlowParameters params;
    params.dt = 1 / (16 * 4000.0);
    params.direction_x = 1.0;
    params.direction_y = 0.0;

    csv.write("iteration");
    csv.write("time");
    csv.write("crank_angle");
    csv.write("cylinder_volume");
    csv.write("n_mol");
    csv.write("cylinder_air_velocity");
    csv.write("runner_air_velocity");
    csv.write("cylinder_pressure");
    csv.write("runner_pressure");

    constexpr double speed = 3000; // rpm
    constexpr double stroke = units::distance(4.0, units::inch);

    double max_n = 0.0;
    double max_n_angle = 0.0;

    double max_v = 0.0;
    double max_v_angle = 0.0;

    double flow = 1.0;

    const int steps = 10000;
    for (int i = 1; i <= steps; ++i) {
        const double velocity_x_0 = cylinder.velocity_x();
        const double velocity_x_1 = runner.velocity_x();

        const double P_0 = cylinder.pressure();
        const double P_1 = runner.pressure() + runner.dynamicPressure(1.0, 0.0);
        const double exhaustStaticPressure = runner.pressure();

        const double t = i * params.dt;
        const double pistonHeight =
            units::distance(0.25, units::inch)
            + stroke / 2
            + (stroke / 2) * -std::cos(2 * constants::pi * (t * (speed / 60)));

        cylinder.setVolume(pistonHeight * cylinderArea);
        if (i == 1) {
            cylinder.changePressure(units::pressure(1.0, units::atm) - cylinder.pressure());
        }

        params.system_0 = &runner;
        params.system_1 = &cylinder;
        params.crossSectionArea_0 = runnerArea;
        params.crossSectionArea_1 = cylinderArea;
        params.k_flow = GasSystem::k_28inH2O(230.0) * flow;
        GasSystem::flow(params);

        params.system_0 = &atmosphere;
        params.system_1 = &runner;
        params.crossSectionArea_0 = atmosphereArea;
        params.crossSectionArea_1 = cylinderArea;
        params.k_flow = GasSystem::k_carb(500);
        GasSystem::flow(params);

        cylinder.updateVelocity(params.dt, 1.0);
        runner.updateVelocity(params.dt, 0.1);
        cylinder.dissipateExcessVelocity();
        runner.dissipateExcessVelocity();

        const double angle = 360 * (t * (speed / 60));

        if (cylinder.n() > max_n) {
            max_n = cylinder.n();
            max_n_angle = angle;
        }

        if (cylinder.volume() > max_v) {
            max_v = cylinder.volume();
            max_v_angle = angle;
        }

        ++csv.m_rows;
        csv.write(std::to_string(i).c_str());
        csv.write(std::to_string(i * params.dt).c_str());
        csv.write(std::to_string(angle).c_str());
        csv.write(std::to_string(cylinder.volume()).c_str());
        csv.write(std::to_string(cylinder.n()).c_str());
        csv.write(std::to_string(velocity_x_0).c_str());
        csv.write(std::to_string(velocity_x_1).c_str());
        csv.write(std::to_string(P_0).c_str());
        csv.write(std::to_string(P_1).c_str());
    }

    csv.writeCsv("gas_system_test_output.csv", nullptr, '\t');
    csv.destroy();

    const double delay = max_n_angle - max_v_angle;
    const double m_n = max_n;

    int a = 0;
}

TEST(GasSystemTests, GasVelocityStabilizesInClosedSystem) {
    atg_csv::CsvData csv;
    csv.initialize();
    csv.m_columns = 2;

    GasSystem system1;
    system1.initialize(
        units::pressure(100, units::psi),
        units::volume(1000, units::cc),
        units::celcius(1000.0)
    );
    system1.setGeometry(
        units::distance(10.0, units::cm),
        units::distance(10.0, units::cm),
        1.0,
        0.0);

    const double initialSystemEnergy = system1.totalEnergy();
    const double initialMolecules = system1.n();

    csv.write("time");
    csv.write("velocity");

    const int steps = 10000;
    const double dt = 1 / 10000.0;
    for (int i = 1; i <= steps; ++i) {
        system1.updateVelocity(dt);

        ++csv.m_rows;
        csv.write(std::to_string(i * dt).c_str());
        csv.write(std::to_string(system1.velocity_x()).c_str());
    }

    csv.writeCsv("gas_system_test_output.csv", nullptr, '\t');
    csv.destroy();
}

// A port and a collector with a large opening between them: one step moves enough gas to
// overshoot, unless the flow stops where the pressures meet
TEST(GasSystemTests, FlowStopsAtEqualPressure) {
    for (const bool limited : { false, true }) {
        GasSystem port, collector;
        port.initialize(units::pressure(2.0, units::atm), units::volume(100.0, units::cc), units::celcius(600.0));
        collector.initialize(units::pressure(1.0, units::atm), units::volume(300.0, units::cc), units::celcius(25.0));

        GasSystem::FlowParameters params;
        params.k_flow = 1.0;
        params.dt = 1.0;
        params.crossSectionArea_0 = params.crossSectionArea_1 = 0.0;
        params.direction_x = 1.0;
        params.direction_y = 0.0;
        params.system_0 = &port;
        params.system_1 = &collector;
        params.limitToEqualPressure = limited;
        const double flow = GasSystem::flow(params);

        EXPECT_GT(flow, 0.0);
        if (limited) {
            // 1 atm more in a quarter of the total volume
            EXPECT_NEAR(port.pressure(), units::pressure(1.25, units::atm), 1.0);
            EXPECT_NEAR(collector.pressure(), units::pressure(1.25, units::atm), 1.0);
        }
        else {
            EXPECT_LT(port.pressure(), collector.pressure());
        }
    }
}

// Moving gas pushes too: it keeps flowing into a collector at the same static pressure
TEST(GasSystemTests, LimitedFlowCountsTheGasSpeed) {
    GasSystem port, collector;
    port.initialize(units::pressure(1.0, units::atm), units::volume(100.0, units::cc), units::celcius(25.0));
    port.setGeometry(units::distance(10.0, units::cm), units::distance(3.0, units::cm), 1.0, 0.0);
    collector.initialize(units::pressure(1.0, units::atm), units::volume(300.0, units::cc), units::celcius(25.0));
    port.matchEndVelocity(1.0, 100.0, 1.0);
    port.changePressure(collector.pressure() - port.pressure());

    GasSystem::FlowParameters params;
    params.k_flow = 1.0;
    params.dt = 1.0;
    params.crossSectionArea_0 = params.crossSectionArea_1 = 0.0;
    params.direction_x = 1.0;
    params.direction_y = 0.0;
    params.system_0 = &port;
    params.system_1 = &collector;
    params.limitToEqualPressure = true;
    EXPECT_GT(GasSystem::flow(params), 0.0);
}

// Behind a shut valve the gas slows to 1 / e of its speed in the time a wave needs to cross the pipe
TEST(GasSystemTests, ClosedEndStopsTheGas) {
    constexpr double length = units::distance(20.0, units::cm);
    GasSystem port;
    port.initialize(units::pressure(1.0, units::atm), units::volume(200.0, units::cc), units::celcius(25.0));
    port.setGeometry(length, units::distance(3.0, units::cm), 1.0, 0.0);
    port.matchEndVelocity(1000.0, 100.0, 1.0); // Long enough to reach the speed at the valve
    ASSERT_NEAR(port.velocity_x(), 100.0, 0.01);

    const double energy = port.totalEnergy();
    const double crossing = length / port.c();
    for (int i = 0; i < 1000; ++i) port.matchEndVelocity(crossing / 1000, 0.0, 1.0);
    EXPECT_NEAR(port.velocity_x(), 100.0 * 0.368, 1.0); // e^-1
    EXPECT_NEAR(port.totalEnergy(), energy, 1E-9 * energy);
}

TEST(GasSystemTests, ZeroFlowConstantLeavesSystemsUnchanged) {
    // Two-system flow with pressure differential and nonzero velocity
    GasSystem s0, s1;
    s0.initialize(units::pressure(3.0, units::atm), units::volume(500.0, units::cc), units::celcius(25.0));
    s0.setGeometry(units::distance(10.0, units::cm), units::distance(10.0, units::cm), 1.0, 0.0);
    s0.matchEndVelocity(1.0, 50.0, 1.0);
    s1.initialize(units::pressure(1.0, units::atm), units::volume(500.0, units::cc), units::celcius(25.0));
    s1.setGeometry(units::distance(10.0, units::cm), units::distance(10.0, units::cm), 1.0, 0.0);

    const double n0 = s0.n(), p0 = s0.pressure(), ek0 = s0.kineticEnergy(), vx0 = s0.velocity_x(), vy0 = s0.velocity_y();
    const double n1 = s1.n(), p1 = s1.pressure(), ek1 = s1.kineticEnergy(), vx1 = s1.velocity_x(), vy1 = s1.velocity_y();

    GasSystem::FlowParameters params;
    params.k_flow = 0.0;
    params.dt = 1e-4;
    params.direction_x = 1.0;
    params.direction_y = 0.0;
    params.crossSectionArea_0 = units::area(10.0, units::cm2);
    params.crossSectionArea_1 = units::area(10.0, units::cm2);
    params.system_0 = &s0;
    params.system_1 = &s1;

    EXPECT_DOUBLE_EQ(GasSystem::flow(params), 0.0);
    EXPECT_DOUBLE_EQ(s0.n(), n0);
    EXPECT_DOUBLE_EQ(s0.pressure(), p0);
    EXPECT_DOUBLE_EQ(s0.kineticEnergy(), ek0);
    EXPECT_DOUBLE_EQ(s0.velocity_x(), vx0);
    EXPECT_DOUBLE_EQ(s0.velocity_y(), vy0);
    EXPECT_DOUBLE_EQ(s1.n(), n1);
    EXPECT_DOUBLE_EQ(s1.pressure(), p1);
    EXPECT_DOUBLE_EQ(s1.kineticEnergy(), ek1);
    EXPECT_DOUBLE_EQ(s1.velocity_x(), vx1);
    EXPECT_DOUBLE_EQ(s1.velocity_y(), vy1);

    // Environment overload with k_flow == 0
    EXPECT_DOUBLE_EQ(s0.flow(0.0, 1e-4, units::pressure(1.0, units::atm), units::celcius(25.0)), 0.0);
    EXPECT_DOUBLE_EQ(s0.n(), n0);
    EXPECT_DOUBLE_EQ(s0.pressure(), p0);
    EXPECT_DOUBLE_EQ(s0.kineticEnergy(), ek0);
    EXPECT_DOUBLE_EQ(s0.velocity_x(), vx0);

    // Empty systems with nonzero cross-section areas must not produce NaN when k_flow == 0
    GasSystem empty0, empty1;
    empty0.initialize(0.0, units::volume(100.0, units::cc), units::celcius(25.0));
    empty1.initialize(0.0, units::volume(100.0, units::cc), units::celcius(25.0));
    params.system_0 = &empty0;
    params.system_1 = &empty1;
    params.crossSectionArea_0 = 1e-3;
    params.crossSectionArea_1 = 1e-3;

    EXPECT_DOUBLE_EQ(GasSystem::flow(params), 0.0);
    EXPECT_DOUBLE_EQ(empty0.flow(0.0, 1e-4, units::pressure(1.0, units::atm), units::celcius(25.0)), 0.0);

    // An empty system reports no velocity, whatever its momentum: only gas added later shows a NaN
    for (GasSystem *system : { &empty0, &empty1 }) {
        system->gainN(1.0, 1000.0);
        EXPECT_DOUBLE_EQ(system->n(), 1.0);
        EXPECT_DOUBLE_EQ(system->kineticEnergy(), 1000.0);
        EXPECT_DOUBLE_EQ(system->velocity_x(), 0.0);
        EXPECT_DOUBLE_EQ(system->velocity_y(), 0.0);
    }
}

TEST(GasSystemTests, SpeedOfSoundSquaredMatchesC) {
    GasSystem air;
    air.initialize(units::pressure(1.0, units::atm), units::volume(500.0, units::cc), units::celcius(25.0));
    const double expectedAir = 1.4 * constants::R * units::celcius(25.0) / units::AirMolecularMass;
    EXPECT_NEAR(air.c_squared(), expectedAir, 1e-6 * expectedAir);
    EXPECT_NEAR(std::sqrt(air.c_squared()), air.c(), 1e-9);

    GasSystem monatomic;
    monatomic.initialize(
        units::pressure(2.0, units::atm),
        units::volume(200.0, units::cc),
        units::celcius(600.0),
        {},
        3);
    const double expectedMono = (5.0 / 3.0) * constants::R * units::celcius(600.0) / units::AirMolecularMass;
    EXPECT_NEAR(monatomic.c_squared(), expectedMono, 1e-6 * expectedMono);
    EXPECT_NEAR(std::sqrt(monatomic.c_squared()), monatomic.c(), 1e-9);

    GasSystem empty;
    empty.initialize(0.0, units::volume(100.0, units::cc), units::celcius(25.0));
    EXPECT_DOUBLE_EQ(empty.c_squared(), 0.0);
    EXPECT_DOUBLE_EQ(empty.c(), 0.0);

    GasSystem zeroVol;
    zeroVol.initialize(units::pressure(1.0, units::atm), 0.0, units::celcius(25.0));
    EXPECT_DOUBLE_EQ(zeroVol.c_squared(), 0.0);
    EXPECT_DOUBLE_EQ(zeroVol.c(), 0.0);
}

TEST(GasSystemTests, DissipateExcessVelocityCapsSupersonicSpeedAndConservesEnergy) {
    // Stationary gas is unchanged
    GasSystem still;
    still.initialize(units::pressure(1.0, units::atm), units::volume(500.0, units::cc), units::celcius(25.0));
    const double stillEk = still.kineticEnergy();
    still.dissipateExcessVelocity();
    EXPECT_DOUBLE_EQ(still.velocity_x(), 0.0);
    EXPECT_DOUBLE_EQ(still.kineticEnergy(), stillEk);

    // Subsonic gas is unchanged
    GasSystem subsonic;
    subsonic.initialize(units::pressure(1.0, units::atm), units::volume(500.0, units::cc), units::celcius(25.0));
    subsonic.setGeometry(units::distance(10.0, units::cm), units::distance(10.0, units::cm), 1.0, 0.0);
    subsonic.matchEndVelocity(1e6, 0.5 * subsonic.c(), 1.0);
    const double subVx = subsonic.velocity_x();
    const double subEk = subsonic.kineticEnergy();
    subsonic.dissipateExcessVelocity();
    EXPECT_DOUBLE_EQ(subsonic.velocity_x(), subVx);
    EXPECT_DOUBLE_EQ(subsonic.kineticEnergy(), subEk);

    // Supersonic gas is capped at its pre-dissipation speed of sound and total energy is conserved
    GasSystem supersonic;
    supersonic.initialize(units::pressure(1.0, units::atm), units::volume(500.0, units::cc), units::celcius(25.0));
    supersonic.setGeometry(units::distance(10.0, units::cm), units::distance(10.0, units::cm), 1.0, 0.0);
    supersonic.matchEndVelocity(1e6, 1.5 * supersonic.c(), 1.0);
    ASSERT_GT(supersonic.velocity_x(), supersonic.c());
    ASSERT_GT(supersonic.kineticEnergy(), 0.0);

    const double cBefore = supersonic.c();
    const double totalEnergyBefore = supersonic.totalEnergy();
    supersonic.dissipateExcessVelocity();

    EXPECT_NEAR(supersonic.velocity_x(), cBefore, 1e-6 * cBefore);
    EXPECT_NEAR(supersonic.totalEnergy(), totalEnergyBefore, 1e-6 * totalEnergyBefore);
}

TEST(GasSystemTests, FlowRateMatchesExactIsentropicFormula) {
    const auto exactUnchoked = [](double k, double P0, double P1, double T0, double hcr) {
        const double r = P1 / P0;
        const double s = std::pow(r, 1.0 / hcr);
        const double term = ((2.0 * hcr) / (hcr - 1.0)) * s * (s - r);
        return k * P0 * std::sqrt(std::fmax(term, 0.0) / (constants::R * T0));
    };

    const double k = GasSystem::k_28inH2O(250.0);
    const double P0 = units::pressure(2.0, units::atm);
    const double T0 = units::celcius(600.0);
    const double T1 = units::celcius(25.0);
    const double hcr5 = GasSystem::heatCapacityRatio(5);
    const double limit5 = GasSystem::chokedFlowLimit(5);
    const double choked5 = GasSystem::chokedFlowRate(5);

    // Unchoked sweep across [0.5283, 0.999999] for dof == 5
    for (int i = 0; i <= 200; ++i) {
        const double ratio = 0.5283 + (0.999 - 0.5283) * (i / 200.0);
        const double P1 = P0 * ratio;
        const double got = GasSystem::flowRate(k, P0, P1, T0, T1, hcr5, limit5, choked5);
        const double expected = exactUnchoked(k, P0, P1, T0, hcr5);
        EXPECT_NEAR(got, expected, 1e-6 * expected) << "ratio=" << ratio;
    }
    for (const double ratio : { 0.999, 0.9999, 0.999999 }) {
        const double P1 = P0 * ratio;
        const double got = GasSystem::flowRate(k, P0, P1, T0, T1, hcr5, limit5, choked5);
        const double expected = exactUnchoked(k, P0, P1, T0, hcr5);
        EXPECT_NEAR(got, expected, 1e-6 * expected) << "ratio=" << ratio;
    }

    // Equal pressures must produce exact zero flow
    EXPECT_DOUBLE_EQ(GasSystem::flowRate(k, P0, P0, T0, T1, hcr5, limit5, choked5), 0.0);

    // Reversed pressures negate the flow symmetrically
    const double forward = GasSystem::flowRate(k, P0, 0.8 * P0, T0, T1, hcr5, limit5, choked5);
    const double reverse = GasSystem::flowRate(k, 0.8 * P0, P0, T1, T0, hcr5, limit5, choked5);
    EXPECT_DOUBLE_EQ(reverse, -forward);

    // Choked flow matches analytical choked formula
    const double chokedGot = GasSystem::flowRate(k, P0, 0.5 * P0, T0, T1, hcr5, limit5, choked5);
    const double chokedExpected = k * P0 * choked5 / std::sqrt(constants::R * T0);
    EXPECT_NEAR(chokedGot, chokedExpected, 1e-12 * chokedExpected);

    // Non-default dof == 3 (hcr = 5/3) falls back to exact std::pow
    const double hcr3 = GasSystem::heatCapacityRatio(3);
    const double limit3 = GasSystem::chokedFlowLimit(3);
    const double choked3 = GasSystem::chokedFlowRate(3);
    for (const double ratio : { 0.7, 0.9 }) {
        const double P1 = P0 * ratio;
        const double got = GasSystem::flowRate(k, P0, P1, T0, T1, hcr3, limit3, choked3);
        const double expected = exactUnchoked(k, P0, P1, T0, hcr3);
        EXPECT_NEAR(got, expected, 1e-12 * expected) << "dof=3 ratio=" << ratio;
    }

    // Custom chokedFlowLimit < 0.528 with p_ratio < 0.528 falls back to exact std::pow
    const double customGot = GasSystem::flowRate(k, P0, 0.4 * P0, T0, T1, hcr5, 0.3, choked5);
    const double customExpected = exactUnchoked(k, P0, 0.4 * P0, T0, hcr5);
    EXPECT_NEAR(customGot, customExpected, 1e-12 * customExpected);
}
