#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "est/locate/geometry.hpp"
#include "est/proto/frame.hpp"

namespace est::proto {

/// Thrown when a CRC-valid frame carries a payload that does not match its type
/// (wrong length, impossible values). Such frames are logged and rejected.
class DecodeError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

enum class DeviceKind : std::uint8_t {
    HardwareTarget = 0,
    Simulator = 1,  ///< everything it sends is SIMULATION data
};

/// Sent by the target once after connecting.
struct Hello {
    DeviceKind kind = DeviceKind::HardwareTarget;
    std::string device_id;         ///< stable hardware identifier, 1..64 bytes
    std::string firmware_version;  ///< 1..32 bytes
    std::uint8_t channel_count = 0;
    std::uint32_t clock_hz = 0;    ///< tick rate of the timestamping clock
};

/// Sent by the target about once per second.
struct Heartbeat {
    std::uint32_t uptime_ms = 0;
    std::int16_t temperature_centi_c = 0;  ///< chamber temperature, 0.01 °C
    std::uint16_t supply_mv = 0;
    std::int8_t wifi_rssi_dbm = 0;
    std::uint32_t unacked_shots = 0;       ///< shots buffered on the target
    std::uint16_t frame_errors = 0;        ///< frames the target rejected
    std::vector<std::uint16_t> channel_noise_floor;  ///< raw units, one per channel
};

/// Raw measurement of one acoustic event. Only measurements; no coordinates or scores.
struct ShotEvent {
    struct Channel {
        bool triggered = false;
        std::uint32_t arrival_offset_ticks = 0;  ///< after trigger_ticks
        std::uint16_t peak = 0;                  ///< peak amplitude, raw units
    };
    std::uint64_t trigger_ticks = 0;  ///< first trigger on the target clock
    std::uint32_t clock_hz = 0;
    std::int16_t temperature_centi_c = 0;
    std::uint16_t flags = 0;          ///< bit 0: buffer overflow, bit 1: clipped signal
    std::vector<Channel> channels;
};

/// UDP discovery beacon, broadcast by a target about every 2 s (one frame per datagram).
struct Beacon {
    DeviceKind kind = DeviceKind::HardwareTarget;
    std::string device_id;         ///< 1..64 bytes
    std::string firmware_version;  ///< 1..32 bytes
    std::uint16_t tcp_port = 0;    ///< where the target accepts the desktop's connection
};

/// Desktop -> target commands. Unknown codes are rejected by the decoder.
enum class CommandCode : std::uint8_t {
    ResendUnacked = 0x01,  ///< send every stored, unacknowledged shot again, in order
};

struct Command {
    CommandCode code = CommandCode::ResendUnacked;
};

/// Desktop -> target: the shot with this sequence number is stored and may be dropped.
struct Ack {
    std::uint32_t acked_sequence = 0;
};

[[nodiscard]] std::vector<std::uint8_t> encode(const Hello& message);
[[nodiscard]] std::vector<std::uint8_t> encode(const Heartbeat& message);
[[nodiscard]] std::vector<std::uint8_t> encode(const ShotEvent& message);
[[nodiscard]] std::vector<std::uint8_t> encode(const Ack& message);
[[nodiscard]] std::vector<std::uint8_t> encode(const Beacon& message);
[[nodiscard]] std::vector<std::uint8_t> encode(const Command& message);

[[nodiscard]] Hello decode_hello(const std::vector<std::uint8_t>& payload);
[[nodiscard]] Heartbeat decode_heartbeat(const std::vector<std::uint8_t>& payload);
[[nodiscard]] ShotEvent decode_shot_event(const std::vector<std::uint8_t>& payload);
[[nodiscard]] Ack decode_ack(const std::vector<std::uint8_t>& payload);
[[nodiscard]] Beacon decode_beacon(const std::vector<std::uint8_t>& payload);
[[nodiscard]] Command decode_command(const std::vector<std::uint8_t>& payload);

/// Converts raw ticks to arrival times in µs relative to the first trigger.
[[nodiscard]] locate::ArrivalSet to_arrival_set(const ShotEvent& event);

}  // namespace est::proto
