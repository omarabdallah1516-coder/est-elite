#include "est/scoring/score.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace est::scoring {
namespace {

// Tolerance in units of decimal zones, so that a position exactly on a decimal line
// (up to floating-point noise) is assigned the higher value.
constexpr double kZoneTolerance = 1e-9;

ShotScore score_at_distance(const TargetSpec& spec, double r) {
    ShotScore result;
    result.distance_mm = r;
    const double pellet_radius = spec.projectile_diameter_mm / 2.0;

    // Highest ring whose scoring radius the projectile reaches.
    int ring = 0;
    for (const RingSpec& candidate : spec.rings) {  // sorted 10 -> 1
        if (r <= candidate.diameter_mm / 2.0 + pellet_radius + kBoundaryToleranceMm) {
            ring = candidate.value;
            break;
        }
    }
    if (ring == 0) {
        result.miss = true;
        return result;
    }

    const double outer = scoring_radius_mm(spec, ring);
    const double inner = ring == 10 ? 0.0 : scoring_radius_mm(spec, ring + 1);
    const double zones = (outer - r) / (outer - inner) * 10.0;
    const int tenth = std::clamp(static_cast<int>(std::floor(zones + kZoneTolerance)), 0, 10);

    result.integer_score = ring;
    result.decimal_tenths = std::min(ring * 10 + tenth, ring == 10 ? spec.max_decimal_tenths
                                                                   : ring * 10 + 9);

    switch (spec.inner_ten.method) {
        case InnerTenMethod::TouchRing:
            result.inner_ten =
                r <= spec.inner_ten.diameter_mm / 2.0 + pellet_radius + kBoundaryToleranceMm;
            break;
        case InnerTenMethod::CoverDot:
            result.inner_ten =
                r + spec.inner_ten.diameter_mm / 2.0 <= pellet_radius + kBoundaryToleranceMm;
            break;
    }
    return result;
}

double checked_distance(double x_mm, double y_mm) {
    if (!std::isfinite(x_mm) || !std::isfinite(y_mm)) {
        throw std::invalid_argument("shot coordinates must be finite numbers");
    }
    return std::hypot(x_mm, y_mm);
}

}  // namespace

ShotScore score_shot(const TargetSpec& spec, double x_mm, double y_mm) {
    return score_at_distance(spec, checked_distance(x_mm, y_mm));
}

ScoreRange score_range(const TargetSpec& spec, double x_mm, double y_mm,
                       double radial_uncertainty_mm) {
    if (!std::isfinite(radial_uncertainty_mm) || radial_uncertainty_mm < 0.0) {
        throw std::invalid_argument("uncertainty must be a non-negative finite number");
    }
    const double r = checked_distance(x_mm, y_mm);
    // Score never increases with distance, so the extremes are at r -/+ uncertainty.
    const ShotScore best = score_at_distance(spec, std::max(0.0, r - radial_uncertainty_mm));
    const ShotScore worst = score_at_distance(spec, r + radial_uncertainty_mm);
    ScoreRange range;
    range.min_decimal_tenths = worst.decimal_tenths;
    range.max_decimal_tenths = best.decimal_tenths;
    range.min_integer = worst.integer_score;
    range.max_integer = best.integer_score;
    range.boundary_uncertain = range.min_decimal_tenths != range.max_decimal_tenths;
    return range;
}

std::string format_decimal(int decimal_tenths) {
    if (decimal_tenths < 0) {
        throw std::invalid_argument("decimal score cannot be negative");
    }
    return std::to_string(decimal_tenths / 10) + "." + std::to_string(decimal_tenths % 10);
}

}  // namespace est::scoring
