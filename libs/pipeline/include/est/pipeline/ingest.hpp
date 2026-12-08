#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "est/core/data_source.hpp"
#include "est/data/database.hpp"
#include "est/locate/localize.hpp"
#include "est/proto/messages.hpp"
#include "est/scoring/score.hpp"

namespace est::pipeline {

/// Registers a device from its Hello (or updates last-seen and firmware) and returns its id.
std::int64_t register_device(data::Database& db, const proto::Hello& hello);

/// The data source a device's measurements must carry.
[[nodiscard]] core::DataSource data_source_for(proto::DeviceKind kind) noexcept;

struct IngestContext {
    std::int64_t session_id = 0;
    std::int64_t device_id = 0;           ///< from register_device
    proto::DeviceKind device_kind = proto::DeviceKind::HardwareTarget;
    locate::SensorLayout layout;          ///< from the active calibration profile
    locate::LocalizationOptions localization;
    const scoring::TargetSpec* target = nullptr;
    bool sighter = false;
    /// Used only if the event carries no temperature (flags or out-of-range value).
    double fallback_temperature_c = 20.0;
};

enum class IngestOutcome {
    Stored,          ///< new shot stored (valid, boundary-uncertain or invalid)
    Duplicate,       ///< this exact event was stored before: acknowledge, do not store
    /// The device reused a stored sequence number for a different event (e.g. its
    /// counter was reset). Nothing is stored and the event must NOT be acknowledged,
    /// so the target keeps it; an operator has to resolve the conflict.
    Conflict,
};

struct IngestResult {
    IngestOutcome outcome = IngestOutcome::Stored;
    std::int64_t raw_event_id = 0;
    std::int64_t shot_id = 0;
    int shot_number = 0;
    int series_number = 0;
    locate::LocalizationResult localization;
    std::optional<scoring::ShotScore> score;  ///< empty when localization failed
    std::optional<scoring::ScoreRange> range;
    /// Why the shot is INVALID or BOUNDARY_UNCERTAIN; stored with the shot.
    std::optional<std::string> status_reason;
};

/// Stores one shot event durably, in a single transaction:
///   1. the raw payload (unique per device and sequence; a repeat is a Duplicate),
///   2. the localization and score, or an INVALID shot that keeps the event on record.
/// Only a RUNNING session scores shots. A shot in a PREPARATION or PAUSED session is
/// stored as INVALID with its position and the reason, never silently scored or lost.
/// Only after this returns may the caller acknowledge the sequence to the device.
/// Throws std::logic_error if the device kind does not match the session's data source
/// (e.g. simulator shots into a real-hardware session), std::invalid_argument if the
/// event's channel count differs from the layout, and data::SqliteError on storage
/// failure (including a closed session); in every case nothing is written.
IngestResult ingest_shot(data::Database& db, const IngestContext& context, std::uint32_t sequence,
                         const proto::ShotEvent& event,
                         const std::vector<std::uint8_t>& raw_payload);

}  // namespace est::pipeline
