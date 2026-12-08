#include "est/sim/acoustic_model.hpp"

#include <cmath>
#include <stdexcept>

namespace est::sim {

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
    std::normal_distribution<double> noise(0.0, 1.0);
    std::bernoulli_distribution missed(config_.missed_channel_probability);
    locate::ArrivalSet set;
    const auto& layout = config_.true_layout;
    for (std::size_t i = 0; i < layout.positions.size(); ++i) {
        const double distance = std::hypot(impact.x_mm - layout.positions[i].x_mm,
                                           impact.y_mm - layout.positions[i].y_mm);
        const double jitter = config_.timing_sigma_us * noise(rng_);
        const bool drop = missed(rng_);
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
