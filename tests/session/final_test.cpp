#include "est/session/final.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "../data/test_support.hpp"
#include "est/rules/rule_set.hpp"
#include "est/scoring/score.hpp"
#include "est/session/athletes.hpp"
#include "est/session/competition.hpp"
#include "est/session/corrections.hpp"
#include "est/session/session.hpp"

using est::session::FinalStatus;
using est::session::SessionError;

namespace {

constexpr const char* kPistol = "ISSF_10M_AIR_PISTOL";
constexpr const char* kVersion = "2023.3";

double x_for_tenths(int tenths) {
    const auto& spec = est::rules::find_builtin(kPistol, kVersion).target;
    for (double x = 0.0; x < 80.0; x += 0.001) {
        if (est::scoring::score_shot(spec, x, 0.0).decimal_tenths == tenths) {
            return x + 0.0005;
        }
    }
    throw std::runtime_error("no position for score");
}

class FinalTest : public ::testing::Test {
protected:
    void SetUp() override {
        db_.emplace(est::data::Database::open((dir_.path() / "est.db").string()));
        est::session::NewCompetition n;
        n.name = "Cairo Open";
        n.rule_set_code = kPistol;
        n.rule_set_version = kVersion;
        n.data_source = est::core::DataSource::TestFixture;
        comp_ = est::session::create_competition(*db_, n, "director");
    }

    /// Appends match shots with the given decimal values to a session.
    void shoot(std::int64_t session, const std::vector<int>& tenths) {
        auto& c = db_->connection();
        est::data::Statement count(c, "SELECT COUNT(*) FROM shots WHERE session_id = ?");
        count.bind(1, session);
        count.step();
        const auto already = count.column_int64(0);
        const auto& spec = est::rules::find_builtin(kPistol, kVersion).target;
        for (std::size_t i = 0; i < tenths.size(); ++i) {
            const double x = x_for_tenths(tenths[i]);
            const auto sc = est::scoring::score_shot(spec, x, 0.0);
            const auto number = already + static_cast<std::int64_t>(i) + 1;
            est::data::Statement s(c,
                                   "INSERT INTO shots(session_id, is_sighter, shot_number, "
                                   "series_number, x_mm, y_mm, decimal_tenths, integer_score, "
                                   "inner_ten, shot_at, data_source, validation_status) VALUES "
                                   "(?, 0, ?, ?, ?, 0, ?, ?, ?, '2026-12-08T10:00:00.000000Z', "
                                   "'TEST_FIXTURE', 'VALID')");
            s.bind(1, session)
                .bind(2, number)
                .bind(3, (number - 1) / 10 + 1)
                .bind(4, x)
                .bind(5, static_cast<std::int64_t>(sc.decimal_tenths))
                .bind(6, static_cast<std::int64_t>(sc.integer_score))
                .bind(7, static_cast<std::int64_t>(sc.inner_ten))
                .run();
        }
    }

    /// `count` athletes shoot one-shot qualifications; athlete k (1-based) scores 11 - k
    /// rings, so the qualification order is the entry order. Returns athlete ids.
    std::vector<std::int64_t> qualify(int count, bool complete = true) {
        std::vector<std::int64_t> ids;
        for (int k = 1; k <= count; ++k) {
            est::session::Athlete a;
            a.first_name = "A";
            a.last_name = "Athlete" + std::to_string(k);
            const auto athlete = est::session::create_athlete(*db_, a, "d");
            ids.push_back(athlete);
            const auto entry = est::session::add_entry(*db_, comp_, athlete, 1, k, std::nullopt, "d");
            const auto session = est::session::create_qualification_session(*db_, entry, "d");
            (void)est::session::apply_event(*db_, session, est::session::SessionEvent::Start, "d");
            shoot(session, {(11 - std::min(k, 10)) * 10 + 5});
            if (complete) {
                (void)est::session::apply_event(*db_, session,
                                                est::session::SessionEvent::Complete, "d");
            }
        }
        return ids;
    }

    /// Creates the final and starts every finalist's session; returns session ids by
    /// start position.
    std::vector<std::int64_t> start_final() {
        final_ = est::session::create_final(*db_, comp_, "director");
        std::vector<std::int64_t> sessions;
        for (const auto& f : est::session::final_standings(*db_, final_).finalists) {
            sessions.push_back(f.session_id);
        }
        std::sort(sessions.begin(), sessions.end());
        for (auto s : sessions) {
            (void)est::session::apply_event(*db_, s, est::session::SessionEvent::Start, "d");
        }
        return sessions;
    }

    const est::session::Finalist& by_athlete(const est::session::FinalStandings& st,
                                             std::int64_t athlete) {
        for (const auto& f : st.finalists) {
            if (f.athlete_id == athlete) {
                return f;
            }
        }
        throw std::runtime_error("not a finalist");
    }

    est::test::TempDir dir_;
    std::optional<est::data::Database> db_;
    std::int64_t comp_ = 0;
    std::int64_t final_ = 0;
};

}  // namespace

TEST(FinalFormat, BuiltinRuleSetsDefineItAsUnverified) {
    for (const char* code : {"ISSF_10M_AIR_PISTOL", "ISSF_10M_AIR_RIFLE"}) {
        const auto& set = est::rules::find_builtin(code, kVersion);
        ASSERT_TRUE(set.final_format.has_value()) << code;
        EXPECT_FALSE(set.target.verified);
        EXPECT_EQ(set.final_format->finalists, 8);
        EXPECT_EQ(set.final_format->shots, 24);
        EXPECT_EQ(set.final_format->first_elimination_after, 12);
        EXPECT_EQ(set.final_format->eliminate_every, 2);
        EXPECT_EQ(set.final_format->opening_series, (std::vector<int>{5, 5}));
    }
}

TEST(FinalFormat, ParserRejectsInconsistentFormats) {
    std::string base(est::rules::builtin_rule_set_text(kPistol, kVersion));
    const auto with = [&](const std::string& from, const std::string& to) {
        std::string t = base;
        const auto pos = t.find(from);
        EXPECT_NE(pos, std::string::npos) << from;
        t.replace(pos, from.size(), to);
        return t;
    };
    using est::rules::RuleSetError;
    EXPECT_NO_THROW((void)est::rules::parse_rule_set(base));
    EXPECT_THROW((void)est::rules::parse_rule_set(with("\"shots\": 24", "\"shots\": 22")),
                 RuleSetError);  // 12 + 2 x 6 = 24
    EXPECT_THROW((void)est::rules::parse_rule_set(with("\"finalists\": 8", "\"finalists\": 1")),
                 RuleSetError);
    EXPECT_THROW((void)est::rules::parse_rule_set(
                     with("\"first_elimination_after\": 12", "\"first_elimination_after\": 8")),
                 RuleSetError);  // opening series (10 shots) must end first
    EXPECT_THROW((void)est::rules::parse_rule_set(with("\"series_time_s\"", "\"time\"")),
                 RuleSetError);
}

TEST_F(FinalTest, TakesTheTopEightInQualificationOrder) {
    const auto athletes = qualify(9);
    final_ = est::session::create_final(*db_, comp_, "director");
    EXPECT_EQ(est::session::final_for_competition(*db_, comp_), final_);
    const auto st = est::session::final_standings(*db_, final_);
    ASSERT_EQ(st.finalists.size(), 8u);
    for (int k = 0; k < 8; ++k) {
        const auto& f = by_athlete(st, athletes[static_cast<std::size_t>(k)]);
        EXPECT_EQ(f.start_position, k + 1);
        EXPECT_EQ(f.qualification_rank, k + 1);
        const auto info = est::session::get_session(*db_, f.session_id);
        EXPECT_EQ(info.kind, est::session::SessionKind::Final);
        EXPECT_EQ(info.planned_shots, 24);
        EXPECT_EQ(info.data_source, est::core::DataSource::TestFixture);
        EXPECT_EQ(info.state, est::session::SessionState::Preparation);
    }
    EXPECT_THROW((void)by_athlete(st, athletes[8]), std::runtime_error);
    EXPECT_EQ(st.status, FinalStatus::InProgress);
    EXPECT_EQ(st.stage_shot, 12);
    EXPECT_THROW((void)est::session::create_final(*db_, comp_, "d"), SessionError);
}

TEST_F(FinalTest, IsRefusedUntilTheQualificationAllowsIt) {
    qualify(7);
    EXPECT_THROW((void)est::session::create_final(*db_, comp_, "d"), SessionError);  // 7 < 8
    qualify(0);
    // A running qualification blocks the final.
    est::session::Athlete a;
    a.first_name = "Late";
    a.last_name = "Starter";
    const auto late = est::session::create_athlete(*db_, a, "d");
    const auto entry = est::session::add_entry(*db_, comp_, late, 2, 1, std::nullopt, "d");
    const auto session = est::session::create_qualification_session(*db_, entry, "d");
    (void)est::session::apply_event(*db_, session, est::session::SessionEvent::Start, "d");
    shoot(session, {55});
    try {
        (void)est::session::create_final(*db_, comp_, "d");
        FAIL() << "final created during a qualification";
    } catch (const SessionError& e) {
        EXPECT_NE(std::string(e.what()).find("not finished"), std::string::npos) << e.what();
    }
    (void)est::session::apply_event(*db_, session, est::session::SessionEvent::Complete, "d");
    EXPECT_NO_THROW((void)est::session::create_final(*db_, comp_, "d"));
    EXPECT_EQ(est::test::count_rows(db_->connection(), "final_entries"), 8);
}

TEST_F(FinalTest, IsRefusedWithATieAcrossTheCut) {
    qualify(7);
    // Two more athletes with identical results: ranks 8 and 8 (tied).
    for (int k = 0; k < 2; ++k) {
        est::session::Athlete a;
        a.first_name = "Twin";
        a.last_name = std::to_string(k);
        const auto id = est::session::create_athlete(*db_, a, "d");
        const auto entry = est::session::add_entry(*db_, comp_, id, 3, k + 1, std::nullopt, "d");
        const auto s = est::session::create_qualification_session(*db_, entry, "d");
        (void)est::session::apply_event(*db_, s, est::session::SessionEvent::Start, "d");
        shoot(s, {35});
        (void)est::session::apply_event(*db_, s, est::session::SessionEvent::Complete, "d");
    }
    try {
        (void)est::session::create_final(*db_, comp_, "d");
        FAIL() << "final created with a tie across the cut";
    } catch (const SessionError& e) {
        EXPECT_NE(std::string(e.what()).find("jury"), std::string::npos) << e.what();
    }
    EXPECT_EQ(est::test::count_rows(db_->connection(), "finals"), 0);
    EXPECT_EQ(est::test::count_rows(db_->connection(), "sessions"), 9);
}

TEST_F(FinalTest, EliminatesTheLowestTotalEveryTwoShotsUntilTheWinner) {
    const auto athletes = qualify(8);
    const auto sessions = start_final();
    // Start position k (0-based) shoots 10.0 + k/10 every shot: position 1 is lowest.
    for (std::size_t k = 0; k < 8; ++k) {
        shoot(sessions[k], std::vector<int>(11, 100 + static_cast<int>(k)));
    }
    auto st = est::session::final_standings(*db_, final_);
    EXPECT_EQ(st.status, FinalStatus::InProgress);
    EXPECT_EQ(st.stage_shot, 12);
    EXPECT_FALSE(by_athlete(st, athletes[0]).place.has_value());
    EXPECT_EQ(st.finalists.front().athlete_id, athletes[7]);  // highest total leads

    for (std::size_t k = 0; k < 8; ++k) {
        shoot(sessions[k], {100 + static_cast<int>(k)});
    }
    st = est::session::final_standings(*db_, final_);
    EXPECT_EQ(by_athlete(st, athletes[0]).place, 8);
    EXPECT_EQ(by_athlete(st, athletes[0]).eliminated_after, 12);
    EXPECT_EQ(st.stage_shot, 14);
    EXPECT_EQ(st.finalists.back().athlete_id, athletes[0]);

    // Everyone fires to 24, eliminated athletes too: their later shots are excess.
    for (std::size_t k = 0; k < 8; ++k) {
        shoot(sessions[k], std::vector<int>(12, 100 + static_cast<int>(k)));
    }
    st = est::session::final_standings(*db_, final_);
    ASSERT_EQ(st.status, FinalStatus::Finished);
    for (std::size_t k = 0; k < 8; ++k) {
        const auto& f = by_athlete(st, athletes[k]);
        EXPECT_EQ(f.place, 8 - static_cast<int>(k)) << k;
        EXPECT_EQ(st.finalists[k].athlete_id, athletes[7 - k]);
    }
    const auto& eighth = by_athlete(st, athletes[0]);
    EXPECT_EQ(eighth.shots.size(), 12u);
    EXPECT_EQ(eighth.total, 12 * 100);
    EXPECT_EQ(eighth.excess_shots, 12);
    const auto& winner = by_athlete(st, athletes[7]);
    EXPECT_EQ(winner.shots.size(), 24u);
    EXPECT_EQ(winner.total, 24 * 107);
    EXPECT_EQ(winner.excess_shots, 0);
    EXPECT_EQ(by_athlete(st, athletes[6]).eliminated_after, 24);
}

TEST_F(FinalTest, TieAtAnEliminationWaitsForTheRefereeAfterAShootOff) {
    const auto athletes = qualify(8);
    const auto sessions = start_final();
    // Positions 1 and 2 tie for the lowest total after 12 shots.
    for (std::size_t k = 0; k < 8; ++k) {
        shoot(sessions[k], std::vector<int>(12, k < 2 ? 100 : 100 + static_cast<int>(k)));
    }
    auto st = est::session::final_standings(*db_, final_);
    ASSERT_EQ(st.status, FinalStatus::TieAtElimination);
    EXPECT_EQ(st.stage_shot, 12);
    EXPECT_EQ(st.tied_athletes, (std::vector<std::int64_t>{athletes[0], athletes[1]}));
    EXPECT_FALSE(by_athlete(st, athletes[0]).place.has_value());

    using est::session::record_final_decision;
    EXPECT_THROW((void)record_final_decision(*db_, final_, 12, athletes[5], "Ref", "shoot-off"),
                 SessionError);  // not tied
    EXPECT_THROW((void)record_final_decision(*db_, final_, 14, athletes[1], "Ref", "shoot-off"),
                 SessionError);  // no tie there
    EXPECT_THROW((void)record_final_decision(*db_, final_, 12, athletes[1], " ", "shoot-off"),
                 SessionError);
    EXPECT_THROW((void)record_final_decision(*db_, final_, 12, athletes[1], "Ref", ""),
                 SessionError);
    EXPECT_EQ(est::test::count_rows(db_->connection(), "final_decisions"), 0);

    (void)record_final_decision(*db_, final_, 12, athletes[1], "Ref A",
                                "shoot-off 9.8 against 10.2");
    st = est::session::final_standings(*db_, final_);
    EXPECT_EQ(st.status, FinalStatus::InProgress);
    EXPECT_EQ(st.stage_shot, 14);
    EXPECT_EQ(by_athlete(st, athletes[1]).place, 8);
    EXPECT_FALSE(by_athlete(st, athletes[0]).place.has_value());
    // A settled tie cannot be decided again.
    EXPECT_THROW((void)record_final_decision(*db_, final_, 12, athletes[0], "Ref", "again"),
                 SessionError);
    // Decisions are append-only in the database too.
    EXPECT_THROW(db_->connection().execute("DELETE FROM final_decisions"), std::exception);
}

TEST_F(FinalTest, RefereeCorrectionsChangeTheElimination) {
    const auto athletes = qualify(8);
    const auto sessions = start_final();
    for (std::size_t k = 0; k < 8; ++k) {
        shoot(sessions[k], std::vector<int>(12, 100 + static_cast<int>(k)));
    }
    EXPECT_EQ(by_athlete(est::session::final_standings(*db_, final_), athletes[0]).place, 8);
    // Position 2's last shot did not count: now it has 11 counted shots, so the
    // elimination waits for its next valid shot.
    const auto shots = est::session::effective_shots(*db_, sessions[1]);
    est::session::CorrectionRequest r;
    r.shot_id = shots.back().shot_id;
    r.action = est::session::CorrectionAction::MarkInvalid;
    r.operator_name = "Ref";
    r.reason = "fired before the command";
    (void)est::session::correct_shot(*db_, r);
    auto st = est::session::final_standings(*db_, final_);
    EXPECT_EQ(st.status, FinalStatus::InProgress);
    EXPECT_EQ(st.stage_shot, 12);
    EXPECT_FALSE(by_athlete(st, athletes[0]).place.has_value());
    shoot(sessions[1], {50});  // a poor 12th shot for position 2
    st = est::session::final_standings(*db_, final_);
    EXPECT_EQ(by_athlete(st, athletes[1]).place, 8);
    EXPECT_EQ(by_athlete(st, athletes[1]).total, 11 * 101 + 50);
}
