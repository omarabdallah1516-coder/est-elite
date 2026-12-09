# Reports: one table model rendered as CSV, Excel (.xlsx) and PDF, so the numbers agree
# across formats. PDF uses Qt Gui (QPdfWriter).
add_library(est_reports
    src/table.cpp
    src/csv.cpp
    src/xlsx.cpp
    src/report_data.cpp
    src/pdf.cpp)
add_library(est::reports ALIAS est_reports)
target_include_directories(est_reports PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(est_reports
    PUBLIC est::session est::scoring Qt6::Gui
    PRIVATE est::rules est::proto est::calibration)
est_set_warnings(est_reports)
