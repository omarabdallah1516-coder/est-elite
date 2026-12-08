#pragma once

#include <cstdint>
#include <random>

#include "est/core/data_source.hpp"
#include "est/locate/geometry.hpp"

namespace est::sim {

/// Physical forward model of an acoustic target, used by the hardware simulator and
/// by tests. Everything it produces is SIMULATION data and must be labelled as such.
struct AcousticModelConfig {
    locate::SensorLayout true_layout;   ///< the "real" sensors, unknown to the solver
    double temperature_c = 20.0;
    double timing_sigma_us = 0.5;       ///< Gaussian timing noise per channel
    double missed_channel_probability = 0.0;
    std::uint64_t seed = 1;
};

class AcousticTargetModel {
public:
    static constexpr core::DataSource kDataSource = core::DataSource::Simulation;

    explicit AcousticTargetModel(AcousticModelConfig config);

    /// Arrival times (µs) for an impact at `impact` emitted at `emission_time_us`.
    [[nodiscard]] locate::ArrivalSet simulate(locate::Point2 impact, double emission_time_us);

    [[nodiscard]] const AcousticModelConfig& config() const noexcept { return config_; }

private:
    AcousticModelConfig config_;
    std::mt19937_64 rng_;
};

}  // namespace est::sim
