#pragma once

#include <cstdint>
#include <string_view>

#include "est/data/sqlite.hpp"
#include "est/rules/rule_set.hpp"

namespace est::session::detail {

/// Returns the id of the stored rule set, inserting the built-in text the first time.
/// A stored rule set whose text differs from the built-in one with the same code and
/// version is refused (SessionError): rule values never change without a new version.
std::int64_t ensure_rule_set(data::Connection& c, const rules::RuleSet& set,
                             std::string_view text);

}  // namespace est::session::detail
