#include "est/scoring/statistics.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <vector>

using est::scoring::compute_statistics;
using est::scoring::ScoredShot;

TEST(Statistics, EmptyInputHasNoStatistics) {
    EXPECT_FALSE(compute_statistics({}).has_value());
}

TEST(Statistics, SingleShotHasNoStandardDeviation) {
    const std::vector<ScoredShot> shots = {{1.0, 2.0, 104, 10, true}};
    const auto s = compute_statistics(shots);
    ASSERT_TRUE(s.has_value());
    EXPECT_EQ(s->count, 1);
    EXPECT_FALSE(s->std_dev_x_mm.has_value());
    EXPECT_DOUBLE_EQ(s->extreme_spread_mm, 0.0);
    EXPECT_DOUBLE_EQ(s->mpi_x_mm, 1.0);
}

TEST(Statistics, KnownValues) {
    // Four shots on a 6 x 8 mm rectangle around (1, -1): computed by hand.
    const std::vector<ScoredShot> shots = {
        {-2.0, -5.0, 95, 9, false},
        {4.0, -5.0, 101, 10, false},
        {4.0, 3.0, 106, 10, true},
        {-2.0, 3.0, 88, 8, false},
    };
    const auto s = compute_statistics(shots);
    ASSERT_TRUE(s.has_value());
    EXPECT_EQ(s->total_decimal_tenths, 390);
    EXPECT_EQ(s->total_integer, 37);
    EXPECT_EQ(s->inner_tens, 1);
    EXPECT_EQ(s->best_decimal_tenths, 106);
    EXPECT_EQ(s->worst_decimal_tenths, 88);
    EXPECT_DOUBLE_EQ(s->average_decimal, 9.75);
    EXPECT_DOUBLE_EQ(s->mpi_x_mm, 1.0);
    EXPECT_DOUBLE_EQ(s->mpi_y_mm, -1.0);
    EXPECT_DOUBLE_EQ(s->extreme_spread_mm, 10.0);   // diagonal of 6 x 8
    EXPECT_DOUBLE_EQ(s->mean_radius_mm, 5.0);        // every corner is 5 mm from MPI
    EXPECT_DOUBLE_EQ(*s->std_dev_x_mm, 2.0 * std::sqrt(3.0));  // sqrt(36/3)
    EXPECT_DOUBLE_EQ(*s->std_dev_y_mm, 4.0 * std::sqrt(4.0 / 3.0));  // sqrt(64/3)
}
