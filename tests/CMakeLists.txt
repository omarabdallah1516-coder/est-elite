find_package(GTest CONFIG QUIET)
if(NOT GTest_FOUND)
    include(FetchContent)
    FetchContent_Declare(googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.17.0
        GIT_SHALLOW TRUE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()
include(GoogleTest)

add_executable(est_tests
    core/data_source_test.cpp
    core/time_test.cpp
    data/test_support.cpp
    data/database_test.cpp
    data/migrations_test.cpp
    data/schema_integrity_test.cpp
    data/backup_test.cpp)
target_link_libraries(est_tests PRIVATE est::core est::data GTest::gtest_main)
est_set_warnings(est_tests)
gtest_discover_tests(est_tests DISCOVERY_MODE PRE_TEST)
