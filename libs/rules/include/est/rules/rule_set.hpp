#pragma once

#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <optional>

#include "est/scoring/target_spec.hpp"

namespace est::rules {

struct EmbeddedText {
    std::string_view name;
    std::string_view text;
};

/// Rule-set JSON files compiled into the application from libs/rules/rulesets/.
const std::vector<EmbeddedText>& builtin_rule_set_files();

class RuleSetError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

enum class QualificationScoring { Integer, Decimal };

/// One step of breaking a tie in qualification ranking, applied in the listed order.
enum class TieBreak {
    InnerTens,        ///< more inner tens ranks higher
    SeriesBackwards,  ///< higher last series total, then the one before, ...
    ShotsBackwards,   ///< higher last shot, then the one before, ...
};

/// Qualification format of a rule set (optional field "qualification").
struct QualificationFormat {
    int shots = 0;
    int series_size = 0;
    QualificationScoring scoring = QualificationScoring::Integer;
    std::vector<TieBreak> tie_break;
};

/// Final format (optional field "final"): a fixed group of finalists starts from zero,
/// fires opening series, then single shots; after `first_elimination_after` shots and
/// every `eliminate_every` shots after that the lowest total is eliminated, until two
/// athletes fire the last shots for first place. Scores are decimal.
struct FinalFormat {
    int finalists = 0;
    std::vector<int> opening_series;  ///< shots per opening series
    int series_time_s = 0;            ///< informational (displayed, not enforced)
    int single_shot_time_s = 0;       ///< informational (displayed, not enforced)
    int first_elimination_after = 0;
    int eliminate_every = 0;
    int shots = 0;
};

/// A parsed rule set: the scoring geometry plus the questions still open about it.
struct RuleSet {
    scoring::TargetSpec target;
    std::vector<std::string> open_questions;
    std::optional<QualificationFormat> qualification;
    std::optional<FinalFormat> final_format;
};

/// Parses and validates one rule-set document (format 1). Unknown fields, missing
/// fields, wrong types and inconsistent geometry are all errors.
[[nodiscard]] RuleSet parse_rule_set(std::string_view json_text);

/// All built-in rule sets, parsed and validated.
[[nodiscard]] const std::vector<RuleSet>& builtin_rule_sets();

/// The built-in rule set with this code and version. Throws RuleSetError if absent.
[[nodiscard]] const RuleSet& find_builtin(std::string_view code, std::string_view version);

/// The exact JSON text of that built-in rule set (stored with sessions for traceability).
/// Throws RuleSetError if absent.
[[nodiscard]] std::string_view builtin_rule_set_text(std::string_view code,
                                                      std::string_view version);

}  // namespace est::rules
