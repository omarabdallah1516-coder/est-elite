#include "est/session/competition.hpp"

#include <gtest/gtest.h>

#include "../data/test_support.hpp"
#include "est/rules/rule_set.hpp"
#include "est/scoring/score.hpp"
#include "est/session/athletes.hpp"
#include "est/session/corrections.hpp"
#include "est/session/session.hpp"

using est::session::SessionError;
using est::session::ValidationError;

namespace {

/// Shot positions on the pistol target for given decimal values, found from the engine
/// (x on the +x axis), so tests specify scores, not geometry.
double x_for_tenths(const est::scoring::TargetSpec& spec, int tenths) {
    for (double x = 0.0; x < 80.0; x += 0.001) {
        if (est::scoring::score_shot(spec, x, 0.0).decimal_tenths == tenths) {
            return x + 0.0005;  // inside the band, away from its edge
        }
    }
    throw std::runtime_error("no position for score");
}

class CompetitionTest : public ::testing::Test {
protected:
    void SetUp() override {
        db_.emplace(est::data::Database::open((dir_.path() / "est.db").string()));
    }

    std::int64_t competition(const char* code) {
        est::session::NewCompetition n;
        n.name = "Cairo Open";
        n.rule_set_code = code;
        n.rule_set_version = "2023.2";
        n.data_source = est::core::DataSource::TestFixture;
        return est::session::create_competition(*db_, n, "director");
    }

    std::int64_t athlete(const char* last) {
        est::session::Athlete a;
        a.first_name = "A";
        a.last_name = last;
        return est::session::create_athlete(*db_, a, "director");
    }

    /// Enters an athlete, starts the qualification and records match shots with the given
    /// decimal values (tenths), 10 per series. inner: indices of shots that are inner tens.
    std::int64_t shoot_qualification(std::int64_t comp, const char* last, int fp,
                                     const std::vector<int>& tenths, const char* code) {
        const auto entry =
            est::session::add_entry(*db_, comp, athlete(last), 1, fp, std::nullopt, "d");
        const auto session = est::session::create_qualification_session(*db_, entry, "d");
        (void)est::session::apply_event(*db_, session, est::session::SessionEvent::Start, "d");
        const auto& spec = est::rules::find_builtin(code, "2023.2").target;
        for (std::size_t i = 0; i < tenths.size(); ++i) {
            const double x = x_for_tenths(spec, tenths[i]);
            const auto sc = est::scoring::score_shot(spec, x, 0.0);
            est::data::Statement s(db_->connection(),
                                   "INSERT INTO shots(session_id, is_sighter, shot_number, "
                                   "series_number, x_mm, y_mm, decimal_tenths, integer_score, "
                                   "inner_ten, shot_at, data_source, validation_status) VALUES "
                                   "(?, 0, ?, ?, ?, 0, ?, ?, ?, '2026-12-08T10:00:00.000000Z', "
                                   "'TEST_FIXTURE', 'VALID')");
            s.bind(1, session)
                .bind(2, static_cast<std::int64_t>(i + 1))
                .bind(3, static_cast<std::int64_t>(i / 10 + 1))
                .bind(4, x)
                .bind(5, static_cast<std::int64_t>(sc.decimal_tenths))
                .bind(6, static_cast<std::int64_t>(sc.integer_score))
                .bind(7, static_cast<std::int64_t>(sc.inner_ten))
                .run();
        }
        return session;
    }

    est::test::TempDir dir_;
    std::optional<est::data::Database> db_;
};

}  // namespace

TEST(QualificationFormat, BuiltinRuleSetsDefineItAsUnverified) {
    const auto& pistol = est::rules::find_builtin("ISSF_10M_AIR_PISTOL", "2023.2");
    ASSERT_TRUE(pistol.qualification.has_value());
    EXPECT_EQ(pistol.qualification->shots, 60);
    EXPECT_EQ(pistol.qualification->scoring, est::rules::QualificationScoring::Integer);
    EXPECT_EQ(pistol.qualification->tie_break.front(), est::rules::TieBreak::InnerTens);
    const auto& rifle = est::rules::find_builtin("ISSF_10M_AIR_RIFLE", "2023.2");
    ASSERT_TRUE(rifle.qualification.has_value());
    EXPECT_EQ(rifle.qualification->scoring, est::rules::QualificationScoring::Decimal);
    EXPECT_FALSE(pistol.target.verified);
    EXPECT_FALSE(rifle.target.verified);
}

TEST(QualificationFormat, ParserRejectsBadSections) {
    std::string base(est::rules::builtin_rule_set_text("ISSF_10M_AIR_PISTOL", "2023.2"));
    const auto with = [&](const std::string& from, const std::string& to) {
        std::string t = base;
        const auto pos = t.find(from);
        EXPECT_NE(pos, std::string::npos) << from;
        t.replace(pos, from.size(), to);
        return t;
    };
    EXPECT_THROW((void)est::rules::parse_rule_set(with("\"shots\": 60", "\"shots\": 55")),
                 est::rules::RuleSetError);  // not a multiple of the series size
    EXPECT_THROW((void)est::rules::parse_rule_set(with("\"INTEGER\"", "\"FLOAT\"")),
                 est::rules::RuleSetError);
    EXPECT_THROW((void)est::rules::parse_rule_set(with("\"INNER_TENS\"", "\"COIN_TOSS\"")),
                 est::rules::RuleSetError);
    EXPECT_THROW((void)est::rules::parse_rule_set(with("\"INNER_TENS\"", "\"SHOTS_BACKWARDS\"")),
                 est::rules::RuleSetError);  // listed twice
    EXPECT_THROW((void)est::rules::parse_rule_set(with("\"series_size\"", "\"series\"")),
                 est::rules::RuleSetError);
}

TEST_F(CompetitionTest, EntriesAreUniquePerAthleteAndFiringPoint) {
    const auto comp = competition("ISSF_10M_AIR_PISTOL");
    const auto a = athlete("One");
    const auto b = athlete("Two");
    (void)est::session::add_entry(*db_, comp, a, 1, 5, std::string("101"), "d");
    EXPECT_THROW((void)est::session::add_entry(*db_, comp, a, 2, 6, std::nullopt, "d"),
                 ValidationError);
    EXPECT_THROW((void)est::session::add_entry(*db_, comp, b, 1, 5, std::nullopt, "d"),
                 ValidationError);
    EXPECT_THROW((void)est::session::add_entry(*db_, comp, b, 0, 5, std::nullopt, "d"),
                 ValidationError);
    EXPECT_THROW((void)est::session::add_entry(*db_, 999, b, 1, 1, std::nullopt, "d"),
                 SessionError);
    (void)est::session::add_entry(*db_, comp, b, 1, 6, std::nullopt, "d");
    EXPECT_EQ(est::test::count_rows(db_->connection(), "competition_entries"), 2);
}

TEST_F(CompetitionTest, ListsCompetitionsNewestFirstWithEntryCounts) {
    EXPECT_TRUE(est::session::list_competitions(*db_).empty());
    const auto pistol = competition("ISSF_10M_AIR_PISTOL");
    (void)est::session::add_entry(*db_, pistol, athlete("One"), 1, 1, std::nullopt, "d");
    const auto rifle = competition("ISSF_10M_AIR_RIFLE");
    const auto list = est::session::list_competitions(*db_);
    ASSERT_EQ(list.size(), 2u);
    EXPECT_EQ(list[0].id, rifle);
    EXPECT_EQ(list[0].rule_set_code, "ISSF_10M_AIR_RIFLE");
    EXPECT_EQ(list[0].entries, 0);
    EXPECT_EQ(list[1].id, pistol);
    EXPECT_EQ(list[1].name, "Cairo Open");
    EXPECT_EQ(list[1].rule_set_version, "2023.2");
    EXPECT_EQ(list[1].data_source, est::core::DataSource::TestFixture);
    EXPECT_EQ(list[1].entries, 1);
}

TEST_F(CompetitionTest, QualificationSessionFollowsTheCompetition) {
    const auto comp = competition("ISSF_10M_AIR_PISTOL");
    const auto ath = athlete("One");
    const auto entry = est::session::add_entry(*db_, comp, ath, 1, 1, std::nullopt, "d");
    const auto id = est::session::create_qualification_session(*db_, entry, "d");
    const auto info = est::session::get_session(*db_, id);
    EXPECT_EQ(info.kind, est::session::SessionKind::Qualification);
    EXPECT_EQ(info.planned_shots, 60);
    EXPECT_EQ(info.data_source, est::core::DataSource::TestFixture);
    EXPECT_THROW((void)est::session::create_qualification_session(*db_, entry, "d"),
                 SessionError);  // one at a time
    (void)est::session::apply_event(*db_, id, est::session::SessionEvent::Abort, "d", "re-shoot");
    EXPECT_NO_THROW((void)est::session::create_qualification_session(*db_, entry, "d"));

    // A hand-made session must match the competition.
    est::session::NewSession n;
    n.athlete_id = ath;
    n.kind = est::session::SessionKind::Qualification;
    n.competition_id = comp;
    n.rule_set_code = "ISSF_10M_AIR_PISTOL";
    n.rule_set_version = "2023.2";
    n.data_source = est::core::DataSource::Simulation;
    EXPECT_THROW((void)est::session::create_session(*db_, n, "d"), SessionError);
    n.data_source = est::core::DataSource::TestFixture;
    n.athlete_id = athlete("NotEntered");
    EXPECT_THROW((void)est::session::create_session(*db_, n, "d"), SessionError);
}

TEST_F(CompetitionTest, IntegerRankingBreaksTiesByInnerTensThenSeriesThenShots) {
    const auto comp = competition("ISSF_10M_AIR_PISTOL");
    // Totals in integers. Leader 30.
    shoot_qualification(comp, "Leader", 1, {100, 100, 100}, "ISSF_10M_AIR_PISTOL");
    // 29 with one inner ten (10.9) vs 29 with none (10.0): inner tens decide.
    shoot_qualification(comp, "InnerTen", 2, {109, 100, 90}, "ISSF_10M_AIR_PISTOL");
    shoot_qualification(comp, "NoInner", 3, {100, 100, 90}, "ISSF_10M_AIR_PISTOL");
    // 9 + 10 = 19 in different shot order: last shot decides (same series).
    shoot_qualification(comp, "LastTen", 4, {90, 100}, "ISSF_10M_AIR_PISTOL");
    shoot_qualification(comp, "LastNine", 5, {100, 90}, "ISSF_10M_AIR_PISTOL");
    // Identical: shared rank.
    shoot_qualification(comp, "TwinA", 6, {80}, "ISSF_10M_AIR_PISTOL");
    shoot_qualification(comp, "TwinB", 7, {80}, "ISSF_10M_AIR_PISTOL");
    // Entered, no session: unranked, last.
    (void)est::session::add_entry(*db_, comp, athlete("NoShow"), 2, 1, std::nullopt, "d");

    const auto r = est::session::qualification_ranking(*db_, comp);
    ASSERT_EQ(r.size(), 8u);
    const auto name = [&](std::size_t i) { return r[i].athlete_name.substr(0, r[i].athlete_name.find(',')); };
    EXPECT_EQ(name(0), "Leader");
    EXPECT_EQ(r[0].total_text, "30");
    EXPECT_EQ(name(1), "InnerTen");
    EXPECT_EQ(name(2), "NoInner");
    EXPECT_EQ(r[1].rank, 2);
    EXPECT_EQ(r[2].rank, 3);  // separated by inner tens, not shared
    EXPECT_FALSE(r[1].tied);
    EXPECT_EQ(r[3].rank, 4);
    EXPECT_EQ(r[4].rank, 5);  // separated by the last shot
    EXPECT_EQ(name(3), "LastTen");
    EXPECT_EQ(name(4), "LastNine");
    EXPECT_EQ(r[5].rank, 6);
    EXPECT_EQ(r[6].rank, 6);  // shared
    EXPECT_TRUE(r[5].tied && r[6].tied);
    EXPECT_EQ(name(7), "NoShow");
    EXPECT_FALSE(r[7].rank.has_value());
    EXPECT_EQ(r[1].inner_tens, 1);
}

TEST_F(CompetitionTest, DecimalRankingUsesTenthsAndLastSeries) {
    const auto comp = competition("ISSF_10M_AIR_RIFLE");
    // Equal decimal totals (two series), better last series wins.
    std::vector<int> a(10, 104);
    a.insert(a.end(), 10, 100);  // series 104.0 then 100.0
    std::vector<int> b(10, 100);
    b.insert(b.end(), 10, 104);  // series 100.0 then 104.0
    shoot_qualification(comp, "FirstStrong", 1, a, "ISSF_10M_AIR_RIFLE");
    shoot_qualification(comp, "LastStrong", 2, b, "ISSF_10M_AIR_RIFLE");
    const auto r = est::session::qualification_ranking(*db_, comp);
    ASSERT_EQ(r.size(), 2u);
    EXPECT_EQ(r[0].total_text, "204.0");
    EXPECT_EQ(r[0].athlete_name.substr(0, 10), "LastStrong");
    EXPECT_EQ(r[1].rank, 2);
    ASSERT_EQ(r[0].series.size(), 2u);
    EXPECT_EQ(r[0].series[1], 1040);
}

TEST_F(CompetitionTest, RankingAppliesRefereeCorrections) {
    const auto comp = competition("ISSF_10M_AIR_PISTOL");
    shoot_qualification(comp, "First", 1, {100, 100}, "ISSF_10M_AIR_PISTOL");
    const auto second = shoot_qualification(comp, "Second", 2, {100, 90}, "ISSF_10M_AIR_PISTOL");
    EXPECT_EQ(est::session::qualification_ranking(*db_, comp)[0].athlete_name.substr(0, 5), "First");
    // The jury rescores Second's last shot to a ten.
    const auto shots = est::session::effective_shots(*db_, second);
    est::session::CorrectionRequest req;
    req.shot_id = shots.back().shot_id;
    req.action = est::session::CorrectionAction::RescoreAtPosition;
    req.x_mm = 0.0;
    req.y_mm = 0.0;
    req.operator_name = "Jury";
    req.reason = "protest upheld";
    (void)est::session::correct_shot(*db_, req);
    const auto r = est::session::qualification_ranking(*db_, comp);
    EXPECT_EQ(r[0].athlete_name.substr(0, 6), "Second");  // 20 with an inner ten beats 20
    EXPECT_EQ(r[0].total, 20);
}

TEST_F(CompetitionTest, CompetitionNeedsNameAndQualificationFormat) {
    est::session::NewCompetition n;
    n.name = "  ";
    n.rule_set_code = "ISSF_10M_AIR_PISTOL";
    n.rule_set_version = "2023.2";
    EXPECT_THROW((void)est::session::create_competition(*db_, n, "d"), SessionError);
    n.name = "X";
    n.rule_set_version = "1999";
    EXPECT_THROW((void)est::session::create_competition(*db_, n, "d"), SessionError);
}
