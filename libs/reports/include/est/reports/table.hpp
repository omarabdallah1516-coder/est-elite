#pragma once

#include <string>
#include <variant>
#include <vector>

namespace est::reports {

/// A number written with a fixed count of decimals (10.4 stays "10.4", 571 stays "571").
struct Number {
    double value = 0.0;
    int decimals = 0;
};

/// Empty cell, text or number.
using Cell = std::variant<std::monostate, std::string, Number>;

/// One sheet / CSV file / PDF table: what every export format is built from, so the
/// numbers in CSV, Excel and PDF are the same by construction.
struct Table {
    std::string title;
    std::vector<std::string> columns;
    std::vector<std::vector<Cell>> rows;
};

/// Text of a cell as written to CSV and PDF ('.' decimal separator, fixed decimals).
[[nodiscard]] std::string cell_text(const Cell& cell);

}  // namespace est::reports
