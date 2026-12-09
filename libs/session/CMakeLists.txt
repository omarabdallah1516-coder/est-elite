add_library(est_session
    src/athletes.cpp
    src/session.cpp
    src/corrections.cpp
    src/competition.cpp
    src/final.cpp)
add_library(est::session ALIAS est_session)
target_include_directories(est_session PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(est_session
    PUBLIC est::data est::scoring est::core
    PRIVATE est::rules nlohmann_json::nlohmann_json)
est_set_warnings(est_session)
