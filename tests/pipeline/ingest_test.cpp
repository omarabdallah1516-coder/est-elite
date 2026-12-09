#include "est/pipeline/ingest.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "../data/test_support.hpp"
#include "../locate/layouts.hpp"
#include "est/rules/rule_set.hpp"
#include "est/scoring/score.hpp"

using est::pipeline::IngestContext;
using est::pipeline::IngestOutcome;
using est::proto::DeviceKind;
using est::proto::ShotEvent;

namespace {

constexpr std::uint32_t kClockHz = 80'000'000;  // 12.5 ns ticks

const est::scoring::TargetSpec& pistol() {
    return est::rules::find_builtin("ISSF_10M_AIR_PISTOL", "2023.3").target;
}

/// A noiseless event for an impact at (x, y) as a target with `layout` would report it.
ShotEvent make_event(const est::locate::SensorLayout& layout, double x, double y,
                     double temperature_c = 20.0, int triggered_channels = 4) {
    const double c = est::locate::speed_of_sound_mm_per_us(temperature_c);
    std::vector<double> t;
    for (const auto& s : layout.positions) {
        t.push_back(std::hypot(x - s.x_mm, y - s.y_mm) / c);
    }
    const double first = *std::min_element(t.begin(), t.end());
    ShotEvent event;
    event.trigger_ticks = 1'000'000;
    event.clock_hz = kClockHz;
    event.temperature_centi_c = static_cast<std::int16_t>(std::lround(temperature_c * 100.0));
    for (std::size_t i = 0; i < t.size(); ++i) {
        ShotEvent::Channel ch;
        ch.triggered = static_cast<int>(i) < triggered_channels;
        ch.arrival_offset_ticks =
            static_cast<std::uint32_t>(std::lround((t[i] - first) * kClockHz / 1e6));
        ch.peak = 1000;
        event.channels.push_back(ch);
    }
    return event;
}

est::proto::Hello hello(DeviceKind kind, std::string id = "SIM-0001") {
    est::proto::Hello h;
    h.kind = kind;
    h.device_id = std::move(id);
    h.firmware_version = "test-1";
    h.channel_count = 4;
    h.clock_hz = kClockHz;
    return h;
}

class IngestTest : public ::testing::Test {
protected:
    void SetUp() override {
        db_.emplace(est::data::Database::open((dir_.path() / "est.db").string()));
        auto& c = db_->connection();
        athlete_ = est::test::insert_athlete(c);
        session_ = est::test::insert_session(c, athlete_, "SIMULATION");
        ctx_.session_id = session_;
        ctx_.device_id = est::pipeline::register_device(*db_, hello(DeviceKind::Simulator));
        ctx_.device_kind = DeviceKind::Simulator;
        ctx_.layout = est::test::square_layout();
        ctx_.localization.timing_sigma_us = 0.02;
        ctx_.target = &pistol();
    }

    est::pipeline::IngestResult ingest(std::uint32_t seq, const ShotEvent& event) {
        return est::pipeline::ingest_shot(*db_, ctx_, seq, event, est::proto::encode(event));
    }

    std::int64_t rows(std::string_view table) {
        return est::test::count_rows(db_->connection(), table);
    }

    est::test::TempDir dir_;
    std::optional<est::data::Database> db_;
    std::int64_t athlete_ = 0;
    std::int64_t session_ = 0;
    IngestContext ctx_;
};

}  // namespace

TEST_F(IngestTest, StoresRawEventAndScoredShot) {
    const auto r = ingest(1, make_event(ctx_.layout, 12.0, -7.0));
    ASSERT_EQ(r.outcome, IngestOutcome::Stored);
    ASSERT_EQ(r.localization.status, est::locate::LocalizationStatus::Ok);
    EXPECT_NEAR(r.localization.position.x_mm, 12.0, 0.01);
    EXPECT_NEAR(r.localization.position.y_mm, -7.0, 0.01);
    ASSERT_TRUE(r.score.has_value());
    const auto expected = est::scoring::score_shot(pistol(), 12.0, -7.0);
    EXPECT_EQ(r.score->decimal_tenths, expected.decimal_tenths);
    EXPECT_EQ(r.shot_number, 1);
    EXPECT_EQ(r.series_number, 1);

    est::data::Statement s(db_->connection(),
                           "SELECT raw_event_id, data_source, validation_status, decimal_tenths, "
                           "x_mm FROM shots WHERE id = ?");
    s.bind(1, r.shot_id);
    ASSERT_TRUE(s.step());
    EXPECT_EQ(s.column_int64(0), r.raw_event_id);
    EXPECT_EQ(s.column_text(1), "SIMULATION");
    EXPECT_EQ(s.column_text(2), "VALID");
    EXPECT_EQ(s.column_int64(3), expected.decimal_tenths);
    EXPECT_NEAR(s.column_double(4), 12.0, 0.01);

    // The stored raw payload decodes back to the same measurement.
    est::data::Statement raw(db_->connection(),
                             "SELECT payload, device_seq FROM raw_shot_events WHERE id = ?");
    raw.bind(1, r.raw_event_id);
    ASSERT_TRUE(raw.step());
    const auto decoded = est::proto::decode_shot_event(raw.column_blob(0));
    EXPECT_EQ(decoded.channels.size(), 4u);
    EXPECT_EQ(raw.column_int64(1), 1);
}

TEST_F(IngestTest, RepeatedSequenceIsDuplicateAndWritesNothing) {
    const auto event = make_event(ctx_.layout, 0.0, 0.0);
    ASSERT_EQ(ingest(7, event).outcome, IngestOutcome::Stored);
    const auto again = ingest(7, event);
    EXPECT_EQ(again.outcome, IngestOutcome::Duplicate);
    EXPECT_EQ(rows("raw_shot_events"), 1);
    EXPECT_EQ(rows("shots"), 1);
    // A new sequence is a new shot even with identical measurements.
    EXPECT_EQ(ingest(8, event).outcome, IngestOutcome::Stored);
    EXPECT_EQ(rows("shots"), 2);
}

TEST_F(IngestTest, ReusedSequenceWithDifferentDataIsConflict) {
    ASSERT_EQ(ingest(5, make_event(ctx_.layout, 0.0, 0.0)).outcome, IngestOutcome::Stored);
    // e.g. the target lost its counter after a reset and numbers a new shot 5 again
    EXPECT_EQ(ingest(5, make_event(ctx_.layout, 30.0, 10.0)).outcome, IngestOutcome::Conflict);
    EXPECT_EQ(rows("raw_shot_events"), 1);
    EXPECT_EQ(rows("shots"), 1);
}

TEST_F(IngestTest, ChannelCountMismatchIsRejected) {
    auto event = make_event(ctx_.layout, 0.0, 0.0);
    event.channels.pop_back();
    EXPECT_THROW((void)ingest(1, event), std::invalid_argument);
    EXPECT_EQ(rows("raw_shot_events"), 0);
}

TEST_F(IngestTest, NumbersShotsIntoSeriesOfTenAndSightersSeparately) {
    ctx_.sighter = true;
    for (std::uint32_t i = 1; i <= 3; ++i) {
        const auto r = ingest(i, make_event(ctx_.layout, 1.0, 1.0));
        EXPECT_EQ(r.shot_number, static_cast<int>(i));
        EXPECT_EQ(r.series_number, 1);
    }
    ctx_.sighter = false;
    for (std::uint32_t i = 1; i <= 21; ++i) {
        const auto r = ingest(100 + i, make_event(ctx_.layout, 1.0, 1.0));
        EXPECT_EQ(r.shot_number, static_cast<int>(i));
        EXPECT_EQ(r.series_number, static_cast<int>((i - 1) / 10 + 1)) << "shot " << i;
    }
    EXPECT_EQ(rows("shots"), 24);
}

TEST_F(IngestTest, UnlocatableEventIsKeptAsInvalidShot) {
    const auto r = ingest(1, make_event(ctx_.layout, 5.0, 5.0, 20.0, /*triggered=*/2));
    ASSERT_EQ(r.outcome, IngestOutcome::Stored);
    EXPECT_EQ(r.localization.status, est::locate::LocalizationStatus::TooFewChannels);
    EXPECT_FALSE(r.score.has_value());
    est::data::Statement s(db_->connection(),
                           "SELECT validation_status, x_mm IS NULL, decimal_tenths IS NULL "
                           "FROM shots WHERE id = ?");
    s.bind(1, r.shot_id);
    ASSERT_TRUE(s.step());
    EXPECT_EQ(s.column_text(0), "INVALID");
    EXPECT_EQ(s.column_int64(1), 1);
    EXPECT_EQ(s.column_int64(2), 1);
    EXPECT_EQ(rows("raw_shot_events"), 1);
}

TEST_F(IngestTest, ShotsOutsideARunningSessionAreKeptButNotScored) {
    for (const char* state : {"PREPARATION", "PAUSED"}) {
        ctx_.session_id =
            est::test::insert_session(db_->connection(), athlete_, "SIMULATION", state);
        const auto r = ingest(state[0] == 'P' && state[1] == 'R' ? 50 : 51,
                              make_event(ctx_.layout, 4.0, 3.0));
        ASSERT_EQ(r.outcome, IngestOutcome::Stored);
        EXPECT_FALSE(r.score.has_value());
        ASSERT_TRUE(r.status_reason.has_value());
        EXPECT_EQ(*r.status_reason, std::string("fired while the session was ") + state);
        est::data::Statement s(db_->connection(),
                               "SELECT validation_status, x_mm, decimal_tenths IS NULL, "
                               "status_reason FROM shots WHERE id = ?");
        s.bind(1, r.shot_id);
        ASSERT_TRUE(s.step());
        EXPECT_EQ(s.column_text(0), "INVALID");
        EXPECT_NEAR(s.column_double(1), 4.0, 0.01);  // position kept for the referee
        EXPECT_EQ(s.column_int64(2), 1);
        EXPECT_EQ(s.column_text(3), *r.status_reason);
    }
}

TEST_F(IngestTest, ValidShotHasNoReasonAndFailedLocalizationSaysWhy) {
    const auto ok = ingest(1, make_event(ctx_.layout, 0.0, 0.0));
    EXPECT_FALSE(ok.status_reason.has_value());
    const auto bad = ingest(2, make_event(ctx_.layout, 0.0, 0.0, 20.0, 2));
    ASSERT_TRUE(bad.status_reason.has_value());
    EXPECT_EQ(*bad.status_reason, "localization: TOO_FEW_CHANNELS");
}

TEST_F(IngestTest, LargeUncertaintyMarksBoundaryUncertain) {
    ctx_.localization.timing_sigma_us = 1.0;  // ~0.6 mm r95: wider than a pistol decimal (0.8 mm)
    const auto r = ingest(1, make_event(ctx_.layout, 20.0, 0.0));
    ASSERT_TRUE(r.range.has_value());
    EXPECT_TRUE(r.range->boundary_uncertain);
    est::data::Statement s(db_->connection(), "SELECT validation_status FROM shots WHERE id = ?");
    s.bind(1, r.shot_id);
    ASSERT_TRUE(s.step());
    EXPECT_EQ(s.column_text(0), "BOUNDARY_UNCERTAIN");
    ASSERT_TRUE(r.status_reason.has_value());
    EXPECT_NE(r.status_reason->find("spans"), std::string::npos);
}

TEST_F(IngestTest, SimulatorShotsAreRefusedInRealHardwareSession) {
    ctx_.session_id = est::test::insert_session(db_->connection(), athlete_, "REAL_HARDWARE");
    EXPECT_THROW((void)ingest(1, make_event(ctx_.layout, 0.0, 0.0)), std::logic_error);
    EXPECT_EQ(rows("raw_shot_events"), 0);
    EXPECT_EQ(rows("shots"), 0);
}

TEST_F(IngestTest, ClosedSessionRejectsShotAndKeepsNothing) {
    ctx_.session_id =
        est::test::insert_session(db_->connection(), athlete_, "SIMULATION", "COMPLETED");
    EXPECT_THROW((void)ingest(1, make_event(ctx_.layout, 0.0, 0.0)), est::data::SqliteError);
    EXPECT_EQ(rows("raw_shot_events"), 0);
    EXPECT_EQ(rows("shots"), 0);
}

TEST_F(IngestTest, ImplausibleEventTemperatureUsesFallback) {
    // Arrivals generated at 0 °C but the event reports an impossible temperature.
    auto event = make_event(ctx_.layout, 40.0, 30.0, 0.0);
    event.temperature_centi_c = -20000;  // -200 °C
    ctx_.fallback_temperature_c = 0.0;
    const auto good = ingest(1, event);
    EXPECT_NEAR(good.localization.position.x_mm, 40.0, 0.01);
    EXPECT_NEAR(good.localization.position.y_mm, 30.0, 0.01);

    ctx_.fallback_temperature_c = 30.0;  // wrong fallback: position is visibly off
    const auto off = ingest(2, event);
    const double err = std::hypot(off.localization.position.x_mm - 40.0,
                                  off.localization.position.y_mm - 30.0);
    EXPECT_GT(err, 0.5);
}

TEST_F(IngestTest, MissingTargetSpecIsALogicError) {
    ctx_.target = nullptr;
    EXPECT_THROW((void)ingest(1, make_event(ctx_.layout, 0.0, 0.0)), std::logic_error);
}

TEST(RegisterDevice, ReturnsSameIdAndRefusesKindChange) {
    est::test::TempDir dir;
    auto db = est::data::Database::open((dir.path() / "est.db").string());
    const auto id = est::pipeline::register_device(db, hello(DeviceKind::HardwareTarget, "T-1"));
    EXPECT_EQ(est::pipeline::register_device(db, hello(DeviceKind::HardwareTarget, "T-1")), id);
    EXPECT_NE(est::pipeline::register_device(db, hello(DeviceKind::HardwareTarget, "T-2")), id);
    EXPECT_THROW((void)est::pipeline::register_device(db, hello(DeviceKind::Simulator, "T-1")),
                 std::logic_error);
    EXPECT_EQ(est::test::count_rows(db.connection(), "devices"), 2);
}

TEST(RegisterDevice, DataSourceFollowsDeviceKind) {
    EXPECT_EQ(est::pipeline::data_source_for(DeviceKind::Simulator),
              est::core::DataSource::Simulation);
    EXPECT_EQ(est::pipeline::data_source_for(DeviceKind::HardwareTarget),
              est::core::DataSource::RealHardware);
}
