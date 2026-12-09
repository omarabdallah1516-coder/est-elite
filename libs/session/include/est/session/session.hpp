#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "est/core/data_source.hpp"
#include "est/data/database.hpp"
#include "est/scoring/target_spec.hpp"

namespace est::session {

enum class SessionKind { Training, Qualification, Final, Custom };
enum class SessionState { Preparation, Running, Paused, Completed, Aborted };
enum class SessionEvent { Start, Pause, Resume, Complete, Abort };

/// Stable identifiers matching the database CHECK constraints.
[[nodiscard]] std::string_view to_string(SessionKind kind) noexcept;
[[nodiscard]] std::string_view to_string(SessionState state) noexcept;
[[nodiscard]] std::string_view to_string(SessionEvent event) noexcept;
[[nodiscard]] std::optional<SessionState> session_state_from_string(std::string_view text) noexcept;
[[nodiscard]] std::optional<SessionKind> session_kind_from_string(std::string_view text) noexcept;

/// The session state machine, as a pure function:
///   PREPARATION --Start--> RUNNING --Pause--> PAUSED --Resume--> RUNNING
///   RUNNING/PAUSED --Complete--> COMPLETED
///   any non-final state --Abort--> ABORTED
/// Returns std::nullopt for a transition that is not allowed. COMPLETED and ABORTED are
/// final (the database enforces this too).
[[nodiscard]] std::optional<SessionState> next_state(SessionState from, SessionEvent event) noexcept;

/// A session operation that is not allowed in the current state, or bad input.
class SessionError : public std::logic_error {
public:
    using std::logic_error::logic_error;
};

struct NewSession {
    std::int64_t athlete_id = 0;
    SessionKind kind = SessionKind::Training;
    core::DataSource data_source = core::DataSource::RealHardware;
    std::string rule_set_code;     ///< built-in rule set, e.g. "ISSF_10M_AIR_PISTOL"
    std::string rule_set_version;  ///< e.g. "2023.3"
    std::optional<int> planned_shots;  ///< match shots; > 0 when set
    std::optional<std::int64_t> device_id;
    std::optional<std::int64_t> competition_id;
};

struct SessionInfo {
    std::int64_t id = 0;
    std::int64_t athlete_id = 0;
    SessionKind kind = SessionKind::Training;
    scoring::Discipline discipline = scoring::Discipline::AirPistol10m;
    core::DataSource data_source = core::DataSource::RealHardware;
    SessionState state = SessionState::Preparation;
    std::optional<int> planned_shots;
    std::string rule_set_code;
    std::string rule_set_version;
    std::optional<std::int64_t> device_id;
    std::string created_at;
    std::optional<std::string> started_at;
    std::optional<std::string> ended_at;
    std::optional<std::int64_t> competition_id;
};

/// Creates a session in PREPARATION. The discipline comes from the rule set, whose exact
/// JSON text is stored once in `rule_sets` and referenced, so results stay traceable to
/// the rules they were scored with. Audited.
std::int64_t create_session(data::Database& db, const NewSession& session, std::string_view actor);

[[nodiscard]] SessionInfo get_session(data::Database& db, std::int64_t session_id);

/// Applies a state-machine event in one transaction, with an audit record. Abort needs a
/// non-empty reason. Sets started_at on the first Start and ended_at on Complete/Abort.
/// Throws SessionError if the event is not allowed in the current state.
SessionInfo apply_event(data::Database& db, std::int64_t session_id, SessionEvent event,
                        std::string_view actor, std::string_view reason = {});

/// Whether sighting shots may be fired now. Training and custom sessions: always.
/// Qualification and final: only before the first match shot (unverified rule, see
/// docs/RULES_TO_VERIFY.md; a referee override comes with competition management).
[[nodiscard]] bool sighters_allowed(data::Database& db, std::int64_t session_id);

struct SeriesTotal {
    int series = 0;
    int shots = 0;               ///< scored shots in the series
    int decimal_tenths = 0;      ///< sum of decimal scores, in tenths
    int integer_total = 0;
};

/// Scores with referee corrections applied (latest correction per shot). Only VALID and
/// BOUNDARY_UNCERTAIN shots count towards totals; INVALID shots are counted in
/// `invalid_shots` for the referee.
struct SessionSummary {
    int match_shots = 0;          ///< every non-sighter shot on record, any status
    int scored_shots = 0;         ///< non-sighters that count
    int sighters = 0;
    int invalid_shots = 0;        ///< match + sighter shots with status INVALID
    int boundary_uncertain = 0;   ///< scored match shots whose decimal may be off by the uncertainty
    int decimal_tenths = 0;
    int integer_total = 0;
    int inner_tens = 0;
    std::vector<SeriesTotal> series;
    bool planned_reached = false;  ///< scored_shots >= planned_shots (when planned)
};

[[nodiscard]] SessionSummary summarize(data::Database& db, std::int64_t session_id);

}  // namespace est::session
