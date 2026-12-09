#include "est/session/session.hpp"

#include <map>

#include "audit.hpp"
#include "rule_store.hpp"
#include "est/session/corrections.hpp"
#include "est/rules/rule_set.hpp"

namespace est::session {
namespace {

std::string now_text() { return core::to_iso8601(core::UtcTimestamp::now()); }

}  // namespace

namespace detail {

std::int64_t ensure_rule_set(data::Connection& c, const rules::RuleSet& set,
                             std::string_view text) {
    data::Statement find(c, "SELECT id, content_json FROM rule_sets WHERE code = ? AND version = ?");
    find.bind(1, set.target.code).bind(2, set.target.version);
    if (find.step()) {
        if (find.column_text(1) != text) {
            throw SessionError("stored rule set " + set.target.code + " " + set.target.version +
                               " differs from the built-in one; a changed rule set needs a "
                               "new version");
        }
        return find.column_int64(0);
    }
    std::string citation;
    for (const auto& cite : set.target.citations) {
        citation += (citation.empty() ? "" : "; ") + cite;
    }
    if (citation.empty()) {
        throw SessionError("rule set " + set.target.code + " has no source citation");
    }
    data::Statement insert(c,
                           "INSERT INTO rule_sets(code, version, discipline, source_citation, "
                           "verified, content_json, created_at) VALUES (?, ?, ?, ?, ?, ?, ?)");
    insert.bind(1, set.target.code)
        .bind(2, set.target.version)
        .bind(3, scoring::to_string(set.target.discipline))
        .bind(4, citation)
        .bind(5, static_cast<std::int64_t>(set.target.verified ? 1 : 0))
        .bind(6, text)
        .bind(7, now_text())
        .run();
    return c.last_insert_rowid();
}

}  // namespace detail

namespace {

scoring::Discipline discipline_from_text(const std::string& text) {
    if (text == scoring::to_string(scoring::Discipline::AirRifle10m)) {
        return scoring::Discipline::AirRifle10m;
    }
    return scoring::Discipline::AirPistol10m;
}

}  // namespace

std::string_view to_string(SessionKind kind) noexcept {
    switch (kind) {
        case SessionKind::Training: return "TRAINING";
        case SessionKind::Qualification: return "QUALIFICATION";
        case SessionKind::Final: return "FINAL";
        case SessionKind::Custom: return "CUSTOM";
    }
    return "INVALID";
}

std::string_view to_string(SessionState state) noexcept {
    switch (state) {
        case SessionState::Preparation: return "PREPARATION";
        case SessionState::Running: return "RUNNING";
        case SessionState::Paused: return "PAUSED";
        case SessionState::Completed: return "COMPLETED";
        case SessionState::Aborted: return "ABORTED";
    }
    return "INVALID";
}

std::string_view to_string(SessionEvent event) noexcept {
    switch (event) {
        case SessionEvent::Start: return "START";
        case SessionEvent::Pause: return "PAUSE";
        case SessionEvent::Resume: return "RESUME";
        case SessionEvent::Complete: return "COMPLETE";
        case SessionEvent::Abort: return "ABORT";
    }
    return "INVALID";
}

std::optional<SessionState> session_state_from_string(std::string_view text) noexcept {
    for (auto s : {SessionState::Preparation, SessionState::Running, SessionState::Paused,
                   SessionState::Completed, SessionState::Aborted}) {
        if (to_string(s) == text) {
            return s;
        }
    }
    return std::nullopt;
}

std::optional<SessionKind> session_kind_from_string(std::string_view text) noexcept {
    for (auto k : {SessionKind::Training, SessionKind::Qualification, SessionKind::Final,
                   SessionKind::Custom}) {
        if (to_string(k) == text) {
            return k;
        }
    }
    return std::nullopt;
}

std::optional<SessionState> next_state(SessionState from, SessionEvent event) noexcept {
    using S = SessionState;
    using E = SessionEvent;
    if (from == S::Completed || from == S::Aborted) {
        return std::nullopt;
    }
    switch (event) {
        case E::Start: return from == S::Preparation ? std::optional(S::Running) : std::nullopt;
        case E::Pause: return from == S::Running ? std::optional(S::Paused) : std::nullopt;
        case E::Resume: return from == S::Paused ? std::optional(S::Running) : std::nullopt;
        case E::Complete:
            return (from == S::Running || from == S::Paused) ? std::optional(S::Completed)
                                                             : std::nullopt;
        case E::Abort: return S::Aborted;
    }
    return std::nullopt;
}

std::int64_t detail::insert_session(data::Connection& c, const NewSession& in,
                                    std::string_view actor) {
    if (in.planned_shots && *in.planned_shots <= 0) {
        throw SessionError("planned shots must be positive");
    }
    const rules::RuleSet* set = nullptr;
    std::string_view text;
    try {
        set = &rules::find_builtin(in.rule_set_code, in.rule_set_version);
        text = rules::builtin_rule_set_text(in.rule_set_code, in.rule_set_version);
    } catch (const rules::RuleSetError& e) {
        throw SessionError(e.what());
    }
    {
        data::Statement athlete(c, "SELECT 1 FROM athletes WHERE id = ?");
        athlete.bind(1, in.athlete_id);
        if (!athlete.step()) {
            throw SessionError("athlete " + std::to_string(in.athlete_id) + " does not exist");
        }
    }
    if (in.competition_id) {
        data::Statement comp(c,
                             "SELECT r.code, r.version, co.data_source, (SELECT COUNT(*) FROM "
                             "competition_entries WHERE competition_id = co.id AND "
                             "athlete_id = ?) FROM competitions co LEFT JOIN rule_sets r ON "
                             "r.id = co.rule_set_id WHERE co.id = ?");
        comp.bind(1, in.athlete_id).bind(2, *in.competition_id);
        if (!comp.step()) {
            throw SessionError("competition " + std::to_string(*in.competition_id) +
                               " does not exist");
        }
        if (comp.is_null(0) || comp.column_text(0) != in.rule_set_code ||
            comp.column_text(1) != in.rule_set_version) {
            throw SessionError("the session's rule set differs from the competition's");
        }
        if (comp.is_null(2) || comp.column_text(2) != core::to_string(in.data_source)) {
            throw SessionError("the session's data source differs from the competition's");
        }
        if (comp.column_int64(3) == 0) {
            throw SessionError("the athlete is not entered in this competition");
        }
    }
    const std::int64_t rule_set_id = detail::ensure_rule_set(c, *set, text);
    data::Statement s(c,
                      "INSERT INTO sessions(kind, discipline, athlete_id, device_id, "
                      "competition_id, rule_set_id, data_source, state, planned_shots, "
                      "created_at) VALUES (?, ?, ?, ?, ?, ?, ?, 'PREPARATION', ?, ?)");
    s.bind(1, to_string(in.kind))
        .bind(2, scoring::to_string(set->target.discipline))
        .bind(3, in.athlete_id);
    if (in.device_id) {
        s.bind(4, *in.device_id);
    } else {
        s.bind_null(4);
    }
    if (in.competition_id) {
        s.bind(5, *in.competition_id);
    } else {
        s.bind_null(5);
    }
    s.bind(6, rule_set_id).bind(7, core::to_string(in.data_source));
    if (in.planned_shots) {
        s.bind(8, static_cast<std::int64_t>(*in.planned_shots));
    } else {
        s.bind_null(8);
    }
    s.bind(9, now_text()).run();
    const std::int64_t id = c.last_insert_rowid();
    detail::audit(c, actor, "CREATE", "session", id,
                  {{"kind", to_string(in.kind)},
                   {"data_source", core::to_string(in.data_source)},
                   {"rule_set", set->target.code + " " + set->target.version},
                   {"rule_set_verified", set->target.verified}});
    return id;
}

std::int64_t create_session(data::Database& db, const NewSession& in, std::string_view actor) {
    auto& c = db.connection();
    data::Transaction tx(c);
    const std::int64_t id = detail::insert_session(c, in, actor);
    tx.commit();
    return id;
}

SessionInfo get_session(data::Database& db, std::int64_t session_id) {
    data::Statement s(db.connection(),
                      "SELECT s.id, s.athlete_id, s.kind, s.discipline, s.data_source, s.state, "
                      "s.planned_shots, r.code, r.version, s.device_id, s.created_at, "
                      "s.started_at, s.ended_at, s.competition_id FROM sessions s "
                      "LEFT JOIN rule_sets r ON r.id = s.rule_set_id WHERE s.id = ?");
    s.bind(1, session_id);
    if (!s.step()) {
        throw SessionError("session " + std::to_string(session_id) + " does not exist");
    }
    SessionInfo info;
    info.id = s.column_int64(0);
    info.athlete_id = s.column_int64(1);
    info.kind = session_kind_from_string(s.column_text(2)).value_or(SessionKind::Custom);
    info.discipline = discipline_from_text(s.column_text(3));
    const auto source = core::data_source_from_string(s.column_text(4));
    const auto state = session_state_from_string(s.column_text(5));
    if (!source || !state) {
        throw SessionError("session " + std::to_string(session_id) + " has an unknown state");
    }
    info.data_source = *source;
    info.state = *state;
    if (!s.is_null(6)) {
        info.planned_shots = static_cast<int>(s.column_int64(6));
    }
    if (!s.is_null(7)) {
        info.rule_set_code = s.column_text(7);
        info.rule_set_version = s.column_text(8);
    }
    if (!s.is_null(9)) {
        info.device_id = s.column_int64(9);
    }
    info.created_at = s.column_text(10);
    if (!s.is_null(11)) {
        info.started_at = s.column_text(11);
    }
    if (!s.is_null(12)) {
        info.ended_at = s.column_text(12);
    }
    if (!s.is_null(13)) {
        info.competition_id = s.column_int64(13);
    }
    return info;
}

SessionInfo apply_event(data::Database& db, std::int64_t session_id, SessionEvent event,
                        std::string_view actor, std::string_view reason) {
    if (event == SessionEvent::Abort && reason.empty()) {
        throw SessionError("aborting a session needs a reason");
    }
    auto& c = db.connection();
    data::Transaction tx(c);
    const SessionInfo before = get_session(db, session_id);
    const auto after = next_state(before.state, event);
    if (!after) {
        throw SessionError("cannot " + std::string(to_string(event)) + " a session that is " +
                           std::string(to_string(before.state)));
    }
    const std::string now = now_text();
    data::Statement s(c,
                      "UPDATE sessions SET state = ?, "
                      "started_at = CASE WHEN ? AND started_at IS NULL THEN ? ELSE started_at END, "
                      "ended_at = CASE WHEN ? THEN ? ELSE ended_at END WHERE id = ?");
    const bool starting = event == SessionEvent::Start;
    const bool ending = *after == SessionState::Completed || *after == SessionState::Aborted;
    s.bind(1, to_string(*after))
        .bind(2, static_cast<std::int64_t>(starting ? 1 : 0))
        .bind(3, now)
        .bind(4, static_cast<std::int64_t>(ending ? 1 : 0))
        .bind(5, now)
        .bind(6, session_id)
        .run();
    nlohmann::json details{{"from", to_string(before.state)}, {"to", to_string(*after)}};
    if (!reason.empty()) {
        details["reason"] = std::string(reason);
    }
    detail::audit(c, actor, to_string(event), "session", session_id, details);
    tx.commit();
    return get_session(db, session_id);
}

bool sighters_allowed(data::Database& db, std::int64_t session_id) {
    const SessionInfo info = get_session(db, session_id);
    if (info.state == SessionState::Completed || info.state == SessionState::Aborted) {
        return false;
    }
    if (info.kind == SessionKind::Training || info.kind == SessionKind::Custom) {
        return true;
    }
    data::Statement s(db.connection(),
                      "SELECT COUNT(*) FROM shots WHERE session_id = ? AND is_sighter = 0");
    s.bind(1, session_id);
    s.step();
    return s.column_int64(0) == 0;
}

SessionSummary summarize(data::Database& db, std::int64_t session_id) {
    const SessionInfo info = get_session(db, session_id);
    SessionSummary out;
    std::map<int, SeriesTotal> series;
    for (const EffectiveShot& shot : effective_shots(db, session_id)) {
        const bool invalid = shot.validation_status == "INVALID";
        out.invalid_shots += invalid ? 1 : 0;
        if (shot.sighter) {
            ++out.sighters;
            continue;
        }
        ++out.match_shots;
        if (invalid || !shot.decimal_tenths || !shot.integer_score) {
            continue;
        }
        ++out.scored_shots;
        out.boundary_uncertain += shot.validation_status == "BOUNDARY_UNCERTAIN" ? 1 : 0;
        out.decimal_tenths += *shot.decimal_tenths;
        out.integer_total += *shot.integer_score;
        out.inner_tens += shot.inner_ten ? 1 : 0;
        auto& t = series[shot.series_number];
        t.series = shot.series_number;
        ++t.shots;
        t.decimal_tenths += *shot.decimal_tenths;
        t.integer_total += *shot.integer_score;
    }
    for (const auto& [number, total] : series) {
        out.series.push_back(total);
    }
    out.planned_reached = info.planned_shots && out.scored_shots >= *info.planned_shots;
    return out;
}

}  // namespace est::session
