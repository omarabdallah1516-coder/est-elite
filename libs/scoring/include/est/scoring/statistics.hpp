#pragma once

#include <optional>
#include <span>

namespace est::scoring {

/// The inputs statistics need from one scored shot. Callers pass only shots that
/// count (valid, non-sighter); filtering is the session layer's job.
struct ScoredShot {
    double x_mm = 0.0;
    double y_mm = 0.0;
    int decimal_tenths = 0;
    int integer_score = 0;
    bool inner_ten = false;
};

struct ShotStatistics {
    int count = 0;
    long long total_decimal_tenths = 0;
    int total_integer = 0;
    int inner_tens = 0;
    int best_decimal_tenths = 0;
    int worst_decimal_tenths = 0;
    double average_decimal = 0.0;  ///< total / count, in points (e.g. 9.85)
    double mpi_x_mm = 0.0;         ///< mean point of impact
    double mpi_y_mm = 0.0;
    /// Sample standard deviation (n - 1); empty with fewer than 2 shots.
    std::optional<double> std_dev_x_mm;
    std::optional<double> std_dev_y_mm;
    /// Largest centre-to-centre distance between any two shots (group size).
    double extreme_spread_mm = 0.0;
    /// Mean distance of shots from the mean point of impact.
    double mean_radius_mm = 0.0;
};

/// Returns std::nullopt for an empty input rather than a misleading zero.
[[nodiscard]] std::optional<ShotStatistics> compute_statistics(std::span<const ScoredShot> shots);

}  // namespace est::scoring
