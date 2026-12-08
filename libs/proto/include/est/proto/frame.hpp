#pragma once

#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <vector>

namespace est::proto {

/// Wire frame (all integers little-endian):
///
///   offset  size  field
///   0       2     magic 'E' 'S' (0x45 0x53)
///   2       1     protocol version (1)
///   3       1     message type
///   4       4     sequence number (per device, increments per new message)
///   8       2     payload length N (0..kMaxPayload)
///   10      N     payload
///   10+N    4     CRC-32 of bytes 0 .. 10+N-1
inline constexpr std::uint8_t kMagic0 = 0x45;
inline constexpr std::uint8_t kMagic1 = 0x53;
inline constexpr std::uint8_t kProtocolVersion = 1;
inline constexpr std::size_t kHeaderSize = 10;
inline constexpr std::size_t kCrcSize = 4;
inline constexpr std::size_t kMaxPayload = 1024;

enum class MessageType : std::uint8_t {
    Hello = 0x01,
    Heartbeat = 0x02,
    Beacon = 0x03,  ///< UDP discovery, never on the TCP stream
    ShotEvent = 0x10,
    Ack = 0x20,
    Command = 0x30,
};

struct Frame {
    std::uint8_t version = kProtocolVersion;
    MessageType type = MessageType::Hello;
    std::uint32_t sequence = 0;
    std::vector<std::uint8_t> payload;
};

/// Serialises a frame. Throws std::length_error if the payload is too large.
[[nodiscard]] std::vector<std::uint8_t> encode_frame(const Frame& frame);

struct DecoderStats {
    std::uint64_t frames = 0;
    std::uint64_t crc_errors = 0;
    std::uint64_t bad_headers = 0;        ///< wrong version or oversized length
    std::uint64_t bytes_skipped = 0;      ///< discarded while re-synchronising
};

/// Incremental decoder for a byte stream (TCP or serial). Bytes may arrive split or
/// merged arbitrarily. Corrupted data is skipped and counted, never turned into a frame.
class FrameDecoder {
public:
    void feed(std::span<const std::uint8_t> bytes);
    /// Next complete, CRC-valid frame, or std::nullopt if more bytes are needed.
    [[nodiscard]] std::optional<Frame> next();
    [[nodiscard]] const DecoderStats& stats() const noexcept { return stats_; }
    [[nodiscard]] std::size_t buffered() const noexcept { return buffer_.size(); }

private:
    void skip(std::size_t count);
    std::deque<std::uint8_t> buffer_;
    DecoderStats stats_;
};

}  // namespace est::proto
