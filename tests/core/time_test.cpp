#include "est/core/time.hpp"

#include <gtest/gtest.h>

using est::core::parse_iso8601;
using est::core::to_iso8601;
using est::core::UtcTimestamp;

TEST(Time, EpochFormatsExactly) {
    EXPECT_EQ(to_iso8601(UtcTimestamp{0}), "1970-01-01T00:00:00.000000Z");
}

TEST(Time, KnownInstantFormatsExactly) {
    // 2026-12-08T15:27:39.123456Z, computed independently: 1796743659 s since epoch.
    const UtcTimestamp ts{1'796'743'659'123'456};
    EXPECT_EQ(to_iso8601(ts), "2026-12-08T15:27:39.123456Z");
}

TEST(Time, PreEpochUsesFloorDivision) {
    EXPECT_EQ(to_iso8601(UtcTimestamp{-1}), "1969-12-31T23:59:59.999999Z");
}

TEST(Time, LeapDayRoundTrips) {
    const auto parsed = parse_iso8601("2028-02-29T23:59:59.000001Z");
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(to_iso8601(*parsed), "2028-02-29T23:59:59.000001Z");
}

TEST(Time, RoundTripPreservesMicroseconds) {
    for (const std::int64_t micros :
         {std::int64_t{0}, std::int64_t{1}, std::int64_t{999'999}, std::int64_t{1'796'743'659'123'456},
          std::int64_t{-86'400'000'001}}) {
        const auto parsed = parse_iso8601(to_iso8601(UtcTimestamp{micros}));
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(parsed->micros_since_epoch, micros);
    }
}

TEST(Time, ShortFractionsAreScaled) {
    const auto parsed = parse_iso8601("2026-12-08T15:27:39.5Z");
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->micros_since_epoch % 1'000'000, 500'000);
    EXPECT_TRUE(parse_iso8601("2026-12-08T15:27:39Z").has_value());
}

TEST(Time, MalformedTextIsRejected) {
    EXPECT_FALSE(parse_iso8601("").has_value());
    EXPECT_FALSE(parse_iso8601("2026-12-08 15:27:39Z").has_value());
    EXPECT_FALSE(parse_iso8601("2026-12-08T15:27:39").has_value());          // no zone
    EXPECT_FALSE(parse_iso8601("2026-12-08T15:27:39+02:00").has_value());    // offsets refused
    EXPECT_FALSE(parse_iso8601("2026-02-30T00:00:00Z").has_value());         // invalid date
    EXPECT_FALSE(parse_iso8601("2026-12-08T24:00:00Z").has_value());
    EXPECT_FALSE(parse_iso8601("2026-12-08T15:27:39.1234567Z").has_value()); // >6 digits
    EXPECT_FALSE(parse_iso8601("2026-12-08T15:27:39.Z").has_value());
}

TEST(Time, NowIsAfter2025) {
    EXPECT_GT(UtcTimestamp::now().micros_since_epoch, std::int64_t{1'735'689'600'000'000});
}
