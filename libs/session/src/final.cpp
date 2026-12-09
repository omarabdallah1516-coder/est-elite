#include "est/session/final.hpp"

#include <algorithm>
#include <set>

#include "audit.hpp"
#include "est/session/competition.hpp"
#include "est/session/corrections.hpp"
#include "est/session/session.hpp"
#include "rule_store.hpp"

namespace est::session {
namespace {

struct FinalRules {
    std::int64_t competition_id = 0;
    std::string code;
    std::string version;
    core::DataSource source = core::DataSource::RealHardware;
    rules::FinalFormat format;
};

FinalRules competition_final_rules(data::Connection& c, std::int64_t competition_id) {
    data::Statement s(c,
                      "SELECT r.code, r.version, co.data_source FROM competitions co "
                      "JOIN rule_sets r ON r.id = co.rule_set_id WHERE co.id = ?");
    s.bind(1, competition_id);
    if (!s.step()) {
        throw SessionError("competition " + std::to_string(competition_id) +
                           " does not exist or has no rule set");
    }
    FinalRules out;
    out.competition_id = competition_id;
    out.code = s.column_text(0);
    out.version = s.column_text(1);
    const auto source = core::data_source_from_string(s.is_null(2) ? "" : s.column_text(2));
    if (!source) {
        throw SessionError("competition has no data source");
    }
    out.source = *source;
    const auto& set = rules::find_builtin(out.code, out.version);
    if (!set.final_format) {
        throw SessionError("rule set " + out.code + " " + out.version + " has no final format");
    }
    out.format = *set.final_format;
    return out;
}

FinalRules final_rules(data::Connection& c, std::int64_t final_id) {
    data::Statement s(c, "SELECT competition_id FROM finals WHERE id = ?");
    s.bind(1, final_id);
    if (!s.step()) {
        throw SessionError("final " + std::to_string(final_id) + " does not exist");
    }
    return competition_final_rules(c, s.column_int64(0));
}

}  // namespace

std::string_view to_string(FinalStatus status) noexcept {
    switch (status) {
        case FinalStatus::InProgress: return "IN_PROGRESS";
        case FinalStatus::TieAtElimination: return "TIE_AT_ELIMINATION";
        case FinalStatus::Finished: return "FINISHED";
    }
    return "IN_PROGRESS";
}

std::optional<std::int64_t> final_for_competition(data::Database& db,
                                                  std::int64_t competition_id) {
    data::Statement s(db.connection(), "SELECT id FROM finals WHERE competition_id = ?");
    s.bind(1, competition_id);
    if (!s.step()) {
        return std::nullopt;
    }
    return s.column_int64(0);
}

std::int64_t create_final(data::Database& db, std::int64_t competition_id,
                          std::string_view actor) {
    auto& c = db.connection();
    const FinalRules r = competition_final_rules(c, competition_id);
    if (final_for_competition(db, competition_id)) {
        throw SessionError("this competition already has a final");
    }
    const std::vector<RankedEntry> ranking = qualification_ranking(db, competition_id);
    for (const RankedEntry& e : ranking) {
        if (e.session_state == "RUNNING" || e.session_state == "PAUSED" ||
            e.session_state == "PREPARATION") {
            throw SessionError("the qualification of " + e.athlete_name +
                               " is not finished");
        }
    }
    const int n = r.format.finalists;
    std::vector<const RankedEntry*> ranked;
    for (const RankedEntry& e : ranking) {
        if (e.rank) {
            ranked.push_back(&e);
        }
    }
    if (static_cast<int>(ranked.size()) < n) {
        throw SessionError("the final needs " + std::to_string(n) + " ranked athletes; " +
                           std::to_string(ranked.size()) + " have qualification results");
    }
    const auto cut = static_cast<std::size_t>(n);
    if (ranked.size() > cut && ranked[cut - 1]->tied && ranked[cut]->tied &&
        ranked[cut - 1]->rank == ranked[cut]->rank) {
        throw SessionError("athletes are tied across the final cut (rank " +
                           std::to_string(*ranked[cut - 1]->rank) +
                           "): the jury must decide before the final");
    }

    data::Transaction tx(c);
    data::Statement f(c, "INSERT INTO finals(competition_id, created_at) VALUES (?, ?)");
    f.bind(1, competition_id).bind(2, core::to_iso8601(core::UtcTimestamp::now())).run();
    const std::int64_t final_id = c.last_insert_rowid();
    for (std::size_t i = 0; i < cut; ++i) {
        NewSession s;
        s.athlete_id = ranked[i]->athlete_id;
        s.kind = SessionKind::Final;
        s.data_source = r.source;
        s.rule_set_code = r.code;
        s.rule_set_version = r.version;
        s.planned_shots = r.format.shots;
        s.competition_id = competition_id;
        const std::int64_t session_id = detail::insert_session(c, s, actor);
        data::Statement e(c,
                          "INSERT INTO final_entries(final_id, athlete_id, start_position, "
                          "qualification_rank, session_id) VALUES (?, ?, ?, ?, ?)");
        e.bind(1, final_id)
            .bind(2, ranked[i]->athlete_id)
            .bind(3, static_cast<std::int64_t>(i + 1))
            .bind(4, static_cast<std::int64_t>(*ranked[i]->rank))
            .bind(5, session_id)
            .run();
    }
    detail::audit(c, actor, "CREATE", "final", final_id,
                  {{"competition_id", competition_id}, {"finalists", n}});
    tx.commit();
    return final_id;
}

FinalStandings final_standings(data::Database& db, std::int64_t final_id) {
    auto& c = db.connection();
    const FinalRules r = final_rules(c, final_id);
    FinalStandings out;
    out.final_id = final_id;
    out.format = r.format;
    out.data_source = r.source;

    std::vector<Finalist> all;
    std::vector<std::vector<int>> raw;  // every valid match shot value, in order
    {
        data::Statement s(c,
                          "SELECT fe.athlete_id, a.last_name || ', ' || a.first_name, "
                          "fe.start_position, fe.qualification_rank, fe.session_id "
                          "FROM final_entries fe JOIN athletes a ON a.id = fe.athlete_id "
                          "WHERE fe.final_id = ? ORDER BY fe.start_position");
        s.bind(1, final_id);
        while (s.step()) {
            Finalist f;
            f.athlete_id = s.column_int64(0);
            f.name = s.column_text(1);
            f.start_position = static_cast<int>(s.column_int64(2));
            f.qualification_rank = static_cast<int>(s.column_int64(3));
            f.session_id = s.column_int64(4);
            all.push_back(std::move(f));
        }
    }
    for (Finalist& f : all) {
        f.session_state = std::string(to_string(get_session(db, f.session_id).state));
        std::vector<int> values;
        for (const EffectiveShot& shot : effective_shots(db, f.session_id)) {
            if (shot.sighter || shot.validation_status == "INVALID" || !shot.decimal_tenths) {
                continue;
            }
            values.push_back(*shot.decimal_tenths);
        }
        raw.push_back(std::move(values));
    }
    // Decisions: after_shot -> eliminated athletes (latest first is irrelevant: one per
    // elimination; a later decision for the same shot replaces an earlier one).
    std::vector<std::pair<int, std::int64_t>> decisions;
    {
        data::Statement s(c,
                          "SELECT after_shot, eliminated_athlete_id FROM final_decisions "
                          "WHERE final_id = ? ORDER BY id");
        s.bind(1, final_id);
        while (s.step()) {
            decisions.emplace_back(static_cast<int>(s.column_int64(0)), s.column_int64(1));
        }
    }
    const auto decided = [&](int after_shot,
                             const std::vector<std::size_t>& tied) -> std::optional<std::size_t> {
        std::optional<std::size_t> found;
        for (const auto& [shot, athlete] : decisions) {
            if (shot != after_shot) {
                continue;
            }
            for (std::size_t i : tied) {
                if (all[i].athlete_id == athlete) {
                    found = i;
                }
            }
        }
        return found;
    };
    const auto sum_first = [&](std::size_t i, int k) {
        int total = 0;
        for (int j = 0; j < k; ++j) {
            total += raw[i][static_cast<std::size_t>(j)];
        }
        return total;
    };

    std::vector<std::size_t> remaining(all.size());
    for (std::size_t i = 0; i < all.size(); ++i) {
        remaining[i] = i;
    }
    const auto eliminate = [&](std::size_t i, int after) {
        all[i].place = static_cast<int>(remaining.size());
        all[i].eliminated_after = after;
        remaining.erase(std::find(remaining.begin(), remaining.end(), i));
    };
    out.status = FinalStatus::InProgress;
    const auto& fmt = r.format;
    for (int stage = fmt.first_elimination_after; stage <= fmt.shots;
         stage += fmt.eliminate_every) {
        const bool ready = std::all_of(remaining.begin(), remaining.end(), [&](std::size_t i) {
            return static_cast<int>(raw[i].size()) >= stage;
        });
        if (!ready) {
            out.stage_shot = stage;
            break;
        }
        int lowest = 0;
        bool first = true;
        for (std::size_t i : remaining) {
            const int t = sum_first(i, stage);
            if (first || t < lowest) {
                lowest = t;
                first = false;
            }
        }
        std::vector<std::size_t> tied;
        for (std::size_t i : remaining) {
            if (sum_first(i, stage) == lowest) {
                tied.push_back(i);
            }
        }
        std::optional<std::size_t> loser;
        if (tied.size() == 1 && remaining.size() > 1) {
            loser = tied.front();
        } else if (tied.size() > 1) {
            loser = decided(stage, tied);
            if (!loser) {
                out.status = FinalStatus::TieAtElimination;
                out.stage_shot = stage;
                for (std::size_t i : tied) {
                    out.tied_athletes.push_back(all[i].athlete_id);
                }
                break;
            }
        }
        if (loser) {
            eliminate(*loser, stage);
        }
        if (remaining.size() == 1) {
            all[remaining.front()].place = 1;
            out.status = FinalStatus::Finished;
            out.stage_shot = stage;
            break;
        }
    }

    // Counted shots: up to the elimination shot, or the final's last shot.
    for (std::size_t i = 0; i < all.size(); ++i) {
        const int limit = all[i].eliminated_after ? *all[i].eliminated_after : fmt.shots;
        const int counted = std::min(limit, static_cast<int>(raw[i].size()));
        all[i].shots.assign(raw[i].begin(), raw[i].begin() + counted);
        all[i].total = sum_first(i, counted);
        all[i].excess_shots = static_cast<int>(raw[i].size()) - counted;
    }
    std::vector<std::size_t> order = remaining;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        if (all[a].place.has_value() != all[b].place.has_value()) {
            return all[a].place.has_value();  // the winner (place 1) first when finished
        }
        return all[a].total > all[b].total;
    });
    std::vector<std::size_t> out_of_final;
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (std::find(remaining.begin(), remaining.end(), i) == remaining.end()) {
            out_of_final.push_back(i);
        }
    }
    std::sort(out_of_final.begin(), out_of_final.end(),
              [&](std::size_t a, std::size_t b) { return *all[a].place < *all[b].place; });
    order.insert(order.end(), out_of_final.begin(), out_of_final.end());
    for (std::size_t i : order) {
        out.finalists.push_back(all[i]);
    }
    return out;
}

std::int64_t record_final_decision(data::Database& db, std::int64_t final_id, int after_shot,
                                   std::int64_t eliminated_athlete_id,
                                   std::string_view referee, std::string_view reason) {
    const auto blank = [](std::string_view t) {
        return t.find_first_not_of(" \t") == std::string_view::npos;
    };
    if (blank(referee) || blank(reason)) {
        throw SessionError("a final decision needs the referee and the reason");
    }
    const FinalStandings now = final_standings(db, final_id);
    if (now.status != FinalStatus::TieAtElimination || now.stage_shot != after_shot) {
        throw SessionError("there is no tie to decide after shot " + std::to_string(after_shot));
    }
    if (std::find(now.tied_athletes.begin(), now.tied_athletes.end(), eliminated_athlete_id) ==
        now.tied_athletes.end()) {
        throw SessionError("the athlete is not one of the tied athletes");
    }
    auto& c = db.connection();
    data::Transaction tx(c);
    data::Statement s(c,
                      "INSERT INTO final_decisions(final_id, after_shot, eliminated_athlete_id, "
                      "referee, reason, decided_at) VALUES (?, ?, ?, ?, ?, ?)");
    s.bind(1, final_id)
        .bind(2, static_cast<std::int64_t>(after_shot))
        .bind(3, eliminated_athlete_id)
        .bind(4, referee)
        .bind(5, reason)
        .bind(6, core::to_iso8601(core::UtcTimestamp::now()))
        .run();
    const std::int64_t id = c.last_insert_rowid();
    detail::audit(c, referee, "FINAL_DECISION", "final", final_id,
                  {{"after_shot", after_shot},
                   {"eliminated_athlete_id", eliminated_athlete_id},
                   {"reason", std::string(reason)}});
    tx.commit();
    return id;
}

}  // namespace est::session
