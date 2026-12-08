#include "est/proto/sequence.hpp"

namespace est::proto {

SequenceClass SequenceTracker::classify(std::uint32_t sequence) {
    if (seen_.contains(sequence)) {
        return SequenceClass::Duplicate;
    }
    if (any_ && sequence > highest_ + 1) {
        gaps_ += sequence - highest_ - 1;
    }
    if (any_ && sequence < highest_ && gaps_ > 0) {
        --gaps_;  // a late resend filled an earlier gap
    }
    seen_.insert(sequence);
    if (!any_ || sequence > highest_) {
        highest_ = sequence;
        any_ = true;
    }
    while (!seen_.empty() && highest_ - *seen_.begin() >= window_) {
        seen_.erase(seen_.begin());
    }
    return SequenceClass::New;
}

}  // namespace est::proto
