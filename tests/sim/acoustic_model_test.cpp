#include "est/sim/acoustic_model.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "../locate/layouts.hpp"

TEST(AcousticModel, IsAlwaysLabelledSimulation) {
    static_assert(est::sim::AcousticTargetModel::kDataSource == est::core::DataSource::Simulation);
    SUCCEED();
}

TEST(AcousticModel, SameSeedSameOutput) {
    est::sim::AcousticModelConfig config;
    config.true_layout = est::test::square_layout();
    config.timing_sigma_us = 1.0;
    config.seed = 3;
    est::sim::AcousticTargetModel a(config);
    est::sim::AcousticTargetModel b(config);
    EXPECT_EQ(a.simulate({1, 2}, 0).arrival_us, b.simulate({1, 2}, 0).arrival_us);
}

TEST(AcousticModel, MissedChannelsAreMissingNotZero) {
    est::sim::AcousticModelConfig config;
    config.true_layout = est::test::square_layout();
    config.missed_channel_probability = 1.0;
    est::sim::AcousticTargetModel model(config);
    for (const auto& t : model.simulate({0, 0}, 0).arrival_us) {
        EXPECT_FALSE(t.has_value());
    }
}

TEST(AcousticModel, NoiseHasRequestedMeanAndSigma) {
    est::sim::AcousticModelConfig config;
    config.true_layout = est::test::square_layout();
    config.timing_sigma_us = 0.7;
    config.seed = 11;
    est::sim::AcousticTargetModel model(config);
    const double c = est::locate::speed_of_sound_mm_per_us(20.0);
    const double ideal = std::hypot(100.0, 100.0) / c;  // centre impact, every channel
    double sum = 0.0, sum2 = 0.0;
    int n = 0;
    for (int i = 0; i < 25000; ++i) {
        for (const auto& t : model.simulate({0, 0}, 0).arrival_us) {
            const double e = *t - ideal;
            sum += e;
            sum2 += e * e;
            ++n;
        }
    }
    const double mean = sum / n;
    const double sigma = std::sqrt(sum2 / n - mean * mean);
    EXPECT_NEAR(mean, 0.0, 0.01);   // standard error ~0.0022
    EXPECT_NEAR(sigma, 0.7, 0.01);  // standard error ~0.0016
}

TEST(AcousticModel, MissedChannelRateMatchesProbability) {
    est::sim::AcousticModelConfig config;
    config.true_layout = est::test::square_layout();
    config.missed_channel_probability = 0.25;
    config.seed = 5;
    est::sim::AcousticTargetModel model(config);
    int missed = 0, total = 0;
    for (int i = 0; i < 10000; ++i) {
        for (const auto& t : model.simulate({0, 0}, 0).arrival_us) {
            missed += t ? 0 : 1;
            ++total;
        }
    }
    EXPECT_NEAR(static_cast<double>(missed) / total, 0.25, 0.01);  // standard error ~0.0022
}

TEST(AcousticModel, SeedGivesSameValuesOnEveryPlatform) {
    // Golden values: the simulator must not depend on the standard library's
    // distribution implementations (they differ between MSVC and GCC).
    est::sim::AcousticModelConfig config;
    config.true_layout = est::test::square_layout();
    config.timing_sigma_us = 1.0;
    config.seed = 42;
    est::sim::AcousticTargetModel model(config);
    const auto a = model.simulate({0, 0}, 0).arrival_us;
    const double ideal = std::hypot(100.0, 100.0) / est::locate::speed_of_sound_mm_per_us(20.0);
    const double golden[] = {-0.481217699802, 1.639000962552, -0.734456035042, 1.367647628752};
    for (std::size_t i = 0; i < 4; ++i) {
        EXPECT_NEAR(*a[i] - ideal, golden[i], 1e-9) << "channel " << i;
    }
}
