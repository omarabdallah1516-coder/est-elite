// RangeController and CompetitionController end to end: two simulated targets shoot one
// qualification in one window, with live ranking and referee corrections (SIMULATION).

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>

#include <gtest/gtest.h>

#include <array>
#include <functional>
#include <optional>
#include <vector>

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
        o.reports_directory = QString::fromStdString((dir_.path() / "reports").string());
        range_.emplace(o);
    }

    est::app::CompetitionController& comp() { return *range_->competition(); }

    qint64 simulation_competition() {
        const auto id = comp().createCompetition(
            QStringLiteral("Club match"), QString(), QStringLiteral("ISSF_10M_AIR_PISTOL"),
            QStringLiteral("2023.3"), QStringLiteral("SIMULATION"));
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

TEST_F(RangeTest, ExportsSessionAndResultReportsInEveryFormat) {
    simulation_competition();
    start_match(0, enter("Hassan", 1));
    StationController* s = range_->station(0);
    fire(0, 0.0, 0.0, 1);
    fire(0, 10.0, 0.0, 2);

    const QString pdf = s->exportSessionReport(QStringLiteral("PDF"));
    ASSERT_FALSE(pdf.isEmpty()) << s->lastError().toStdString();
    EXPECT_TRUE(pdf.endsWith(".pdf"));
    QFile pdf_file(pdf);
    ASSERT_TRUE(pdf_file.open(QIODevice::ReadOnly));
    EXPECT_TRUE(pdf_file.read(5).startsWith("%PDF-"));
    EXPECT_EQ(s->lastExport(), pdf);

    const QString xlsx = s->exportSessionReport(QStringLiteral("XLSX"));
    ASSERT_TRUE(xlsx.endsWith(".xlsx")) << s->lastError().toStdString();
    QFile xlsx_file(xlsx);
    ASSERT_TRUE(xlsx_file.open(QIODevice::ReadOnly));
    EXPECT_TRUE(xlsx_file.read(2) == "PK");

    const QString csv = s->exportSessionReport(QStringLiteral("CSV"));
    ASSERT_TRUE(csv.endsWith("-Report.csv")) << csv.toStdString();
    QFile csv_file(csv);
    ASSERT_TRUE(csv_file.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(csv_file.readAll());
    EXPECT_TRUE(text.contains(QStringLiteral("Total (decimal),") + s->totalText())) << text.toStdString();
    EXPECT_TRUE(text.contains(QStringLiteral("Data source,SIMULATION")));
    EXPECT_TRUE(QFile::exists(QString(csv).replace("-Report.csv", "-Shots.csv")));

    EXPECT_TRUE(s->exportSessionReport(QStringLiteral("DOCX")).isEmpty());
    EXPECT_TRUE(s->lastError().contains(QStringLiteral("unknown report format")));

    auto& c = comp();
    const QString results = c.exportResults(QStringLiteral("QUALIFICATION"), QStringLiteral("CSV"));
    ASSERT_FALSE(results.isEmpty()) << c.lastError().toStdString();
    QFile results_file(QString(results).replace("-Report.csv", "-Qualification.csv"));
    ASSERT_TRUE(results_file.open(QIODevice::ReadOnly)) << results_file.fileName().toStdString();
    const QString rows = QString::fromUtf8(results_file.readAll());
    EXPECT_TRUE(rows.contains(QStringLiteral("\"Hassan, A\""))) << rows.toStdString();
    EXPECT_TRUE(rows.contains(c.ranking()[0].toMap().value("total").toString()));
    EXPECT_FALSE(c.exportResults(QStringLiteral("QUALIFICATION"), QStringLiteral("PDF")).isEmpty())
        << c.lastError().toStdString();
    EXPECT_TRUE(c.exportResults(QStringLiteral("FINAL"), QStringLiteral("PDF")).isEmpty());
    EXPECT_TRUE(c.lastError().contains(QStringLiteral("no final")));
}

TEST_F(RangeTest, CompetitionDataSourceMustMatchTheTarget) {
    const auto id = comp().createCompetition(QStringLiteral("Real match"), QString(),
                                             QStringLiteral("ISSF_10M_AIR_PISTOL"),
                                             QStringLiteral("2023.3"),
                                             QStringLiteral("REAL_HARDWARE"));
    ASSERT_GT(id, 0);
    const auto entry = enter("Hassan", 1);
    go_online(0);
    EXPECT_FALSE(range_->station(0)->startQualification(entry));
    EXPECT_TRUE(range_->station(0)->lastError().contains(QStringLiteral("SIMULATION")));
    EXPECT_EQ(est::test::count_rows(range_->database().connection(), "sessions"), 0);
    EXPECT_EQ(comp().createCompetition("x", "", "ISSF_10M_AIR_PISTOL", "2023.3", "REPLAY"), 0);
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
                                            QStringLiteral("2023.3"), QStringLiteral("SIMULATION"));
    ASSERT_GT(b, 0);
    EXPECT_EQ(comp().currentId(), b);
    EXPECT_TRUE(comp().ranking().isEmpty());
    EXPECT_EQ(comp().competitions().size(), 2);
    EXPECT_FALSE(comp().currentVerified());
    ASSERT_TRUE(comp().selectCompetition(a));
    EXPECT_EQ(comp().currentName(), QStringLiteral("Club match"));
    EXPECT_EQ(comp().currentRuleSet(), QStringLiteral("ISSF_10M_AIR_PISTOL 2023.3"));
    EXPECT_EQ(comp().currentDataSource(), QStringLiteral("SIMULATION"));
    ASSERT_EQ(comp().ranking().size(), 1);
    EXPECT_FALSE(comp().ranking()[0].toMap().value("rank").isValid());  // no shots yet
    EXPECT_FALSE(comp().selectCompetition(4242));
    EXPECT_EQ(comp().ruleSets().size(), 2);
}

namespace {

/// Eight simulated targets and stations: a full qualification and final (SIMULATION).
class FinalRangeTest : public ::testing::Test {
protected:
    static constexpr int kStations = 8;

    void SetUp() override {
        for (int i = 0; i < kStations; ++i) {
            est::device::SimulatedTargetOptions sim;
            sim.device_id = QStringLiteral("SIM-%1").arg(i + 1);
            sim.model.true_layout = est::test::square_layout();
            sim.model.timing_sigma_us = 0.0;
            sim.heartbeat_interval_ms = 100;
            targets_[static_cast<std::size_t>(i)].emplace(sim);
            ASSERT_TRUE(targets_[static_cast<std::size_t>(i)]->listen());
        }
        RangeController::Options o;
        o.database_path = QString::fromStdString((dir_.path() / "est.db").string());
        o.discovery_port = 0;
        o.link.silence_timeout_ms = 2000;
        o.link.min_backoff_ms = 50;
        o.link.max_backoff_ms = 200;
        o.initial_stations = kStations;
        range_.emplace(o);
        for (int i = 0; i < kStations; ++i) {
            StationController* s = range_->station(i);
            ASSERT_TRUE(s->connectToTarget(QStringLiteral("127.0.0.1"),
                                           targets_[static_cast<std::size_t>(i)]->port()));
        }
        ASSERT_TRUE(wait_for([&] {
            for (int i = 0; i < kStations; ++i) {
                if (!range_->station(i)->targetOnline()) {
                    return false;
                }
            }
            return true;
        }));
    }

    void fire(int station, double x, int shots) {
        StationController* s = range_->station(station);
        const int expected = s->shots()->rowCount() + shots;
        for (int k = 0; k < shots; ++k) {
            targets_[static_cast<std::size_t>(station)]->fire({x, 0.0});
        }
        ASSERT_TRUE(wait_for([&] { return s->shots()->rowCount() == expected; }))
            << "station " << station;
    }

    QVariantMap finalist(qint64 athlete) {
        for (const QVariant& v : range_->competition()->finalStandings()) {
            if (v.toMap().value("athleteId").toLongLong() == athlete) {
                return v.toMap();
            }
        }
        return {};
    }

    est::test::TempDir dir_;
    std::array<std::optional<est::device::SimulatedTarget>, kStations> targets_;
    std::optional<RangeController> range_;
};

}  // namespace

TEST_F(FinalRangeTest, EightTargetsShootQualificationAndAFinalWithAShootOff) {
    auto& comp = *range_->competition();
    ASSERT_GT(comp.createCompetition("Cup", "", "ISSF_10M_AIR_PISTOL", "2023.3", "SIMULATION"), 0);
    EXPECT_FALSE(comp.createFinal());  // nobody has qualified yet
    std::vector<qint64> athletes;
    for (int i = 0; i < kStations; ++i) {
        const auto a = comp.createAthlete("A", QStringLiteral("Shooter%1").arg(i + 1), "");
        athletes.push_back(a);
        const auto entry = comp.addEntry(a, 1, i + 1, "");
        StationController* s = range_->station(i);
        ASSERT_TRUE(s->startQualification(entry)) << s->lastError().toStdString();
        ASSERT_TRUE(s->setSighterMode(false));
        fire(i, 3.0 * i, 1);  // station 0 best
        ASSERT_TRUE(s->completeSession());
    }
    ASSERT_TRUE(comp.createFinal()) << comp.lastError().toStdString();
    ASSERT_TRUE(comp.hasFinal());
    EXPECT_FALSE(comp.createFinal());
    ASSERT_EQ(comp.finalStandings().size(), kStations);
    EXPECT_EQ(comp.finalStatus(), QStringLiteral("IN_PROGRESS"));
    EXPECT_EQ(comp.finalStageShot(), 12);
    EXPECT_TRUE(comp.finalFormatText().contains(QStringLiteral("8 finalists")));

    // Each station starts its own athlete's final session.
    for (int i = 0; i < kStations; ++i) {
        const qint64 session = finalist(athletes[static_cast<std::size_t>(i)]).value("sessionId").toLongLong();
        StationController* s = range_->station(i);
        ASSERT_TRUE(s->startPreparedSession(session)) << s->lastError().toStdString();
        EXPECT_EQ(s->sessionKind(), QStringLiteral("FINAL"));
        EXPECT_EQ(s->plannedShots(), 24);
        ASSERT_TRUE(s->setSighterMode(false));
    }
    EXPECT_FALSE(range_->station(0)->startPreparedSession(
        finalist(athletes[1]).value("sessionId").toLongLong()));  // already started

    // 12 shots: stations 6 and 7 tie for the lowest total.
    for (int i = 0; i < kStations; ++i) {
        fire(i, i < 6 ? 2.0 * i : 14.0, 12);
    }
    EXPECT_EQ(comp.finalStatus(), QStringLiteral("TIE_AT_ELIMINATION"));
    EXPECT_TRUE(finalist(athletes[6]).value("tied").toBool());
    EXPECT_TRUE(finalist(athletes[7]).value("tied").toBool());
    EXPECT_FALSE(finalist(athletes[5]).value("tied").toBool());
    EXPECT_FALSE(comp.recordFinalDecision(athletes[5], "Ref", "shoot-off"));
    ASSERT_TRUE(comp.recordFinalDecision(athletes[7], "Ref", "shoot-off 9.9 against 10.3"))
        << comp.lastError().toStdString();
    EXPECT_EQ(finalist(athletes[7]).value("place").toInt(), 8);
    EXPECT_EQ(comp.finalStageShot(), 14);

    // Two shots per stage; the lowest of the remaining athletes drops each time.
    for (int stage = 14, active = 7; stage <= 24; stage += 2, --active) {
        for (int i = 0; i < active; ++i) {
            fire(i, i < 6 ? 2.0 * i : 14.0, 2);
        }
        EXPECT_EQ(finalist(athletes[static_cast<std::size_t>(active - 1)]).value("place").toInt(),
                  active)
            << "after shot " << stage;
    }
    EXPECT_EQ(comp.finalStatus(), QStringLiteral("FINISHED"));
    EXPECT_EQ(finalist(athletes[0]).value("place").toInt(), 1);
    EXPECT_EQ(finalist(athletes[0]).value("shots").toInt(), 24);
    EXPECT_EQ(comp.finalStandings()[0].toMap().value("athleteId").toLongLong(), athletes[0]);
    for (int i = 0; i < kStations; ++i) {
        EXPECT_TRUE(range_->station(i)->completeSession());
    }
}
