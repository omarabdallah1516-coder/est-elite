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
find_package(Eigen3 3.3 REQUIRED NO_MODULE)

add_subdirectory(libs/core)
add_subdirectory(libs/data)
add_subdirectory(libs/scoring)
add_subdirectory(libs/rules)
add_subdirectory(libs/locate)
add_subdirectory(libs/proto)
add_subdirectory(libs/sim)

if(EST_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
