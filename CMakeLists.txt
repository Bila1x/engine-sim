cmake_minimum_required(VERSION 3.10)

include(CMakeDependentOption)

option(DTV "Enable video output" OFF)
option(PIRANHA_ENABLED "Enable scripting input" ON)
option(DISCORD_ENABLED "Enable Discord Rich Presence" ON)

# Default to compiling as Release in single-configuration generators
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

if (DTV)
    add_compile_definitions(ATG_ENGINE_SIM_VIDEO_CAPTURE)
endif (DTV)

if (PIRANHA_ENABLED)
    add_compile_definitions(ATG_ENGINE_SIM_PIRANHA_ENABLED)
endif (PIRANHA_ENABLED)

if (DISCORD_ENABLED)
    add_compile_definitions(ATG_ENGINE_SIM_DISCORD_ENABLED)
endif (DISCORD_ENABLED)

# Enable group projects in folders
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set_property(GLOBAL PROPERTY PREDEFINED_TARGETS_FOLDER "cmake")

project(engine-sim VERSION 0.1.12)

set(CMAKE_CXX_STANDARD 17)

# ========================================================
# GTEST

include(FetchContent)
FetchContent_Declare(
    googletest
    URL
    # v1.14.0. Older ones don't configure with CMake 4.
    https://github.com/google/googletest/archive/f8d7d77c06936315286eb55f8de22cd23c188571.zip
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

set_property(TARGET gmock PROPERTY FOLDER "gtest")
set_property(TARGET gmock_main PROPERTY FOLDER "gtest")
set_property(TARGET gtest PROPERTY FOLDER "gtest")
set_property(TARGET gtest_main PROPERTY FOLDER "gtest")

# ========================================================

add_library(engine-sim STATIC
    # Source files
    src/audio_buffer.cpp
    src/cabin.cpp
    src/camshaft.cpp
    src/car_list.cpp
    src/crankshaft.cpp
    src/combustion_chamber.cpp
    src/connecting_rod.cpp
    src/controller_mapping.cpp
    src/convolution_filter.cpp
    src/cylinder_bank.cpp
    src/cylinder_head.cpp
    src/delay_filter.cpp
    src/derivative_filter.cpp
    src/direct_throttle_linkage.cpp
    src/dynamometer.cpp
    src/engine.cpp
    src/exhaust_system.cpp
    src/feedback_comb_filter.cpp
    src/filter.cpp
    src/fuel.cpp
    src/function.cpp
    src/gas_system.cpp
    src/gaussian_filter.cpp
    src/gear_whine.cpp
    src/governor.cpp
    src/ignition_module.cpp
    src/impulse_response.cpp
    src/intake.cpp
    src/jitter_filter.cpp
    src/leveling_filter.cpp
    src/low_pass_filter.cpp
    src/options_menu.cpp
    src/part.cpp
    src/piston.cpp
    src/piston_engine_simulator.cpp
    src/scope_trace.cpp
    src/simulation_controls.cpp
    src/simulation_snapshot.cpp
    src/simulation_thread.cpp
    src/simulator.cpp
    src/standard_valvetrain.cpp
    src/starter_motor.cpp
    src/synthesizer.cpp
    src/throttle.cpp
    src/transmission.cpp
    src/ui_text_layout.cpp
    src/utilities.cpp
    src/valvetrain.cpp
    src/vehicle.cpp
    src/vehicle_drag_constraint.cpp
    src/vtec_valvetrain.cpp

    # Include files
    include/audio_buffer.h
    include/application_settings.h
    include/cabin.h
    include/camshaft.h
    include/captured_keys.h
    include/car_list.h
    include/crankshaft.h
    include/combustion_chamber.h
    include/connecting_rod.h
    include/controller_input.h
    include/controller_mapping.h
    include/convolution_filter.h
    include/cycle_average.h
    include/cylinder_bank.h
    include/cylinder_head.h
    include/delay_filter.h
    include/derivative_filter.h
    include/direct_throttle_linkage.h
    include/dynamometer.h
    include/engine.h
    include/exhaust_system.h
    include/feedback_comb_filter.h
    include/filter.h
    include/fuel.h
    include/function.h
    include/gas_system.h
    include/gaussian_filter.h
    include/gear_whine.h
    include/governor.h
    include/ignition_module.h
    include/impulse_response.h
    include/intake.h
    include/jitter_filter.h
    include/leveling_filter.h
    include/low_pass_filter.h
    include/options_menu.h
    include/part.h
    include/piston.h
    include/piston_engine_simulator.h
    include/scope_trace.h
    include/simulation_controls.h
    include/simulation_snapshot.h
    include/simulation_thread.h
    include/simulator.h
    include/standard_valvetrain.h
    include/starter_motor.h
    include/synthesizer.h
    include/throttle.h
    include/transmission.h
    include/ui_text_layout.h
    include/units.h
    include/utilities.h
    include/valvetrain.h
    include/vehicle.h
    include/vehicle_drag_constraint.h
    include/vtec_valvetrain.h
)

# Audio rendering spends most of its time here, and these compilers only vectorize it when
# they may reorder the additions
if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    set_source_files_properties(src/convolution_filter.cpp
        PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math")
endif()

target_link_libraries(engine-sim
    simple-2d-constraint-solver
    csv-io
    delta-basic)

target_include_directories(engine-sim
    PUBLIC dependencies/submodules)

if (PIRANHA_ENABLED)
    add_library(engine-sim-script-interpreter STATIC
        # Source files
        scripting/src/channel_types.cpp
        scripting/src/compiler.cpp
        scripting/src/engine_context.cpp
        scripting/src/language_rules.cpp

        # Include files
        scripting/include/actions.h
        scripting/include/camshaft_node.h
        scripting/include/channel_types.h
        scripting/include/compiler.h
        scripting/include/connecting_rod_node.h
        scripting/include/crankshaft_node.h
        scripting/include/cylinder_bank_node.h
        scripting/include/cylinder_head_node.h
        scripting/include/engine_context.h
        scripting/include/engine_node.h
        scripting/include/engine_sim.h
        scripting/include/exhaust_system_node.h
        scripting/include/intake_node.h
        scripting/include/function_node.h
        scripting/include/ignition_module_node.h
        scripting/include/ignition_wire_node.h
        scripting/include/impulse_response_node.h
        scripting/include/intake_node.h
        scripting/include/language_rules.h
        scripting/include/node.h
        scripting/include/object_reference_node.h
        scripting/include/object_reference_node_output.h
        scripting/include/piranha.h
        scripting/include/piston_node.h
        scripting/include/rod_journal_node.h
        scripting/include/standard_valvetrain_node.h
        scripting/include/transmission_node.h
        scripting/include/valvetrain_node.h
        scripting/include/vtec_valvetrain_node.h
		scripting/include/vehicle_node.h
    )

    target_include_directories(engine-sim-script-interpreter
        PUBLIC dependencies/submodules)

    target_link_libraries(engine-sim-script-interpreter
        csv-io
        piranha)
endif (PIRANHA_ENABLED)

add_executable(engine-sim-app WIN32
    # Source files
    src/main.cpp
    src/engine_sim_application.cpp
    src/game_controller.cpp
    src/geometry_generator.cpp
    src/simulation_object.cpp
    src/piston_object.cpp
    src/connecting_rod_object.cpp
    src/ui_element.cpp
    src/ui_manager.cpp
    src/cylinder_pressure_gauge.cpp
    src/ui_math.cpp
    src/gauge.cpp
    src/crankshaft_object.cpp
    src/cylinder_bank_object.cpp
    src/cylinder_head_object.cpp
    src/ui_button.cpp
    src/ui_utilities.cpp
    src/combustion_chamber_object.cpp
    src/oscilloscope.cpp
    src/shaders.cpp
    src/engine_view.cpp
    src/right_gauge_cluster.cpp
    src/cylinder_temperature_gauge.cpp
    src/labeled_gauge.cpp
    src/throttle_display.cpp
    src/afr_cluster.cpp
    src/fuel_cluster.cpp
    src/oscilloscope_cluster.cpp
    src/performance_cluster.cpp
    src/firing_order_display.cpp
    src/load_simulation_cluster.cpp
    src/mixer_cluster.cpp
    src/info_cluster.cpp
    src/car_list_view.cpp
    src/options_menu_view.cpp

    # Include files
    include/delta.h
    include/dtv.h
    include/engine_sim_application.h
    include/game_controller.h
    include/geometry_generator.h
    include/simulation_object.h
    include/piston_object.h
    include/connecting_rod_object.h
    include/ui_element.h
    include/ui_manager.h
    include/cylinder_pressure_gauge.h
    include/ui_math.h
    include/units.h
    include/crankshaft_object.h
    include/cylinder_bank_object.h
    include/cylinder_head_object.h
    include/ui_button.h
    include/ui_utilities.h
    include/combustion_chamber_object.h
    include/oscilloscope.h
    include/shaders.h
    include/engine_view.h
    include/right_gauge_cluster.h
    include/cylinder_temperature_gauge.h
    include/labeled_gauge.h
    include/throttle_display.h
    include/afr_cluster.h
    include/fuel_cluster.h
    include/oscilloscope_cluster.h
    include/performance_cluster.h
    include/firing_order_display.h
    include/load_simulation_cluster.h
    include/mixer_cluster.h
    include/info_cluster.h
    include/car_list_view.h
    include/options_menu_view.h
)

if (DTV)
    target_link_libraries(engine-sim-app
        direct-to-video)
endif (DTV)

if (PIRANHA_ENABLED)
    target_link_libraries(engine-sim-app
        engine-sim-script-interpreter)
endif (PIRANHA_ENABLED)

target_include_directories(engine-sim-app
    PUBLIC dependencies/submodules)

add_subdirectory(dependencies)

if (DISCORD_ENABLED)
    target_sources(engine-sim-app PUBLIC
        src/discord.cpp
        include/discord.h
    )
    target_include_directories(engine-sim-app PUBLIC
        dependencies/discord/include
    )
    target_link_libraries(engine-sim-app
        discord-rpc
    )
endif (DISCORD_ENABLED)

target_link_libraries(engine-sim-app
    engine-sim
)

if (NOT WIN32)
    find_package(SDL2 REQUIRED)
    target_include_directories(engine-sim-app PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(engine-sim-app ${SDL2_LIBRARIES})
endif()

# ========================================================
# Generated build info

# Fallback if not provided: '..' suits the layout of the Windows release, and the
# source folder lets the app start from any directory
if (NOT DEFINED ENGINE_SIM_DATA_ROOT)
    if (WIN32)
        set(ENGINE_SIM_DATA_ROOT ".." CACHE STRING "Where to look for data")
    else()
        set(ENGINE_SIM_DATA_ROOT "${CMAKE_CURRENT_SOURCE_DIR}" CACHE STRING "Where to look for data")
    endif()
endif()
message(STATUS "Data root set to '${ENGINE_SIM_DATA_ROOT}'")

configure_file(include/build_info.h.in
    generated/build_info.h @ONLY)
target_include_directories(engine-sim-app
    PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)

# ========================================================
# GTEST

enable_testing()

add_executable(engine-sim-test
    # Source files
    test/car_list_tests.cpp
    test/combustion_chamber_tests.cpp
    test/controller_mapping_tests.cpp
    test/gas_system_tests.cpp
    test/gear_whine_tests.cpp
    test/function_test.cpp
    test/options_menu_tests.cpp
    test/synthesizer_tests.cpp
    test/ui_text_layout_tests.cpp
)

if (PIRANHA_ENABLED)
    target_sources(engine-sim-test PRIVATE
        test/compiler_tests.cpp
        test/drivetrain_feed_tests.cpp
        test/simulation_snapshot_tests.cpp
        test/simulation_thread_tests.cpp)
    target_link_libraries(engine-sim-test engine-sim-script-interpreter)
endif (PIRANHA_ENABLED)

target_compile_definitions(engine-sim-test
    PRIVATE ENGINE_SIM_TEST_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")

target_link_libraries(engine-sim-test
    gtest_main
    engine-sim
)

include(GoogleTest)
gtest_discover_tests(engine-sim-test)
