// StationController end to end against the simulated target (all SIMULATION data).

#include <QCoreApplication>
#include <QElapsedTimer>

#include <gtest/gtest.h>

#include <cmath>
#include <functional>

#include "../data/test_support.hpp"
#include "../locate/layouts.hpp"
#include "est/app/station_controller.hpp"
#include "est/device/simulated_target.hpp"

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

class ControllerTest : public ::testing::Test {
protected:
    void SetUp() override {
        est::device::SimulatedTargetOptions sim;
        sim.model.true_layout = est::test::square_layout();
        sim.model.timing_sigma_us = 0.0;
        sim.heartbeat_interval_ms = 100;
        target_.emplace(sim);
        ASSERT_TRUE(target_->listen());

        StationController::Options o;
        o.database_path = QString::fromStdString((dir_.path() / "est.db").string());
        o.actor = QStringLiteral("test-officer");
        o.discovery_port = 0;
        o.link.silence_timeout_ms = 1000;
        o.link.min_backoff_ms = 50;
        o.link.max_backoff_ms = 200;
        controller_.emplace(o);
        athlete_ = controller_->createAthlete(QStringLiteral("Mona"), QStringLiteral("Hassan"),
                                              QString());
        ASSERT_GT(athlete_, 0);
    }

    void connect_and_start(const QString& kind = QStringLiteral("TRAINING"), int planned = 0) {
        ASSERT_TRUE(controller_->connectToTarget(QStringLiteral("127.0.0.1"), target_->port()));
        ASSERT_TRUE(wait_for([&] { return controller_->targetOnline(); }));
        ASSERT_TRUE(controller_->startSession(athlete_, kind, QStringLiteral("ISSF_10M_AIR_PISTOL"),
                                              QStringLiteral("2023.2"), planned))
            << controller_->lastError().toStdString();
    }

    est::test::TempDir dir_;
    std::optional<est::device::SimulatedTarget> target_;
    std::optional<StationController> controller_;
    qint64 athlete_ = 0;
};

}  // namespace

TEST_F(ControllerTest, SessionNeedsAnOnlineTarget) {
    EXPECT_FALSE(controller_->startSession(athlete_, QStringLiteral("TRAINING"),
                                           QStringLiteral("ISSF_10M_AIR_PISTOL"),
                                           QStringLiteral("2023.2"), 0));
    EXPECT_TRUE(controller_->lastError().contains(QStringLiteral("connect to a target")));
    EXPECT_EQ(controller_->sessionState(), QStringLiteral("NONE"));
}

TEST_F(ControllerTest, SimulatorMakesASimulationSessionAndShotsArrive) {
    connect_and_start();
    EXPECT_TRUE(controller_->simulatedTarget());
    EXPECT_EQ(controller_->dataSource(), QStringLiteral("SIMULATION"));
    EXPECT_EQ(controller_->sessionState(), QStringLiteral("RUNNING"));
    EXPECT_FALSE(controller_->ruleSetVerified());  // shown as a warning in the UI
    EXPECT_FALSE(controller_->layoutCalibrated());
    EXPECT_EQ(controller_->ringDiameters().size(), 10);
    EXPECT_DOUBLE_EQ(controller_->ringDiameters().front().toDouble(), 155.5);
    EXPECT_TRUE(controller_->sighterMode());  // sessions open with sighters

    target_->fire({0.0, 0.0});  // a sighter
    ASSERT_TRUE(wait_for([&] { return controller_->shots()->rowCount() == 1; }));
    ASSERT_TRUE(controller_->setSighterMode(false));
    target_->fire({0.0, 0.0});
    target_->fire({20.0, 0.0});
    ASSERT_TRUE(wait_for([&] { return controller_->shots()->rowCount() == 3; }));

    const auto& items = controller_->shots()->items();
    EXPECT_TRUE(items[0].sighter);
    EXPECT_FALSE(items[1].sighter);
    EXPECT_EQ(items[1].number, 1);
    EXPECT_EQ(items[1].decimal_tenths, 109);
    EXPECT_EQ(controller_->scoredShots(), 2);
    EXPECT_EQ(controller_->totalText(),
              est::app::format_tenths(109 + items[2].decimal_tenths));
    const auto idx = controller_->shots()->index(1);
    EXPECT_EQ(controller_->shots()->data(idx, est::app::ShotListModel::ScoreTextRole).toString(),
              QStringLiteral("10.9"));
}

TEST_F(ControllerTest, QualificationLocksSightersAfterFirstMatchShot) {
    connect_and_start(QStringLiteral("QUALIFICATION"));
    ASSERT_TRUE(controller_->setSighterMode(false));
    target_->fire({1.0, 1.0});
    ASSERT_TRUE(wait_for([&] { return controller_->shots()->rowCount() == 1; }));
    EXPECT_FALSE(controller_->sightersAllowed());
    EXPECT_FALSE(controller_->setSighterMode(true));
    EXPECT_TRUE(controller_->lastError().contains(QStringLiteral("no longer allowed")));
}

TEST_F(ControllerTest, PausedShotIsShownInvalidWithReason) {
    connect_and_start();
    ASSERT_TRUE(controller_->setSighterMode(false));
    ASSERT_TRUE(controller_->pauseSession());
    EXPECT_EQ(controller_->sessionState(), QStringLiteral("PAUSED"));
    target_->fire({2.0, 2.0});
    ASSERT_TRUE(wait_for([&] { return controller_->shots()->rowCount() == 1; }));
    const auto& shot = controller_->shots()->items().front();
    EXPECT_EQ(shot.status, QStringLiteral("INVALID"));
    EXPECT_TRUE(shot.located);  // position kept for the referee
    EXPECT_EQ(shot.reason, QStringLiteral("fired while the session was PAUSED"));
    EXPECT_EQ(controller_->scoredShots(), 0);
    EXPECT_EQ(controller_->invalidShots(), 1);
    ASSERT_TRUE(controller_->resumeSession());
    EXPECT_EQ(controller_->sessionState(), QStringLiteral("RUNNING"));
}

TEST_F(ControllerTest, CompleteEndsScoringAndAbortNeedsReason) {
    connect_and_start(QStringLiteral("TRAINING"), 2);
    EXPECT_EQ(controller_->plannedShots(), 2);
    EXPECT_FALSE(controller_->abortSession(QStringLiteral("   ")));
    EXPECT_TRUE(controller_->lastError().contains(QStringLiteral("reason")));
    ASSERT_TRUE(controller_->completeSession());
    EXPECT_EQ(controller_->sessionState(), QStringLiteral("COMPLETED"));
    EXPECT_FALSE(controller_->pauseSession());

    // After completion the target's shots are held (not stored, not acknowledged).
    target_->fire({0.0, 0.0});
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 300) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    EXPECT_EQ(controller_->shots()->rowCount(), 0);
    EXPECT_EQ(target_->pendingCount(), 1u);

    // The next session receives the held shot.
    ASSERT_TRUE(controller_->startSession(athlete_, QStringLiteral("TRAINING"),
                                          QStringLiteral("ISSF_10M_AIR_PISTOL"),
                                          QStringLiteral("2023.2"), 0));
    ASSERT_TRUE(wait_for([&] { return target_->pendingCount() == 0; }));
    EXPECT_EQ(controller_->shots()->rowCount(), 1);
}

TEST_F(ControllerTest, CannotSwitchTargetDuringASession) {
    connect_and_start();
    EXPECT_FALSE(controller_->connectToTarget(QStringLiteral("127.0.0.1"), 1));
    EXPECT_TRUE(controller_->lastError().contains(QStringLiteral("finish or abort")));
    EXPECT_TRUE(controller_->targetOnline());
}

TEST_F(ControllerTest, AthleteValidationErrorsReachTheUi) {
    EXPECT_EQ(controller_->createAthlete(QStringLiteral(" "), QStringLiteral("X"), QString()), 0);
    EXPECT_FALSE(controller_->lastError().isEmpty());
    EXPECT_EQ(controller_->athletes().size(), 1);
    EXPECT_GT(controller_->createAthlete(QStringLiteral("Ali"), QStringLiteral("Saad"),
                                         QStringLiteral("EGY-7")),
              0);
    EXPECT_EQ(controller_->athletes().size(), 2);
    EXPECT_EQ(controller_->ruleSets().size(), 2);
}
