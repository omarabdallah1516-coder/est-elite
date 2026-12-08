#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "est/core/data_source.hpp"
#include "est/data/database.hpp"

namespace est::session {

struct NewCompetition {
    std::string name;
    std::optional<std::string> venue;
    std::optional<std::string> starts_at;  ///< ISO 8601, informational
    std::string rule_set_code;
    std::string rule_set_version;          ///< must define a qualification format
    core::DataSource data_source = core::DataSource::RealHardware;
};

/// Creates a competition (audited). Throws SessionError for an empty name or a rule set
/// without a qualification format.
std::int64_t create_competition(data::Database& db, const NewCompetition& competition,
                                std::string_view actor);

struct CompetitionInfo {
    std::int64_t id = 0;
    std::string name;
    std::optional<std::string> venue;
    std::string rule_set_code;
    std::string rule_set_version;
    core::DataSource data_source = core::DataSource::RealHardware;
    int entries = 0;
};

/// Competitions that have a rule set and data source (created by create_competition),
/// newest first.
[[nodiscard]] std::vector<CompetitionInfo> list_competitions(data::Database& db);

/// Enters an athlete on a relay and firing point (audited). Each athlete once per
/// competition, each relay/firing point once. Throws SessionError / ValidationError.
std::int64_t add_entry(data::Database& db, std::int64_t competition_id, std::int64_t athlete_id,
                       int relay, int firing_point, std::optional<std::string> bib,
                       std::string_view actor);

/// Creates the entry's QUALIFICATION session (PREPARATION) with the competition's rule
/// set, data source and planned shot count. Refused while the entry already has a
/// qualification session that is not ABORTED. device_id: the target that will record it.
std::int64_t create_qualification_session(data::Database& db, std::int64_t entry_id,
                                          std::string_view actor,
                                          std::optional<std::int64_t> device_id = std::nullopt);

struct EntryInfo {
    std::int64_t entry_id = 0;
    std::int64_t competition_id = 0;
    std::int64_t athlete_id = 0;
    core::DataSource data_source = core::DataSource::RealHardware;
};

/// Throws SessionError for an unknown entry.
[[nodiscard]] EntryInfo get_entry(data::Database& db, std::int64_t entry_id);

struct RankedEntry {
    std::optional<int> rank;       ///< empty: no qualification shots yet (not ranked)
    bool tied = false;             ///< equal with another entry after every tie-break step
    std::int64_t entry_id = 0;
    std::int64_t athlete_id = 0;
    std::string athlete_name;      ///< "Last, First"
    int relay = 0;
    int firing_point = 0;
    std::optional<std::int64_t> session_id;
    std::string session_state;     ///< empty without a session
    int shots = 0;                 ///< scored match shots
    int total = 0;                 ///< integer points, or tenths for decimal scoring
    std::string total_text;        ///< "571" or "628.4"
    int inner_tens = 0;
    std::vector<int> series;       ///< series totals in the same unit as `total`
};

/// Qualification ranking using the rule set's scoring (integer or decimal) and tie-break
/// steps, with referee corrections applied. Entries without shots come last, unranked.
/// Includes sessions still running (live results); see session_state.
[[nodiscard]] std::vector<RankedEntry> qualification_ranking(data::Database& db,
                                                             std::int64_t competition_id);

}  // namespace est::session
