#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "est/locate/geometry.hpp"
#include "est/scoring/target_spec.hpp"

namespace est::validation {

/// One shot with its reference position (truth) and what the system reported.
struct ShotComparison {
    locate::Point2 truth;
    std::optional<locate::Point2> measured;  ///< empty: the system could not locate it
    double reported_uncertainty_95_mm = 0.0;
};

/// Accuracy and scoring agreement of a set of shots against reference positions.
struct AccuracyReport {
    int shots = 0;
    int located = 0;
    double error_p50_mm = 0.0;
    double error_p95_mm = 0.0;
    double error_max_mm = 0.0;
    /// Fraction of located shots whose true position lies within the reported 95 % radius
    /// (should be close to 0.95; much lower means the system is over-confident).
    double uncertainty_coverage = 0.0;
    double decimal_agreement = 0.0;   ///< located shots with the true decimal score
    double integer_agreement = 0.0;
    double flagged_near_line = 0.0;   ///< located shots flagged BOUNDARY_UNCERTAIN
    /// The dangerous case: a wrong decimal score NOT flagged as near a line.
    double wrong_and_unflagged = 0.0;
    /// ISSF rule 6.3.2.2 (2023): half a decimal ring (pistol 0.40 mm, rifle 0.125 mm).
    double issf_requirement_mm = 0.0;
    bool p95_within_requirement = false;
    bool max_within_requirement = false;
};

/// Scores truth and measurement with `target` and summarises. Throws
/// std::invalid_argument for an empty input.
[[nodiscard]] AccuracyReport evaluate(const scoring::TargetSpec& target,
                                      const std::vector<ShotComparison>& shots);

/// Half a decimal ring for the target: (10-ring step) / 20, e.g. 8 mm / 20 = 0.40 mm.
[[nodiscard]] double issf_accuracy_requirement_mm(const scoring::TargetSpec& target);

struct StudyConfig {
    locate::SensorLayout true_layout;
    /// Layout the solver assumes; differs from true_layout by `sensor_position_error_mm`
    /// (each coordinate, uniform +/-) to model imperfect calibration.
    double sensor_position_error_mm = 0.0;
    double timing_sigma_us = 0.5;
    double true_temperature_c = 20.0;
    double assumed_temperature_c = 20.0;  ///< e.g. a temperature sensor error
    int shots = 2000;
    double impact_radius_mm = 30.0;       ///< uniform over a disc around the centre
    /// The solver's model_sigma_mm: calibration uncertainty it is told about.
    double assumed_model_sigma_mm = 0.0;
    std::uint64_t seed = 1;
};

/// Monte Carlo through the physical model and the production solver (SIMULATION).
[[nodiscard]] std::vector<ShotComparison> simulate_study(const StudyConfig& config);

/// Markdown table row helpers for the validation report.
[[nodiscard]] std::string percent(double fraction);

}  // namespace est::validation
