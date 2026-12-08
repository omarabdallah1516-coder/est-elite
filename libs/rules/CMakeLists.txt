file(GLOB EST_RULESET_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/rulesets/*.json)
set(EST_RULESETS_CPP ${CMAKE_CURRENT_BINARY_DIR}/generated/builtin_rule_sets.cpp)
est_embed_text_files(${EST_RULESETS_CPP} "est/rules/rule_set.hpp" "est::rules"
                     "builtin_rule_set_files" ${EST_RULESET_FILES})

add_library(est_rules
    src/rule_set.cpp
    ${EST_RULESETS_CPP})
add_library(est::rules ALIAS est_rules)
target_include_directories(est_rules PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(est_rules PUBLIC est::scoring PRIVATE nlohmann_json::nlohmann_json)
est_set_warnings(est_rules)
