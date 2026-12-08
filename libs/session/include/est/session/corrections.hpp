#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "est/data/database.hpp"

namespace est::session {

enum class CorrectionAction {
    /// The referee determined the impact position (e.g. with a scoring gauge or a
    /// paper/backup record): the shot is rescored at that position with the session's
    /// rule set and becomes VALID.
    RescoreAtPosition,
    /// The shot does not count (e.g. cross fire, excess shot, fired outside firing time).
    MarkInvalid,
    /// The referee accepts the shot at its current position (e.g. a BOUNDARY_UNCERTAIN
    /// shot confirmed, or a shot fired while paused ruled valid): rescored, VALID.
    Accept,
};

struct CorrectionRequest {
    std::int64_t shot_id = 0;
    CorrectionAction action = CorrectionAction::Accept;
    std::optional<double> x_mm;  ///< required for RescoreAtPosition
    std::optional<double> y_mm;
    std::string operator_name;   ///< who decided; required
    std::string reason;          ///< why; required
};

/// A shot as it counts now: the original record with its latest correction applied.
struct EffectiveShot {
    std::int64_t shot_id = 0;
    bool sighter = false;
    int shot_number = 0;
    int series_number = 0;
    std::optional<double> x_mm;
    std::optional<double> y_mm;
    std::optional<int> decimal_tenths;
    std::optional<int> integer_score;
    bool inner_ten = false;
    std::string validation_status;   ///< VALID, BOUNDARY_UNCERTAIN, INVALID
    std::optional<std::string> reason;  ///< correction reason if corrected, else status_reason
    int correction_count = 0;
};

/// Appends a correction (the shot itself never changes) and an audit record, in one
/// transaction. Throws SessionError for an unknown shot, a missing operator or reason,
/// a missing position, or Accept on a shot that has no position. Returns the
/// correction id.
std::int64_t correct_shot(data::Database& db, const CorrectionRequest& request);

/// Every shot of a session in shot order (sighters first), with corrections applied.
[[nodiscard]] std::vector<EffectiveShot> effective_shots(data::Database& db,
                                                         std::int64_t session_id);

/// Correction history of one shot, oldest first, as stored.
struct CorrectionRecord {
    std::int64_t id = 0;
    std::string corrected_at;
    std::string operator_name;
    std::string reason;
    std::string new_status;
    std::optional<int> new_decimal_tenths;
};
[[nodiscard]] std::vector<CorrectionRecord> correction_history(data::Database& db,
                                                               std::int64_t shot_id);

}  // namespace est::session
