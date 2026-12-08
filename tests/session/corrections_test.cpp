#include "est/session/corrections.hpp"

#include <gtest/gtest.h>

#include "../data/test_support.hpp"
#include "est/rules/rule_set.hpp"
#include "est/scoring/score.hpp"
#include "est/session/athletes.hpp"
#include "est/session/session.hpp"

using est::session::CorrectionAction;
using est::session::CorrectionRequest;
using est::session::SessionError;

namespace {

class CorrectionTest : public ::testing::Test {
protected:
    void SetUp() override {
        db_.emplace(est::data::Database::open((dir_.path() / "est.db").string()));
        est::session::Athlete a;
        a.first_name = "Ali";
        a.last_name = "Saad";
        const auto athlete = est::session::create_athlete(*db_, a, "t");
        est::session::NewSession n;
        n.athlete_id = athlete;
        n.data_source = est::core::DataSource::TestFixture;
        n.rule_set_code = "ISSF_10M_AIR_PISTOL";
        n.rule_set_version = "2023.2";
        session_ = est::session::create_session(*db_, n, "t");
        (void)est::session::apply_event(*db_, session_, est::session::SessionEvent::Start, "t");
    }

    const est::scoring::TargetSpec& spec() {
        return est::rules::find_builtin("ISSF_10M_AIR_PISTOL", "2023.2").target;
    }

    /// A match shot with the given stored status; scored at (x, y) unless INVALID.
    std::int64_t shot(int number, std::optional<std::pair<double, double>> pos,
                      const char* status, const char* reason = nullptr) {
        est::data::Statement s(db_->connection(),
                               "INSERT INTO shots(session_id, is_sighter, shot_number, "
                               "series_number, x_mm, y_mm, decimal_tenths, integer_score, "
                               "inner_ten, shot_at, data_source, validation_status, "
                               "status_reason) VALUES (?, 0, ?, 1, ?, ?, ?, ?, ?, "
                               "'2026-12-08T10:00:00.000000Z', 'TEST_FIXTURE', ?, ?)");
        s.bind(1, session_).bind(2, static_cast<std::int64_t>(number));
        if (pos) {
            s.bind(3, pos->first).bind(4, pos->second);
        } else {
            s.bind_null(3).bind_null(4);
        }
        if (pos && std::string(status) != "INVALID") {
            const auto sc = est::scoring::score_shot(spec(), pos->first, pos->second);
            s.bind(5, static_cast<std::int64_t>(sc.decimal_tenths))
                .bind(6, static_cast<std::int64_t>(sc.integer_score))
                .bind(7, static_cast<std::int64_t>(sc.inner_ten));
        } else {
            s.bind_null(5).bind_null(6).bind_null(7);
        }
        s.bind(8, std::string_view(status));
        if (reason) {
            s.bind(9, std::string_view(reason));
        } else {
            s.bind_null(9);
        }
        s.run();
        return db_->connection().last_insert_rowid();
    }

    CorrectionRequest request(std::int64_t id, CorrectionAction action) {
        CorrectionRequest r;
        r.shot_id = id;
        r.action = action;
        r.operator_name = "Chief Range Officer";
        r.reason = "jury decision 1";
        return r;
    }

    est::test::TempDir dir_;
    std::optional<est::data::Database> db_;
    std::int64_t session_ = 0;
};

}  // namespace

TEST_F(CorrectionTest, RescoreChangesTotalsButNeverTheOriginalShot) {
    const auto a = shot(1, std::pair{0.0, 0.0}, "VALID");        // 10.9
    shot(2, std::pair{10.0, 0.0}, "VALID");                       // 9.7
    const auto before = est::session::summarize(*db_, session_);
    EXPECT_EQ(before.decimal_tenths, 109 + 97);

    auto r = request(a, CorrectionAction::RescoreAtPosition);
    r.x_mm = 20.0;
    r.y_mm = 0.0;
    (void)est::session::correct_shot(*db_, r);
    const int rescored = est::scoring::score_shot(spec(), 20.0, 0.0).decimal_tenths;
    const auto after = est::session::summarize(*db_, session_);
    EXPECT_EQ(after.decimal_tenths, rescored + 97);
    EXPECT_EQ(after.inner_tens, 0);

    // The stored shot is untouched (shots are immutable by trigger as well).
    est::data::Statement s(db_->connection(), "SELECT decimal_tenths, x_mm FROM shots WHERE id = ?");
    s.bind(1, a);
    ASSERT_TRUE(s.step());
    EXPECT_EQ(s.column_int64(0), 109);
    EXPECT_DOUBLE_EQ(s.column_double(1), 0.0);

    const auto eff = est::session::effective_shots(*db_, session_);
    EXPECT_EQ(eff[0].correction_count, 1);
    EXPECT_EQ(eff[0].reason, "jury decision 1");
}

TEST_F(CorrectionTest, MarkInvalidRemovesTheShotFromTotals) {
    shot(1, std::pair{0.0, 0.0}, "VALID");
    const auto b = shot(2, std::pair{5.0, 0.0}, "VALID");
    (void)est::session::correct_shot(*db_, request(b, CorrectionAction::MarkInvalid));
    const auto sum = est::session::summarize(*db_, session_);
    EXPECT_EQ(sum.scored_shots, 1);
    EXPECT_EQ(sum.invalid_shots, 1);
    EXPECT_EQ(sum.decimal_tenths, 109);
    const auto eff = est::session::effective_shots(*db_, session_);
    EXPECT_TRUE(eff[1].x_mm.has_value());  // position kept for the record
    EXPECT_FALSE(eff[1].decimal_tenths.has_value());
}

TEST_F(CorrectionTest, AcceptScoresAPausedShotAtItsPosition) {
    const auto p = shot(1, std::pair{3.0, 4.0}, "INVALID", "fired while the session was PAUSED");
    EXPECT_EQ(est::session::summarize(*db_, session_).scored_shots, 0);
    (void)est::session::correct_shot(*db_, request(p, CorrectionAction::Accept));
    const auto sum = est::session::summarize(*db_, session_);
    EXPECT_EQ(sum.scored_shots, 1);
    EXPECT_EQ(sum.decimal_tenths, est::scoring::score_shot(spec(), 3.0, 4.0).decimal_tenths);
}

TEST_F(CorrectionTest, LatestCorrectionWinsAndHistoryIsKept) {
    const auto a = shot(1, std::pair{0.0, 0.0}, "BOUNDARY_UNCERTAIN");
    (void)est::session::correct_shot(*db_, request(a, CorrectionAction::MarkInvalid));
    auto second = request(a, CorrectionAction::Accept);
    second.reason = "protest upheld";
    (void)est::session::correct_shot(*db_, second);
    const auto sum = est::session::summarize(*db_, session_);
    EXPECT_EQ(sum.scored_shots, 1);
    EXPECT_EQ(sum.boundary_uncertain, 0);  // accepted shots are VALID
    const auto history = est::session::correction_history(*db_, a);
    ASSERT_EQ(history.size(), 2u);
    EXPECT_EQ(history[0].new_status, "INVALID");
    EXPECT_EQ(history[1].new_status, "VALID");
    EXPECT_EQ(history[1].reason, "protest upheld");
    est::data::Statement audit(db_->connection(),
                               "SELECT COUNT(*) FROM audit_log WHERE action = 'CORRECT_SHOT'");
    audit.step();
    EXPECT_EQ(audit.column_int64(0), 2);
}

TEST_F(CorrectionTest, BadRequestsAreRefusedAndWriteNothing) {
    const auto unlocated = shot(1, std::nullopt, "INVALID", "localization: TOO_FEW_CHANNELS");
    EXPECT_THROW((void)est::session::correct_shot(*db_, request(unlocated, CorrectionAction::Accept)),
                 SessionError);  // nothing to accept: no position
    EXPECT_THROW((void)est::session::correct_shot(
                     *db_, request(unlocated, CorrectionAction::RescoreAtPosition)),
                 SessionError);  // position missing
    auto no_reason = request(unlocated, CorrectionAction::MarkInvalid);
    no_reason.reason.clear();
    EXPECT_THROW((void)est::session::correct_shot(*db_, no_reason), SessionError);
    EXPECT_THROW((void)est::session::correct_shot(*db_, request(9999, CorrectionAction::MarkInvalid)),
                 SessionError);
    EXPECT_EQ(est::test::count_rows(db_->connection(), "shot_corrections"), 0);

    // With a referee-measured position the unlocated shot can be scored.
    auto rescore = request(unlocated, CorrectionAction::RescoreAtPosition);
    rescore.x_mm = 1.0;
    rescore.y_mm = -1.0;
    (void)est::session::correct_shot(*db_, rescore);
    EXPECT_EQ(est::session::summarize(*db_, session_).scored_shots, 1);
}

TEST_F(CorrectionTest, CorrectionsAreAppendOnly) {
    const auto a = shot(1, std::pair{0.0, 0.0}, "VALID");
    (void)est::session::correct_shot(*db_, request(a, CorrectionAction::MarkInvalid));
    est::data::Statement upd(db_->connection(), "UPDATE shot_corrections SET reason = 'x'");
    EXPECT_THROW(upd.run(), est::data::SqliteError);
    est::data::Statement del(db_->connection(), "DELETE FROM shot_corrections");
    EXPECT_THROW(del.run(), est::data::SqliteError);
}
