#include "est/session/competition.hpp"

#include <algorithm>
#include <map>

#include "audit.hpp"
#include "est/rules/rule_set.hpp"
#include "est/session/athletes.hpp"
#include "est/session/corrections.hpp"
#include "est/session/session.hpp"
#include "rule_store.hpp"

namespace est::session {
namespace {

struct CompetitionRules {
    std::string code;
    std::string version;
    core::DataSource source = core::DataSource::RealHardware;
    rules::QualificationFormat format;
};

CompetitionRules load_rules(data::Connection& c, std::int64_t competition_id) {
    data::Statement s(c,
                      "SELECT r.code, r.version, co.data_source FROM competitions co "
                      "JOIN rule_sets r ON r.id = co.rule_set_id WHERE co.id = ?");
    s.bind(1, competition_id);
    if (!s.step()) {
        throw SessionError("competition " + std::to_string(competition_id) +
                           " does not exist or has no rule set");
    }
    CompetitionRules out;
    out.code = s.column_text(0);
    out.version = s.column_text(1);
    const auto source = core::data_source_from_string(s.column_text(2));
    if (!source) {
        throw SessionError("competition has no data source");
    }
    out.source = *source;
    const auto& set = rules::find_builtin(out.code, out.version);
    if (!set.qualification) {
        throw SessionError("rule set " + out.code + " " + out.version +
                           " has no qualification format");
    }
    out.format = *set.qualification;
    return out;
}

std::string format_total(int total, rules::QualificationScoring scoring) {
    if (scoring == rules::QualificationScoring::Integer) {
        return std::to_string(total);
    }
    return std::to_string(total / 10) + "." + std::to_string(total % 10);
}

/// Compares two entries under the tie-break steps. <0: a ranks higher, >0: b higher.
int compare(const RankedEntry& a, const std::vector<int>& a_shots, const RankedEntry& b,
            const std::vector<int>& b_shots, const std::vector<rules::TieBreak>& steps) {
    if (a.total != b.total) {
        return a.total > b.total ? -1 : 1;
    }
    for (rules::TieBreak step : steps) {
        switch (step) {
            case rules::TieBreak::InnerTens:
                if (a.inner_tens != b.inner_tens) {
                    return a.inner_tens > b.inner_tens ? -1 : 1;
                }
                break;
            case rules::TieBreak::SeriesBackwards: {
                auto ia = a.series.rbegin();
                auto ib = b.series.rbegin();
                for (; ia != a.series.rend() && ib != b.series.rend(); ++ia, ++ib) {
                    if (*ia != *ib) {
                        return *ia > *ib ? -1 : 1;
                    }
                }
                break;
            }
            case rules::TieBreak::ShotsBackwards: {
                auto ia = a_shots.rbegin();
                auto ib = b_shots.rbegin();
                for (; ia != a_shots.rend() && ib != b_shots.rend(); ++ia, ++ib) {
                    if (*ia != *ib) {
                        return *ia > *ib ? -1 : 1;
                    }
                }
                break;
            }
        }
    }
    return 0;
}

}  // namespace

std::int64_t create_competition(data::Database& db, const NewCompetition& in,
                                std::string_view actor) {
    if (in.name.find_first_not_of(" \t") == std::string::npos) {
        throw SessionError("a competition needs a name");
    }
    const rules::RuleSet* set = nullptr;
    std::string_view text;
    try {
        set = &rules::find_builtin(in.rule_set_code, in.rule_set_version);
        text = rules::builtin_rule_set_text(in.rule_set_code, in.rule_set_version);
    } catch (const rules::RuleSetError& e) {
        throw SessionError(e.what());
    }
    if (!set->qualification) {
        throw SessionError("rule set " + in.rule_set_code + " " + in.rule_set_version +
                           " has no qualification format");
    }
    auto& c = db.connection();
    data::Transaction tx(c);
    const std::int64_t rule_set_id = detail::ensure_rule_set(c, *set, text);
    data::Statement s(c,
                      "INSERT INTO competitions(name, discipline, venue, starts_at, created_at, "
                      "rule_set_id, data_source) VALUES (?, ?, ?, ?, ?, ?, ?)");
    s.bind(1, in.name).bind(2, scoring::to_string(set->target.discipline));
    if (in.venue) {
        s.bind(3, *in.venue);
    } else {
        s.bind_null(3);
    }
    if (in.starts_at) {
        s.bind(4, *in.starts_at);
    } else {
        s.bind_null(4);
    }
    s.bind(5, core::to_iso8601(core::UtcTimestamp::now()))
        .bind(6, rule_set_id)
        .bind(7, core::to_string(in.data_source))
        .run();
    const std::int64_t id = c.last_insert_rowid();
    detail::audit(c, actor, "CREATE", "competition", id,
                  {{"name", in.name},
                   {"rule_set", in.rule_set_code + " " + in.rule_set_version},
                   {"data_source", core::to_string(in.data_source)}});
    tx.commit();
    return id;
}

std::vector<CompetitionInfo> list_competitions(data::Database& db) {
    data::Statement s(db.connection(),
                      "SELECT co.id, co.name, co.venue, r.code, r.version, co.data_source, "
                      "(SELECT COUNT(*) FROM competition_entries e WHERE e.competition_id = "
                      "co.id) FROM competitions co JOIN rule_sets r ON r.id = co.rule_set_id "
                      "WHERE co.data_source IS NOT NULL ORDER BY co.id DESC");
    std::vector<CompetitionInfo> out;
    while (s.step()) {
        CompetitionInfo info;
        info.id = s.column_int64(0);
        info.name = s.column_text(1);
        if (!s.is_null(2)) {
            info.venue = s.column_text(2);
        }
        info.rule_set_code = s.column_text(3);
        info.rule_set_version = s.column_text(4);
        const auto source = core::data_source_from_string(s.column_text(5));
        if (!source) {
            throw SessionError("competition " + std::to_string(info.id) +
                               " has an unknown data source");
        }
        info.data_source = *source;
        info.entries = static_cast<int>(s.column_int64(6));
        out.push_back(std::move(info));
    }
    return out;
}

std::int64_t add_entry(data::Database& db, std::int64_t competition_id, std::int64_t athlete_id,
                       int relay, int firing_point, std::optional<std::string> bib,
                       std::string_view actor) {
    if (relay <= 0 || firing_point <= 0) {
        throw ValidationError("relay and firing point must be positive");
    }
    auto& c = db.connection();
    data::Transaction tx(c);
    (void)load_rules(c, competition_id);  // exists and is usable
    if (!find_athlete(db, athlete_id)) {
        throw ValidationError("athlete " + std::to_string(athlete_id) + " does not exist");
    }
    {
        data::Statement dup(c,
                            "SELECT athlete_id = ?, relay = ? AND firing_point = ? FROM "
                            "competition_entries WHERE competition_id = ? AND (athlete_id = ? "
                            "OR (relay = ? AND firing_point = ?))");
        dup.bind(1, athlete_id)
            .bind(2, static_cast<std::int64_t>(relay))
            .bind(3, static_cast<std::int64_t>(firing_point))
            .bind(4, competition_id)
            .bind(5, athlete_id)
            .bind(6, static_cast<std::int64_t>(relay))
            .bind(7, static_cast<std::int64_t>(firing_point));
        if (dup.step()) {
            throw ValidationError(dup.column_int64(0) == 1
                                      ? "the athlete is already entered"
                                      : "relay " + std::to_string(relay) + " firing point " +
                                            std::to_string(firing_point) + " is taken");
        }
    }
    data::Statement s(c,
                      "INSERT INTO competition_entries(competition_id, athlete_id, bib, relay, "
                      "firing_point, created_at) VALUES (?, ?, ?, ?, ?, ?)");
    s.bind(1, competition_id).bind(2, athlete_id);
    if (bib && !bib->empty()) {
        s.bind(3, *bib);
    } else {
        s.bind_null(3);
    }
    s.bind(4, static_cast<std::int64_t>(relay))
        .bind(5, static_cast<std::int64_t>(firing_point))
        .bind(6, core::to_iso8601(core::UtcTimestamp::now()))
        .run();
    const std::int64_t id = c.last_insert_rowid();
    detail::audit(c, actor, "CREATE", "competition_entry", id,
                  {{"competition_id", competition_id},
                   {"athlete_id", athlete_id},
                   {"relay", relay},
                   {"firing_point", firing_point}});
    tx.commit();
    return id;
}

EntryInfo get_entry(data::Database& db, std::int64_t entry_id) {
    data::Statement s(db.connection(),
                      "SELECT e.competition_id, e.athlete_id, co.data_source FROM "
                      "competition_entries e JOIN competitions co ON co.id = e.competition_id "
                      "WHERE e.id = ?");
    s.bind(1, entry_id);
    if (!s.step()) {
        throw SessionError("entry " + std::to_string(entry_id) + " does not exist");
    }
    EntryInfo info;
    info.entry_id = entry_id;
    info.competition_id = s.column_int64(0);
    info.athlete_id = s.column_int64(1);
    const auto source = core::data_source_from_string(s.is_null(2) ? "" : s.column_text(2));
    if (!source) {
        throw SessionError("competition has no data source");
    }
    info.data_source = *source;
    return info;
}

std::int64_t create_qualification_session(data::Database& db, std::int64_t entry_id,
                                          std::string_view actor,
                                          std::optional<std::int64_t> device_id) {
    auto& c = db.connection();
    std::int64_t competition_id = 0;
    std::int64_t athlete_id = 0;
    {
        data::Statement e(c,
                          "SELECT competition_id, athlete_id FROM competition_entries "
                          "WHERE id = ?");
        e.bind(1, entry_id);
        if (!e.step()) {
            throw SessionError("entry " + std::to_string(entry_id) + " does not exist");
        }
        competition_id = e.column_int64(0);
        athlete_id = e.column_int64(1);
    }
    const CompetitionRules r = load_rules(c, competition_id);
    {
        data::Statement open(c,
                             "SELECT COUNT(*) FROM sessions WHERE competition_id = ? AND "
                             "athlete_id = ? AND kind = 'QUALIFICATION' AND state != 'ABORTED'");
        open.bind(1, competition_id).bind(2, athlete_id);
        open.step();
        if (open.column_int64(0) > 0) {
            throw SessionError("this entry already has a qualification session");
        }
    }
    NewSession n;
    n.athlete_id = athlete_id;
    n.kind = SessionKind::Qualification;
    n.data_source = r.source;
    n.rule_set_code = r.code;
    n.rule_set_version = r.version;
    n.planned_shots = r.format.shots;
    n.competition_id = competition_id;
    n.device_id = device_id;
    return create_session(db, n, actor);
}

std::vector<RankedEntry> qualification_ranking(data::Database& db, std::int64_t competition_id) {
    auto& c = db.connection();
    const CompetitionRules r = load_rules(c, competition_id);
    const bool decimal = r.format.scoring == rules::QualificationScoring::Decimal;

    struct Row {
        RankedEntry entry;
        std::vector<int> shot_values;
    };
    std::vector<Row> rows;
    data::Statement s(c,
                      "SELECT e.id, e.athlete_id, a.last_name || ', ' || a.first_name, e.relay, "
                      "e.firing_point, (SELECT id FROM sessions WHERE competition_id = "
                      "e.competition_id AND athlete_id = e.athlete_id AND kind = "
                      "'QUALIFICATION' AND state != 'ABORTED' ORDER BY id DESC LIMIT 1) "
                      "FROM competition_entries e JOIN athletes a ON a.id = e.athlete_id "
                      "WHERE e.competition_id = ? ORDER BY e.relay, e.firing_point");
    s.bind(1, competition_id);
    while (s.step()) {
        Row row;
        RankedEntry& e = row.entry;
        e.entry_id = s.column_int64(0);
        e.athlete_id = s.column_int64(1);
        e.athlete_name = s.column_text(2);
        e.relay = static_cast<int>(s.column_int64(3));
        e.firing_point = static_cast<int>(s.column_int64(4));
        if (!s.is_null(5)) {
            e.session_id = s.column_int64(5);
        }
        rows.push_back(std::move(row));
    }

    for (Row& row : rows) {
        RankedEntry& e = row.entry;
        if (!e.session_id) {
            continue;
        }
        e.session_state = std::string(to_string(get_session(db, *e.session_id).state));
        std::map<int, int> series;
        for (const EffectiveShot& shot : effective_shots(db, *e.session_id)) {
            if (shot.sighter || shot.validation_status == "INVALID" || !shot.decimal_tenths ||
                !shot.integer_score) {
                continue;
            }
            const int value = decimal ? *shot.decimal_tenths : *shot.integer_score;
            ++e.shots;
            e.total += value;
            e.inner_tens += shot.inner_ten ? 1 : 0;
            series[shot.series_number] += value;
            row.shot_values.push_back(value);
        }
        for (const auto& [number, total] : series) {
            e.series.push_back(total);
        }
        e.total_text = format_total(e.total, r.format.scoring);
    }

    // Ranked: entries with shots, best first. Unranked: the rest, in start order.
    std::stable_sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) {
        if ((a.entry.shots > 0) != (b.entry.shots > 0)) {
            return a.entry.shots > 0;
        }
        if (a.entry.shots == 0) {
            return false;
        }
        return compare(a.entry, a.shot_values, b.entry, b.shot_values, r.format.tie_break) < 0;
    });
    for (std::size_t i = 0; i < rows.size() && rows[i].entry.shots > 0; ++i) {
        if (i > 0 && compare(rows[i - 1].entry, rows[i - 1].shot_values, rows[i].entry,
                             rows[i].shot_values, r.format.tie_break) == 0) {
            rows[i].entry.rank = rows[i - 1].entry.rank;  // shared rank
            rows[i].entry.tied = true;
            rows[i - 1].entry.tied = true;
        } else {
            rows[i].entry.rank = static_cast<int>(i) + 1;
        }
    }
    std::vector<RankedEntry> out;
    for (Row& row : rows) {
        out.push_back(std::move(row.entry));
    }
    return out;
}

}  // namespace est::session
