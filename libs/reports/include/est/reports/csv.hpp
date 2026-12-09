#pragma once

#include <string>

#include "est/reports/table.hpp"

namespace est::reports {

/// RFC 4180 CSV: comma separated, CRLF line ends, fields with a comma, quote or line
/// break quoted with doubled quotes. Starts with a UTF-8 byte order mark so spreadsheet
/// programs read non-ASCII names (e.g. Arabic) correctly. Fields that start with
/// = + - @ are prefixed with ' so a spreadsheet does not run them as formulas.
[[nodiscard]] std::string to_csv(const Table& table);

}  // namespace est::reports
