#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "est/reports/table.hpp"

namespace est::reports {

/// An Office Open XML workbook (.xlsx), one worksheet per table, with a bold header
/// row. Written without compression (a stored ZIP archive), which every reader accepts.
/// Numbers are real numeric cells, text is inline strings. Throws std::invalid_argument
/// for an empty table list.
[[nodiscard]] std::vector<std::uint8_t> to_xlsx(std::span<const Table> tables);

/// Sheet name rules: at most 31 characters, none of : \ / ? * [ ], unique.
[[nodiscard]] std::string sheet_name(const std::string& title, int index);

}  // namespace est::reports
