#include "est/calibration/profile.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <stdexcept>

#include "est/core/time.hpp"
#include "est/locate/localize.hpp"
#include "est/proto/messages.hpp"

namespace est::calibration {
namespace {

constexpr std::string_view kPayloadFormat = "EST_PROTO_V1_SHOT";
constexpr int kParametersFormat = 1;

struct RecordedShot {
    std::int64_t device_id = 0;
    std::string device_name;
    std::string payload_format;
    std::vector<std::uint8_t> payload;
};

std::string fmt(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.2f", v);
    return buf;
}

/// Nearest-rank percentile of non-empty values.
double percentile(std::vector<double> values, double p) {
    std::sort(values.begin(), values.end());
    const auto rank = static_cast<std::size_t>(
        std::ceil(p * static_cast<double>(values.size())));
    return values[std::clamp<std::size_t>(rank, 1, values.size()) - 1];
}

/// 5 % quantile of the chi-square distribution with k degrees of freedom
/// (Wilson-Hilferty approximation; within 1 % for k >= 10).
double chi_square_lower_quantile(double k) {
    const double z = -1.6449;
    const double a = 2.0 / (9.0 * k);
    return k * std::pow(1.0 - a + z * std::sqrt(a), 3.0);
}

nlohmann::json parameters_json(const Profile& p) {
    nlohmann::json sensors = nlohmann::json::array();
    for (std::size_t i = 0; i < p.layout.positions.size(); ++i) {
        sensors.push_back({{"x_mm", p.layout.positions[i].x_mm},
                           {"y_mm", p.layout.positions[i].y_mm},
                           {"delay_us", p.layout.channel_delay_us[i]},
                           {"position_sigma_mm", p.position_sigma_mm.at(i)},
                           {"delay_sigma_us", p.delay_sigma_us.at(i)}});
    }
    return {{"format", kParametersFormat},
            {"sensors", sensors},
            {"model_sigma_mm", p.model_sigma_mm},
            {"timing_sigma_us", p.timing_sigma_us},
            {"residual_rms_us", p.residual_rms_us},
            {"source_session_id", p.source_session_id},
            {"data_source", p.data_source},
            {"holdout",
             {{"rms_mm", p.holdout_error_rms_mm},
              {"p95_mm", p.holdout_error_p95_mm},
              {"max_mm", p.holdout_error_max_mm}}}};
}

constexpr std::string_view kSelectProfile =
    "SELECT p.id, p.device_id, d.hardware_id, p.created_at, p.method, p.parameters_json, "
    "p.reference_shot_count, p.notes FROM calibration_profiles p "
    "JOIN devices d ON d.id = p.device_id ";

Profile read_profile(const data::Statement& s) {
    Profile p;
    p.id = s.column_int64(0);
    p.device_id = s.column_int64(1);
    p.device_name = s.column_text(2);
    p.created_at = s.column_text(3);
    p.method = s.column_text(4);
    const auto j = nlohmann::json::parse(s.column_text(5));
    if (p.method != kMethod || j.at("format").get<int>() != kParametersFormat) {
        throw std::runtime_error("calibration profile " + std::to_string(p.id) +
                                 " has an unknown format");
    }
    for (const auto& sensor : j.at("sensors")) {
        p.layout.positions.push_back(
            {sensor.at("x_mm").get<double>(), sensor.at("y_mm").get<double>()});
        p.layout.channel_delay_us.push_back(sensor.at("delay_us").get<double>());
        p.position_sigma_mm.push_back(sensor.at("position_sigma_mm").get<double>());
        p.delay_sigma_us.push_back(sensor.at("delay_sigma_us").get<double>());
    }
    p.layout.validate();
    p.model_sigma_mm = j.at("model_sigma_mm").get<double>();
    if (!std::isfinite(p.model_sigma_mm) || p.model_sigma_mm < 0.0) {
        throw std::runtime_error("calibration profile " + std::to_string(p.id) +
                                 " has an invalid model uncertainty");
    }
    p.timing_sigma_us = j.at("timing_sigma_us").get<double>();
    p.residual_rms_us = j.at("residual_rms_us").get<double>();
    p.source_session_id = j.at("source_session_id").get<std::int64_t>();
    p.data_source = j.at("data_source").get<std::string>();
    const auto& h = j.at("holdout");
    p.holdout_error_rms_mm = h.at("rms_mm").get<double>();
    p.holdout_error_p95_mm = h.at("p95_mm").get<double>();
    p.holdout_error_max_mm = h.at("max_mm").get<double>();
    p.reference_shots = s.is_null(6) ? 0 : static_cast<int>(s.column_int64(6));
    p.notes = s.is_null(7) ? std::string() : s.column_text(7);
    return p;
}

}  // namespace

FitReport fit_from_session(data::Database& db, std::int64_t session_id,
                           const std::vector<validation::ReferenceShot>& reference,
                           const FitOptions& options) {
    options.initial.validate();
    if (!(options.timing_sigma_us > 0.0) || !(options.max_residual_factor > 0.0) ||
        options.min_reference_shots < 1) {
        throw std::invalid_argument("invalid calibration options");
    }
    auto& c = db.connection();
    FitReport report;
    Profile& profile = report.profile;
    profile.source_session_id = session_id;
    profile.timing_sigma_us = options.timing_sigma_us;
    {
        data::Statement s(c, "SELECT data_source FROM sessions WHERE id = ?");
        s.bind(1, session_id);
        if (!s.step()) {
            throw std::invalid_argument("no session " + std::to_string(session_id));
        }
        profile.data_source = s.column_text(0);
    }

    std::map<int, RecordedShot> recorded;
    std::set<std::int64_t> devices;
    {
        data::Statement s(c,
                          "SELECT s.shot_number, r.device_id, d.hardware_id, r.payload_format, "
                          "r.payload FROM shots s "
                          "JOIN raw_shot_events r ON r.id = s.raw_event_id "
                          "JOIN devices d ON d.id = r.device_id "
                          "WHERE s.session_id = ? AND s.is_sighter = 0");
        s.bind(1, session_id);
        while (s.step()) {
            RecordedShot shot{s.column_int64(1), s.column_text(2), s.column_text(3),
                              s.column_blob(4)};
            devices.insert(shot.device_id);
            recorded.emplace(static_cast<int>(s.column_int64(0)), std::move(shot));
        }
    }
    if (recorded.empty()) {
        throw std::invalid_argument("session " + std::to_string(session_id) +
                                    " has no match shots with raw target data");
    }
    if (devices.size() > 1) {
        report.problems.push_back("the session's shots come from " +
                                  std::to_string(devices.size()) +
                                  " different targets; calibrate one target per session");
    }
    profile.device_id = recorded.begin()->second.device_id;
    profile.device_name = recorded.begin()->second.device_name;

    std::vector<locate::ReferenceEvent> events;
    std::vector<int> event_shot;
    for (const auto& ref : reference) {
        const auto it = recorded.find(ref.shot_number);
        if (it == recorded.end()) {
            report.missing_shots.push_back(ref.shot_number);
            continue;
        }
        const std::string shot = "shot " + std::to_string(ref.shot_number);
        if (it->second.payload_format != kPayloadFormat) {
            report.problems.push_back(shot + " has raw data in an unknown format (" +
                                      it->second.payload_format + ")");
            continue;
        }
        const proto::ShotEvent event = proto::decode_shot_event(it->second.payload);
        if (event.channels.size() != options.initial.positions.size()) {
            report.problems.push_back(shot + " has " + std::to_string(event.channels.size()) +
                                      " channels but the layout has " +
                                      std::to_string(options.initial.positions.size()));
            continue;
        }
        const double temperature = static_cast<double>(event.temperature_centi_c) / 100.0;
        if (!(temperature > -40.0 && temperature < 60.0)) {
            report.problems.push_back(shot + " carries no valid temperature; the speed of "
                                             "sound would be a guess");
            continue;
        }
        events.push_back({ref.position, proto::to_arrival_set(event),
                          locate::speed_of_sound_mm_per_us(temperature)});
        event_shot.push_back(ref.shot_number);
    }
    profile.reference_shots = static_cast<int>(events.size());
    if (static_cast<int>(events.size()) < options.min_reference_shots) {
        report.problems.push_back("only " + std::to_string(events.size()) +
                                  " usable reference shots; at least " +
                                  std::to_string(options.min_reference_shots) + " are needed");
    }

    const locate::CalibrationOptions fit_options{.timing_sigma_us = options.timing_sigma_us,
                                                 .max_iterations = 100};
    const double fallback_speed = locate::speed_of_sound_mm_per_us(20.0);  // every event has its own
    try {
        report.fit = locate::calibrate(options.initial, events, fallback_speed, fit_options);
    } catch (const std::invalid_argument& e) {
        report.problems.push_back(std::string("the fit is not possible: ") + e.what());
        return report;
    }
    const auto& fit = report.fit;
    profile.layout = fit.layout;
    profile.position_sigma_mm = fit.position_sigma_mm;
    profile.delay_sigma_us = fit.delay_sigma_us;
    profile.residual_rms_us = fit.residual_rms_us;
    if (!fit.converged) {
        report.problems.push_back("the fit did not converge or the reference shots do not "
                                  "determine every sensor (spread them over the target)");
        return report;
    }
    if (fit.residual_rms_us > options.max_residual_factor * options.timing_sigma_us) {
        report.problems.push_back(
            "arrival times disagree with the reference positions (residual " +
            fmt(fit.residual_rms_us) + " µs, expected about " + fmt(options.timing_sigma_us) +
            " µs): check shot numbering, reference measurements and channel wiring");
    }
    for (std::size_t i = 0; i < fit.layout.positions.size(); ++i) {
        const double shift =
            std::hypot(fit.layout.positions[i].x_mm - options.initial.positions[i].x_mm,
                       fit.layout.positions[i].y_mm - options.initial.positions[i].y_mm);
        if (shift > options.max_sensor_shift_mm) {
            report.problems.push_back("sensor " + std::to_string(i + 1) + " fitted " +
                                      fmt(shift) + " mm from its nominal place: check the "
                                      "sensor layout and channel order");
        }
    }

    // Leave-one-out: locate each reference shot with a profile fitted without it, so the
    // error is not flattered by the shot having pulled the fit towards itself.
    locate::LocalizationOptions loc;
    loc.timing_sigma_us = options.timing_sigma_us;
    std::vector<double> errors;
    double sum_axis_sq = 0.0;     // per-axis squared error, summed
    double sum_solver_var = 0.0;  // per-axis variance the solver reported, summed
    for (std::size_t i = 0; i < events.size(); ++i) {
        HoldoutShot h{event_shot[i], events[i].true_position, std::nullopt, 0.0};
        std::vector<locate::ReferenceEvent> others = events;
        others.erase(others.begin() + static_cast<std::ptrdiff_t>(i));
        try {
            const auto partial =
                locate::calibrate(options.initial, others, fallback_speed, fit_options);
            if (partial.converged) {
                const auto r = locate::localize(partial.layout, events[i].arrivals,
                                                events[i].speed_mm_per_us, loc);
                if (r.status == locate::LocalizationStatus::Ok) {
                    h.located = r.position;
                    h.error_mm = std::hypot(r.position.x_mm - h.reference.x_mm,
                                            r.position.y_mm - h.reference.y_mm);
                    errors.push_back(h.error_mm);
                    sum_axis_sq += h.error_mm * h.error_mm / 2.0;
                    sum_solver_var += (r.cov_xx + r.cov_yy) / 2.0;
                }
            }
        } catch (const std::invalid_argument&) {
            // too few events without this one: reported below as not checked
        }
        if (!h.located) {
            report.problems.push_back("shot " + std::to_string(h.shot_number) +
                                      " could not be checked (leave-one-out fit or location "
                                      "failed)");
        }
        report.shots.push_back(h);
    }
    if (!errors.empty()) {
        double sum_sq = 0.0;
        for (double e : errors) {
            sum_sq += e * e;
        }
        profile.holdout_error_rms_mm = std::sqrt(sum_sq / static_cast<double>(errors.size()));
        profile.holdout_error_p95_mm = percentile(errors, 0.95);
        profile.holdout_error_max_mm = *std::max_element(errors.begin(), errors.end());
        // What the timing noise does not explain is model error (sensor positions,
        // delays, the reference measurement itself). Its size is taken from the 95 %
        // upper confidence bound of the observed per-axis variance (chi-square with 2n
        // degrees of freedom), so a lucky small sample does not make the flags optimistic.
        const double n = static_cast<double>(errors.size());
        const double upper_var = 2.0 * sum_axis_sq / chi_square_lower_quantile(2.0 * n);
        profile.model_sigma_mm = std::sqrt(std::max(upper_var - sum_solver_var / n, 0.0));
    }
    return report;
}

std::int64_t store_profile(data::Database& db, const FitReport& report, std::string_view actor) {
    if (!report.acceptable()) {
        throw std::invalid_argument("this calibration has problems and must not be stored: " +
                                    report.problems.front());
    }
    if (actor.empty()) {
        throw std::invalid_argument("actor must not be empty");
    }
    const Profile& p = report.profile;
    auto& c = db.connection();
    data::Transaction tx(c);
    const std::string now = core::to_iso8601(core::UtcTimestamp::now());
    data::Statement s(c,
                      "INSERT INTO calibration_profiles(device_id, created_at, method, "
                      "parameters_json, rms_residual_mm, reference_shot_count, notes) "
                      "VALUES (?, ?, ?, ?, ?, ?, ?)");
    s.bind(1, p.device_id)
        .bind(2, now)
        .bind(3, p.method)
        .bind(4, parameters_json(p).dump())
        .bind(5, p.holdout_error_rms_mm)
        .bind(6, static_cast<std::int64_t>(p.reference_shots));
    if (p.notes.empty()) {
        s.bind_null(7);
    } else {
        s.bind(7, p.notes);
    }
    s.run();
    const std::int64_t id = c.last_insert_rowid();
    const nlohmann::json details = {{"device_id", p.device_id},
                                    {"source_session_id", p.source_session_id},
                                    {"reference_shots", p.reference_shots},
                                    {"holdout_p95_mm", p.holdout_error_p95_mm},
                                    {"model_sigma_mm", p.model_sigma_mm}};
    data::Statement a(c,
                      "INSERT INTO audit_log(at, actor, action, entity, entity_id, details_json) "
                      "VALUES (?, ?, 'STORE_CALIBRATION', 'calibration_profile', ?, ?)");
    a.bind(1, now).bind(2, actor).bind(3, id).bind(4, details.dump()).run();
    tx.commit();
    return id;
}

std::optional<Profile> latest_profile(data::Database& db, std::int64_t device_id) {
    data::Statement s(db.connection(), std::string(kSelectProfile) +
                                           "WHERE p.device_id = ? ORDER BY p.id DESC LIMIT 1");
    s.bind(1, device_id);
    if (!s.step()) {
        return std::nullopt;
    }
    return read_profile(s);
}

std::optional<Profile> find_profile(data::Database& db, std::int64_t profile_id) {
    data::Statement s(db.connection(), std::string(kSelectProfile) + "WHERE p.id = ?");
    s.bind(1, profile_id);
    if (!s.step()) {
        return std::nullopt;
    }
    return read_profile(s);
}

std::vector<Profile> list_profiles(data::Database& db, std::optional<std::int64_t> device_id) {
    data::Statement s(db.connection(),
                      std::string(kSelectProfile) +
                          (device_id ? "WHERE p.device_id = ? " : "") + "ORDER BY p.id DESC");
    if (device_id) {
        s.bind(1, *device_id);
    }
    std::vector<Profile> out;
    while (s.step()) {
        out.push_back(read_profile(s));
    }
    return out;
}

std::optional<std::int64_t> session_profile_id(data::Database& db, std::int64_t session_id) {
    data::Statement s(db.connection(), "SELECT calibration_profile_id FROM sessions WHERE id = ?");
    s.bind(1, session_id);
    if (!s.step()) {
        throw std::invalid_argument("no session " + std::to_string(session_id));
    }
    if (s.is_null(0)) {
        return std::nullopt;
    }
    return s.column_int64(0);
}

void bind_session(data::Database& db, std::int64_t session_id, std::int64_t profile_id) {
    data::Statement s(db.connection(),
                      "UPDATE sessions SET calibration_profile_id = ? WHERE id = ?");
    s.bind(1, profile_id).bind(2, session_id).run();
    if (db.connection().changes() != 1) {
        throw std::invalid_argument("no session " + std::to_string(session_id));
    }
}

}  // namespace est::calibration
