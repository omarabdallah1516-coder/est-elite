#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "est/data/database.hpp"
#include "est/scoring/target_spec.hpp"
#include "est/validation/accuracy.hpp"

namespace est::validation {

/// A reference position for one match shot, measured independently of the system
/// (scoring gauge, paper target under a measuring microscope, ...).
struct ReferenceShot {
    int shot_number = 0;
    locate::Point2 position;
};

/// Parses "shot,x_mm,y_mm" CSV (header line required, '.' decimals). Throws
/// std::invalid_argument with the line number on malformed input or repeated shots.
[[nodiscard]] std::vector<ReferenceShot> parse_reference_csv(std::string_view text);

struct SessionComparison {
    std::string data_source;            ///< of the session: only REAL_HARDWARE validates hardware
    std::string rule_set;
    const scoring::TargetSpec* target = nullptr;
    std::vector<ShotComparison> shots;  ///< in reference order
    std::vector<int> missing_shots;     ///< referenced but not recorded by the system
};

/// Pairs each reference shot with the system's own stored position (as measured by the
/// target, before any referee correction) of the session's match shot with that number.
[[nodiscard]] SessionComparison compare_session(data::Database& db, std::int64_t session_id,
                                                const std::vector<ReferenceShot>& reference);

}  // namespace est::validation
