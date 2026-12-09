#include "est/locate/localize.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <random>

#include "est/sim/acoustic_model.hpp"
#include "layouts.hpp"

using est::locate::localize;
using est::locate::LocalizationStatus;
using est::locate::Point2;

namespace {

est::sim::AcousticModelConfig noiseless(const est::locate::SensorLayout& layout) {
    est::sim::AcousticModelConfig config;
    config.true_layout = layout;
    config.timing_sigma_us = 0.0;
    return config;
}

}  // namespace

TEST(SpeedOfSound, KnownValues) {
    EXPECT_NEAR(est::locate::speed_of_sound_mm_per_us(0.0), 0.3313, 1e-12);
    EXPECT_NEAR(est::locate::speed_of_sound_mm_per_us(20.0), 0.343214, 1e-6);  // 331.3 * sqrt(293.15 / 273.15)
    EXPECT_THROW((void)est::locate::speed_of_sound_mm_per_us(200.0), std::invalid_argument);
}

TEST(Localize, NoiselessRoundTripIsExactEverywhere) {
    const auto layout = est::test::square_layout();
    est::sim::AcousticTargetModel model(noiseless(layout));
    const double c = est::locate::speed_of_sound_mm_per_us(20.0);
    double worst = 0.0;
    for (double x = -90.0; x <= 90.0; x += 7.5) {
        for (double y = -90.0; y <= 90.0; y += 7.5) {
            // Large absolute times, like a free-running microsecond counter.
            const auto arrivals = model.simulate({x, y}, 4.2e9);
            const auto r = localize(layout, arrivals, c);
            ASSERT_EQ(r.status, LocalizationStatus::Ok) << x << "," << y;
            worst = std::max(worst, std::hypot(r.position.x_mm - x, r.position.y_mm - y));
        }
    }
    EXPECT_LT(worst, 1e-6);  // roadmap exit criterion: noise-free error < 1e-6 mm
}

TEST(Localize, ChannelDelaysAreRemoved) {
    auto layout = est::test::square_layout();
    layout.channel_delay_us = {3.0, -1.5, 0.7, 12.0};
    est::sim::AcousticTargetModel model(noiseless(layout));
    const auto r = localize(layout, model.simulate({12.0, -7.0}, 100.0),
                            est::locate::speed_of_sound_mm_per_us(20.0));
    ASSERT_EQ(r.status, LocalizationStatus::Ok);
    EXPECT_NEAR(r.position.x_mm, 12.0, 1e-6);
    EXPECT_NEAR(r.position.y_mm, -7.0, 1e-6);
}

TEST(Localize, ThreeChannelsStillSolveWithoutRedundancy) {
    const auto layout = est::test::square_layout();
    est::sim::AcousticTargetModel model(noiseless(layout));
    auto arrivals = model.simulate({5.0, 20.0}, 0.0);
    arrivals.arrival_us[2] = std::nullopt;
    const auto r = localize(layout, arrivals, est::locate::speed_of_sound_mm_per_us(20.0));
    ASSERT_EQ(r.status, LocalizationStatus::Ok);
    EXPECT_EQ(r.channels_used, 3);
    EXPECT_NEAR(r.position.x_mm, 5.0, 1e-6);
    EXPECT_NEAR(r.position.y_mm, 20.0, 1e-6);
}

TEST(Localize, TooFewChannelsIsReportedNotGuessed) {
    const auto layout = est::test::square_layout();
    est::locate::ArrivalSet arrivals{{1.0, std::nullopt, std::nullopt, 2.0}};
    const auto r = localize(layout, arrivals, 0.343);
    EXPECT_EQ(r.status, LocalizationStatus::TooFewChannels);
    EXPECT_EQ(r.channels_used, 2);
}

TEST(Localize, InconsistentChannelIsRejected) {
    const auto layout = est::test::square_layout();
    est::sim::AcousticTargetModel model(noiseless(layout));
    auto arrivals = model.simulate({0.0, 0.0}, 0.0);
    *arrivals.arrival_us[1] += 60.0;  // e.g. an echo triggered one channel late
    const auto r = localize(layout, arrivals, est::locate::speed_of_sound_mm_per_us(20.0));
    EXPECT_NE(r.status, LocalizationStatus::Ok);
}

TEST(Localize, MuzzleBlastLikeSimultaneousArrivalsLookCentral) {
    // A plane wave from the front reaches all sensors together. The solver returns the
    // centre: this is why the firmware must gate events (documented risk), and this test
    // pins the behaviour so it is never mistaken for a feature.
    const auto layout = est::test::square_layout();
    est::locate::ArrivalSet arrivals{{50.0, 50.0, 50.0, 50.0}};
    const auto r = localize(layout, arrivals, est::locate::speed_of_sound_mm_per_us(20.0));
    ASSERT_EQ(r.status, LocalizationStatus::Ok);
    EXPECT_NEAR(std::hypot(r.position.x_mm, r.position.y_mm), 0.0, 1e-6);
}

TEST(Localize, InvalidConfigurationThrows) {
    est::locate::SensorLayout bad{{{0, 0}, {1, 1}}, {0, 0}};
    EXPECT_THROW((void)localize(bad, {{1.0, 2.0}}, 0.343), std::invalid_argument);
    const auto layout = est::test::square_layout();
    EXPECT_THROW((void)localize(layout, {{1.0, 2.0}}, 0.343), std::invalid_argument);
    EXPECT_THROW((void)localize(layout, {{1.0, 2.0, 3.0, 4.0}}, 0.0), std::invalid_argument);
}

// Roadmap exit criterion: the reported 95 % uncertainty must be honest.
TEST(Localize, NoisyCentreShotsDoNotDivergeRegression) {
    // Found by CI on Windows: near the centre of a symmetric square the closed-form start
    // is ill-conditioned under noise and a single Gauss-Newton run escaped to a far-field
    // minimum (~10^6 mm away). These arrival times (sigma 0.5 us) reproduced it exactly.
    const auto layout = est::test::square_layout();
    const double c = est::locate::speed_of_sound_mm_per_us(20.0);
    est::locate::LocalizationOptions options;
    options.timing_sigma_us = 0.5;
    struct Case {
        Point2 truth;
        double t[4];
    };
    const Case cases[] = {
        {{5.376212640123839, -4.9073954586614974},
         {1433.1849845798699, 1410.8430447660514, 1390.8658904100992, 1413.1809883208637}},
        {{13.060095047430636, -3.4478282877351702},
         {1446.8705211999206, 1393.1174747109872, 1378.7087369484439, 1432.560733477748}},
    };
    for (const auto& k : cases) {
        est::locate::ArrivalSet arrivals;
        for (double t : k.t) {
            arrivals.arrival_us.emplace_back(t);
        }
        const auto r = localize(layout, arrivals, c, options);
        ASSERT_EQ(r.status, LocalizationStatus::Ok);
        const double err = std::hypot(r.position.x_mm - k.truth.x_mm,
                                      r.position.y_mm - k.truth.y_mm);
        EXPECT_LT(err, 2.0 * r.uncertainty_95_mm);
    }
}

TEST(Localize, DenseCentreScanAlwaysConverges) {
    const auto layout = est::test::square_layout();
    est::sim::AcousticModelConfig config;
    config.true_layout = layout;
    config.timing_sigma_us = 0.5;
    config.seed = 2024;
    est::sim::AcousticTargetModel model(config);
    est::locate::LocalizationOptions options;
    options.timing_sigma_us = 0.5;
    const double c = est::locate::speed_of_sound_mm_per_us(20.0);
    int failures = 0;
    for (int i = -20; i <= 20; ++i) {
        for (int j = -20; j <= 20; ++j) {
            const Point2 truth{i * 1.0, j * 1.0};  // +-20 mm around the centre
            const auto r = localize(layout, model.simulate(truth, 500.0), c, options);
            failures += r.status == LocalizationStatus::Ok ? 0 : 1;
        }
    }
    EXPECT_EQ(failures, 0);
}

TEST(Localize, MonteCarloUncertaintyCoverage) {
    const auto layout = est::test::square_layout();
    const double sigma = 0.5;
    est::sim::AcousticModelConfig config;
    config.true_layout = layout;
    config.timing_sigma_us = sigma;
    config.seed = 99;
    est::sim::AcousticTargetModel model(config);
    est::locate::LocalizationOptions options;
    options.timing_sigma_us = sigma;
    const double c = est::locate::speed_of_sound_mm_per_us(20.0);

    std::mt19937_64 rng(5);
    std::uniform_real_distribution<double> coord(-60.0, 60.0);
    const int trials = 4000;
    int inside_ellipse = 0;
    int inside_radius = 0;
    for (int i = 0; i < trials; ++i) {
        const Point2 truth{coord(rng), coord(rng)};
        const auto r = localize(layout, model.simulate(truth, 1000.0), c, options);
        ASSERT_EQ(r.status, LocalizationStatus::Ok);
        const double dx = r.position.x_mm - truth.x_mm;
        const double dy = r.position.y_mm - truth.y_mm;
        const double det = r.cov_xx * r.cov_yy - r.cov_xy * r.cov_xy;
        const double mahalanobis2 = (r.cov_yy * dx * dx - 2 * r.cov_xy * dx * dy + r.cov_xx * dy * dy) / det;
        inside_ellipse += mahalanobis2 <= 5.991464547107979 ? 1 : 0;
        inside_radius += std::hypot(dx, dy) <= r.uncertainty_95_mm ? 1 : 0;
    }
    const double ellipse_rate = static_cast<double>(inside_ellipse) / trials;
    const double radius_rate = static_cast<double>(inside_radius) / trials;
    EXPECT_GE(ellipse_rate, 0.93);
    EXPECT_LE(ellipse_rate, 0.97);
    EXPECT_GE(radius_rate, 0.95);  // the reported radius is conservative
    RecordProperty("ellipse_coverage", std::to_string(ellipse_rate));
    RecordProperty("radius_coverage", std::to_string(radius_rate));
}

TEST(Localize, ModelSigmaWidensTheUncertaintyAndIsValidated) {
    const auto layout = est::test::square_layout();
    est::sim::AcousticTargetModel model(noiseless(layout));
    const double c = est::locate::speed_of_sound_mm_per_us(20.0);
    const auto arrivals = model.simulate({5.0, -3.0}, 1000.0);
    est::locate::LocalizationOptions o;
    o.timing_sigma_us = 0.1;
    const auto base = localize(layout, arrivals, c, o);
    o.model_sigma_mm = 1.0;
    const auto wide = localize(layout, arrivals, c, o);
    ASSERT_EQ(wide.status, LocalizationStatus::Ok);
    // Same position; covariance grows by exactly 1 mm² per axis.
    EXPECT_DOUBLE_EQ(wide.position.x_mm, base.position.x_mm);
    EXPECT_NEAR(wide.cov_xx - base.cov_xx, 1.0, 1e-12);
    EXPECT_NEAR(wide.cov_yy - base.cov_yy, 1.0, 1e-12);
    EXPECT_NEAR(wide.cov_xy, base.cov_xy, 1e-12);
    EXPECT_GE(wide.uncertainty_95_mm, std::sqrt(5.991));  // chi-square(2), 95 %
    EXPECT_GT(wide.uncertainty_95_mm, base.uncertainty_95_mm);
    o.model_sigma_mm = -0.1;
    EXPECT_THROW((void)localize(layout, arrivals, c, o), std::invalid_argument);
    o.model_sigma_mm = std::nan("");
    EXPECT_THROW((void)localize(layout, arrivals, c, o), std::invalid_argument);
}
