# UI-independent application logic exposed to QML (Qt Core only, tested headless).
add_library(est_app
    src/shot_list_model.cpp
    src/station_controller.cpp
    src/competition_controller.cpp
    src/range_controller.cpp
    src/report_export.cpp
    src/report_export.hpp
    src/language.cpp
    include/est/app/language.hpp
    include/est/app/competition_controller.hpp
    include/est/app/range_controller.hpp
    include/est/app/shot_list_model.hpp
    include/est/app/station_controller.hpp)
add_library(est::app ALIAS est_app)
# Translations: {"English source": "translation"}, read at run time from :/i18n/<code>.json.
qt_add_resources(est_app "est_app_i18n"
    PREFIX "/"
    FILES i18n/ar.json)
set_target_properties(est_app PROPERTIES AUTOMOC ON)
target_include_directories(est_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(est_app
    PUBLIC est::device est::session est::pipeline est::calibration Qt6::Core
    PRIVATE est::rules est::reports)
est_set_warnings(est_app)
