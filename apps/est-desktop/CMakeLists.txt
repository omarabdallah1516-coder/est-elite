qt_add_executable(est-desktop WIN32 main.cpp)
qt_add_resources(est-desktop "est_desktop_qml"
    PREFIX "/"
    FILES qml/Main.qml qml/TargetView.qml qml/StationPanel.qml qml/CorrectionDialog.qml
          qml/CompetitionPage.qml qml/ResultsPage.qml qml/FinalResults.qml
          qml/Terms.js)
target_link_libraries(est-desktop PRIVATE est::app Qt6::Gui Qt6::Qml Qt6::Quick)
est_set_warnings(est-desktop)
target_compile_definitions(est-desktop PRIVATE EST_VERSION="${PROJECT_VERSION}")
