#include "est/sim/acoustic_model.hpp"

#include <gtest/gtest.h>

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
