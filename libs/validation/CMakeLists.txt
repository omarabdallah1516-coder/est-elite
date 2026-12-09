# Accuracy validation: Monte Carlo studies through the production solver (SIMULATION) and
# comparison of recorded shots with reference positions (e.g. a scoring gauge).
add_library(est_validation
    src/accuracy.cpp
    src/reference.cpp
    include/est/validation/accuracy.hpp
    include/est/validation/reference.hpp)
add_library(est::validation ALIAS est_validation)
target_include_directories(est_validation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(est_validation
    PUBLIC est::locate est::scoring est::data
    PRIVATE est::sim est::session est::rules)
est_set_warnings(est_validation)
