// Randomised properties of the scoring function (fixed seed, so runs are repeatable).
#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <random>

#include "est/scoring/score.hpp"
#include "test_specs.hpp"

using est::scoring::score_shot;

namespace {

constexpr int kCases = 10'000;

}  // namespace

TEST(ScoreProperties, NeverIncreasesWithDistance) {
    std::mt19937_64 rng(20261208);
    for (const auto* spec : {&est::test::pistol(), &est::test::rifle()}) {
        std::uniform_real_distribution<double> radius(0.0, 90.0);
        std::uniform_real_distribution<double> angle(0.0, 2.0 * std::numbers::pi);
        for (int i = 0; i < kCases; ++i) {
            const double a = angle(rng);
            const double r1 = radius(rng);
            const double r2 = radius(rng);
            const double lo = std::min(r1, r2);
            const double hi = std::max(r1, r2);
            const auto near = score_shot(*spec, lo * std::cos(a), lo * std::sin(a));
            const auto far = score_shot(*spec, hi * std::cos(a), hi * std::sin(a));
            ASSERT_GE(near.decimal_tenths, far.decimal_tenths) << lo << " vs " << hi;
            ASSERT_GE(near.integer_score, far.integer_score);
        }
    }
}

TEST(ScoreProperties, RotationDoesNotChangeTheScore) {
    std::mt19937_64 rng(42);
    for (const auto* spec : {&est::test::pistol(), &est::test::rifle()}) {
        std::uniform_real_distribution<double> coord(-85.0, 85.0);
        for (int i = 0; i < kCases; ++i) {
            const double x = coord(rng);
            const double y = coord(rng);
            const auto a = score_shot(*spec, x, y);
            for (const auto& [rx, ry] : {std::pair{-x, y}, std::pair{x, -y}, std::pair{-y, x},
                                         std::pair{y, -x}}) {
                ASSERT_EQ(score_shot(*spec, rx, ry).decimal_tenths, a.decimal_tenths);
            }
        }
    }
}

TEST(ScoreProperties, IntegerIsDecimalTruncatedAndRangesHold) {
    std::mt19937_64 rng(7);
    for (const auto* spec : {&est::test::pistol(), &est::test::rifle()}) {
        std::uniform_real_distribution<double> coord(-90.0, 90.0);
        for (int i = 0; i < kCases; ++i) {
            const auto s = score_shot(*spec, coord(rng), coord(rng));
            ASSERT_EQ(s.integer_score, s.decimal_tenths / 10);
            ASSERT_TRUE(s.miss ? s.decimal_tenths == 0 : (s.decimal_tenths >= 10 &&
                                                          s.decimal_tenths <= 109));
            if (s.inner_ten) {
                ASSERT_EQ(s.integer_score, 10);
            }
        }
    }
}
