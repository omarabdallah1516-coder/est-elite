#pragma once

#include <cstdint>
#include <string_view>

#include <nlohmann/json.hpp>

#include "est/core/time.hpp"
#include "est/data/sqlite.hpp"

namespace est::session::detail {

/// Appends an audit record inside the caller's transaction.
inline void audit(data::Connection& c, std::string_view actor, std::string_view action,
                  std::string_view entity, std::int64_t entity_id,
                  const nlohmann::json& details = nlohmann::json::object()) {
    if (actor.empty()) {
        throw std::invalid_argument("audit actor must not be empty");
    }
    data::Statement stmt(c,
                         "INSERT INTO audit_log(at, actor, action, entity, entity_id, "
                         "details_json) VALUES (?, ?, ?, ?, ?, ?)");
    stmt.bind(1, core::to_iso8601(core::UtcTimestamp::now()))
        .bind(2, actor)
        .bind(3, action)
        .bind(4, entity)
        .bind(5, entity_id)
        .bind(6, details.dump())
        .run();
}

}  // namespace est::session::detail
