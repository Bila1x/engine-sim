#include <gtest/gtest.h>

#include "../include/car_list.h"
#include "../scripting/include/compiler.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>

namespace {

es_script::Compiler::Output run(const std::string &source, std::string *problems = nullptr) {
    const std::string path = "compiler_test.mr";
    std::ofstream(path) << source;

    es_script::Compiler compiler;
    compiler.initialize({ ENGINE_SIM_TEST_ROOT "/es" });

    std::ostringstream log;
    const bool compiled = compiler.compile(path, log);
    EXPECT_TRUE(compiled) << log.str();

    es_script::Compiler::Output output;
    if (compiled) output = compiler.execute(log);
    if (problems != nullptr) *problems = log.str();

    compiler.destroy();
    std::remove(path.c_str());

    return output;
}

std::string replace(std::string source, const std::string &part, const std::string &replacement) {
    const size_t at = source.find(part);
    EXPECT_NE(at, std::string::npos) << part;
    if (at != std::string::npos) source.replace(at, part.size(), replacement);

    return source;
}

std::string mustang() {
    std::ifstream file(ENGINE_SIM_TEST_ROOT "/cars/s197-mustang/v6.mr");
    return { std::istreambuf_iterator<char>(file), {} };
}

// The Mustang's script with this part of it replaced
std::string mustangWith(const std::string &part, const std::string &replacement) {
    return replace(mustang(), part, replacement);
}

// The problems logged for the Mustang without this part of its script. Its engine must not be built.
std::string problemsWithout(const std::string &part) {
    const std::string source = mustangWith(part, "");

    std::string problems;
    EXPECT_EQ(run(source + "\nmain()\n", &problems).engine, nullptr);

    return problems;
}

} /* namespace */

// The app frees the previous vehicle on reload, so a script that sets none must not get it back
TEST(CompilerTests, OutputDoesNotLeakIntoTheNextScript) {
    const auto first = run(
        "import \"engine_sim.mr\"\n"
        "set_vehicle(vehicle(mass: 1000, drag_coefficient: 0.3, cross_sectional_area: 2.0,"
        " diff_ratio: 3.0, tire_radius: 0.3, rolling_resistance: 100))\n");
    EXPECT_NE(first.vehicle, nullptr);

    const auto second = run("import \"engine_sim.mr\"\n");
    EXPECT_EQ(second.vehicle, nullptr);
}

// What the app does when a car is picked in its list
TEST(CompilerTests, MainScriptRunsTheCar) {
    const auto mustang = run(CarList::mainScript(ENGINE_SIM_TEST_ROOT "/cars/s197-mustang/v6.mr"));
    ASSERT_NE(mustang.engine, nullptr);
    EXPECT_EQ(mustang.engine->getName(), "Ford 4.0L SOHC V6 (2007 Mustang)");
    EXPECT_NE(mustang.vehicle, nullptr);
    EXPECT_NE(mustang.transmission, nullptr);

    const auto bundled = run(CarList::mainScript(ENGINE_SIM_TEST_ROOT "/assets/engines/atg-video-2/07_gm_ls.mr"));
    ASSERT_NE(bundled.engine, nullptr);
    EXPECT_NE(bundled.engine->getName(), mustang.engine->getName());
}

// The app keeps the current engine if a script sets none. Building an incomplete one used to crash it.
TEST(CompilerTests, NamesAMissingCrankshaft) {
    EXPECT_NE(problemsWithout("engine.add_crankshaft(c0)").find("`add_crankshaft`"), std::string::npos);
}

TEST(CompilerTests, NamesAMissingIgnitionModule) {
    EXPECT_NE(
        problemsWithout("engine.add_ignition_module(ignition_module)").find("`add_ignition_module`"),
        std::string::npos);
}

TEST(CompilerTests, NamesMissingCylinderBanks) {
    EXPECT_NE(
        problemsWithout(
            "    engine\n"
            "        .add_cylinder_bank(bank_r)\n"
            "        .add_cylinder_bank(bank_l)\n").find("`add_cylinder_bank`"),
        std::string::npos);
}

// The ignition still fires the cylinders of the bank that was left out
TEST(CompilerTests, NamesOneMissingCylinderBank) {
    EXPECT_NE(
        problemsWithout("        .add_cylinder_bank(bank_l)\n").find("`add_cylinder_bank`"),
        std::string::npos);
}

TEST(CompilerTests, NamesTheBankWithoutACylinderHead) {
    const std::string problems = problemsWithout(
        "        .set_cylinder_head(\n"
        "            cologne_sohc_head(\n"
        "                intake_camshaft: camshafts.intake_cam_l,\n"
        "                exhaust_camshaft: camshafts.exhaust_cam_l,\n"
        "                flip_display: false)\n"
        "        )\n");
    EXPECT_NE(problems.find("`set_cylinder_head` for cylinder bank 2 of 2"), std::string::npos) << problems;
}

TEST(CompilerTests, NamesTheCylinderWithoutARodJournal) {
    const std::string problems = problemsWithout("        .add_rod_journal(rj6)\n");
    EXPECT_NE(
        problems.find("`add_rod_journal` for cylinder 3 of cylinder bank 2 of 2"),
        std::string::npos) << problems;
}

// `primary_length` then only delays the sound: cylinders at different distances breathe alike
TEST(CompilerTests, SharedManifoldVolumeEvensOutThePorts) {
    const std::string setting = "shared_manifold_volume: 1.0";
    const auto portVolume = [](const es_script::Compiler::Output &output, int cylinder) {
        return output.engine->getChamber(cylinder)->m_exhaustRunnerAndPrimary.volume();
    };

    const auto separate = run(mustangWith(setting, "shared_manifold_volume: 0.0") + "\nmain()\n");
    ASSERT_NE(separate.engine, nullptr);
    EXPECT_GT(portVolume(separate, 0), 1.1 * portVolume(separate, 2));

    const auto shared = run(mustangWith(setting, setting) + "\nmain()\n");
    ASSERT_NE(shared.engine, nullptr);
    EXPECT_DOUBLE_EQ(portVolume(shared, 0), portVolume(shared, 2));
    EXPECT_DOUBLE_EQ(portVolume(shared, 2), portVolume(separate, 2));
}

// The order picks each exhaust's noise, so the sound only repeats if it doesn't depend on where the
// nodes happen to be in memory. That changes from one load to the next.
TEST(CompilerTests, OrdersExhaustsAndIntakesAsTheCylindersNameThem) {
    // An exhaust and an intake of its own for each cylinder but the last, which shares the first's
    // Declared in reverse, because a first load tends to put nodes in memory in the order declared
    std::string source = mustang();
    std::string parts;
    for (int i = 0; i < 6; ++i) {
        const std::string number = std::to_string(i % 5);
        source = replace(
            source,
            std::string("intake: intake,\n            exhaust_system: exhaust_") + (i < 3 ? "r," : "l,"),
            "intake: intake_" + number + ",\n            exhaust_system: exhaust_" + number + ",");
        if (i == 5) break;

        const std::string length = std::to_string(10 + i) + ".0 * units.inch";
        parts = "    intake intake_" + number + "(runner_length: " + length + ")\n"
            + "    exhaust_system exhaust_" + number
            + "(es_params, length: " + length + ", impulse_response: stock_exhaust)\n"
            + parts;
    }
    const std::string next = "    cylinder_bank_parameters bank_params(";
    source = replace(source, next, parts + next);

    for (int load = 1; load <= 3; ++load) {
        const auto output = run(source + "\nmain()\n");
        ASSERT_NE(output.engine, nullptr);
        ASSERT_EQ(output.engine->getExhaustSystemCount(), 5);
        ASSERT_EQ(output.engine->getIntakeCount(), 5);

        for (int i = 0; i < 5; ++i) {
            const double length = units::distance(10.0 + i, units::inch);
            EXPECT_NEAR(output.engine->getExhaustSystem(i)->getLength(), length, 1e-9)
                << "exhaust " << i << ", load " << load;
            EXPECT_NEAR(output.engine->getIntake(i)->getRunnerLength(), length, 1e-9)
                << "intake " << i << ", load " << load;
        }
    }
}
