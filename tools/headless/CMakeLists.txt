# Headless (no GUI, no audio device) build of the simulator, for Linux.
# Standalone on purpose: the root CMakeLists.txt needs DirectX and Discord.
cmake_minimum_required(VERSION 3.16)
set(CMAKE_CXX_COMPILER clang++) # GCC rejects some of the MSVC-only C++ in piranha
project(engine-sim-headless CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif ()

get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(SUBMODULES "${ROOT}/dependencies/submodules")

find_package(FLEX REQUIRED)
find_package(BISON REQUIRED)
find_package(Boost REQUIRED COMPONENTS filesystem)
find_package(Threads REQUIRED)

# The sources target MSVC, whose standard headers include each other more freely.
add_compile_options(-fms-extensions -w
    "SHELL:-include cstring" "SHELL:-include cmath" "SHELL:-include cassert" "SHELL:-include algorithm")

# --- 2D rigid body solver
file(GLOB SCS_SOURCES "${SUBMODULES}/simple-2d-constraint-solver/src/*.cpp")
add_library(scs STATIC ${SCS_SOURCES})
target_compile_options(scs PUBLIC "SHELL:-include ${SUBMODULES}/simple-2d-constraint-solver/include/matrix.h")

# --- Piranha (the .mr language)
flex_target(lexer "${SUBMODULES}/piranha/flex-bison/scanner.l"
    "${CMAKE_CURRENT_BINARY_DIR}/scanner.auto.cpp"
    DEFINES_FILE "${CMAKE_CURRENT_BINARY_DIR}/scanner.auto.h")
bison_target(parser "${SUBMODULES}/piranha/flex-bison/specification.y"
    "${CMAKE_CURRENT_BINARY_DIR}/parser.auto.cpp"
    DEFINES_FILE "${CMAKE_CURRENT_BINARY_DIR}/parser.auto.h")
add_flex_bison_dependency(lexer parser)

file(GLOB PIRANHA_SOURCES "${SUBMODULES}/piranha/src/*.cpp")
add_library(piranha STATIC
    ${PIRANHA_SOURCES} ${BISON_parser_OUTPUTS} ${FLEX_lexer_OUTPUTS})
target_include_directories(piranha PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}"
    "${SUBMODULES}/piranha/include")
target_link_libraries(piranha PUBLIC Boost::filesystem)

# --- Simulation core: every source the root project puts in `engine-sim`
file(STRINGS "${ROOT}/CMakeLists.txt" ROOT_LINES REGEX "^(add_library|add_executable)|^    src/.*\\.cpp")
set(CORE_SOURCES)
set(IN_CORE OFF)
foreach (LINE IN LISTS ROOT_LINES)
    if (LINE MATCHES "^add_library\\(engine-sim STATIC")
        set(IN_CORE ON)
    elseif (LINE MATCHES "^add_")
        set(IN_CORE OFF)
    elseif (IN_CORE)
        string(STRIP "${LINE}" LINE)
        list(APPEND CORE_SOURCES "${ROOT}/${LINE}")
    endif ()
endforeach ()

file(GLOB SCRIPT_SOURCES "${ROOT}/scripting/src/*.cpp")
add_library(engine-sim-core STATIC ${CORE_SOURCES} ${SCRIPT_SOURCES})
# Lets the compiler vectorize the convolution, which dominates audio rendering. This
# runs before every build, so a build folder moved to another machine adapts to it.
set(CONVOLUTION_OPTIONS -O3 -ffast-math)
file(STRINGS /proc/cpuinfo CPU_FLAGS REGEX "^flags" LIMIT_COUNT 1)
if ("${CPU_FLAGS} " MATCHES " avx2 " AND "${CPU_FLAGS} " MATCHES " fma ")
    list(APPEND CONVOLUTION_OPTIONS -mavx2 -mfma)
endif ()
set_source_files_properties("${ROOT}/src/convolution_filter.cpp"
    PROPERTIES COMPILE_OPTIONS "${CONVOLUTION_OPTIONS}")
target_include_directories(engine-sim-core BEFORE PUBLIC
    compat
    "${SUBMODULES}/simple-2d-constraint-solver/include"
    "${SUBMODULES}")
target_link_libraries(engine-sim-core PUBLIC scs piranha Threads::Threads)

add_executable(engine-sim-headless main.cpp)
target_link_libraries(engine-sim-headless engine-sim-core)
target_compile_definitions(engine-sim-headless PRIVATE REPOSITORY_ROOT="${ROOT}")
# units.h and constants.h define `extern constexpr` values in headers. MSVC folds
# the identical copies; ask the linker to do the same.
target_link_options(engine-sim-headless PRIVATE -Wl,-z,muldefs)

# --- The project's unit tests
find_package(GTest REQUIRED)
file(GLOB TEST_SOURCES "${ROOT}/test/*.cpp")
add_executable(engine-sim-tests ${TEST_SOURCES} "${SUBMODULES}/csv-io/src/csv_data.cpp")
target_compile_definitions(engine-sim-tests PRIVATE PROJECT_NAMESPACE=atg_csv)
target_link_libraries(engine-sim-tests engine-sim-core GTest::gtest_main)
target_link_options(engine-sim-tests PRIVATE -Wl,-z,muldefs)
