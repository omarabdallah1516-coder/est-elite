#include "est/pipeline/ingest.hpp"

#include <cstdio>
#include <stdexcept>

#include "est/core/time.hpp"

namespace est::pipeline {
namespace {

std::string now_text() { return core::to_iso8601(core::UtcTimestamp::now()); }

std::string session_source(data::Connection& c, std::int64_t session_id, std::string& state) {
    data::Statement stmt(c, "SELECT data_source, state FROM sessions WHERE id = ?");
    stmt.bind(1, session_id);
    if (!stmt.step()) {
        throw std::logic_error("session " + std::to_string(session_id) + " does not exist");
    }
    state = stmt.column_text(1);
    return stmt.column_text(0);
}

}  // namespace

core::DataSource data_source_for(proto::DeviceKind kind) noexcept {
    return kind == proto::DeviceKind::Simulator ? core::DataSource::Simulation
                                                : core::DataSource::RealHardware;
}

std::int64_t register_device(data::Database& db, const proto::Hello& hello) {
    auto& c = db.connection();
    const std::string kind =
        hello.kind == proto::DeviceKind::Simulator ? "SIMULATOR" : "ACOUSTIC_TARGET";
    const std::string now = now_text();
    data::Transaction tx(c);
    {
        data::Statement find(c, "SELECT id, kind FROM devices WHERE hardware_id = ?");
        find.bind(1, hello.device_id);
        if (find.step()) {
            const std::int64_t id = find.column_int64(0);
            if (find.column_text(1) != kind) {
                throw std::logic_error("device '" + hello.device_id +
                                       "' changed kind; refusing to mix simulated and real data");
            }
            data::Statement update(
                c, "UPDATE devices SET firmware_version = ?, last_seen_at = ? WHERE id = ?");
            update.bind(1, hello.firmware_version).bind(2, now).bind(3, id).run();
            tx.commit();
            return id;
        }
    }
    data::Statement insert(c,
                           "INSERT INTO devices(hardware_id, kind, firmware_version, "
                           "first_seen_at, last_seen_at) VALUES (?, ?, ?, ?, ?)");
    insert.bind(1, hello.device_id).bind(2, kind).bind(3, hello.firmware_version).bind(4, now)
        .bind(5, now).run();
    const std::int64_t id = c.last_insert_rowid();
    tx.commit();
    return id;
}

IngestResult ingest_shot(data::Database& db, const IngestContext& ctx, std::uint32_t sequence,
                         const proto::ShotEvent& event,
                         const std::vector<std::uint8_t>& raw_payload) {
    if (ctx.target == nullptr) {
        throw std::logic_error("ingest context has no target spec");
    }
    if (event.channels.size() != ctx.layout.positions.size()) {
        throw std::invalid_argument("shot event has " + std::to_string(event.channels.size()) +
                                    " channels but the sensor layout has " +
                                    std::to_string(ctx.layout.positions.size()));
    }
    auto& c = db.connection();
    IngestResult result;

    data::Transaction tx(c);
    std::string state;
    const std::string source = session_source(c, ctx.session_id, state);
    const std::string expected(core::to_string(data_source_for(ctx.device_kind)));
    if (source != expected) {
        throw std::logic_error("device data source " + expected + " does not match session " +
                               "data source " + source);
    }

    try {
        data::Statement raw(c,
                            "INSERT INTO raw_shot_events(device_id, device_seq, received_at, "
                            "payload_format, payload) VALUES (?, ?, ?, 'EST_PROTO_V1_SHOT', ?)");
        raw.bind(1, ctx.device_id)
            .bind(2, static_cast<std::int64_t>(sequence))
            .bind(3, now_text())
            .bind_blob(4, raw_payload)
            .run();
    } catch (const data::SqliteError& e) {
        if (e.is_constraint_violation()) {
            // Same device and sequence already stored: a resend only if the bytes match.
            data::Statement stored(c,
                                   "SELECT id, payload FROM raw_shot_events "
                                   "WHERE device_id = ? AND device_seq = ?");
            stored.bind(1, ctx.device_id).bind(2, static_cast<std::int64_t>(sequence));
            if (stored.step() && stored.column_blob(1) == raw_payload) {
                result.outcome = IngestOutcome::Duplicate;
                result.raw_event_id = stored.column_int64(0);
            } else {
                result.outcome = IngestOutcome::Conflict;
            }
            return result;  // transaction rolls back; nothing new written
        }
        throw;
    }
    result.raw_event_id = c.last_insert_rowid();

    // Temperature: the event's own reading when plausible, otherwise the fallback.
    const double event_temp = static_cast<double>(event.temperature_centi_c) / 100.0;
    const double temperature =
        (event_temp > -40.0 && event_temp < 60.0) ? event_temp : ctx.fallback_temperature_c;
    result.localization =
        locate::localize(ctx.layout, proto::to_arrival_set(event),
                         locate::speed_of_sound_mm_per_us(temperature), ctx.localization);

    std::string status = "INVALID";
    std::optional<std::string> reason;
    const bool located = result.localization.status == locate::LocalizationStatus::Ok;
    if (!located) {
        reason = "localization: " + std::string(locate::to_string(result.localization.status));
    } else if (state != "RUNNING") {
        // Kept on record with its position for the referee, but not scored.
        reason = "fired while the session was " + state;
    } else {
        const auto& p = result.localization.position;
        result.score = scoring::score_shot(*ctx.target, p.x_mm, p.y_mm);
        result.range = scoring::score_range(*ctx.target, p.x_mm, p.y_mm,
                                            result.localization.uncertainty_95_mm);
        status = result.range->boundary_uncertain ? "BOUNDARY_UNCERTAIN" : "VALID";
        if (result.range->boundary_uncertain) {
            char text[128];
            std::snprintf(text, sizeof text, "95%% uncertainty %.3f mm spans %d to %d tenths",
                          result.localization.uncertainty_95_mm,
                          result.range->min_decimal_tenths, result.range->max_decimal_tenths);
            reason = text;
        }
    }
    result.status_reason = reason;

    {
        data::Statement next(c,
                             "SELECT COALESCE(MAX(shot_number), 0) + 1 FROM shots "
                             "WHERE session_id = ? AND is_sighter = ?");
        next.bind(1, ctx.session_id).bind(2, static_cast<std::int64_t>(ctx.sighter ? 1 : 0));
        next.step();
        result.shot_number = static_cast<int>(next.column_int64(0));
    }
    result.series_number = ctx.sighter ? 1 : (result.shot_number - 1) / 10 + 1;

    data::Statement shot(c,
                         "INSERT INTO shots(session_id, raw_event_id, is_sighter, shot_number, "
                         "series_number, x_mm, y_mm, decimal_tenths, integer_score, inner_ten, "
                         "shot_at, uncertainty_mm, data_source, validation_status, "
                         "status_reason) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    shot.bind(1, ctx.session_id)
        .bind(2, result.raw_event_id)
        .bind(3, static_cast<std::int64_t>(ctx.sighter ? 1 : 0))
        .bind(4, static_cast<std::int64_t>(result.shot_number))
        .bind(5, static_cast<std::int64_t>(result.series_number));
    if (located) {
        shot.bind(6, result.localization.position.x_mm)
            .bind(7, result.localization.position.y_mm)
            .bind(12, result.localization.uncertainty_95_mm);
    } else {
        shot.bind_null(6).bind_null(7).bind_null(12);
    }
    if (result.score) {
        shot.bind(8, static_cast<std::int64_t>(result.score->decimal_tenths))
            .bind(9, static_cast<std::int64_t>(result.score->integer_score))
            .bind(10, static_cast<std::int64_t>(result.score->inner_ten ? 1 : 0));
    } else {
        shot.bind_null(8).bind_null(9).bind_null(10);
    }
    if (reason) {
        shot.bind(15, *reason);
    } else {
        shot.bind_null(15);
    }
    shot.bind(11, now_text()).bind(13, source).bind(14, status).run();
    result.shot_id = c.last_insert_rowid();
    tx.commit();
    return result;
}

}  // namespace est::pipeline
