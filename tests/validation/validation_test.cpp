#include "est/validation/accuracy.hpp"
#include "est/validation/reference.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <vector>

#include "../data/test_support.hpp"
#include "../locate/layouts.hpp"
#include "est/rules/rule_set.hpp"
#include "est/session/athletes.hpp"
#include "est/session/session.hpp"

using est::validation::ShotComparison;

namespace {

const est::scoring::TargetSpec& target(const char* code) {
    return est::rules::find_builtin(code, "2023.3").target;
}

}  // namespace

TEST(Accuracy, IssfRequirementIsHalfADecimalRing) {
    EXPECT_NEAR(est::validation::issf_accuracy_requirement_mm(target("ISSF_10M_AIR_PISTOL")), 0.40,
                1e-12);
    EXPECT_NEAR(est::validation::issf_accuracy_requirement_mm(target("ISSF_10M_AIR_RIFLE")), 0.125,
                1e-12);
}

TEST(Accuracy, EvaluateCountsErrorsAgreementAndTheDangerousCase) {
    const auto& t = target("ISSF_10M_AIR_PISTOL");
    std::vector<ShotComparison> shots;
    // 1: exact. 2: 0.3 mm off, honest radius. 3: not located.
    // 4: 2.4 mm off with a tiny radius -> wrong decimal, not flagged (dangerous).
    shots.push_back({{10.0, 0.0}, est::locate::Point2{10.0, 0.0}, 0.1});
    shots.push_back({{20.0, 0.0}, est::locate::Point2{20.3, 0.0}, 0.5});
    shots.push_back({{0.0, 0.0}, std::nullopt, 0.0});
    shots.push_back({{30.0, 0.0}, est::locate::Point2{32.4, 0.0}, 0.01});
    const auto r = est::validation::evaluate(t, shots);
    EXPECT_EQ(r.shots, 4);
    EXPECT_EQ(r.located, 3);
    EXPECT_NEAR(r.error_max_mm, 2.4, 1e-9);
    EXPECT_NEAR(r.error_p50_mm, 0.3, 1e-9);
    EXPECT_NEAR(r.uncertainty_coverage, 2.0 / 3.0, 1e-12);
    EXPECT_NEAR(r.wrong_and_unflagged, 1.0 / 3.0, 1e-12);
    EXPECT_FALSE(r.max_within_requirement);
    EXPECT_THROW((void)est::validation::evaluate(t, {}), std::invalid_argument);
}

TEST(Accuracy, CalibrationErrorIsOnlySafeWhenTheSolverIsToldAboutIt) {
    est::validation::StudyConfig c;
    c.true_layout = est::test::square_layout();
    c.timing_sigma_us = 0.1;
    c.sensor_position_error_mm = 0.5;
    c.shots = 1500;
    const auto& t = target("ISSF_10M_AIR_PISTOL");
    const auto blind = est::validation::evaluate(t, est::validation::simulate_study(c));
    EXPECT_LT(blind.uncertainty_coverage, 0.5);   // over-confident
    EXPECT_GT(blind.wrong_and_unflagged, 0.05);   // wrong scores pass unflagged
    c.assumed_model_sigma_mm = 0.4;
    const auto told = est::validation::evaluate(t, est::validation::simulate_study(c));
    EXPECT_GT(told.uncertainty_coverage, 0.9);
    EXPECT_LT(told.wrong_and_unflagged, 0.005);
    // Pure timing noise: the reported radius is calibrated (about 95 %).
    c.sensor_position_error_mm = 0.0;
    c.assumed_model_sigma_mm = 0.0;
    const auto timing = est::validation::evaluate(t, est::validation::simulate_study(c));
    EXPECT_NEAR(timing.uncertainty_coverage, 0.95, 0.02);
    EXPECT_EQ(timing.wrong_and_unflagged, 0.0);
}

TEST(Reference, ParsesStrictCsv) {
    const auto r = est::validation::parse_reference_csv(
        "\xEF\xBB\xBFshot,x_mm,y_mm\r\n1,0.5,-1.25\r\n\r\n2,10,3\n");
    ASSERT_EQ(r.size(), 2u);
    EXPECT_EQ(r[0].shot_number, 1);
    EXPECT_DOUBLE_EQ(r[0].position.y_mm, -1.25);
    using est::validation::parse_reference_csv;
    EXPECT_THROW((void)parse_reference_csv("x,y\n1,2\n"), std::invalid_argument);
    EXPECT_THROW((void)parse_reference_csv("shot,x_mm,y_mm\n1,0,0\n1,2,2\n"),
                 std::invalid_argument);
    EXPECT_THROW((void)parse_reference_csv("shot,x_mm,y_mm\n1,0;5,0\n"), std::invalid_argument);
    EXPECT_THROW((void)parse_reference_csv("shot,x_mm,y_mm\n1,0,0,7\n"), std::invalid_argument);
    EXPECT_THROW((void)parse_reference_csv("shot,x_mm,y_mm\n"), std::invalid_argument);
    EXPECT_THROW((void)parse_reference_csv("shot,x_mm,y_mm\n0,1,1\n"), std::invalid_argument);
}

TEST(Reference, ComparesTheTargetsOwnPositionsWithTheReference) {
    est::test::TempDir dir;
    auto db = est::data::Database::open((dir.path() / "est.db").string());
    est::session::Athlete a;
    a.first_name = "A";
    a.last_name = "B";
    est::session::NewSession n;
    n.athlete_id = est::session::create_athlete(db, a, "d");
    n.kind = est::session::SessionKind::Training;
    n.data_source = est::core::DataSource::TestFixture;
    n.rule_set_code = "ISSF_10M_AIR_PISTOL";
    n.rule_set_version = "2023.3";
    const auto id = est::session::create_session(db, n, "d");
    (void)est::session::apply_event(db, id, est::session::SessionEvent::Start, "d");
    for (int k = 1; k <= 2; ++k) {
        est::data::Statement s(db.connection(),
                               "INSERT INTO shots(session_id, is_sighter, shot_number, "
                               "series_number, x_mm, y_mm, decimal_tenths, integer_score, "
                               "inner_ten, uncertainty_mm, shot_at, data_source, "
                               "validation_status) VALUES (?, 0, ?, 1, ?, 0, 100, 10, 0, 0.3, "
                               "'2026-12-08T10:00:00.000000Z', 'TEST_FIXTURE', 'VALID')");
        s.bind(1, id).bind(2, static_cast<std::int64_t>(k)).bind(3, 1.0 * k).run();
    }
    const auto cmp = est::validation::compare_session(
        db, id, {{1, {1.1, 0.0}}, {2, {2.0, 0.0}}, {3, {0.0, 0.0}}});
    EXPECT_EQ(cmp.data_source, "TEST_FIXTURE");
    ASSERT_EQ(cmp.shots.size(), 3u);
    EXPECT_EQ(cmp.missing_shots, std::vector<int>{3});
    ASSERT_TRUE(cmp.shots[0].measured.has_value());
    EXPECT_DOUBLE_EQ(cmp.shots[0].measured->x_mm, 1.0);
    EXPECT_DOUBLE_EQ(cmp.shots[0].reported_uncertainty_95_mm, 0.3);
    const auto r = est::validation::evaluate(*cmp.target, cmp.shots);
    EXPECT_EQ(r.located, 2);
    EXPECT_NEAR(r.error_max_mm, 0.1, 1e-9);
}
