add_executable(est-calibrate main.cpp)
target_link_libraries(est-calibrate PRIVATE est::calibration est::rules est::validation Qt6::Core)
est_set_warnings(est-calibrate)
