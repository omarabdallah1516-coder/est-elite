add_library(est_core
    src/data_source.cpp
    src/time.cpp)
add_library(est::core ALIAS est_core)
target_include_directories(est_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(est_core PUBLIC cxx_std_20)
est_set_warnings(est_core)
