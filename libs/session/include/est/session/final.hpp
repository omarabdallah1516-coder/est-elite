#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "est/core/data_source.hpp"
#include "est/data/database.hpp"
#include "est/rules/rule_set.hpp"

namespace est::session {

/// Creates the competition's final from the qualification ranking: the top
/// `finalists` athletes (rule set) get a FINAL session each (PREPARATION, same rule set
/// and data source), start positions in qualification order. Refused (SessionError)
/// while a qualification is still running, with fewer ranked athletes than finalists,
/// with a tie across the cut, when the rule set has no final format, or when the
/// competition already has a final. Audited.
std::int64_t create_final(data::Database& db, std::int64_t competition_id,
                          std::string_view actor);

/// The competition's final, if created.
[[nodiscard]] std::optional<std::int64_t> final_for_competition(data::Database& db,
                                                                std::int64_t competition_id);

struct Finalist {
    std::int64_t athlete_id = 0;
    std::string name;                ///< "Last, First"
    int start_position = 0;
    int qualification_rank = 0;
    std::int64_t session_id = 0;
    std::string session_state;
    std::vector<int> shots;          ///< counted shot values in tenths, in order
    int total = 0;                   ///< tenths, counted shots only
    int excess_shots = 0;            ///< match shots after the athlete's last counted shot
    std::optional<int> place;        ///< set once eliminated, or for the last two at the end
    std::optional<int> eliminated_after;  ///< shot number after which eliminated
};

enum class FinalStatus {
    InProgress,        ///< waiting for shots before the next elimination
    TieAtElimination,  ///< the lowest totals are equal: shoot-off, then a referee decision
    Finished,
};

struct FinalStandings {
    std::int64_t final_id = 0;
    rules::FinalFormat format;
    core::DataSource data_source = core::DataSource::RealHardware;
    FinalStatus status = FinalStatus::InProgress;
    /// InProgress: shot number of the next elimination. TieAtElimination: where the tie is.
    int stage_shot = 0;
    std::vector<std::int64_t> tied_athletes;  ///< TieAtElimination only
    /// Still competing first (highest total first), then eliminated by place.
    std::vector<Finalist> finalists;
};

/// Standings with referee corrections and tie decisions applied. Each athlete's shots
/// count up to the shot after which they were eliminated (or the final's last shot);
/// later shots are reported as excess, never counted.
[[nodiscard]] FinalStandings final_standings(data::Database& db, std::int64_t final_id);

/// Records which athlete is eliminated after a shoot-off at a tie. Only accepted while
/// the standings show a tie at that shot and the athlete is one of the tied athletes;
/// referee and reason are required. Append-only and audited.
std::int64_t record_final_decision(data::Database& db, std::int64_t final_id, int after_shot,
                                   std::int64_t eliminated_athlete_id,
                                   std::string_view referee, std::string_view reason);

[[nodiscard]] std::string_view to_string(FinalStatus status) noexcept;

}  // namespace est::session
