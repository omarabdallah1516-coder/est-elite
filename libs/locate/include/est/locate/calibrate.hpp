#pragma once

#include <vector>

#include "est/locate/geometry.hpp"

namespace est::locate {

/// One calibration impact: its independently measured true position (e.g. from a
/// scanned card) and the arrival times the target recorded for it.
struct ReferenceEvent {
    Point2 true_position;
    ArrivalSet arrivals;
    /// Speed of sound for this event (from its own temperature); 0 uses the speed passed
    /// to calibrate().
    double speed_mm_per_us = 0.0;
};

struct CalibrationOptions {
    double timing_sigma_us = 0.5;  ///< expected per-channel timing noise (1 sigma)
    int max_iterations = 100;
};

struct CalibrationResult {
    SensorLayout layout;          ///< fitted positions; delays have zero mean
    bool converged = false;
    int iterations = 0;
    int events_used = 0;
    double residual_rms_us = 0;   ///< fit quality; compare with timing_sigma_us
    /// 1-sigma uncertainty of each fitted sensor position (major axis, mm).
    std::vector<double> position_sigma_mm;
    /// 1-sigma uncertainty of each fitted channel delay (µs).
    std::vector<double> delay_sigma_us;
};

/// Fits sensor positions and channel delays to reference events by least squares.
/// Unknowns: 2 coordinates and 1 delay per sensor, 1 emission time per event; the
/// delays are constrained to zero mean because a common delay is indistinguishable
/// from the emission time. Events with fewer than 3 triggered channels are skipped.
/// Throws std::invalid_argument when there are too few usable events to determine
/// the unknowns (needs more equations than unknowns) or an event's speed is negative or
/// not finite.
[[nodiscard]] CalibrationResult calibrate(const SensorLayout& initial,
                                          const std::vector<ReferenceEvent>& events,
                                          double speed_mm_per_us,
                                          const CalibrationOptions& options = {});

}  // namespace est::locate
