// Calibration from a recorded session (SIMULATION data from the physical model).

#include "est/calibration/profile.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>

#include "../data/test_support.hpp"
#include "../locate/layouts.hpp"
#include "est/pipeline/ingest.hpp"
#include "est/proto/messages.hpp"
#include "est/rules/rule_set.hpp"
#include "est/sim/acoustic_model.hpp"

using est::calibration::FitOptions;
using est::validation::ReferenceShot;

namespace {

constexpr std::uint32_t kClockHz = 80'000'000;

est::locate::SensorLayout misplaced_truth() {
    auto truth = est::test::square_layout();
    truth.positions = {{-101.4, 99.2}, {100.9, 101.3}, {99.2, -100.8}, {-100.6, -98.7}};
    truth.channel_delay_us = {1.5, -0.5, 0.25, -1.25};
    return truth;
}

/// What the target firmware would send for these arrival times.
est::proto::ShotEvent to_event(const est::locate::ArrivalSet& arrivals, double temperature_c) {
    double first = 1e300;
    for (const auto& t : arrivals.arrival_us) {
        if (t) {
            first = std::min(first, *t);
        }
    }
    est::proto::ShotEvent e;
    e.trigger_ticks = 5'000'000;
    e.clock_hz = kClockHz;
    e.temperature_centi_c = static_cast<std::int16_t>(std::lround(temperature_c * 100.0));
    for (const auto& t : arrivals.arrival_us) {
        est::proto::ShotEvent::Channel ch;
        ch.triggered = t.has_value();
        ch.arrival_offset_ticks =
            t ? static_cast<std::uint32_t>(std::lround((*t - first) * kClockHz / 1e6)) : 0;
        ch.peak = 900;
        e.channels.push_back(ch);
    }
    return e;
}

class CalibrationTest : public ::testing::Test {
protected:
    void SetUp() override {
        db_.emplace(est::data::Database::open((dir_.path() / "est.db").string()));
        auto& c = db_->connection();
        session_ = est::test::insert_session(c, est::test::insert_athlete(c), "SIMULATION");
        est::proto::Hello hello;
        hello.kind = est::proto::DeviceKind::Simulator;
        hello.device_id = "SIM-CAL-1";
        hello.firmware_version = "test";
        hello.channel_count = 4;
        hello.clock_hz = kClockHz;
        ctx_.session_id = session_;
        ctx_.device_id = est::pipeline::register_device(*db_, hello);
        ctx_.device_kind = est::proto::DeviceKind::Simulator;
        ctx_.layout = est::test::square_layout();  // nominal: what the app uses uncalibrated
        ctx_.localization.timing_sigma_us = 0.05;
        ctx_.target = &est::rules::find_builtin("ISSF_10M_AIR_PISTOL", "2023.3").target;

        options_.initial = est::test::square_layout();
        options_.timing_sigma_us = 0.05;
    }

    /// Fires a 5 x 5 grid of reference shots (numbers 1..25) and returns the reference.
    std::vector<ReferenceShot> fire_grid(double temperature_c = 22.0,
                                         std::optional<double> reported_c = {}) {
        est::sim::AcousticModelConfig config;
        config.true_layout = misplaced_truth();
        config.temperature_c = temperature_c;
        config.timing_sigma_us = 0.05;
        config.seed = 3;
        est::sim::AcousticTargetModel model(config);
        std::vector<ReferenceShot> reference;
        int n = 0;
        for (double x = -60.0; x <= 60.0; x += 30.0) {
            for (double y = -60.0; y <= 60.0; y += 30.0) {
                const auto event = to_event(model.simulate({x, y}, 1000.0),
                                            reported_c.value_or(temperature_c));
                const auto r = est::pipeline::ingest_shot(*db_, ctx_, ++seq_, event,
                                                          est::proto::encode(event));
                EXPECT_EQ(r.outcome, est::pipeline::IngestOutcome::Stored);
                reference.push_back({++n, {x, y}});
                nominal_worst_mm_ = std::max(
                    nominal_worst_mm_, std::hypot(r.localization.position.x_mm - x,
                                                  r.localization.position.y_mm - y));
            }
        }
        return reference;
    }

    est::test::TempDir dir_;
    std::optional<est::data::Database> db_;
    std::int64_t session_ = 0;
    est::pipeline::IngestContext ctx_;
    FitOptions options_;
    std::uint32_t seq_ = 0;
    double nominal_worst_mm_ = 0.0;
};

}  // namespace

TEST_F(CalibrationTest, FitsStoresAndReloadsAProfile) {
    const auto reference = fire_grid();
    const auto report = est::calibration::fit_from_session(*db_, session_, reference, options_);
    ASSERT_TRUE(report.acceptable()) << report.problems.front();
    const auto& p = report.profile;
    EXPECT_EQ(p.device_name, "SIM-CAL-1");
    EXPECT_EQ(p.data_source, "SIMULATION");
    EXPECT_EQ(p.reference_shots, 25);
    EXPECT_TRUE(report.missing_shots.empty());
    EXPECT_LT(report.fit.residual_rms_us, 0.08);
    // Shots located with a fit that never saw them land close to the truth, whereas the
    // nominal layout was millimetres off.
    EXPECT_GT(nominal_worst_mm_, 1.0);
    EXPECT_LT(p.holdout_error_p95_mm, 0.3);
    EXPECT_GE(p.holdout_error_max_mm, p.holdout_error_p95_mm);
    EXPECT_GE(p.model_sigma_mm, 0.0);
    EXPECT_LT(p.model_sigma_mm, 0.3);
    ASSERT_EQ(report.shots.size(), 25u);
    for (const auto& s : report.shots) {
        EXPECT_TRUE(s.located.has_value()) << "shot " << s.shot_number;
    }

    const auto id = est::calibration::store_profile(*db_, report, "officer");
    const auto loaded = est::calibration::latest_profile(*db_, ctx_.device_id);
    ASSERT_TRUE(loaded);
    EXPECT_EQ(loaded->id, id);
    EXPECT_EQ(loaded->device_name, "SIM-CAL-1");
    ASSERT_EQ(loaded->layout.positions.size(), 4u);
    for (std::size_t i = 0; i < 4; ++i) {
        EXPECT_DOUBLE_EQ(loaded->layout.positions[i].x_mm, p.layout.positions[i].x_mm);
        EXPECT_DOUBLE_EQ(loaded->layout.channel_delay_us[i], p.layout.channel_delay_us[i]);
    }
    EXPECT_DOUBLE_EQ(loaded->model_sigma_mm, p.model_sigma_mm);
    EXPECT_DOUBLE_EQ(loaded->holdout_error_p95_mm, p.holdout_error_p95_mm);
    EXPECT_EQ(loaded->source_session_id, session_);
    EXPECT_EQ(est::calibration::list_profiles(*db_).size(), 1u);
    EXPECT_EQ(est::calibration::list_profiles(*db_, ctx_.device_id + 1).size(), 0u);
    EXPECT_FALSE(est::calibration::latest_profile(*db_, ctx_.device_id + 1));

    auto& c = db_->connection();
    {
        est::data::Statement a(c, "SELECT count(*) FROM audit_log WHERE action = "
                                  "'STORE_CALIBRATION' AND entity_id = ?");
        a.bind(1, id);
        ASSERT_TRUE(a.step());
        EXPECT_EQ(a.column_int64(0), 1);
    }
    // Profiles are measurements: never edited or deleted.
    EXPECT_THROW(c.execute("UPDATE calibration_profiles SET notes = 'x'"), est::data::SqliteError);
    EXPECT_THROW(c.execute("DELETE FROM calibration_profiles"), est::data::SqliteError);

    // A newer profile supersedes the older one for new sessions.
    const auto id2 = est::calibration::store_profile(*db_, report, "officer");
    EXPECT_EQ(est::calibration::latest_profile(*db_, ctx_.device_id)->id, id2);
}

TEST_F(CalibrationTest, ASessionKeepsTheProfileItWasStartedWith) {
    const auto report =
        est::calibration::fit_from_session(*db_, session_, fire_grid(), options_);
    ASSERT_TRUE(report.acceptable());
    const auto first = est::calibration::store_profile(*db_, report, "officer");
    const auto second = est::calibration::store_profile(*db_, report, "officer");
    EXPECT_FALSE(est::calibration::session_profile_id(*db_, session_));
    est::calibration::bind_session(*db_, session_, first);
    EXPECT_EQ(est::calibration::session_profile_id(*db_, session_), first);
    EXPECT_THROW(est::calibration::bind_session(*db_, session_, second), est::data::SqliteError);
    EXPECT_EQ(est::calibration::session_profile_id(*db_, session_), first);
    EXPECT_THROW(est::calibration::bind_session(*db_, 9999, first), std::invalid_argument);
    EXPECT_THROW((void)est::calibration::session_profile_id(*db_, 9999), std::invalid_argument);
}

TEST_F(CalibrationTest, WrongShotNumbersAreRefused) {
    auto reference = fire_grid();
    // The person transcribing the card swapped two shots.
    std::swap(reference[3].position, reference[17].position);
    const auto report = est::calibration::fit_from_session(*db_, session_, reference, options_);
    ASSERT_FALSE(report.acceptable());
    const bool mentions_numbering =
        std::any_of(report.problems.begin(), report.problems.end(), [](const std::string& p) {
            return p.find("shot numbering") != std::string::npos;
        });
    EXPECT_TRUE(mentions_numbering);
    EXPECT_THROW((void)est::calibration::store_profile(*db_, report, "officer"),
                 std::invalid_argument);
    EXPECT_TRUE(est::calibration::list_profiles(*db_).empty());
}

TEST_F(CalibrationTest, TooFewShotsAreRefusedAndMissingShotsListed) {
    auto reference = fire_grid();
    reference.resize(6);
    reference.push_back({99, {0.0, 0.0}});
    const auto report = est::calibration::fit_from_session(*db_, session_, reference, options_);
    EXPECT_FALSE(report.acceptable());
    EXPECT_EQ(report.missing_shots, std::vector<int>{99});
    EXPECT_EQ(report.profile.reference_shots, 6);
}

TEST_F(CalibrationTest, ShotsWithoutTemperatureAreNotUsed) {
    const auto reference = fire_grid(22.0, 300.0);  // out of range: no valid reading
    const auto report = est::calibration::fit_from_session(*db_, session_, reference, options_);
    EXPECT_FALSE(report.acceptable());
    EXPECT_EQ(report.profile.reference_shots, 0);
    EXPECT_NE(report.problems.front().find("temperature"), std::string::npos);
}

TEST_F(CalibrationTest, RejectsUnknownOrEmptySessions) {
    EXPECT_THROW((void)est::calibration::fit_from_session(*db_, 9999, {}, options_),
                 std::invalid_argument);
    EXPECT_THROW((void)est::calibration::fit_from_session(*db_, session_, {}, options_),
                 std::invalid_argument);  // no shots yet
}
