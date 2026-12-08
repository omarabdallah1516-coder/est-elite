#include "est/core/time.hpp"

#include <chrono>
#include <cstdio>

namespace est::core {
namespace {

constexpr std::int64_t kMicrosPerSecond = 1'000'000;
constexpr std::int64_t kSecondsPerDay = 86'400;

std::int64_t floor_div(std::int64_t a, std::int64_t b) {
    std::int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) {
        --q;
    }
    return q;
}

bool parse_digits(std::string_view text, std::size_t pos, std::size_t count, int& out) {
    if (pos + count > text.size()) {
        return false;
    }
    int value = 0;
    for (std::size_t i = pos; i < pos + count; ++i) {
        const char c = text[i];
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10 + (c - '0');
    }
    out = value;
    return true;
}

}  // namespace

UtcTimestamp UtcTimestamp::now() {
    const auto since_epoch = std::chrono::system_clock::now().time_since_epoch();
    return UtcTimestamp{
        std::chrono::duration_cast<std::chrono::microseconds>(since_epoch).count()};
}

std::string to_iso8601(UtcTimestamp ts) {
    using namespace std::chrono;
    const std::int64_t secs = floor_div(ts.micros_since_epoch, kMicrosPerSecond);
    const std::int64_t micros = ts.micros_since_epoch - secs * kMicrosPerSecond;
    const std::int64_t days = floor_div(secs, kSecondsPerDay);
    const std::int64_t sec_of_day = secs - days * kSecondsPerDay;

    const year_month_day ymd{sys_days{std::chrono::days{days}}};
    const auto hour = sec_of_day / 3600;
    const auto minute = (sec_of_day % 3600) / 60;
    const auto second = sec_of_day % 60;

    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "%04d-%02u-%02uT%02lld:%02lld:%02lld.%06lldZ",
                  static_cast<int>(ymd.year()), static_cast<unsigned>(ymd.month()),
                  static_cast<unsigned>(ymd.day()), static_cast<long long>(hour),
                  static_cast<long long>(minute), static_cast<long long>(second),
                  static_cast<long long>(micros));
    return buffer;
}

std::optional<UtcTimestamp> parse_iso8601(std::string_view text) {
    using namespace std::chrono;
    // YYYY-MM-DDTHH:MM:SS[.ffffff]Z
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
    if (text.size() < 20 || !parse_digits(text, 0, 4, y) || text[4] != '-' ||
        !parse_digits(text, 5, 2, mo) || text[7] != '-' || !parse_digits(text, 8, 2, d) ||
        text[10] != 'T' || !parse_digits(text, 11, 2, h) || text[13] != ':' ||
        !parse_digits(text, 14, 2, mi) || text[16] != ':' || !parse_digits(text, 17, 2, s)) {
        return std::nullopt;
    }
    std::size_t pos = 19;
    std::int64_t micros = 0;
    if (pos < text.size() && text[pos] == '.') {
        ++pos;
        std::size_t digits = 0;
        while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
            if (digits == 6) {
                return std::nullopt;
            }
            micros = micros * 10 + (text[pos] - '0');
            ++digits;
            ++pos;
        }
        if (digits == 0) {
            return std::nullopt;
        }
        for (; digits < 6; ++digits) {
            micros *= 10;
        }
    }
    if (pos + 1 != text.size() || text[pos] != 'Z') {
        return std::nullopt;
    }
    const year_month_day ymd{year{y}, month{static_cast<unsigned>(mo)},
                             day{static_cast<unsigned>(d)}};
    if (!ymd.ok() || h > 23 || mi > 59 || s > 59) {
        return std::nullopt;
    }
    const std::int64_t days = sys_days{ymd}.time_since_epoch().count();
    const std::int64_t secs = days * kSecondsPerDay + h * 3600 + mi * 60 + s;
    return UtcTimestamp{secs * kMicrosPerSecond + micros};
}

}  // namespace est::core
