#pragma once

#include <string_view>

#include "est/locate/geometry.hpp"

namespace est::locate {

enum class LocalizationStatus {
    Ok,
    TooFewChannels,    ///< fewer than 3 channels triggered
    DidNotConverge,    ///< the solver did not settle
    ResidualTooLarge,  ///< channels disagree: likely an echo, noise or a faulty channel
    OutsideSensorArea, ///< solution far outside the sensor frame
};

[[nodiscard]] std::string_view to_string(LocalizationStatus status) noexcept;

struct LocalizationOptions {
    /// Expected random timing error per channel (1 sigma, µs). Drives the uncertainty.
    double timing_sigma_us = 1.0;
    /// Reject when the RMS residual exceeds this (µs). Only checked with >= 4 channels.
    double max_residual_rms_us = 5.0;
    /// Reject solutions further than this outside the sensors' bounding box (mm).
    double max_outside_frame_mm = 20.0;
    int max_iterations = 50;  ///< per starting point
    /// Position error (1 sigma per axis, mm) from everything timing noise does not cover:
    /// sensor positions and channel delays as calibrated, speed of sound (temperature).
    /// Added to the covariance so the 95 % radius and near-line flags stay honest when
    /// the calibration is imperfect. 0 only when the layout is exactly known (simulation).
    double model_sigma_mm = 0.0;
};

struct LocalizationResult {
    LocalizationStatus status = LocalizationStatus::TooFewChannels;
    Point2 position;              ///< valid only when status == Ok
    double emission_time_us = 0;  ///< estimated impact time on the target clock
    int channels_used = 0;
    int iterations = 0;           ///< Gauss-Newton iterations over all starting points
    double residual_rms_us = 0;   ///< 0 with exactly 3 channels (no redundancy)
    /// Position covariance (mm²) from timing_sigma_us and the geometry, plus
    /// model_sigma_mm² on each axis.
    double cov_xx = 0, cov_xy = 0, cov_yy = 0;
    /// Radius (mm) containing the true position with ~95 % probability, using the
    /// major axis of the error ellipse (conservative).
    double uncertainty_95_mm = 0;
};

/// Estimates the impact point from arrival times. Never throws for bad measurements:
/// it reports a status and keeps whatever it could compute. Throws
/// std::invalid_argument only for an invalid layout or options.
///
/// Model: t_i = t0 + |p - s_i| / c + delay_i + noise, unknowns p = (x, y) and t0.
/// Start: closed-form linearisation (differences of squared ranges); then
/// Gauss-Newton with step halving.
[[nodiscard]] LocalizationResult localize(const SensorLayout& layout, const ArrivalSet& arrivals,
                                          double speed_mm_per_us,
                                          const LocalizationOptions& options = {});

}  // namespace est::locate
