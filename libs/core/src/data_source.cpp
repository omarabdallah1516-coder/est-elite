#include "est/core/data_source.hpp"

#include <array>
#include <utility>

namespace est::core {
namespace {

constexpr std::array<std::pair<DataSource, std::string_view>, 4> kNames{{
    {DataSource::RealHardware, "REAL_HARDWARE"},
    {DataSource::Replay, "REPLAY"},
    {DataSource::TestFixture, "TEST_FIXTURE"},
    {DataSource::Simulation, "SIMULATION"},
}};

}  // namespace

std::string_view to_string(DataSource source) noexcept {
    for (const auto& [value, name] : kNames) {
        if (value == source) {
            return name;
        }
    }
    return "INVALID";
}

std::optional<DataSource> data_source_from_string(std::string_view text) noexcept {
    for (const auto& [value, name] : kNames) {
        if (name == text) {
            return value;
        }
    }
    return std::nullopt;
}

}  // namespace est::core
