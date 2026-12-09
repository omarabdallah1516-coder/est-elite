#include "est/validation/accuracy.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>

#include "est/locate/localize.hpp"
#include "est/scoring/score.hpp"
#include "est/sim/acoustic_model.hpp"

namespace est::validation {
namespace {

double quantile(std::vector<double> v, double q) {
    std::sort(v.begin(), v.end());
    const double pos = q * static_cast<double>(v.size() - 1);
    const auto lo = static_cast<std::size_t>(std::floor(pos));
    const auto hi = static_cast<std::size_t>(std::ceil(pos));
    return v[lo] + (v[hi] - v[lo]) * (pos - static_cast<double>(lo));
}

}  // namespace

double issf_accuracy_requirement_mm(const scoring::TargetSpec& target) {
    std::vector<double> d;
    for (const auto& r : target.rings) {
        d.push_back(r.diameter_mm);
    }
    std::sort(d.begin(), d.end());
    if (d.size() < 2) {
        throw std::invalid_argument("target needs at least two rings");
    }
    const double ring_step_radius = (d[1] - d[0]) / 2.0;  // e.g. (27.5 - 11.5) / 2 = 8 mm
    return ring_step_radius / 20.0;                       // half of a tenth of a ring
}

AccuracyReport evaluate(const scoring::TargetSpec& target,
                        const std::vector<ShotComparison>& shots) {
    if (shots.empty()) {
        throw std::invalid_argument("no shots to evaluate");
    }
    AccuracyReport r;
    r.shots = static_cast<int>(shots.size());
    r.issf_requirement_mm = issf_accuracy_requirement_mm(target);
    std::vector<double> errors;
    int covered = 0;
    int decimal_ok = 0;
    int integer_ok = 0;
    int flagged = 0;
    int dangerous = 0;
    for (const auto& s : shots) {
        if (!s.measured) {
            continue;
        }
        ++r.located;
        const double e =
            std::hypot(s.measured->x_mm - s.truth.x_mm, s.measured->y_mm - s.truth.y_mm);
        errors.push_back(e);
        covered += e <= s.reported_uncertainty_95_mm ? 1 : 0;
        const auto truth = scoring::score_shot(target, s.truth.x_mm, s.truth.y_mm);
        const auto got = scoring::score_shot(target, s.measured->x_mm, s.measured->y_mm);
        const auto range = scoring::score_range(target, s.measured->x_mm, s.measured->y_mm,
                                                s.reported_uncertainty_95_mm);
        decimal_ok += truth.decimal_tenths == got.decimal_tenths ? 1 : 0;
        integer_ok += truth.integer_score == got.integer_score ? 1 : 0;
        flagged += range.boundary_uncertain ? 1 : 0;
        dangerous += (truth.decimal_tenths != got.decimal_tenths && !range.boundary_uncertain)
                         ? 1
                         : 0;
    }
    if (r.located > 0) {
        const double n = r.located;
        r.error_p50_mm = quantile(errors, 0.50);
        r.error_p95_mm = quantile(errors, 0.95);
        r.error_max_mm = *std::max_element(errors.begin(), errors.end());
        r.uncertainty_coverage = covered / n;
        r.decimal_agreement = decimal_ok / n;
        r.integer_agreement = integer_ok / n;
        r.flagged_near_line = flagged / n;
        r.wrong_and_unflagged = dangerous / n;
    }
    r.p95_within_requirement = r.located > 0 && r.error_p95_mm <= r.issf_requirement_mm;
    r.max_within_requirement = r.located > 0 && r.error_max_mm <= r.issf_requirement_mm;
    return r;
}

std::vector<ShotComparison> simulate_study(const StudyConfig& c) {
    sim::AcousticModelConfig model;
    model.true_layout = c.true_layout;
    model.temperature_c = c.true_temperature_c;
    model.timing_sigma_us = c.timing_sigma_us;
    model.seed = c.seed;
    sim::AcousticTargetModel target(model);

    std::mt19937_64 rng(c.seed ^ 0x9E3779B97F4A7C15ull);
    // Portable uniform draws (std distributions differ between standard libraries).
    const auto uniform = [&] {
        return static_cast<double>(rng() >> 11) * (1.0 / 9007199254740992.0);
    };
    locate::SensorLayout assumed = c.true_layout;
    for (auto& p : assumed.positions) {
        p.x_mm += (uniform() * 2.0 - 1.0) * c.sensor_position_error_mm;
        p.y_mm += (uniform() * 2.0 - 1.0) * c.sensor_position_error_mm;
    }
    locate::LocalizationOptions options;
    options.timing_sigma_us = std::max(c.timing_sigma_us, 0.01);
    options.model_sigma_mm = c.assumed_model_sigma_mm;
    const double speed = locate::speed_of_sound_mm_per_us(c.assumed_temperature_c);

    std::vector<ShotComparison> out;
    out.reserve(static_cast<std::size_t>(c.shots));
    for (int i = 0; i < c.shots; ++i) {
        const double r = c.impact_radius_mm * std::sqrt(uniform());
        const double a = 2.0 * 3.14159265358979323846 * uniform();
        ShotComparison s;
        s.truth = {r * std::cos(a), r * std::sin(a)};
        const auto arrivals = target.simulate(s.truth, 1000.0);
        const auto result = locate::localize(assumed, arrivals, speed, options);
        if (result.status == locate::LocalizationStatus::Ok) {
            s.measured = result.position;
            s.reported_uncertainty_95_mm = result.uncertainty_95_mm;
        }
        out.push_back(s);
    }
    return out;
}

std::string percent(double fraction) {
    const double p = std::round(fraction * 1000.0) / 10.0;
    std::string s = std::to_string(p);
    s = s.substr(0, s.find('.') + 2);
    return s + " %";
}

}  // namespace est::validation
