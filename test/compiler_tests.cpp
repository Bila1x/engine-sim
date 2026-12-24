#include <gtest/gtest.h>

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
