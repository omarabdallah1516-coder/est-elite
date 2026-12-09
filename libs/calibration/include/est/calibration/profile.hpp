#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "est/data/database.hpp"
#include "est/locate/calibrate.hpp"
#include "est/validation/reference.hpp"

namespace est::calibration {

/// Method name stored with every profile made by fit_from_session().
inline constexpr std::string_view kMethod = "TDOA_REFERENCE_LSQ_V1";

/// A stored calibration of one target: where its sensors really are, the fixed delay of
/// each channel, and how well that was measured.
struct Profile {
    std::int64_t id = 0;         ///< 0 until stored
    std::int64_t device_id = 0;
    std::string device_name;     ///< the target's own id, e.g. "EST-0007"
    std::string created_at;
    std::string method{kMethod};
    locate::SensorLayout layout;
    std::vector<double> position_sigma_mm;  ///< 1 sigma per sensor (from the fit)
    std::vector<double> delay_sigma_us;     ///< 1 sigma per channel (from the fit)
    /// Position uncertainty (1 sigma per axis, mm) added to every located shot, so that
    /// near-line flags account for what the calibration did not capture.
    double model_sigma_mm = 0.0;
    double timing_sigma_us = 0.0;           ///< noise the fit assumed
    double residual_rms_us = 0.0;
    int reference_shots = 0;
    std::int64_t source_session_id = 0;
    std::string data_source;                ///< of the reference session
    /// Leave-one-out check: each reference shot located with a profile fitted without it.
    double holdout_error_rms_mm = 0.0;
    double holdout_error_p95_mm = 0.0;
    double holdout_error_max_mm = 0.0;
    std::string notes;
};

struct FitOptions {
    /// Starting point; the nominal sensor square of the target.
    locate::SensorLayout initial;
    double timing_sigma_us = 0.5;
    /// A fit whose residual exceeds this multiple of timing_sigma_us does not describe
    /// the target (wrong shot numbers, swapped channels, bad reference measurement).
    double max_residual_factor = 3.0;
    /// A fitted sensor this far from its nominal place points to a wiring or layout error.
    double max_sensor_shift_mm = 20.0;
    int min_reference_shots = 8;
};

/// One reference shot used in the fit, with its leave-one-out check.
struct HoldoutShot {
    int shot_number = 0;
    locate::Point2 reference;
    std::optional<locate::Point2> located;  ///< empty when it could not be located
    double error_mm = 0.0;
};

struct FitReport {
    Profile profile;                   ///< valid to store only when acceptable()
    locate::CalibrationResult fit;
    std::vector<HoldoutShot> shots;
    std::vector<int> missing_shots;    ///< in the reference but not recorded
    /// Reasons the profile must not be used; empty when it may be stored.
    std::vector<std::string> problems;
    [[nodiscard]] bool acceptable() const noexcept { return problems.empty(); }
};

/// Fits a profile from a recorded session whose match shots were also measured
/// independently (reference "shot,x_mm,y_mm"). Uses the raw arrival times the target
/// sent and each shot's own temperature. All shots must come from one target.
/// Throws std::invalid_argument for an unknown session or a session with no shots.
[[nodiscard]] FitReport fit_from_session(data::Database& db, std::int64_t session_id,
                                         const std::vector<validation::ReferenceShot>& reference,
                                         const FitOptions& options);

/// Stores an acceptable profile (append-only, audited) and returns its id. Throws
/// std::invalid_argument when the report has problems.
std::int64_t store_profile(data::Database& db, const FitReport& report, std::string_view actor);

/// The newest profile of a target, if any.
[[nodiscard]] std::optional<Profile> latest_profile(data::Database& db, std::int64_t device_id);
[[nodiscard]] std::optional<Profile> find_profile(data::Database& db, std::int64_t profile_id);
/// Every profile, newest first; only those of `device_id` when given.
[[nodiscard]] std::vector<Profile> list_profiles(data::Database& db,
                                                 std::optional<std::int64_t> device_id = {});

/// The profile a session's shots are located with, if one was recorded.
[[nodiscard]] std::optional<std::int64_t> session_profile_id(data::Database& db,
                                                             std::int64_t session_id);
/// Records the profile a session uses. Allowed once; the database refuses a change.
void bind_session(data::Database& db, std::int64_t session_id, std::int64_t profile_id);

}  // namespace est::calibration
