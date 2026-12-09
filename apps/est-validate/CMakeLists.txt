add_executable(est-validate main.cpp)
target_link_libraries(est-validate PRIVATE est::validation est::rules est::data)
est_set_warnings(est-validate)
