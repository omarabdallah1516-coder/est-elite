add_executable(est-simulator main.cpp)
target_link_libraries(est-simulator PRIVATE est::device Qt6::Core Qt6::Network)
est_set_warnings(est-simulator)
target_compile_definitions(est-simulator PRIVATE EST_VERSION="${PROJECT_VERSION}")
