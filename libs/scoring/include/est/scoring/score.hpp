#pragma once

#include <string>

#include "est/scoring/target_spec.hpp"

namespace est::scoring {

/// Distances within this tolerance of a scoring line count as touching it, and a
/// projectile touching a line scores the higher value. Far below any measurement
/// resolution; it only removes floating-point noise at exact boundaries.
inline constexpr double kBoundaryToleranceMm = 1e-9;

struct ShotScore {
    double distance_mm = 0.0;  ///< target centre to projectile centre
    int decimal_tenths = 0;    ///< 0 for a miss, otherwise 10..max (1.0..10.9)
    int integer_score = 0;     ///< 0..10
    bool inner_ten = false;
    bool miss = false;
};

/// Scores one shot at (x_mm, y_mm) from the target centre. Pure function.
/// Throws std::invalid_argument for non-finite coordinates (never guesses).
[[nodiscard]] ShotScore score_shot(const TargetSpec& spec, double x_mm, double y_mm);

/// Scores within `radial_uncertainty_mm` of the measured position.
struct ScoreRange {
    int min_decimal_tenths = 0;
    int max_decimal_tenths = 0;
    int min_integer = 0;
    int max_integer = 0;
    /// True when the uncertainty could change the decimal score.
    bool boundary_uncertain = false;
};

[[nodiscard]] ScoreRange score_range(const TargetSpec& spec, double x_mm, double y_mm,
                                     double radial_uncertainty_mm);

/// "10.9", "9.0", "0.0" for display and exports.
[[nodiscard]] std::string format_decimal(int decimal_tenths);

}  // namespace est::scoring
