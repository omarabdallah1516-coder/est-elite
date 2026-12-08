#pragma once

#include <cstdint>
#include <span>

namespace est::proto {

/// CRC-32 (IEEE 802.3, reflected polynomial 0xEDB88320, init and final XOR 0xFFFFFFFF),
/// the same CRC as zlib and Ethernet. crc32("123456789") == 0xCBF43926.
[[nodiscard]] std::uint32_t crc32(std::span<const std::uint8_t> bytes) noexcept;

}  // namespace est::proto
