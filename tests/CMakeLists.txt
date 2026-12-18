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
    data/backup_test.cpp
    scoring/score_test.cpp
    scoring/reference_dataset_test.cpp
    scoring/property_test.cpp
    scoring/statistics_test.cpp
    rules/rule_set_test.cpp
    locate/localize_test.cpp
    locate/calibrate_test.cpp
    sim/acoustic_model_test.cpp
    proto/proto_test.cpp
    pipeline/ingest_test.cpp
    session/session_test.cpp
    session/corrections_test.cpp
    session/final_test.cpp
    validation/validation_test.cpp
    calibration/calibration_test.cpp
    session/competition_test.cpp)
target_link_libraries(est_tests PRIVATE
    est::core est::data est::scoring est::rules est::locate est::sim est::proto est::pipeline est::session est::validation est::calibration
    nlohmann_json::nlohmann_json GTest::gtest_main)
target_include_directories(est_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/scoring)
target_compile_definitions(est_tests PRIVATE
    EST_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/reference")
est_set_warnings(est_tests)
gtest_discover_tests(est_tests DISCOVERY_MODE PRE_TEST)

# Device I/O over real localhost sockets; needs its own main() for QCoreApplication.
add_executable(est_device_tests
    device/device_test.cpp
    app/station_controller_test.cpp
    app/range_controller_test.cpp
    app/language_test.cpp
    data/test_support.cpp)
target_link_libraries(est_device_tests PRIVATE est::device est::app est::rules Qt6::Gui GTest::gtest)
# The translation test reads the QML and application sources for their marked strings.
target_compile_definitions(est_device_tests PRIVATE EST_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
est_set_warnings(est_device_tests)
gtest_discover_tests(est_device_tests DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 60)

# The real QML UI, loaded offscreen and driven through its controls.
add_executable(est_qml_tests
    app/qml_ui_test.cpp
    data/test_support.cpp)
qt_add_resources(est_qml_tests "est_qml_tests_qml"
    PREFIX "/"
    BASE ${PROJECT_SOURCE_DIR}/apps/est-desktop
    FILES ${PROJECT_SOURCE_DIR}/apps/est-desktop/qml/Main.qml
          ${PROJECT_SOURCE_DIR}/apps/est-desktop/qml/TargetView.qml
          ${PROJECT_SOURCE_DIR}/apps/est-desktop/qml/StationPanel.qml
          ${PROJECT_SOURCE_DIR}/apps/est-desktop/qml/CorrectionDialog.qml
          ${PROJECT_SOURCE_DIR}/apps/est-desktop/qml/CompetitionPage.qml
          ${PROJECT_SOURCE_DIR}/apps/est-desktop/qml/ResultsPage.qml
          ${PROJECT_SOURCE_DIR}/apps/est-desktop/qml/FinalResults.qml
          ${PROJECT_SOURCE_DIR}/apps/est-desktop/qml/Terms.js)
target_link_libraries(est_qml_tests PRIVATE est::app Qt6::Gui Qt6::Qml Qt6::Quick GTest::gtest)
est_set_warnings(est_qml_tests)
gtest_discover_tests(est_qml_tests DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 60
    ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/app/lsan_qtquick.supp")

# Reports (CSV, Excel, PDF); needs a QGuiApplication for PDF fonts.
add_executable(est_report_tests
    reports/reports_test.cpp
    data/test_support.cpp)
target_link_libraries(est_report_tests PRIVATE est::reports est::session est::rules est::proto
    Qt6::Gui GTest::gtest)
est_set_warnings(est_report_tests)
gtest_discover_tests(est_report_tests DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 60)

# Command-line tools: usage errors and an empty database.
add_test(NAME Cli.EstCalibrateUsage COMMAND est-calibrate)
set_tests_properties(Cli.EstCalibrateUsage PROPERTIES WILL_FAIL TRUE)
add_test(NAME Cli.EstCalibrateListsAnEmptyDatabase
         COMMAND est-calibrate list --database ${CMAKE_CURRENT_BINARY_DIR}/cli-empty.db)
set_tests_properties(Cli.EstCalibrateListsAnEmptyDatabase PROPERTIES
                     PASS_REGULAR_EXPRESSION "No calibration profiles")
