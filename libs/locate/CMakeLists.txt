add_library(est_locate
    src/acoustics.cpp
    src/localize.cpp
    src/calibrate.cpp)
add_library(est::locate ALIAS est_locate)
target_include_directories(est_locate PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(est_locate PUBLIC est::core PRIVATE Eigen3::Eigen)
est_set_warnings(est_locate)
