#include <gtest/gtest.h>

#include "../include/car_list.h"
#include "../scripting/include/compiler.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {

es_script::Compiler::Output run(const std::string &source) {
    const std::string path = "compiler_test.mr";
    std::ofstream(path) << source;

    es_script::Compiler compiler;
    compiler.initialize({ ENGINE_SIM_TEST_ROOT "/es" });

    std::ostringstream log;
    const bool compiled = compiler.compile(path, log);
    EXPECT_TRUE(compiled) << log.str();

    es_script::Compiler::Output output;
    if (compiled) output = compiler.execute();

    compiler.destroy();
    std::remove(path.c_str());

    return output;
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
