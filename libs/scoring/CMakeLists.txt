add_library(est_scoring
    src/target_spec.cpp
    src/score.cpp
    src/statistics.cpp)
add_library(est::scoring ALIAS est_scoring)
target_include_directories(est_scoring PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(est_scoring PUBLIC est::core)
est_set_warnings(est_scoring)
