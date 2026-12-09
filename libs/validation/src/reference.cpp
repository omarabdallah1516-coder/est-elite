#include "est/validation/reference.hpp"

#include <charconv>
#include <set>
#include <stdexcept>

#include "est/rules/rule_set.hpp"
#include "est/session/session.hpp"

namespace est::validation {
namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' ||
                          s.front() == '\xEF' || s.front() == '\xBB' || s.front() == '\xBF')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
        s.remove_suffix(1);
    }
    return s;
}

template <typename T>
T number(std::string_view s, std::size_t line) {
    s = trim(s);
    T value{};
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec != std::errc() || end != s.data() + s.size() || s.empty()) {
        throw std::invalid_argument("line " + std::to_string(line) + ": '" + std::string(s) +
                                    "' is not a number");
    }
    return value;
}

}  // namespace

std::vector<ReferenceShot> parse_reference_csv(std::string_view text) {
    std::vector<ReferenceShot> out;
    std::set<int> seen;
    std::size_t line_no = 0;
    bool header = true;
    while (!text.empty()) {
        const auto nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        ++line_no;
        line = trim(line);
        if (line.empty()) {
            continue;
        }
        if (header) {
            header = false;
            if (line != "shot,x_mm,y_mm") {
                throw std::invalid_argument("line 1: expected the header 'shot,x_mm,y_mm'");
            }
            continue;
        }
        const auto c1 = line.find(',');
        const auto c2 = c1 == std::string_view::npos ? c1 : line.find(',', c1 + 1);
        if (c2 == std::string_view::npos || line.find(',', c2 + 1) != std::string_view::npos) {
            throw std::invalid_argument("line " + std::to_string(line_no) +
                                        ": expected three fields");
        }
        ReferenceShot r;
        r.shot_number = number<int>(line.substr(0, c1), line_no);
        r.position.x_mm = number<double>(line.substr(c1 + 1, c2 - c1 - 1), line_no);
        r.position.y_mm = number<double>(line.substr(c2 + 1), line_no);
        if (r.shot_number <= 0 || !seen.insert(r.shot_number).second) {
            throw std::invalid_argument("line " + std::to_string(line_no) +
                                        ": shot numbers must be positive and unique");
        }
        out.push_back(r);
    }
    if (out.empty()) {
        throw std::invalid_argument("no reference shots");
    }
    return out;
}

SessionComparison compare_session(data::Database& db, std::int64_t session_id,
                                  const std::vector<ReferenceShot>& reference) {
    const auto info = session::get_session(db, session_id);
    SessionComparison out;
    out.data_source = std::string(core::to_string(info.data_source));
    out.rule_set = info.rule_set_code + " " + info.rule_set_version;
    out.target = &rules::find_builtin(info.rule_set_code, info.rule_set_version).target;
    for (const auto& ref : reference) {
        data::Statement s(db.connection(),
                          "SELECT x_mm, y_mm, uncertainty_mm FROM shots WHERE session_id = ? "
                          "AND is_sighter = 0 AND shot_number = ?");
        s.bind(1, session_id).bind(2, static_cast<std::int64_t>(ref.shot_number));
        ShotComparison c;
        c.truth = ref.position;
        if (!s.step()) {
            out.missing_shots.push_back(ref.shot_number);
            out.shots.push_back(c);  // counts as not located
            continue;
        }
        if (!s.is_null(0)) {
            c.measured = locate::Point2{s.column_double(0), s.column_double(1)};
            c.reported_uncertainty_95_mm = s.is_null(2) ? 0.0 : s.column_double(2);
        }
        out.shots.push_back(c);
    }
    return out;
}

}  // namespace est::validation
