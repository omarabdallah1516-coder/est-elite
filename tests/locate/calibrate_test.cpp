#include "est/locate/calibrate.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "est/locate/localize.hpp"
#include "est/sim/acoustic_model.hpp"
#include "layouts.hpp"

namespace {

std::vector<est::locate::ReferenceEvent> reference_grid(est::sim::AcousticTargetModel& model) {
    std::vector<est::locate::ReferenceEvent> events;
    for (double x = -60.0; x <= 60.0; x += 20.0) {
        for (double y = -60.0; y <= 60.0; y += 20.0) {
            events.push_back({{x, y}, model.simulate({x, y}, 5000.0 + x)});
        }
    }
    return events;  // 49 events
}

double worst_error(const est::locate::SensorLayout& layout, est::sim::AcousticTargetModel& model,
                   double c) {
    double worst = 0.0;
    for (double x = -50.0; x <= 50.0; x += 25.0) {
        for (double y = -50.0; y <= 50.0; y += 25.0) {
            const auto r = est::locate::localize(layout, model.simulate({x, y}, 0.0), c);
            worst = std::max(worst, std::hypot(r.position.x_mm - x, r.position.y_mm - y));
        }
    }
    return worst;
}

}  // namespace

TEST(Calibrate, RecoversMisplacedSensorsAndDelays) {
    auto truth = est::test::square_layout();
    truth.positions[0] = {-101.2, 99.1};
    truth.positions[1] = {100.8, 101.4};
    truth.positions[2] = {99.3, -100.9};
    truth.positions[3] = {-100.4, -98.8};
    truth.channel_delay_us = {1.8, -0.6, 0.0, -1.2};  // zero mean

    est::sim::AcousticModelConfig config;
    config.true_layout = truth;
    config.timing_sigma_us = 0.05;
    config.seed = 11;
    est::sim::AcousticTargetModel model(config);
    const double c = est::locate::speed_of_sound_mm_per_us(20.0);
    const auto nominal = est::test::square_layout();

    const double before = worst_error(nominal, model, c);
    const auto fit = est::locate::calibrate(nominal, reference_grid(model), c,
                                            {.timing_sigma_us = 0.05, .max_iterations = 100});
    ASSERT_TRUE(fit.converged);
    EXPECT_EQ(fit.events_used, 49);
    EXPECT_LT(fit.residual_rms_us, 0.08);
    // Delays and sensor positions partly trade off when reference shots cover only the
    // centre of the target, so each fitted value is checked against its own reported
    // uncertainty (3 sigma) rather than a fixed number. What matters for scoring is the
    // localization error afterwards, checked below.
    for (std::size_t i = 0; i < 4; ++i) {
        const double pos_err = std::hypot(fit.layout.positions[i].x_mm - truth.positions[i].x_mm,
                                          fit.layout.positions[i].y_mm - truth.positions[i].y_mm);
        const double delay_err =
            std::abs(fit.layout.channel_delay_us[i] - truth.channel_delay_us[i]);
        EXPECT_LT(pos_err, 3.0 * std::sqrt(2.0) * fit.position_sigma_mm[i]) << "sensor " << i;
        EXPECT_LT(delay_err, 3.0 * fit.delay_sigma_us[i]) << "sensor " << i;
        EXPECT_LT(fit.position_sigma_mm[i], 0.2);
        EXPECT_LT(fit.delay_sigma_us[i], 0.5);
    }
    const double after = worst_error(fit.layout, model, c);
    EXPECT_GT(before, 1.0);   // an uncalibrated target is millimetres off
    EXPECT_LT(after, 0.15);   // calibration brings it back near the noise level
    RecordProperty("worst_error_before_mm", std::to_string(before));
    RecordProperty("worst_error_after_mm", std::to_string(after));
}

TEST(Calibrate, RefusesWithTooFewEvents) {
    auto layout = est::test::square_layout();
    est::sim::AcousticModelConfig config;
    config.true_layout = layout;
    config.timing_sigma_us = 0.0;
    est::sim::AcousticTargetModel model(config);
    std::vector<est::locate::ReferenceEvent> events = {{{0, 0}, model.simulate({0, 0}, 0)},
                                                       {{10, 0}, model.simulate({10, 0}, 0)}};
    EXPECT_THROW((void)est::locate::calibrate(layout, events, 0.343), std::invalid_argument);
}

TEST(Calibrate, UsesEachEventsOwnSpeedOfSound) {
    auto truth = est::test::square_layout();
    truth.positions[1] = {100.8, 101.4};
    truth.channel_delay_us = {0.5, -0.5, 0.25, -0.25};
    std::vector<est::locate::ReferenceEvent> events;
    for (const double temperature : {14.0, 26.0}) {
        est::sim::AcousticModelConfig config;
        config.true_layout = truth;
        config.temperature_c = temperature;
        config.timing_sigma_us = 0.02;
        config.seed = 5;
        est::sim::AcousticTargetModel model(config);
        for (auto e : reference_grid(model)) {
            e.speed_mm_per_us = est::locate::speed_of_sound_mm_per_us(temperature);
            events.push_back(e);
        }
    }
    const double c20 = est::locate::speed_of_sound_mm_per_us(20.0);
    const est::locate::CalibrationOptions options{.timing_sigma_us = 0.02, .max_iterations = 100};
    const auto fit = est::locate::calibrate(est::test::square_layout(), events, c20, options);
    ASSERT_TRUE(fit.converged);
    EXPECT_LT(fit.residual_rms_us, 0.03);
    EXPECT_LT(std::hypot(fit.layout.positions[1].x_mm - 100.8,
                         fit.layout.positions[1].y_mm - 101.4),
              0.1);
    // Ignoring the temperature leaves a misfit far above the timing noise.
    for (auto& e : events) {
        e.speed_mm_per_us = 0.0;
    }
    const auto blind = est::locate::calibrate(est::test::square_layout(), events, c20, options);
    EXPECT_GT(blind.residual_rms_us, 0.1);

    events.front().speed_mm_per_us = -1.0;
    EXPECT_THROW((void)est::locate::calibrate(est::test::square_layout(), events, c20, options),
                 std::invalid_argument);
}
