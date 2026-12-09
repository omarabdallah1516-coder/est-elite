#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "est/data/database.hpp"
#include "est/reports/table.hpp"
#include "est/scoring/statistics.hpp"
#include "est/session/corrections.hpp"
#include "est/session/final.hpp"
#include "est/session/session.hpp"
#include "est/session/competition.hpp"

namespace est::reports {

/// Facts every report carries in its header, so a printout can never be mistaken for
/// another kind of data: the data source and whether the rule set is verified.
struct ReportHeader {
    std::string title;
    std::string data_source;       ///< REAL_HARDWARE, SIMULATION, ...
    std::string rule_set;          ///< "ISSF_10M_AIR_PISTOL 2023.3"
    bool rule_set_verified = false;
    std::string generated_at;      ///< ISO 8601 UTC
};

struct SessionReport {
    ReportHeader header;
    std::int64_t session_id = 0;
    std::string athlete;           ///< "Last, First"
    std::string kind;
    std::string state;
    std::optional<std::string> started_at;
    std::optional<std::string> ended_at;
    std::optional<int> planned_shots;
    /// Which sensor geometry located the shots: a calibration profile or the nominal layout.
    std::string calibration;
    std::vector<session::EffectiveShot> shots;
    session::SessionSummary summary;
    /// Over the counted match shots (valid or near a line, not sighters, not invalid).
    std::optional<scoring::ShotStatistics> statistics;
};

[[nodiscard]] SessionReport session_report(data::Database& db, std::int64_t session_id);

struct QualificationReport {
    ReportHeader header;
    std::string competition;
    bool decimal = false;
    std::vector<session::RankedEntry> ranking;
};

[[nodiscard]] QualificationReport qualification_report(data::Database& db,
                                                       std::int64_t competition_id);

struct FinalReport {
    ReportHeader header;
    std::string competition;
    session::FinalStandings standings;
};

/// Throws session::SessionError when the competition has no final.
[[nodiscard]] FinalReport final_report(data::Database& db, std::int64_t competition_id);

// Tables (shared by CSV, Excel and PDF)
[[nodiscard]] Table header_table(const ReportHeader& header,
                                 const std::vector<std::pair<std::string, Cell>>& extra);
[[nodiscard]] std::vector<Table> session_tables(const SessionReport& report);
[[nodiscard]] Table qualification_table(const QualificationReport& report);
[[nodiscard]] Table final_table(const FinalReport& report);

}  // namespace est::reports
