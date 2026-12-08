#include "est/rules/rule_set.hpp"

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "est/scoring/target_spec.hpp"

using est::rules::parse_rule_set;
using est::rules::RuleSetError;
using nlohmann::json;

namespace {

json valid_pistol() {
    return json::parse(est::rules::builtin_rule_set_files().front().text);
}

void expect_invalid(const json& doc, const std::string& fragment) {
    try {
        (void)parse_rule_set(doc.dump());
        FAIL() << "accepted an invalid rule set; expected error containing: " << fragment;
    } catch (const RuleSetError& e) {
        EXPECT_NE(std::string(e.what()).find(fragment), std::string::npos) << e.what();
    }
}

}  // namespace

TEST(RuleSets, BuiltinsLoadAndCiteSources) {
    const auto& sets = est::rules::builtin_rule_sets();
    ASSERT_EQ(sets.size(), 2U);
    for (const auto& set : sets) {
        EXPECT_FALSE(set.target.citations.empty());
        EXPECT_EQ(set.target.rings.size(), 10U);
        // Nothing is verified against the current rules yet; the files must say so.
        EXPECT_FALSE(set.target.verified);
        EXPECT_FALSE(set.open_questions.empty());
    }
}

TEST(RuleSets, PistolGeometryMatchesRuleText) {
    const auto& spec = est::rules::find_builtin("ISSF_10M_AIR_PISTOL", "2023.2").target;
    EXPECT_EQ(spec.discipline, est::scoring::Discipline::AirPistol10m);
    EXPECT_DOUBLE_EQ(spec.rings.front().diameter_mm, 11.5);
    EXPECT_DOUBLE_EQ(spec.rings.back().diameter_mm, 155.5);
    EXPECT_DOUBLE_EQ(est::scoring::scoring_radius_mm(spec, 10), 8.0);
    EXPECT_DOUBLE_EQ(est::scoring::scoring_radius_mm(spec, 1), 80.0);
}

TEST(RuleSets, RifleGeometryMatchesRuleText) {
    const auto& spec = est::rules::find_builtin("ISSF_10M_AIR_RIFLE", "2023.2").target;
    EXPECT_DOUBLE_EQ(est::scoring::scoring_radius_mm(spec, 10), 2.5);
    EXPECT_DOUBLE_EQ(est::scoring::scoring_radius_mm(spec, 1), 25.0);
    EXPECT_EQ(spec.inner_ten.method, est::scoring::InnerTenMethod::CoverDot);
}

TEST(RuleSets, UnknownRuleSetIsAnError) {
    EXPECT_THROW((void)est::rules::find_builtin("ISSF_10M_AIR_PISTOL", "1999"), RuleSetError);
}

TEST(RuleSets, RejectsMalformedDocuments) {
    EXPECT_THROW((void)parse_rule_set("{not json"), RuleSetError);

    json doc = valid_pistol();
    doc["surprise"] = 1;
    expect_invalid(doc, "unknown field");

    doc = valid_pistol();
    doc.erase("sources");
    expect_invalid(doc, "missing field 'sources'");

    doc = valid_pistol();
    doc["verified"] = true;
    expect_invalid(doc, "open questions");

    doc = valid_pistol();
    doc["rings_mm"].erase("5");
    expect_invalid(doc, "exactly 10 rings");

    doc = valid_pistol();
    doc["rings_mm"]["9"] = 10.0;
    expect_invalid(doc, "must be larger");

    doc = valid_pistol();
    doc["boundary_rule"] = "TOUCH_SCORES_LOWER";
    expect_invalid(doc, "boundary_rule");

    doc = valid_pistol();
    doc["inner_ten"]["method"] = "GUESS";
    expect_invalid(doc, "inner_ten method");

    doc = valid_pistol();
    doc["projectile_diameter_mm"] = 5.0;  // 10 ring span no longer equals ring width
    expect_invalid(doc, "unsupported geometry");

    doc = valid_pistol();
    doc["max_decimal"] = 10.95;
    expect_invalid(doc, "one decimal place");
}
