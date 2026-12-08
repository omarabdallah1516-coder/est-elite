# Qt-based device I/O: the desktop's link to a target and the simulated target.
add_library(est_device
    src/target_link.cpp
    src/station_service.cpp
    src/simulated_target.cpp
    src/discovery.cpp
    include/est/device/target_link.hpp
    include/est/device/station_service.hpp
    include/est/device/simulated_target.hpp
    include/est/device/discovery.hpp)
add_library(est::device ALIAS est_device)
set_target_properties(est_device PROPERTIES AUTOMOC ON)
target_include_directories(est_device PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(est_device
    PUBLIC est::pipeline est::proto est::sim est::locate Qt6::Core Qt6::Network)
est_set_warnings(est_device)
