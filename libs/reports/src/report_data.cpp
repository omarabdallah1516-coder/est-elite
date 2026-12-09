#include "est/reports/report_data.hpp"

#include <algorithm>
#include <cstdio>

#include "est/calibration/profile.hpp"
#include "est/core/time.hpp"
#include "est/rules/rule_set.hpp"
#include "est/session/athletes.hpp"

namespace est::reports {
namespace {

Number tenths(int t) { return Number{static_cast<double>(t) / 10.0, 1}; }
Number integer(long long v) { return Number{static_cast<double>(v), 0}; }
Number mm(double v) { return Number{v, 2}; }

ReportHeader make_header(std::string title, core::DataSource source, const std::string& code,
                         const std::string& version) {
    ReportHeader h;
    h.title = std::move(title);
    h.data_source = std::string(core::to_string(source));
    h.rule_set = code + " " + version;
    try {
        h.rule_set_verified = rules::find_builtin(code, version).target.verified;
    } catch (const rules::RuleSetError&) {
        h.rule_set_verified = false;  // unknown rule set: never shown as verified
    }
    h.generated_at = core::to_iso8601(core::UtcTimestamp::now());
    return h;
}

session::CompetitionInfo competition_info(data::Database& db, std::int64_t competition_id) {
    for (const auto& c : session::list_competitions(db)) {
        if (c.id == competition_id) {
            return c;
        }
    }
    throw session::SessionError("competition " + std::to_string(competition_id) +
                                " does not exist");
}

std::string athlete_name(data::Database& db, std::int64_t id) {
    const auto a = session::find_athlete(db, id);
    return a ? a->last_name + ", " + a->first_name : std::string("athlete ") + std::to_string(id);
}

}  // namespace

SessionReport session_report(data::Database& db, std::int64_t session_id) {
    const session::SessionInfo info = session::get_session(db, session_id);
    SessionReport r;
    r.session_id = session_id;
    r.athlete = athlete_name(db, info.athlete_id);
    r.kind = std::string(session::to_string(info.kind));
    r.state = std::string(session::to_string(info.state));
    r.started_at = info.started_at;
    r.ended_at = info.ended_at;
    r.planned_shots = info.planned_shots;
    const auto profile_id = calibration::session_profile_id(db, session_id);
    const auto profile = profile_id ? calibration::find_profile(db, *profile_id) : std::nullopt;
    if (profile) {
        char buf[48];
        std::snprintf(buf, sizeof buf, "%.2f", profile->holdout_error_p95_mm);
        r.calibration = "profile " + std::to_string(profile->id) + " of " + profile->device_name +
                        " (" + profile->created_at.substr(0, 10) + ", leave-one-out p95 " + buf +
                        " mm)";
    } else {
        r.calibration = "none - nominal sensor layout";
    }
    r.header = make_header("Session report", info.data_source, info.rule_set_code,
                           info.rule_set_version);
    r.shots = session::effective_shots(db, session_id);
    r.summary = session::summarize(db, session_id);
    std::vector<scoring::ScoredShot> counted;
    for (const auto& s : r.shots) {
        if (s.sighter || s.validation_status == "INVALID" || !s.decimal_tenths || !s.x_mm ||
            !s.y_mm) {
            continue;
        }
        counted.push_back({*s.x_mm, *s.y_mm, *s.decimal_tenths, s.integer_score.value_or(0),
                           s.inner_ten});
    }
    r.statistics = scoring::compute_statistics(counted);
    return r;
}

QualificationReport qualification_report(data::Database& db, std::int64_t competition_id) {
    const auto c = competition_info(db, competition_id);
    QualificationReport r;
    r.competition = c.name;
    r.header = make_header("Qualification results", c.data_source, c.rule_set_code,
                           c.rule_set_version);
    const auto& set = rules::find_builtin(c.rule_set_code, c.rule_set_version);
    r.decimal = set.qualification &&
                set.qualification->scoring == rules::QualificationScoring::Decimal;
    r.ranking = session::qualification_ranking(db, competition_id);
    return r;
}

FinalReport final_report(data::Database& db, std::int64_t competition_id) {
    const auto c = competition_info(db, competition_id);
    const auto id = session::final_for_competition(db, competition_id);
    if (!id) {
        throw session::SessionError("the competition has no final");
    }
    FinalReport r;
    r.competition = c.name;
    r.header = make_header("Final results", c.data_source, c.rule_set_code, c.rule_set_version);
    r.standings = session::final_standings(db, *id);
    return r;
}

Table header_table(const ReportHeader& h, const std::vector<std::pair<std::string, Cell>>& extra) {
    Table t;
    t.title = "Report";
    t.columns = {"Item", "Value"};
    t.rows.push_back({std::string("Report"), h.title});
    for (const auto& [k, v] : extra) {
        t.rows.push_back({k, v});
    }
    t.rows.push_back({std::string("Data source"), h.data_source});
    t.rows.push_back({std::string("Rule set"), h.rule_set});
    t.rows.push_back({std::string("Rule set verified"),
                      std::string(h.rule_set_verified
                                      ? "yes"
                                      : "no - not checked against the current ISSF edition")});
    t.rows.push_back({std::string("Generated (UTC)"), h.generated_at});
    t.rows.push_back({std::string("Certification"),
                      std::string("EST ELITE is not ISSF-certified")});
    return t;
}

std::vector<Table> session_tables(const SessionReport& r) {
    std::vector<Table> out;
    const auto& s = r.summary;
    std::vector<std::pair<std::string, Cell>> extra = {
        {"Athlete", r.athlete},
        {"Session", integer(r.session_id)},
        {"Type", r.kind},
        {"State", r.state},
        {"Started (UTC)", r.started_at ? Cell(*r.started_at) : Cell()},
        {"Ended (UTC)", r.ended_at ? Cell(*r.ended_at) : Cell()},
        {"Calibration", r.calibration},
        {"Planned match shots", r.planned_shots ? Cell(integer(*r.planned_shots)) : Cell()},
        {"Scored match shots", integer(s.scored_shots)},
        {"Total (decimal)", tenths(s.decimal_tenths)},
        {"Total (integer)", integer(s.integer_total)},
        {"Inner tens", integer(s.inner_tens)},
        {"Sighters", integer(s.sighters)},
        {"Invalid shots", integer(s.invalid_shots)},
        {"Shots near a line (uncertain decimal)", integer(s.boundary_uncertain)},
    };
    if (r.statistics) {
        const auto& st = *r.statistics;
        extra.emplace_back("Average shot", Number{st.average_decimal, 2});
        extra.emplace_back("Best shot", tenths(st.best_decimal_tenths));
        extra.emplace_back("Worst shot", tenths(st.worst_decimal_tenths));
        extra.emplace_back("Mean point of impact x (mm)", mm(st.mpi_x_mm));
        extra.emplace_back("Mean point of impact y (mm)", mm(st.mpi_y_mm));
        extra.emplace_back("Group size, extreme spread (mm)", mm(st.extreme_spread_mm));
        extra.emplace_back("Mean radius (mm)", mm(st.mean_radius_mm));
        extra.emplace_back("Std dev x (mm)", st.std_dev_x_mm ? Cell(mm(*st.std_dev_x_mm)) : Cell());
        extra.emplace_back("Std dev y (mm)", st.std_dev_y_mm ? Cell(mm(*st.std_dev_y_mm)) : Cell());
    }
    out.push_back(header_table(r.header, extra));

    Table series;
    series.title = "Series";
    series.columns = {"Series", "Shots", "Decimal", "Integer"};
    for (const auto& x : s.series) {
        series.rows.push_back(
            {integer(x.series), integer(x.shots), tenths(x.decimal_tenths), integer(x.integer_total)});
    }
    out.push_back(std::move(series));

    Table shots;
    shots.title = "Shots";
    shots.columns = {"Shot",  "Sighter", "Series",  "Decimal", "Integer", "Inner ten",
                     "x (mm)", "y (mm)", "Status", "Referee corrections", "Reason"};
    for (const auto& x : r.shots) {
        shots.rows.push_back({integer(x.shot_number),
                              std::string(x.sighter ? "yes" : "no"),
                              integer(x.series_number),
                              x.decimal_tenths ? Cell(tenths(*x.decimal_tenths)) : Cell(),
                              x.integer_score ? Cell(integer(*x.integer_score)) : Cell(),
                              std::string(x.inner_ten ? "yes" : "no"),
                              x.x_mm ? Cell(mm(*x.x_mm)) : Cell(),
                              x.y_mm ? Cell(mm(*x.y_mm)) : Cell(),
                              x.validation_status,
                              integer(x.correction_count),
                              x.reason ? Cell(*x.reason) : Cell()});
    }
    out.push_back(std::move(shots));
    return out;
}

Table qualification_table(const QualificationReport& r) {
    Table t;
    t.title = "Qualification";
    t.columns = {"Rank", "Tied", "Athlete", "Relay", "Firing point", "Shots"};
    std::size_t series_columns = 0;
    for (const auto& e : r.ranking) {
        series_columns = std::max(series_columns, e.series.size());
    }
    for (std::size_t i = 0; i < series_columns; ++i) {
        t.columns.push_back("S" + std::to_string(i + 1));
    }
    t.columns.insert(t.columns.end(), {"Inner tens", "Total", "State"});
    const auto value = [&](int v) { return r.decimal ? Cell(tenths(v)) : Cell(integer(v)); };
    for (const auto& e : r.ranking) {
        std::vector<Cell> row = {e.rank ? Cell(integer(*e.rank)) : Cell(),
                                 std::string(e.tied ? "yes" : ""),
                                 e.athlete_name,
                                 integer(e.relay),
                                 integer(e.firing_point),
                                 integer(e.shots)};
        for (std::size_t i = 0; i < series_columns; ++i) {
            row.push_back(i < e.series.size() ? value(e.series[i]) : Cell());
        }
        row.push_back(integer(e.inner_tens));
        row.push_back(e.shots > 0 ? value(e.total) : Cell());
        row.push_back(e.session_state.empty() ? std::string("not started") : e.session_state);
        t.rows.push_back(std::move(row));
    }
    return t;
}

Table final_table(const FinalReport& r) {
    Table t;
    t.title = "Final";
    t.columns = {"Place", "Athlete", "Start position", "Qualification rank", "Counted shots",
                 "Total", "Eliminated after shot", "Shots not counted", "State"};
    for (const auto& f : r.standings.finalists) {
        t.rows.push_back({f.place ? Cell(integer(*f.place)) : Cell(),
                          f.name,
                          integer(f.start_position),
                          integer(f.qualification_rank),
                          integer(static_cast<long long>(f.shots.size())),
                          tenths(f.total),
                          f.eliminated_after ? Cell(integer(*f.eliminated_after)) : Cell(),
                          integer(f.excess_shots),
                          f.session_state});
    }
    return t;
}

}  // namespace est::reports
