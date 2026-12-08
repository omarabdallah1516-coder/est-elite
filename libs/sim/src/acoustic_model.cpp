#include "est/sim/acoustic_model.hpp"

#include <cmath>
#include <stdexcept>

namespace est::sim {
namespace {

// Portable draws: std::normal_distribution and std::bernoulli_distribution are
// implementation-defined, so the same seed gave different shots with MSVC and GCC.
// These use only the (standardised) mt19937_64 output, so a seed reproduces the same
// simulation on every platform (up to last-bit differences in std::log/std::cos).
constexpr double kTwoPow53Inv = 1.0 / 9007199254740992.0;  // 2^-53
constexpr double kTwoPi = 6.283185307179586476925286766559;

/// Uniform in (0, 1].
double uniform01(std::mt19937_64& rng) {
    return static_cast<double>((rng() >> 11) + 1) * kTwoPow53Inv;
}

/// Standard normal via Box-Muller.
double standard_normal(std::mt19937_64& rng) {
    const double u1 = uniform01(rng);
    const double u2 = uniform01(rng);
    return std::sqrt(-2.0 * std::log(u1)) * std::cos(kTwoPi * u2);
}

}  // namespace

AcousticTargetModel::AcousticTargetModel(AcousticModelConfig config)
    : config_(std::move(config)), rng_(config_.seed) {
    config_.true_layout.validate();
    if (config_.timing_sigma_us < 0.0 || config_.missed_channel_probability < 0.0 ||
        config_.missed_channel_probability > 1.0) {
        throw std::invalid_argument("invalid simulator noise settings");
    }
}

locate::ArrivalSet AcousticTargetModel::simulate(locate::Point2 impact, double emission_time_us) {
    const double c = locate::speed_of_sound_mm_per_us(config_.temperature_c);
    locate::ArrivalSet set;
    const auto& layout = config_.true_layout;
    for (std::size_t i = 0; i < layout.positions.size(); ++i) {
        const double distance = std::hypot(impact.x_mm - layout.positions[i].x_mm,
                                           impact.y_mm - layout.positions[i].y_mm);
        const double jitter = config_.timing_sigma_us * standard_normal(rng_);
        const bool drop = uniform01(rng_) <= config_.missed_channel_probability &&
                          config_.missed_channel_probability > 0.0;
        if (drop) {
            set.arrival_us.emplace_back(std::nullopt);
        } else {
            set.arrival_us.emplace_back(emission_time_us + distance / c +
                                        layout.channel_delay_us[i] + jitter);
        }
    }
    return set;
}

}  // namespace est::sim
