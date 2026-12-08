#include "est/core/data_source.hpp"

#include <gtest/gtest.h>

using est::core::DataSource;

TEST(DataSource, StableNamesRoundTrip) {
    for (const auto source : {DataSource::RealHardware, DataSource::Replay,
                              DataSource::TestFixture, DataSource::Simulation}) {
        const auto parsed = est::core::data_source_from_string(est::core::to_string(source));
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(*parsed, source);
    }
}

TEST(DataSource, NamesMatchDatabaseValues) {
    // These strings are persisted; changing one would orphan stored data.
    EXPECT_EQ(est::core::to_string(DataSource::RealHardware), "REAL_HARDWARE");
    EXPECT_EQ(est::core::to_string(DataSource::Replay), "REPLAY");
    EXPECT_EQ(est::core::to_string(DataSource::TestFixture), "TEST_FIXTURE");
    EXPECT_EQ(est::core::to_string(DataSource::Simulation), "SIMULATION");
}

TEST(DataSource, UnknownTextIsRejectedNotDefaulted) {
    EXPECT_FALSE(est::core::data_source_from_string("").has_value());
    EXPECT_FALSE(est::core::data_source_from_string("real_hardware").has_value());
    EXPECT_FALSE(est::core::data_source_from_string("SIM").has_value());
}

TEST(DataSource, OnlyRealHardwareIsReal) {
    EXPECT_TRUE(est::core::is_real_hardware(DataSource::RealHardware));
    EXPECT_FALSE(est::core::is_real_hardware(DataSource::Replay));
    EXPECT_FALSE(est::core::is_real_hardware(DataSource::TestFixture));
    EXPECT_FALSE(est::core::is_real_hardware(DataSource::Simulation));
}
