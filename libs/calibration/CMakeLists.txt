# Target calibration: fits a target's sensor positions and channel delays from a recorded
# session with independently measured reference positions, and stores the result as an
# append-only profile that sessions record and use.
add_library(est_calibration
    src/profile.cpp
    include/est/calibration/profile.hpp)
add_library(est::calibration ALIAS est_calibration)
target_include_directories(est_calibration PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(est_calibration
    PUBLIC est::data est::locate est::validation
    PRIVATE est::proto est::core nlohmann_json::nlohmann_json)
est_set_warnings(est_calibration)
