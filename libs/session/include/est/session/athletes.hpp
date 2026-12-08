#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "est/data/database.hpp"
#include "est/scoring/target_spec.hpp"

namespace est::session {

/// Invalid user input (empty name, duplicate code, unknown id). The message is meant
/// for the operator.
class ValidationError : public std::invalid_argument {
public:
    using std::invalid_argument::invalid_argument;
};

struct Athlete {
    std::int64_t id = 0;               ///< 0 for a new athlete
    std::optional<std::string> code;   ///< e.g. a federation number; unique when set
    std::string first_name;
    std::string last_name;
    std::optional<std::string> category;
    std::optional<scoring::Discipline> discipline;
};

/// Creates an athlete and records it in the audit log. Names are trimmed and must not
/// be empty; a code must be unique. Returns the new id.
std::int64_t create_athlete(data::Database& db, const Athlete& athlete, std::string_view actor);

/// Updates every field of an existing athlete (audited). Throws ValidationError for an
/// unknown id or invalid fields.
void update_athlete(data::Database& db, const Athlete& athlete, std::string_view actor);

[[nodiscard]] std::optional<Athlete> find_athlete(data::Database& db, std::int64_t id);

/// Athletes sorted by last name, first name. `search` matches the start of either
/// name or the code, case-insensitively (ASCII).
[[nodiscard]] std::vector<Athlete> list_athletes(data::Database& db, std::string_view search = {});

}  // namespace est::session
