#include "est/session/athletes.hpp"

#include <algorithm>
#include <cctype>

#include "audit.hpp"

namespace est::session {
namespace {

std::string trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = text.find_last_not_of(" \t\r\n");
    return std::string(text.substr(first, last - first + 1));
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return text;
}

std::optional<std::string> trimmed_optional(const std::optional<std::string>& value) {
    if (!value) {
        return std::nullopt;
    }
    std::string t = trim(*value);
    if (t.empty()) {
        return std::nullopt;
    }
    return t;
}

Athlete normalised(const Athlete& in) {
    Athlete a = in;
    a.first_name = trim(in.first_name);
    a.last_name = trim(in.last_name);
    a.code = trimmed_optional(in.code);
    a.category = trimmed_optional(in.category);
    if (a.first_name.empty() || a.last_name.empty()) {
        throw ValidationError("first and last name are required");
    }
    if (a.first_name.size() > 100 || a.last_name.size() > 100 ||
        (a.code && a.code->size() > 64) || (a.category && a.category->size() > 64)) {
        throw ValidationError("a name, code or category is too long");
    }
    return a;
}

void bind_optional(data::Statement& s, int index, const std::optional<std::string>& value) {
    if (value) {
        s.bind(index, *value);
    } else {
        s.bind_null(index);
    }
}

void bind_discipline(data::Statement& s, int index,
                     const std::optional<scoring::Discipline>& discipline) {
    if (discipline) {
        s.bind(index, scoring::to_string(*discipline));
    } else {
        s.bind_null(index);
    }
}

std::optional<scoring::Discipline> discipline_from_text(const std::string& text) {
    if (text == scoring::to_string(scoring::Discipline::AirPistol10m)) {
        return scoring::Discipline::AirPistol10m;
    }
    if (text == scoring::to_string(scoring::Discipline::AirRifle10m)) {
        return scoring::Discipline::AirRifle10m;
    }
    return std::nullopt;
}

Athlete read_athlete(data::Statement& s) {
    Athlete a;
    a.id = s.column_int64(0);
    if (!s.is_null(1)) {
        a.code = s.column_text(1);
    }
    a.first_name = s.column_text(2);
    a.last_name = s.column_text(3);
    if (!s.is_null(4)) {
        a.category = s.column_text(4);
    }
    if (!s.is_null(5)) {
        a.discipline = discipline_from_text(s.column_text(5));
    }
    return a;
}

constexpr const char* kSelect =
    "SELECT id, athlete_code, first_name, last_name, category, discipline FROM athletes";

nlohmann::json describe(const Athlete& a) {
    nlohmann::json j{{"first_name", a.first_name}, {"last_name", a.last_name}};
    j["code"] = a.code ? nlohmann::json(*a.code) : nlohmann::json(nullptr);
    j["category"] = a.category ? nlohmann::json(*a.category) : nlohmann::json(nullptr);
    j["discipline"] = a.discipline ? nlohmann::json(std::string(scoring::to_string(*a.discipline)))
                                   : nlohmann::json(nullptr);
    return j;
}

void check_code_unique(data::Connection& c, const Athlete& a) {
    if (!a.code) {
        return;
    }
    data::Statement s(c, "SELECT id FROM athletes WHERE athlete_code = ? AND id != ?");
    s.bind(1, *a.code).bind(2, a.id);
    if (s.step()) {
        throw ValidationError("athlete code '" + *a.code + "' is already used");
    }
}

}  // namespace

std::int64_t create_athlete(data::Database& db, const Athlete& athlete, std::string_view actor) {
    Athlete a = normalised(athlete);
    a.id = 0;
    auto& c = db.connection();
    data::Transaction tx(c);
    check_code_unique(c, a);
    const std::string now = core::to_iso8601(core::UtcTimestamp::now());
    data::Statement s(c,
                      "INSERT INTO athletes(athlete_code, first_name, last_name, category, "
                      "discipline, created_at, updated_at) VALUES (?, ?, ?, ?, ?, ?, ?)");
    bind_optional(s, 1, a.code);
    s.bind(2, a.first_name).bind(3, a.last_name);
    bind_optional(s, 4, a.category);
    bind_discipline(s, 5, a.discipline);
    s.bind(6, now).bind(7, now).run();
    const std::int64_t id = c.last_insert_rowid();
    detail::audit(c, actor, "CREATE", "athlete", id, describe(a));
    tx.commit();
    return id;
}

void update_athlete(data::Database& db, const Athlete& athlete, std::string_view actor) {
    const Athlete a = normalised(athlete);
    auto& c = db.connection();
    data::Transaction tx(c);
    {
        data::Statement exists(c, "SELECT 1 FROM athletes WHERE id = ?");
        exists.bind(1, a.id);
        if (!exists.step()) {
            throw ValidationError("athlete " + std::to_string(a.id) + " does not exist");
        }
    }
    check_code_unique(c, a);
    data::Statement s(c,
                      "UPDATE athletes SET athlete_code = ?, first_name = ?, last_name = ?, "
                      "category = ?, discipline = ?, updated_at = ? WHERE id = ?");
    bind_optional(s, 1, a.code);
    s.bind(2, a.first_name).bind(3, a.last_name);
    bind_optional(s, 4, a.category);
    bind_discipline(s, 5, a.discipline);
    s.bind(6, core::to_iso8601(core::UtcTimestamp::now())).bind(7, a.id).run();
    detail::audit(c, actor, "UPDATE", "athlete", a.id, describe(a));
    tx.commit();
}

std::optional<Athlete> find_athlete(data::Database& db, std::int64_t id) {
    data::Statement s(db.connection(), std::string(kSelect) + " WHERE id = ?");
    s.bind(1, id);
    if (!s.step()) {
        return std::nullopt;
    }
    return read_athlete(s);
}

std::vector<Athlete> list_athletes(data::Database& db, std::string_view search) {
    const std::string needle = lower(trim(search));
    data::Statement s(db.connection(),
                      std::string(kSelect) + " ORDER BY last_name COLLATE NOCASE, "
                                             "first_name COLLATE NOCASE, id");
    std::vector<Athlete> out;
    while (s.step()) {
        Athlete a = read_athlete(s);
        if (!needle.empty()) {
            const auto starts = [&](const std::string& field) {
                return lower(field).rfind(needle, 0) == 0;
            };
            if (!starts(a.first_name) && !starts(a.last_name) && !(a.code && starts(*a.code))) {
                continue;
            }
        }
        out.push_back(std::move(a));
    }
    return out;
}

}  // namespace est::session
