#include "est/reports/table.hpp"

#include <array>
#include <charconv>

namespace est::reports {

std::string cell_text(const Cell& cell) {
    if (const auto* text = std::get_if<std::string>(&cell)) {
        return *text;
    }
    if (const auto* n = std::get_if<Number>(&cell)) {
        // std::to_chars ignores the C locale (Qt sets it from the environment, which may
        // use a decimal comma), so reports always use '.'.
        std::array<char, 64> buffer{};
        const int decimals = n->decimals < 0 ? 0 : (n->decimals > 6 ? 6 : n->decimals);
        const auto [end, ec] = std::to_chars(buffer.data(), buffer.data() + buffer.size(),
                                             n->value, std::chars_format::fixed, decimals);
        if (ec != std::errc()) {
            return "?";
        }
        std::string out(buffer.data(), end);
        if (!out.empty() && out[0] == '-' && out.find_first_of("123456789") == std::string::npos) {
            out.erase(0, 1);  // no "-0.0"
        }
        return out;
    }
    return {};
}

}  // namespace est::reports
