#include "est/scoring/score.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>

#include "test_specs.hpp"

using est::scoring::score_range;
using est::scoring::score_shot;
using est::test::pistol;
using est::test::rifle;

TEST(Score, CentreIsTenPointNineAndInnerTen) {
    for (const auto* spec : {&pistol(), &rifle()}) {
        const auto s = score_shot(*spec, 0.0, 0.0);
        EXPECT_EQ(s.decimal_tenths, 109);
        EXPECT_EQ(s.integer_score, 10);
        EXPECT_TRUE(s.inner_ten);
        EXPECT_FALSE(s.miss);
    }
}

// Regression for the earlier Surehand code, which scored every rifle shot within
// 2.25 mm of centre as 10.9 and rounded instead of truncating.
TEST(Score, RifleNearCentreIsNotAlwaysTenPointNine) {
    EXPECT_EQ(score_shot(rifle(), 0.5, 0.0).decimal_tenths, 108);
    EXPECT_EQ(score_shot(rifle(), 1.0, 0.0).decimal_tenths, 106);
    EXPECT_EQ(score_shot(rifle(), 2.0, 0.0).decimal_tenths, 102);
    EXPECT_EQ(score_shot(rifle(), 2.25, 0.0).decimal_tenths, 101);
    EXPECT_EQ(score_shot(rifle(), 3.0, 0.0).decimal_tenths, 98);
}

TEST(Score, PistolValuesFromPhaseOneAnalysis) {
    EXPECT_EQ(score_shot(pistol(), 1.0, 0.0).decimal_tenths, 108);
    EXPECT_EQ(score_shot(pistol(), 2.5, 0.0).decimal_tenths, 106);
    EXPECT_EQ(score_shot(pistol(), 5.0, 0.0).decimal_tenths, 103);
    EXPECT_EQ(score_shot(pistol(), 10.0, 0.0).decimal_tenths, 97);
    EXPECT_EQ(score_shot(pistol(), 20.0, 0.0).decimal_tenths, 85);
}

TEST(Score, TouchingTheTenRingScoresTen) {
    // Pistol 10 ring: 11.5 mm diameter -> scoring radius 5.75 + 2.25 = 8.0 mm.
    const auto on_line = score_shot(pistol(), 8.0, 0.0);
    EXPECT_EQ(on_line.integer_score, 10);
    EXPECT_EQ(on_line.decimal_tenths, 100);
    const auto outside = score_shot(pistol(), 8.0 + 1e-6, 0.0);
    EXPECT_EQ(outside.integer_score, 9);
    EXPECT_EQ(outside.decimal_tenths, 99);
}

TEST(Score, OutermostRingAndMiss) {
    // Pistol 1 ring: 155.5 mm -> 77.75 + 2.25 = 80.0 mm.
    EXPECT_EQ(score_shot(pistol(), 0.0, -80.0).decimal_tenths, 10);
    const auto miss = score_shot(pistol(), 0.0, -80.001);
    EXPECT_TRUE(miss.miss);
    EXPECT_EQ(miss.decimal_tenths, 0);
    EXPECT_EQ(miss.integer_score, 0);
    // Rifle 1 ring: 45.5 mm -> 22.75 + 2.25 = 25.0 mm.
    EXPECT_EQ(score_shot(rifle(), 25.0, 0.0).decimal_tenths, 10);
    EXPECT_TRUE(score_shot(rifle(), 25.001, 0.0).miss);
}

TEST(Score, InnerTenPistolTouchesFiveMillimetreRing) {
    EXPECT_TRUE(score_shot(pistol(), 4.75, 0.0).inner_ten);   // 2.5 + 2.25
    EXPECT_FALSE(score_shot(pistol(), 4.751, 0.0).inner_ten);
}

TEST(Score, InnerTenRifleCoversTheDot) {
    EXPECT_TRUE(score_shot(rifle(), 2.0, 0.0).inner_ten);     // 2.25 - 0.25
    EXPECT_FALSE(score_shot(rifle(), 2.001, 0.0).inner_ten);
}

TEST(Score, NonFiniteCoordinatesAreRejected) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    EXPECT_THROW((void)score_shot(pistol(), nan, 0.0), std::invalid_argument);
    EXPECT_THROW((void)score_shot(pistol(), 0.0, inf), std::invalid_argument);
}

TEST(ScoreRange, FlagsShotsNearALine) {
    // 7.9 mm from centre: 10.0 zone; 0.2 mm of uncertainty crosses into the 9 ring.
    const auto near_line = score_range(pistol(), 7.9, 0.0, 0.2);
    EXPECT_TRUE(near_line.boundary_uncertain);
    EXPECT_EQ(near_line.max_integer, 10);
    EXPECT_EQ(near_line.min_integer, 9);
    // Middle of a decimal zone with small uncertainty is not flagged.
    const auto safe = score_range(pistol(), 7.6, 0.0, 0.1);
    EXPECT_FALSE(safe.boundary_uncertain);
    EXPECT_EQ(safe.min_decimal_tenths, 100);
}

TEST(ScoreRange, ZeroUncertaintyEqualsPointScore) {
    const auto range = score_range(rifle(), 1.3, -0.4, 0.0);
    const auto point = score_shot(rifle(), 1.3, -0.4);
    EXPECT_EQ(range.min_decimal_tenths, point.decimal_tenths);
    EXPECT_EQ(range.max_decimal_tenths, point.decimal_tenths);
    EXPECT_THROW((void)score_range(rifle(), 0, 0, -0.1), std::invalid_argument);
}

TEST(Format, DecimalText) {
    EXPECT_EQ(est::scoring::format_decimal(109), "10.9");
    EXPECT_EQ(est::scoring::format_decimal(90), "9.0");
    EXPECT_EQ(est::scoring::format_decimal(0), "0.0");
    EXPECT_THROW((void)est::scoring::format_decimal(-1), std::invalid_argument);
}
