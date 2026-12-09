#include "est/reports/csv.hpp"

namespace est::reports {
namespace {

std::string field(const std::string& raw, bool is_text) {
    std::string text = raw;
    if (is_text && !text.empty() &&
        (text[0] == '=' || text[0] == '+' || text[0] == '-' || text[0] == '@')) {
        text.insert(text.begin(), '\'');
    }
    if (text.find_first_of(",\"\r\n") == std::string::npos) {
        return text;
    }
    std::string out = "\"";
    for (char ch : text) {
        if (ch == '"') {
            out += '"';
        }
        out += ch;
    }
    out += '"';
    return out;
}

}  // namespace

std::string to_csv(const Table& table) {
    std::string out = "\xEF\xBB\xBF";
    for (std::size_t i = 0; i < table.columns.size(); ++i) {
        out += (i > 0 ? "," : "") + field(table.columns[i], true);
    }
    out += "\r\n";
    for (const auto& row : table.rows) {
        for (std::size_t i = 0; i < row.size(); ++i) {
            out += (i > 0 ? "," : "") +
                   field(cell_text(row[i]), std::holds_alternative<std::string>(row[i]));
        }
        out += "\r\n";
    }
    return out;
}

}  // namespace est::reports
