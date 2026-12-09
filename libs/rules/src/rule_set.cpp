#include "est/rules/rule_set.hpp"

#include <cmath>
#include <nlohmann/json.hpp>
#include <set>

namespace est::rules {
namespace {

using nlohmann::json;

const std::set<std::string> kKnownKeys = {
    "format",      "code",          "version",   "discipline",       "verified",
    "sources",     "open_questions", "projectile_diameter_mm",       "boundary_rule",
    "max_decimal", "rings_mm",      "inner_ten", "black_diameter_mm", "qualification", "final"};

[[noreturn]] void fail(const std::string& message) {
    throw RuleSetError("invalid rule set: " + message);
}

const json& required(const json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end()) {
        fail(std::string("missing field '") + key + "'");
    }
    return *it;
}

std::string required_string(const json& object, const char* key) {
    const json& value = required(object, key);
    if (!value.is_string() || value.get<std::string>().empty()) {
        fail(std::string("field '") + key + "' must be a non-empty string");
    }
    return value.get<std::string>();
}

double required_number(const json& object, const char* key) {
    const json& value = required(object, key);
    if (!value.is_number()) {
        fail(std::string("field '") + key + "' must be a number");
    }
    const double number = value.get<double>();
    if (!std::isfinite(number)) {
        fail(std::string("field '") + key + "' must be finite");
    }
    return number;
}

scoring::Discipline parse_discipline(const std::string& text) {
    if (text == "AIR_PISTOL_10M") {
        return scoring::Discipline::AirPistol10m;
    }
    if (text == "AIR_RIFLE_10M") {
        return scoring::Discipline::AirRifle10m;
    }
    fail("unknown discipline '" + text + "'");
}

}  // namespace

QualificationFormat parse_qualification(const json& q) {
    if (!q.is_object()) {
        fail("'qualification' must be an object");
    }
    for (const auto& [key, value] : q.items()) {
        if (key != "shots" && key != "series_size" && key != "scoring" && key != "tie_break") {
            fail("unknown field 'qualification." + key + "'");
        }
    }
    QualificationFormat f;
    const json& shots = required(q, "shots");
    const json& series = required(q, "series_size");
    if (!shots.is_number_integer() || !series.is_number_integer() || shots.get<int>() <= 0 ||
        series.get<int>() <= 0 || shots.get<int>() % series.get<int>() != 0) {
        fail("qualification shots and series_size must be positive integers, shots a "
             "multiple of series_size");
    }
    f.shots = shots.get<int>();
    f.series_size = series.get<int>();
    const std::string scoring_text = required_string(q, "scoring");
    if (scoring_text == "INTEGER") {
        f.scoring = QualificationScoring::Integer;
    } else if (scoring_text == "DECIMAL") {
        f.scoring = QualificationScoring::Decimal;
    } else {
        fail("qualification scoring must be INTEGER or DECIMAL");
    }
    const json& ties = required(q, "tie_break");
    if (!ties.is_array()) {
        fail("'qualification.tie_break' must be an array");
    }
    for (const json& t : ties) {
        const std::string step = t.is_string() ? t.get<std::string>() : std::string();
        TieBreak tb{};
        if (step == "INNER_TENS") {
            tb = TieBreak::InnerTens;
        } else if (step == "SERIES_BACKWARDS") {
            tb = TieBreak::SeriesBackwards;
        } else if (step == "SHOTS_BACKWARDS") {
            tb = TieBreak::ShotsBackwards;
        } else {
            fail("unknown tie_break step '" + step + "'");
        }
        for (TieBreak seen : f.tie_break) {
            if (seen == tb) {
                fail("tie_break step '" + step + "' is listed twice");
            }
        }
        f.tie_break.push_back(tb);
    }
    return f;
}

FinalFormat parse_final(const json& q) {
    if (!q.is_object()) {
        fail("'final' must be an object");
    }
    static const std::set<std::string> known = {
        "finalists",          "scoring",                 "opening_series", "series_time_s",
        "single_shot_time_s", "first_elimination_after", "eliminate_every", "shots"};
    for (const auto& [key, value] : q.items()) {
        if (known.count(key) == 0) {
            fail("unknown field 'final." + key + "'");
        }
    }
    const auto positive = [&](const char* key) {
        const json& v = required(q, key);
        if (!v.is_number_integer() || v.get<int>() <= 0) {
            fail(std::string("'final.") + key + "' must be a positive integer");
        }
        return v.get<int>();
    };
    FinalFormat f;
    f.finalists = positive("finalists");
    f.series_time_s = positive("series_time_s");
    f.single_shot_time_s = positive("single_shot_time_s");
    f.first_elimination_after = positive("first_elimination_after");
    f.eliminate_every = positive("eliminate_every");
    f.shots = positive("shots");
    if (required_string(q, "scoring") != "DECIMAL") {
        fail("final scoring must be DECIMAL");
    }
    const json& series = required(q, "opening_series");
    if (!series.is_array() || series.empty()) {
        fail("'final.opening_series' must be a non-empty array");
    }
    int opening = 0;
    for (const json& n : series) {
        if (!n.is_number_integer() || n.get<int>() <= 0) {
            fail("'final.opening_series' entries must be positive integers");
        }
        f.opening_series.push_back(n.get<int>());
        opening += n.get<int>();
    }
    if (f.finalists < 2) {
        fail("a final needs at least two finalists");
    }
    if (opening > f.first_elimination_after) {
        fail("the opening series must end before the first elimination");
    }
    if (f.shots != f.first_elimination_after + f.eliminate_every * (f.finalists - 2)) {
        fail("final shots must equal first_elimination_after + eliminate_every x "
             "(finalists - 2)");
    }
    return f;
}

RuleSet parse_rule_set(std::string_view json_text) {
    json doc;
    try {
        doc = json::parse(json_text);
    } catch (const json::parse_error& error) {
        fail(std::string("not valid JSON: ") + error.what());
    }
    if (!doc.is_object()) {
        fail("top level must be an object");
    }
    for (const auto& [key, value] : doc.items()) {
        if (!kKnownKeys.contains(key)) {
            fail("unknown field '" + key + "'");
        }
    }
    const json& format = required(doc, "format");
    if (!format.is_number_integer() || format.get<int>() != 1) {
        fail("unsupported format (expected 1)");
    }

    RuleSet set;
    scoring::TargetSpec& spec = set.target;
    spec.code = required_string(doc, "code");
    spec.version = required_string(doc, "version");
    spec.discipline = parse_discipline(required_string(doc, "discipline"));

    const json& verified = required(doc, "verified");
    if (!verified.is_boolean()) {
        fail("field 'verified' must be true or false");
    }
    spec.verified = verified.get<bool>();

    const json& sources = required(doc, "sources");
    if (!sources.is_array() || sources.empty()) {
        fail("'sources' must be a non-empty array");
    }
    for (const json& source : sources) {
        if (!source.is_object()) {
            fail("each source must be an object");
        }
        std::string citation = required_string(source, "document");
        const json& rule_list = required(source, "rules");
        if (!rule_list.is_array() || rule_list.empty()) {
            fail("each source must list the rules it supports");
        }
        citation += ", rules ";
        for (std::size_t i = 0; i < rule_list.size(); ++i) {
            if (!rule_list[i].is_string()) {
                fail("rule references must be strings");
            }
            citation += (i == 0 ? "" : "; ") + rule_list[i].get<std::string>();
        }
        if (source.contains("url")) {
            citation += " <" + required_string(source, "url") + ">";
        }
        spec.citations.push_back(citation);
    }

    const json& questions = required(doc, "open_questions");
    if (!questions.is_array()) {
        fail("'open_questions' must be an array");
    }
    for (const json& question : questions) {
        if (!question.is_string() || question.get<std::string>().empty()) {
            fail("open questions must be non-empty strings");
        }
        set.open_questions.push_back(question.get<std::string>());
    }
    if (spec.verified && !set.open_questions.empty()) {
        fail("a rule set with open questions cannot be marked verified");
    }

    if (required_string(doc, "boundary_rule") != "TOUCH_SCORES_HIGHER") {
        fail("only boundary_rule TOUCH_SCORES_HIGHER is supported");
    }
    spec.projectile_diameter_mm = required_number(doc, "projectile_diameter_mm");
    spec.black_diameter_mm = required_number(doc, "black_diameter_mm");

    const double max_decimal = required_number(doc, "max_decimal");
    const double max_tenths = std::round(max_decimal * 10.0);
    if (std::abs(max_tenths - max_decimal * 10.0) > 1e-9) {
        fail("'max_decimal' must have one decimal place");
    }
    spec.max_decimal_tenths = static_cast<int>(max_tenths);

    const json& rings = required(doc, "rings_mm");
    if (!rings.is_object()) {
        fail("'rings_mm' must be an object of ring value to diameter");
    }
    for (const auto& [key, value] : rings.items()) {
        int ring = 0;
        try {
            std::size_t used = 0;
            ring = std::stoi(key, &used);
            if (used != key.size()) {
                throw std::invalid_argument(key);
            }
        } catch (const std::exception&) {
            fail("ring key '" + key + "' is not an integer");
        }
        if (!value.is_number()) {
            fail("ring " + key + " diameter must be a number");
        }
        spec.rings.push_back({ring, value.get<double>()});
    }

    const json& inner = required(doc, "inner_ten");
    if (!inner.is_object()) {
        fail("'inner_ten' must be an object");
    }
    const std::string method = required_string(inner, "method");
    if (method == "TOUCH_RING") {
        spec.inner_ten.method = scoring::InnerTenMethod::TouchRing;
    } else if (method == "COVER_DOT") {
        spec.inner_ten.method = scoring::InnerTenMethod::CoverDot;
    } else {
        fail("unknown inner_ten method '" + method + "'");
    }
    spec.inner_ten.diameter_mm = required_number(inner, "diameter_mm");

    try {
        spec = scoring::validated(std::move(spec));
    } catch (const scoring::TargetSpecError& error) {
        fail(error.what());
    }
    if (doc.contains("qualification")) {
        set.qualification = parse_qualification(doc["qualification"]);
    }
    if (doc.contains("final")) {
        set.final_format = parse_final(doc["final"]);
    }
    return set;
}

const std::vector<RuleSet>& builtin_rule_sets() {
    static const std::vector<RuleSet> sets = [] {
        std::vector<RuleSet> parsed;
        for (const EmbeddedText& file : builtin_rule_set_files()) {
            try {
                parsed.push_back(parse_rule_set(file.text));
            } catch (const RuleSetError& error) {
                throw RuleSetError(std::string(file.name) + ": " + error.what());
            }
        }
        return parsed;
    }();
    return sets;
}

const RuleSet& find_builtin(std::string_view code, std::string_view version) {
    for (const RuleSet& set : builtin_rule_sets()) {
        if (set.target.code == code && set.target.version == version) {
            return set;
        }
    }
    throw RuleSetError("no built-in rule set " + std::string(code) + " " + std::string(version));
}

std::string_view builtin_rule_set_text(std::string_view code, std::string_view version) {
    for (const EmbeddedText& file : builtin_rule_set_files()) {
        const RuleSet set = parse_rule_set(file.text);
        if (set.target.code == code && set.target.version == version) {
            return file.text;
        }
    }
    throw RuleSetError("no built-in rule set " + std::string(code) + " " + std::string(version));
}

}  // namespace est::rules
