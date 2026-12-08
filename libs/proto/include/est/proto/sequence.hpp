#pragma once

#include <cstdint>
#include <set>

namespace est::proto {

enum class SequenceClass {
    New,        ///< first time seen: store and acknowledge
    Duplicate,  ///< already stored (a resend after reconnect): acknowledge again, do not store
};

/// Detects duplicate deliveries per device. Remembers every sequence number above the
/// lowest one still in the window, so out-of-order resends are classified correctly.
class SequenceTracker {
public:
    explicit SequenceTracker(std::uint32_t window = 4096) : window_(window) {}

    SequenceClass classify(std::uint32_t sequence);
    /// Number of sequence numbers skipped so far (possible lost messages).
    [[nodiscard]] std::uint64_t gaps() const noexcept { return gaps_; }

private:
    std::uint32_t window_;
    std::set<std::uint32_t> seen_;
    bool any_ = false;
    std::uint32_t highest_ = 0;
    std::uint64_t gaps_ = 0;
};

}  // namespace est::proto
