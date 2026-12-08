#include "est/session/corrections.hpp"

#include "audit.hpp"
#include "est/rules/rule_set.hpp"
#include "est/scoring/score.hpp"
#include "est/session/session.hpp"

namespace est::session {
namespace {

constexpr const char* kEffectiveSelect =
    "SELECT s.id, s.is_sighter, s.shot_number, s.series_number, s.x_mm, s.y_mm, "
    "s.decimal_tenths, s.integer_score, s.inner_ten, s.validation_status, s.status_reason, "
    "c.id, c.new_x_mm, c.new_y_mm, c.new_decimal_tenths, c.new_integer_score, "
    "c.new_inner_ten, c.new_validation_status, c.reason, "
    "(SELECT COUNT(*) FROM shot_corrections WHERE shot_id = s.id) "
    "FROM shots s LEFT JOIN shot_corrections c ON c.id = "
    "(SELECT MAX(id) FROM shot_corrections WHERE shot_id = s.id) ";

std::optional<double> opt_double(data::Statement& s, int col) {
    return s.is_null(col) ? std::nullopt : std::optional<double>(s.column_double(col));
}
std::optional<int> opt_int(data::Statement& s, int col) {
    return s.is_null(col) ? std::nullopt
                          : std::optional<int>(static_cast<int>(s.column_int64(col)));
}

EffectiveShot read_effective(data::Statement& s) {
    EffectiveShot e;
    e.shot_id = s.column_int64(0);
    e.sighter = s.column_int64(1) == 1;
    e.shot_number = static_cast<int>(s.column_int64(2));
    e.series_number = static_cast<int>(s.column_int64(3));
    e.correction_count = static_cast<int>(s.column_int64(19));
    if (s.is_null(11)) {  // never corrected: the original record
        e.x_mm = opt_double(s, 4);
        e.y_mm = opt_double(s, 5);
        e.decimal_tenths = opt_int(s, 6);
        e.integer_score = opt_int(s, 7);
        e.inner_ten = !s.is_null(8) && s.column_int64(8) == 1;
        e.validation_status = s.column_text(9);
        if (!s.is_null(10)) {
            e.reason = s.column_text(10);
        }
    } else {  // the latest correction states the whole new decision
        e.x_mm = opt_double(s, 12);
        e.y_mm = opt_double(s, 13);
        e.decimal_tenths = opt_int(s, 14);
        e.integer_score = opt_int(s, 15);
        e.inner_ten = !s.is_null(16) && s.column_int64(16) == 1;
        e.validation_status = s.column_text(17);
        e.reason = s.column_text(18);
    }
    return e;
}

std::string_view action_name(CorrectionAction a) {
    switch (a) {
        case CorrectionAction::RescoreAtPosition: return "RESCORE_AT_POSITION";
        case CorrectionAction::MarkInvalid: return "MARK_INVALID";
        case CorrectionAction::Accept: return "ACCEPT";
    }
    return "UNKNOWN";
}

}  // namespace

std::int64_t correct_shot(data::Database& db, const CorrectionRequest& r) {
    if (r.operator_name.empty() || r.reason.empty()) {
        throw SessionError("a correction needs the deciding official and a reason");
    }
    auto& c = db.connection();
    data::Transaction tx(c);

    std::optional<EffectiveShot> current;
    std::string code, version;
    {
        data::Statement s(c, std::string(kEffectiveSelect) + "WHERE s.id = ?");
        s.bind(1, r.shot_id);
        if (!s.step()) {
            throw SessionError("shot " + std::to_string(r.shot_id) + " does not exist");
        }
        current = read_effective(s);
        data::Statement rs(c,
                           "SELECT r.code, r.version FROM shots sh JOIN sessions se ON "
                           "se.id = sh.session_id JOIN rule_sets r ON r.id = se.rule_set_id "
                           "WHERE sh.id = ?");
        rs.bind(1, r.shot_id);
        if (!rs.step()) {
            throw SessionError("the shot's session has no rule set; it cannot be rescored");
        }
        code = rs.column_text(0);
        version = rs.column_text(1);
    }

    std::optional<double> x = current->x_mm;
    std::optional<double> y = current->y_mm;
    if (r.action == CorrectionAction::RescoreAtPosition) {
        if (!r.x_mm || !r.y_mm) {
            throw SessionError("rescoring needs the impact position");
        }
        x = r.x_mm;
        y = r.y_mm;
    }
    if (r.action != CorrectionAction::MarkInvalid && (!x || !y)) {
        throw SessionError("the shot has no position; give one with a rescoring correction");
    }

    data::Statement ins(c,
                        "INSERT INTO shot_corrections(shot_id, corrected_at, operator, reason, "
                        "new_x_mm, new_y_mm, new_decimal_tenths, new_integer_score, "
                        "new_inner_ten, new_validation_status) "
                        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    ins.bind(1, r.shot_id)
        .bind(2, core::to_iso8601(core::UtcTimestamp::now()))
        .bind(3, r.operator_name)
        .bind(4, r.reason);
    if (x && y) {
        ins.bind(5, *x).bind(6, *y);
    } else {
        ins.bind_null(5).bind_null(6);
    }
    nlohmann::json details{{"action", action_name(r.action)}, {"reason", r.reason},
                           {"previous_status", current->validation_status}};
    if (r.action == CorrectionAction::MarkInvalid) {
        ins.bind_null(7).bind_null(8).bind_null(9).bind(10, std::string_view("INVALID"));
    } else {
        const auto& spec = rules::find_builtin(code, version).target;
        const auto score = scoring::score_shot(spec, *x, *y);
        ins.bind(7, static_cast<std::int64_t>(score.decimal_tenths))
            .bind(8, static_cast<std::int64_t>(score.integer_score))
            .bind(9, static_cast<std::int64_t>(score.inner_ten ? 1 : 0))
            .bind(10, std::string_view("VALID"));
        details["new_decimal_tenths"] = score.decimal_tenths;
    }
    ins.run();
    const std::int64_t id = c.last_insert_rowid();
    detail::audit(c, r.operator_name, "CORRECT_SHOT", "shot", r.shot_id, details);
    tx.commit();
    return id;
}

std::vector<EffectiveShot> effective_shots(data::Database& db, std::int64_t session_id) {
    data::Statement s(db.connection(), std::string(kEffectiveSelect) +
                                           "WHERE s.session_id = ? "
                                           "ORDER BY s.is_sighter DESC, s.shot_number");
    s.bind(1, session_id);
    std::vector<EffectiveShot> out;
    while (s.step()) {
        out.push_back(read_effective(s));
    }
    return out;
}

std::vector<CorrectionRecord> correction_history(data::Database& db, std::int64_t shot_id) {
    data::Statement s(db.connection(),
                      "SELECT id, corrected_at, operator, reason, new_validation_status, "
                      "new_decimal_tenths FROM shot_corrections WHERE shot_id = ? ORDER BY id");
    s.bind(1, shot_id);
    std::vector<CorrectionRecord> out;
    while (s.step()) {
        CorrectionRecord r;
        r.id = s.column_int64(0);
        r.corrected_at = s.column_text(1);
        r.operator_name = s.column_text(2);
        r.reason = s.column_text(3);
        r.new_status = s.is_null(4) ? std::string() : s.column_text(4);
        r.new_decimal_tenths = opt_int(s, 5);
        out.push_back(r);
    }
    return out;
}

}  // namespace est::session
