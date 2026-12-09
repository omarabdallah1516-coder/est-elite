cmake_minimum_required(VERSION 3.25)

project(EstElite
    VERSION 0.1.0
    DESCRIPTION "EST ELITE - electronic shooting target and competition management system"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(EST_BUILD_TESTS "Build the automated test suite" ON)
option(EST_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(EstCompilerWarnings)
include(EstEmbedSql)
include(EstEmbedText)

find_package(SQLite3 REQUIRED)
find_package(nlohmann_json 3.10 REQUIRED)
# No version in find_package: Eigen 3.4 (Ubuntu apt) rejects version ranges and Eigen 5.x
# (vcpkg) rejects a plain 3.x request. Only stable dense APIs are used, so check bounds here.
find_package(Eigen3 REQUIRED NO_MODULE)
if(Eigen3_VERSION VERSION_LESS 3.3 OR NOT Eigen3_VERSION VERSION_LESS 6)
    message(FATAL_ERROR "Eigen ${Eigen3_VERSION} is not supported (need >= 3.3 and < 6)")
endif()
message(STATUS "Using Eigen ${Eigen3_VERSION}")
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Network Gui Qml Quick)

add_subdirectory(libs/core)
add_subdirectory(libs/data)
add_subdirectory(libs/scoring)
add_subdirectory(libs/rules)
add_subdirectory(libs/locate)
add_subdirectory(libs/proto)
add_subdirectory(libs/sim)
add_subdirectory(libs/pipeline)
add_subdirectory(libs/session)
add_subdirectory(libs/device)
add_subdirectory(libs/reports)
add_subdirectory(libs/validation)
add_subdirectory(libs/calibration)
add_subdirectory(libs/app)
add_subdirectory(apps/est-simulator)
add_subdirectory(apps/est-desktop)
add_subdirectory(apps/est-validate)
add_subdirectory(apps/est-calibrate)

if(EST_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

include(EstPackaging)
