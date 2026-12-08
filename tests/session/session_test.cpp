#include "est/session/session.hpp"

#include <gtest/gtest.h>

#include "../data/test_support.hpp"
#include "est/rules/rule_set.hpp"
#include "est/scoring/score.hpp"
#include "est/session/athletes.hpp"

using est::session::SessionError;
using est::session::SessionEvent;
using est::session::SessionKind;
using est::session::SessionState;
using est::session::ValidationError;

namespace {

class SessionTest : public ::testing::Test {
protected:
    void SetUp() override {
        db_.emplace(est::data::Database::open((dir_.path() / "est.db").string()));
        est::session::Athlete a;
        a.first_name = "Mona";
        a.last_name = "Hassan";
        athlete_ = est::session::create_athlete(*db_, a, "tester");
    }

    est::session::NewSession pistol(SessionKind kind = SessionKind::Training) {
        est::session::NewSession n;
        n.athlete_id = athlete_;
        n.kind = kind;
        n.data_source = est::core::DataSource::TestFixture;
        n.rule_set_code = "ISSF_10M_AIR_PISTOL";
        n.rule_set_version = "2023.2";
        return n;
    }

    /// Records a VALID fixture shot (sighter or match) at (x, y), scored by the engine.
    void shoot(std::int64_t session, double x, double y, bool sighter = false) {
        auto& c = db_->connection();
        const auto& spec = est::rules::find_builtin("ISSF_10M_AIR_PISTOL", "2023.2").target;
        const auto score = est::scoring::score_shot(spec, x, y);
        est::data::Statement next(c,
                                  "SELECT COALESCE(MAX(shot_number), 0) + 1 FROM shots "
                                  "WHERE session_id = ? AND is_sighter = ?");
        next.bind(1, session).bind(2, static_cast<std::int64_t>(sighter));
        next.step();
        const auto number = next.column_int64(0);
        est::data::Statement s(c,
                               "INSERT INTO shots(session_id, is_sighter, shot_number, "
                               "series_number, x_mm, y_mm, decimal_tenths, integer_score, "
                               "inner_ten, shot_at, data_source, validation_status) VALUES "
                               "(?, ?, ?, ?, ?, ?, ?, ?, ?, '2026-12-08T10:00:00.000000Z', "
                               "'TEST_FIXTURE', 'VALID')");
        s.bind(1, session)
            .bind(2, static_cast<std::int64_t>(sighter))
            .bind(3, number)
            .bind(4, sighter ? 1 : (number - 1) / 10 + 1)
            .bind(5, x)
            .bind(6, y)
            .bind(7, static_cast<std::int64_t>(score.decimal_tenths))
            .bind(8, static_cast<std::int64_t>(score.integer_score))
            .bind(9, static_cast<std::int64_t>(score.inner_ten))
            .run();
    }

    std::int64_t audit_rows(std::string_view action) {
        est::data::Statement s(db_->connection(), "SELECT COUNT(*) FROM audit_log WHERE action = ?");
        s.bind(1, action);
        s.step();
        return s.column_int64(0);
    }

    est::test::TempDir dir_;
    std::optional<est::data::Database> db_;
    std::int64_t athlete_ = 0;
};

}  // namespace

TEST(SessionStateMachine, TransitionTableIsExactlyAsSpecified) {
    using S = SessionState;
    using E = SessionEvent;
    const S states[] = {S::Preparation, S::Running, S::Paused, S::Completed, S::Aborted};
    const E events[] = {E::Start, E::Pause, E::Resume, E::Complete, E::Abort};
    int allowed = 0;
    for (S from : states) {
        for (E ev : events) {
            const auto to = est::session::next_state(from, ev);
            allowed += to ? 1 : 0;
        }
    }
    EXPECT_EQ(allowed, 8);  // the 8 arrows of the diagram, nothing else
    EXPECT_EQ(est::session::next_state(S::Preparation, E::Start), S::Running);
    EXPECT_EQ(est::session::next_state(S::Running, E::Pause), S::Paused);
    EXPECT_EQ(est::session::next_state(S::Paused, E::Resume), S::Running);
    EXPECT_EQ(est::session::next_state(S::Running, E::Complete), S::Completed);
    EXPECT_EQ(est::session::next_state(S::Paused, E::Complete), S::Completed);
    EXPECT_EQ(est::session::next_state(S::Preparation, E::Abort), S::Aborted);
    EXPECT_EQ(est::session::next_state(S::Running, E::Abort), S::Aborted);
    EXPECT_EQ(est::session::next_state(S::Paused, E::Abort), S::Aborted);
    EXPECT_FALSE(est::session::next_state(S::Preparation, E::Complete));
    EXPECT_FALSE(est::session::next_state(S::Completed, E::Abort));
}

TEST(SessionStateMachine, NamesRoundTrip) {
    for (auto s : {SessionState::Preparation, SessionState::Running, SessionState::Paused,
                   SessionState::Completed, SessionState::Aborted}) {
        EXPECT_EQ(est::session::session_state_from_string(est::session::to_string(s)), s);
    }
    for (auto k : {SessionKind::Training, SessionKind::Qualification, SessionKind::Final,
                   SessionKind::Custom}) {
        EXPECT_EQ(est::session::session_kind_from_string(est::session::to_string(k)), k);
    }
    EXPECT_FALSE(est::session::session_state_from_string("running"));
}

TEST_F(SessionTest, CreateStoresRuleSetOnceAndStartsInPreparation) {
    const auto a = est::session::create_session(*db_, pistol(), "tester");
    const auto b = est::session::create_session(*db_, pistol(), "tester");
    const auto info = est::session::get_session(*db_, a);
    EXPECT_EQ(info.state, SessionState::Preparation);
    EXPECT_EQ(info.discipline, est::scoring::Discipline::AirPistol10m);
    EXPECT_EQ(info.rule_set_code, "ISSF_10M_AIR_PISTOL");
    EXPECT_EQ(info.data_source, est::core::DataSource::TestFixture);
    EXPECT_FALSE(info.started_at.has_value());
    EXPECT_NE(a, b);
    EXPECT_EQ(est::test::count_rows(db_->connection(), "rule_sets"), 1);

    est::data::Statement s(db_->connection(), "SELECT verified, content_json FROM rule_sets");
    ASSERT_TRUE(s.step());
    EXPECT_EQ(s.column_int64(0), 0);  // still unverified, and stored as such
    EXPECT_EQ(s.column_text(1),
              est::rules::builtin_rule_set_text("ISSF_10M_AIR_PISTOL", "2023.2"));
    EXPECT_EQ(audit_rows("CREATE"), 3);  // athlete + two sessions
}

TEST_F(SessionTest, CreateRejectsBadInput) {
    auto n = pistol();
    n.athlete_id = 9999;
    EXPECT_THROW((void)est::session::create_session(*db_, n, "t"), SessionError);
    n = pistol();
    n.rule_set_version = "1999";
    EXPECT_THROW((void)est::session::create_session(*db_, n, "t"), SessionError);
    n = pistol();
    n.planned_shots = 0;
    EXPECT_THROW((void)est::session::create_session(*db_, n, "t"), SessionError);
    EXPECT_EQ(est::test::count_rows(db_->connection(), "sessions"), 0);
}

TEST_F(SessionTest, ChangedRuleSetTextUnderSameVersionIsRefused) {
    (void)est::session::create_session(*db_, pistol(), "tester");
    // Simulate a stored copy that no longer matches the built-in file (rule_sets has no
    // immutability trigger; this guard is the application's).
    est::data::Statement tamper(db_->connection(),
                                "UPDATE rule_sets SET content_json = '{\"changed\":true}'");
    tamper.run();
    EXPECT_THROW((void)est::session::create_session(*db_, pistol(), "tester"), SessionError);
}

TEST_F(SessionTest, LifecycleSetsTimesAndAuditsEveryStep) {
    const auto id = est::session::create_session(*db_, pistol(), "officer");
    auto info = est::session::apply_event(*db_, id, SessionEvent::Start, "officer");
    EXPECT_EQ(info.state, SessionState::Running);
    ASSERT_TRUE(info.started_at.has_value());
    const auto started = *info.started_at;
    info = est::session::apply_event(*db_, id, SessionEvent::Pause, "officer");
    info = est::session::apply_event(*db_, id, SessionEvent::Resume, "officer");
    EXPECT_EQ(info.started_at, started);  // resume does not restart the clock
    EXPECT_FALSE(info.ended_at.has_value());
    info = est::session::apply_event(*db_, id, SessionEvent::Complete, "officer");
    EXPECT_EQ(info.state, SessionState::Completed);
    EXPECT_TRUE(info.ended_at.has_value());
    EXPECT_EQ(audit_rows("START") + audit_rows("PAUSE") + audit_rows("RESUME") +
                  audit_rows("COMPLETE"),
              4);
    EXPECT_THROW((void)est::session::apply_event(*db_, id, SessionEvent::Start, "officer"),
                 SessionError);
}

TEST_F(SessionTest, AbortNeedsReasonAndIsFinal) {
    const auto id = est::session::create_session(*db_, pistol(), "officer");
    EXPECT_THROW((void)est::session::apply_event(*db_, id, SessionEvent::Abort, "officer"),
                 SessionError);
    const auto info =
        est::session::apply_event(*db_, id, SessionEvent::Abort, "officer", "target fault");
    EXPECT_EQ(info.state, SessionState::Aborted);
    EXPECT_THROW((void)est::session::apply_event(*db_, id, SessionEvent::Resume, "officer"),
                 SessionError);
    est::data::Statement s(db_->connection(),
                           "SELECT details_json FROM audit_log WHERE action = 'ABORT'");
    ASSERT_TRUE(s.step());
    EXPECT_NE(s.column_text(0).find("target fault"), std::string::npos);
}

TEST_F(SessionTest, InvalidTransitionChangesNothing) {
    const auto id = est::session::create_session(*db_, pistol(), "officer");
    EXPECT_THROW((void)est::session::apply_event(*db_, id, SessionEvent::Pause, "officer"),
                 SessionError);
    EXPECT_EQ(est::session::get_session(*db_, id).state, SessionState::Preparation);
    EXPECT_EQ(audit_rows("PAUSE"), 0);
}

TEST_F(SessionTest, SightersStopAfterFirstMatchShotInQualificationOnly) {
    const auto q = est::session::create_session(*db_, pistol(SessionKind::Qualification), "t");
    const auto t = est::session::create_session(*db_, pistol(SessionKind::Training), "t");
    for (auto id : {q, t}) {
        (void)est::session::apply_event(*db_, id, SessionEvent::Start, "t");
        EXPECT_TRUE(est::session::sighters_allowed(*db_, id));
        shoot(id, 1.0, 1.0, /*sighter=*/true);
        EXPECT_TRUE(est::session::sighters_allowed(*db_, id));
        shoot(id, 1.0, 1.0);
    }
    EXPECT_FALSE(est::session::sighters_allowed(*db_, q));
    EXPECT_TRUE(est::session::sighters_allowed(*db_, t));
    (void)est::session::apply_event(*db_, t, SessionEvent::Complete, "t");
    EXPECT_FALSE(est::session::sighters_allowed(*db_, t));
}

TEST_F(SessionTest, SummaryCountsOnlyScoredMatchShots) {
    auto n = pistol();
    n.planned_shots = 12;
    const auto id = est::session::create_session(*db_, n, "t");
    (void)est::session::apply_event(*db_, id, SessionEvent::Start, "t");
    shoot(id, 0.0, 0.0, true);  // sighter 10.9: not in totals
    int expected_tenths = 0;
    int expected_integer = 0;
    const auto& spec = est::rules::find_builtin("ISSF_10M_AIR_PISTOL", "2023.2").target;
    for (int i = 0; i < 12; ++i) {
        const double x = i * 3.0;
        shoot(id, x, 0.0);
        const auto sc = est::scoring::score_shot(spec, x, 0.0);
        expected_tenths += sc.decimal_tenths;
        expected_integer += sc.integer_score;
    }
    // An INVALID match shot is on record but never counted.
    est::data::Statement inv(db_->connection(),
                             "INSERT INTO shots(session_id, is_sighter, shot_number, "
                             "series_number, shot_at, data_source, validation_status, "
                             "status_reason) VALUES (?, 0, 13, 2, '2026-12-08T10:00:00.000000Z', "
                             "'TEST_FIXTURE', 'INVALID', 'localization: TOO_FEW_CHANNELS')");
    inv.bind(1, id).run();

    const auto sum = est::session::summarize(*db_, id);
    EXPECT_EQ(sum.sighters, 1);
    EXPECT_EQ(sum.match_shots, 13);
    EXPECT_EQ(sum.scored_shots, 12);
    EXPECT_EQ(sum.invalid_shots, 1);
    EXPECT_EQ(sum.decimal_tenths, expected_tenths);
    EXPECT_EQ(sum.integer_total, expected_integer);
    ASSERT_EQ(sum.series.size(), 2u);
    EXPECT_EQ(sum.series[0].shots, 10);
    EXPECT_EQ(sum.series[1].shots, 2);
    EXPECT_EQ(sum.series[0].decimal_tenths + sum.series[1].decimal_tenths, expected_tenths);
    EXPECT_TRUE(sum.planned_reached);
    EXPECT_GE(sum.inner_tens, 1);  // (0,0) and (3,0) are inside the 5.0 mm inner ten
}

TEST_F(SessionTest, AthletesAreValidatedSearchedAndAudited) {
    est::session::Athlete a;
    a.first_name = "  Omar ";
    a.last_name = "Abdallah";
    a.code = "EGY-001";
    a.discipline = est::scoring::Discipline::AirPistol10m;
    const auto id = est::session::create_athlete(*db_, a, "t");
    const auto stored = est::session::find_athlete(*db_, id);
    ASSERT_TRUE(stored.has_value());
    EXPECT_EQ(stored->first_name, "Omar");  // trimmed
    EXPECT_EQ(stored->discipline, est::scoring::Discipline::AirPistol10m);

    est::session::Athlete dup;
    dup.first_name = "X";
    dup.last_name = "Y";
    dup.code = "EGY-001";
    EXPECT_THROW((void)est::session::create_athlete(*db_, dup, "t"), ValidationError);
    est::session::Athlete empty;
    empty.first_name = "  ";
    empty.last_name = "Z";
    EXPECT_THROW((void)est::session::create_athlete(*db_, empty, "t"), ValidationError);

    EXPECT_EQ(est::session::list_athletes(*db_).size(), 2u);  // + Mona from SetUp
    EXPECT_EQ(est::session::list_athletes(*db_, "abd").size(), 1u);
    EXPECT_EQ(est::session::list_athletes(*db_, "egy").size(), 1u);
    EXPECT_EQ(est::session::list_athletes(*db_, "HAS").front().first_name, "Mona");
    EXPECT_TRUE(est::session::list_athletes(*db_, "zzz").empty());

    auto changed = *stored;
    changed.category = "Junior";
    est::session::update_athlete(*db_, changed, "t");
    EXPECT_EQ(est::session::find_athlete(*db_, id)->category, "Junior");
    changed.id = 4242;
    EXPECT_THROW(est::session::update_athlete(*db_, changed, "t"), ValidationError);
    EXPECT_EQ(audit_rows("UPDATE"), 1);
}
