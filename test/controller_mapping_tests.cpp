#include <gtest/gtest.h>

#include "../include/controller_mapping.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

#ifdef ENGINE_SIM_TEST_ROOT
TEST(ControllerMappingTests, ShippedConfigMatchesDefaults) {
    ControllerMapping shipped;
    std::string warning;
    EXPECT_TRUE(shipped.loadFile(
        std::string(ENGINE_SIM_TEST_ROOT) + "/configuration/controller.conf", &warning));
    EXPECT_EQ(warning, "");

    ControllerMapping defaults;
    EXPECT_EQ(shipped.getStickDeadzone(), defaults.getStickDeadzone());
    EXPECT_EQ(shipped.getTriggerDeadzone(), defaults.getTriggerDeadzone());
    for (int i = 0; i < static_cast<int>(ControllerMapping::Action::Count); ++i) {
        const auto action = static_cast<ControllerMapping::Action>(i);
        if (ControllerMapping::isAxis(action)) {
            EXPECT_EQ(
                static_cast<int>(shipped.getAxis(action)),
                static_cast<int>(defaults.getAxis(action)));
        }
        else {
            EXPECT_EQ(
                static_cast<int>(shipped.getButton(action)),
                static_cast<int>(defaults.getButton(action)));
        }
    }
}
#endif

TEST(ControllerMappingTests, ParsesOverridesWithCommentsAndSpaces) {
    ControllerMapping mapping;
    std::istringstream input(
        "# remap\n"
        "\n"
        "  throttle = lefttrigger # inline comment\n"
        "SHIFT_UP = leftshoulder ; another comment\n"
        "car_list=rightstick\n");

    std::string warning;
    EXPECT_TRUE(mapping.parse(input, "test", &warning));
    EXPECT_EQ(warning, "");

    EXPECT_EQ(mapping.getAxis(ControllerMapping::Action::Throttle), ControllerAxis::LeftTrigger);
    EXPECT_EQ(mapping.getButton(ControllerMapping::Action::ShiftUp), ControllerButton::LeftShoulder);
    EXPECT_EQ(mapping.getButton(ControllerMapping::Action::CarList), ControllerButton::RightStick);
    EXPECT_EQ(mapping.getButton(ControllerMapping::Action::Starter), ControllerButton::A);
    EXPECT_EQ(mapping.getAxis(ControllerMapping::Action::ViewRotate), ControllerAxis::RightX);
}

TEST(ControllerMappingTests, RejectsMalformedEntriesAndKeepsPreviousValues) {
    ControllerMapping mapping;
    std::istringstream input(
        "not_an_action = x\n"
        "starter = not_a_button\n"
        "throttle = a\n"
        "starter = righttrigger\n"
        "no_equals\n"
        "car_list = x\n");

    std::string warning;
    EXPECT_TRUE(mapping.parse(input, "test.conf", &warning));

    EXPECT_NE(warning.find("test.conf:1: unknown action 'not_an_action'"), std::string::npos);
    EXPECT_NE(warning.find("test.conf:2: 'starter' needs a button, got 'not_a_button'"), std::string::npos);
    EXPECT_NE(warning.find("test.conf:3: 'throttle' needs an axis, got 'a'"), std::string::npos);
    EXPECT_NE(warning.find("test.conf:4: 'starter' needs a button, got 'righttrigger'"), std::string::npos);
    EXPECT_NE(warning.find("test.conf:5: expected action = input"), std::string::npos);

    EXPECT_EQ(mapping.getButton(ControllerMapping::Action::Starter), ControllerButton::A);
    EXPECT_EQ(mapping.getAxis(ControllerMapping::Action::Throttle), ControllerAxis::RightTrigger);
    EXPECT_EQ(mapping.getButton(ControllerMapping::Action::CarList), ControllerButton::X);
}

TEST(ControllerMappingTests, LoadsFilesAndReportsMissingOnes) {
    const fs::path path = fs::temp_directory_path() / "engine_sim_controller_mapping_test.conf";
    fs::remove(path);

    ControllerMapping mapping;
    std::string warning;
    EXPECT_FALSE(mapping.loadFile(path.string(), &warning));
    EXPECT_NE(warning.find("Can't read"), std::string::npos);

    {
        std::ofstream file(path);
        file << "ignition = y\n";
    }

    warning.clear();
    EXPECT_TRUE(mapping.loadFile(path.string(), &warning));
    EXPECT_EQ(warning, "");
    EXPECT_EQ(mapping.getButton(ControllerMapping::Action::Ignition), ControllerButton::Y);
    fs::remove(path);
}

TEST(ControllerMappingTests, ReportsInputsSharedByActions) {
    ControllerMapping mapping;
    std::string warning;
    mapping.reportSharedInputs(&warning);
    EXPECT_EQ(warning, "");

    std::istringstream input("shift_up = a\n");
    mapping.parse(input);
    mapping.reportSharedInputs(&warning);
    EXPECT_EQ(warning, "'starter' and 'shift_up' share an input");
}

TEST(ControllerMappingTests, AllowsUnboundActionsAndPauseBinding) {
    ControllerMapping mapping;
    EXPECT_EQ(mapping.getButton(ControllerMapping::Action::Pause), ControllerButton::Count);

    // Unbinding multiple buttons or axes must not conflict with other unbound actions
    std::istringstream unbind("reload = none\nclutch = none\nview_rotate = none\n");
    std::string warning;
    EXPECT_TRUE(mapping.parse(unbind, "test.conf", &warning));
    EXPECT_EQ(warning, "");
    EXPECT_EQ(mapping.getButton(ControllerMapping::Action::Reload), ControllerButton::Count);
    EXPECT_EQ(mapping.getAxis(ControllerMapping::Action::Clutch), ControllerAxis::Count);
    EXPECT_EQ(mapping.getAxis(ControllerMapping::Action::ViewRotate), ControllerAxis::Count);
    mapping.reportSharedInputs(&warning);
    EXPECT_EQ(warning, "");

    // Binding pause to an already-used button warns; moving it to the freed one does not
    std::istringstream share("pause = a\n");
    EXPECT_TRUE(mapping.parse(share, "test.conf", &warning));
    EXPECT_EQ(mapping.getButton(ControllerMapping::Action::Pause), ControllerButton::A);
    mapping.reportSharedInputs(&warning);
    EXPECT_EQ(warning, "'starter' and 'pause' share an input");

    warning.clear();
    std::istringstream freeButton("pause = start\n");
    EXPECT_TRUE(mapping.parse(freeButton, "test.conf", &warning));
    EXPECT_EQ(mapping.getButton(ControllerMapping::Action::Pause), ControllerButton::Start);
    mapping.reportSharedInputs(&warning);
    EXPECT_EQ(warning, "");
}

TEST(ControllerMappingTests, ReadsDeadzones) {
    ControllerMapping mapping;
    std::istringstream input("stick_deadzone = 0.35 # worn stick\ntrigger_deadzone = 0\n");
    std::string warning;
    mapping.parse(input, "", &warning);
    EXPECT_EQ(warning, "");
    EXPECT_FLOAT_EQ(mapping.getStickDeadzone(), 0.35f);
    EXPECT_FLOAT_EQ(mapping.getTriggerDeadzone(), 0.0f);
}

TEST(ControllerMappingTests, RejectsBadDeadzones) {
    for (const std::string value : { "", "a", "-0.1", "1", "20%", "0,2", "nan" }) {
        ControllerMapping mapping;
        std::istringstream input("stick_deadzone = " + value + "\n");
        std::string warning;
        mapping.parse(input, "", &warning);
        EXPECT_EQ(warning, "1: 'stick_deadzone' needs a number from 0 to 0.9, got '" + value + "'");
        EXPECT_FLOAT_EQ(mapping.getStickDeadzone(), 0.2f);
    }
}
