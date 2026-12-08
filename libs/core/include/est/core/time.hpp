#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace est::core {

/// A point in time in UTC with microsecond resolution.
/// Stored as microseconds since the Unix epoch so ordering and arithmetic are exact.
struct UtcTimestamp {
    std::int64_t micros_since_epoch = 0;

    [[nodiscard]] static UtcTimestamp now();

    friend constexpr auto operator<=>(const UtcTimestamp&, const UtcTimestamp&) = default;
};

/// Formats as ISO-8601 with microseconds and a 'Z' suffix, e.g. 2026-12-08T15:27:39.123456Z.
/// This is the only timestamp text format written to the database.
[[nodiscard]] std::string to_iso8601(UtcTimestamp ts);

/// Parses the exact format produced by to_iso8601 (fraction may have 0-6 digits).
/// Returns std::nullopt for anything else; no locale or time-zone guessing.
[[nodiscard]] std::optional<UtcTimestamp> parse_iso8601(std::string_view text);

}  // namespace est::core
