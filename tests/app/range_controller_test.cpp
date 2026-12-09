// RangeController and CompetitionController end to end: two simulated targets shoot one
// qualification in one window, with live ranking and referee corrections (SIMULATION).

#include <QCoreApplication>
#include <QElapsedTimer>

#include <gtest/gtest.h>

#include <functional>

#include "../data/test_support.hpp"
#include "../locate/layouts.hpp"
#include "est/app/range_controller.hpp"
#include "est/device/simulated_target.hpp"

using est::app::RangeController;
using est::app::StationController;

namespace {

bool wait_for(const std::function<bool()>& done, int timeout_ms = 5000) {
    QElapsedTimer t;
    t.start();
    while (!done()) {
        if (t.elapsed() > timeout_ms) {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;
}

QVariantMap row_for(const QVariantList& ranking, const QString& name) {
    for (const QVariant& v : ranking) {
        if (v.toMap().value(QStringLiteral("name")).toString() == name) {
            return v.toMap();
        }
    }
    return {};
}

class RangeTest : public ::testing::Test {
protected:
    void SetUp() override {
        int n = 0;
        for (auto& t : targets_) {
            est::device::SimulatedTargetOptions sim;
            sim.device_id = QStringLiteral("SIM-%1").arg(++n);
            sim.model.true_layout = est::test::square_layout();
            sim.model.timing_sigma_us = 0.0;
            sim.heartbeat_interval_ms = 100;
            t.emplace(sim);
            ASSERT_TRUE(t->listen());
        }
        RangeController::Options o;
        o.database_path = QString::fromStdString((dir_.path() / "est.db").string());
        o.actor = QStringLiteral("range-officer");
        o.discovery_port = 0;
        o.link.silence_timeout_ms = 1000;
        o.link.min_backoff_ms = 50;
        o.link.max_backoff_ms = 200;
        o.initial_stations = 2;
        range_.emplace(o);
    }

    est::app::CompetitionController& comp() { return *range_->competition(); }

    qint64 simulation_competition() {
        const auto id = comp().createCompetition(
            QStringLiteral("Club match"), QString(), QStringLiteral("ISSF_10M_AIR_PISTOL"),
            QStringLiteral("2023.2"), QStringLiteral("SIMULATION"));
        EXPECT_GT(id, 0) << comp().lastError().toStdString();
        return id;
    }

    qint64 enter(const char* last, int fp) {
        const auto athlete =
            comp().createAthlete(QStringLiteral("A"), QString::fromLatin1(last), QString());
        EXPECT_GT(athlete, 0) << comp().lastError().toStdString();
        const auto entry = comp().addEntry(athlete, 1, fp, QString());
        EXPECT_GT(entry, 0) << comp().lastError().toStdString();
        return entry;
    }

    void go_online(int station) {
        StationController* s = range_->station(station);
        ASSERT_TRUE(s->connectToTarget(QStringLiteral("127.0.0.1"),
                                       targets_[static_cast<std::size_t>(station)]->port()));
        ASSERT_TRUE(wait_for([&] { return s->targetOnline(); }));
    }

    void start_match(int station, qint64 entry) {
        go_online(station);
        StationController* s = range_->station(station);
        ASSERT_TRUE(s->startQualification(entry)) << s->lastError().toStdString();
        ASSERT_TRUE(s->setSighterMode(false)) << s->lastError().toStdString();
    }

    void fire(int station, double x, double y, int expected_rows) {
        targets_[static_cast<std::size_t>(station)]->fire({x, y});
        ASSERT_TRUE(wait_for(
            [&] { return range_->station(station)->shots()->rowCount() == expected_rows; }));
    }

    est::test::TempDir dir_;
    std::array<std::optional<est::device::SimulatedTarget>, 2> targets_;
    std::optional<RangeController> range_;
};

}  // namespace

TEST_F(RangeTest, TwoTargetsShootOneQualificationWithLiveRanking) {
    ASSERT_EQ(range_->stationCount(), 2);
    EXPECT_EQ(range_->station(1)->stationName(), QStringLiteral("Station 2"));
    simulation_competition();
    const auto first = enter("Hassan", 1);
    const auto second = enter("Nabil", 2);
    start_match(0, first);
    start_match(1, second);
    EXPECT_EQ(range_->station(0)->sessionKind(), QStringLiteral("QUALIFICATION"));
    EXPECT_EQ(range_->station(0)->plannedShots(), 60);
    EXPECT_EQ(range_->station(0)->athleteName(), QStringLiteral("Hassan, A"));
    EXPECT_EQ(range_->station(0)->competitionId(), comp().currentId());

    // Station 1: two tens; station 2: a ten and a nine (10 mm from centre is the 9 ring).
    fire(0, 0.0, 0.0, 1);
    fire(0, 0.0, 0.0, 2);
    fire(1, 0.0, 0.0, 1);
    fire(1, 10.0, 0.0, 2);

    // No manual refresh: the ranking follows the stations.
    const QVariantList ranking = comp().ranking();
    ASSERT_EQ(ranking.size(), 2);
    const QVariantMap leader = ranking[0].toMap();
    EXPECT_EQ(leader.value("name").toString(), QStringLiteral("Hassan, A"));
    EXPECT_EQ(leader.value("rank").toInt(), 1);
    EXPECT_EQ(leader.value("total").toString(), QStringLiteral("20"));  // pistol: integer
    EXPECT_EQ(leader.value("innerTens").toInt(), 2);
    EXPECT_EQ(leader.value("state").toString(), QStringLiteral("RUNNING"));
    const QVariantMap runner = ranking[1].toMap();
    EXPECT_EQ(runner.value("rank").toInt(), 2);
    EXPECT_EQ(runner.value("total").toString(), QStringLiteral("19"));
    EXPECT_FALSE(runner.value("tied").toBool());

    // A second qualification for the same entry is refused.
    ASSERT_TRUE(range_->station(1)->completeSession());
    EXPECT_FALSE(range_->station(1)->startQualification(second));
    EXPECT_TRUE(range_->station(1)->lastError().contains(QStringLiteral("already")));
    EXPECT_EQ(row_for(comp().ranking(), QStringLiteral("Nabil, A")).value("state").toString(),
              QStringLiteral("COMPLETED"));
}

TEST_F(RangeTest, ATargetServesOnlyOneStation) {
    go_online(0);
    StationController* second = range_->station(1);
    ASSERT_TRUE(second->connectToTarget(QStringLiteral("127.0.0.1"), targets_[0]->port()));
    ASSERT_TRUE(wait_for([&] { return !second->lastError().isEmpty(); }));
    EXPECT_TRUE(second->lastError().contains(QStringLiteral("already used by Station 1")));
    EXPECT_EQ(second->connectionState(), QStringLiteral("Disconnected"));
    EXPECT_FALSE(second->targetOnline());
    // The target serves one desktop at a time, so station 1 was dropped by it; it
    // reconnects on its own and keeps the target.
    EXPECT_TRUE(wait_for([&] { return range_->station(0)->targetOnline(); }));
    EXPECT_EQ(range_->station(0)->deviceName(), QStringLiteral("SIM-1"));
    EXPECT_FALSE(second->targetOnline());
}

TEST_F(RangeTest, RefereeCorrectionsChangeTheShotAndTheRanking) {
    simulation_competition();
    start_match(0, enter("Hassan", 1));
    StationController* s = range_->station(0);
    fire(0, 0.0, 0.0, 1);
    fire(0, 10.0, 0.0, 2);
    EXPECT_EQ(row_for(comp().ranking(), "Hassan, A").value("total").toString(), "19");

    // Reason and referee are required; nothing is stored without them.
    EXPECT_FALSE(s->correctShot(1, QStringLiteral("INVALID"), 0, 0, QStringLiteral("Ref"), ""));
    EXPECT_FALSE(s->correctShot(1, QStringLiteral("INVALID"), 0, 0, "", QStringLiteral("x")));
    EXPECT_FALSE(s->correctShot(5, QStringLiteral("INVALID"), 0, 0, "Ref", "x"));
    EXPECT_FALSE(s->correctShot(1, QStringLiteral("MOVE"), 0, 0, "Ref", "x"));
    EXPECT_TRUE(s->correctionHistory(1).isEmpty());

    ASSERT_TRUE(s->correctShot(1, QStringLiteral("INVALID"), 0, 0, QStringLiteral("Ref A"),
                               QStringLiteral("cross fire")))
        << s->lastError().toStdString();
    const auto& item = s->shots()->items()[1];
    EXPECT_EQ(item.status, QStringLiteral("INVALID"));
    EXPECT_EQ(item.corrections, 1);
    EXPECT_EQ(s->scoredShots(), 1);
    EXPECT_EQ(row_for(comp().ranking(), "Hassan, A").value("total").toString(), "10");

    // Rescored at a referee-measured position: the latest correction wins.
    ASSERT_TRUE(s->correctShot(1, QStringLiteral("RESCORE"), 0.5, 0.0, QStringLiteral("Ref B"),
                               QStringLiteral("gauge")));
    EXPECT_EQ(s->shots()->items()[1].status, QStringLiteral("VALID"));
    EXPECT_DOUBLE_EQ(s->shots()->items()[1].x_mm, 0.5);
    EXPECT_EQ(s->shots()->items()[1].corrections, 2);
    EXPECT_EQ(row_for(comp().ranking(), "Hassan, A").value("total").toString(), "20");
    const QVariantList history = s->correctionHistory(1);
    ASSERT_EQ(history.size(), 2);
    EXPECT_EQ(history[0].toMap().value("referee").toString(), QStringLiteral("Ref A"));
    EXPECT_EQ(history[1].toMap().value("reason").toString(), QStringLiteral("gauge"));
    // The original shot record is untouched.
    EXPECT_EQ(est::test::count_rows(range_->database().connection(), "shot_corrections"), 2);
}

TEST_F(RangeTest, CompetitionDataSourceMustMatchTheTarget) {
    const auto id = comp().createCompetition(QStringLiteral("Real match"), QString(),
                                             QStringLiteral("ISSF_10M_AIR_PISTOL"),
                                             QStringLiteral("2023.2"),
                                             QStringLiteral("REAL_HARDWARE"));
    ASSERT_GT(id, 0);
    const auto entry = enter("Hassan", 1);
    go_online(0);
    EXPECT_FALSE(range_->station(0)->startQualification(entry));
    EXPECT_TRUE(range_->station(0)->lastError().contains(QStringLiteral("SIMULATION")));
    EXPECT_EQ(est::test::count_rows(range_->database().connection(), "sessions"), 0);
    EXPECT_EQ(comp().createCompetition("x", "", "ISSF_10M_AIR_PISTOL", "2023.2", "REPLAY"), 0);
    EXPECT_EQ(comp().addEntry(9999, 1, 2, ""), 0);
    EXPECT_FALSE(comp().lastError().isEmpty());
}

TEST_F(RangeTest, AthletesAddedAnywhereAreOfferedEverywhere) {
    int station_signals = 0;
    int competition_signals = 0;
    QObject::connect(range_->station(1), &StationController::athletesChanged,
                     [&] { ++station_signals; });
    QObject::connect(&comp(), &est::app::CompetitionController::athletesChanged,
                     [&] { ++competition_signals; });
    ASSERT_GT(range_->station(0)->createAthlete("Mona", "Hassan", ""), 0);
    EXPECT_EQ(station_signals, 1);
    EXPECT_EQ(competition_signals, 1);
    EXPECT_EQ(comp().athletes().size(), 1);
    ASSERT_GT(comp().createAthlete("Omar", "Ali", ""), 0);
    EXPECT_EQ(station_signals, 2);
    EXPECT_EQ(range_->station(1)->athletes().size(), 2);
}

TEST_F(RangeTest, StationsAreAddedAndRemovedSafely) {
    EXPECT_EQ(range_->addStation(), 2);
    EXPECT_EQ(range_->station(2)->stationName(), QStringLiteral("Station 3"));
    simulation_competition();
    start_match(0, enter("Hassan", 1));
    EXPECT_FALSE(range_->removeStation(0));
    EXPECT_TRUE(range_->lastError().contains(QStringLiteral("in progress")));
    EXPECT_FALSE(range_->removeStation(7));
    EXPECT_TRUE(range_->removeStation(1));
    EXPECT_EQ(range_->stationCount(), 2);
    EXPECT_EQ(range_->station(1)->stationName(), QStringLiteral("Station 3"));
    EXPECT_TRUE(range_->removeStation(1));
    EXPECT_FALSE(range_->removeStation(0));  // in progress
    ASSERT_TRUE(range_->station(0)->completeSession());
    EXPECT_FALSE(range_->removeStation(0));  // last station
    EXPECT_EQ(range_->stations().size(), 1);
}

TEST_F(RangeTest, CompetitionsAreListedAndSelectable) {
    const auto a = simulation_competition();
    enter("Hassan", 1);
    const auto b = comp().createCompetition(QStringLiteral("Rifle cup"), QStringLiteral("Cairo"),
                                            QStringLiteral("ISSF_10M_AIR_RIFLE"),
                                            QStringLiteral("2023.2"), QStringLiteral("SIMULATION"));
    ASSERT_GT(b, 0);
    EXPECT_EQ(comp().currentId(), b);
    EXPECT_TRUE(comp().ranking().isEmpty());
    EXPECT_EQ(comp().competitions().size(), 2);
    EXPECT_FALSE(comp().currentVerified());
    ASSERT_TRUE(comp().selectCompetition(a));
    EXPECT_EQ(comp().currentName(), QStringLiteral("Club match"));
    EXPECT_EQ(comp().currentRuleSet(), QStringLiteral("ISSF_10M_AIR_PISTOL 2023.2"));
    EXPECT_EQ(comp().currentDataSource(), QStringLiteral("SIMULATION"));
    ASSERT_EQ(comp().ranking().size(), 1);
    EXPECT_FALSE(comp().ranking()[0].toMap().value("rank").isValid());  // no shots yet
    EXPECT_FALSE(comp().selectCompetition(4242));
    EXPECT_EQ(comp().ruleSets().size(), 2);
}
