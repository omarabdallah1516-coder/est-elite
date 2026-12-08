#include "est/proto/frame.hpp"

#include <stdexcept>

#include "est/proto/crc32.hpp"

namespace est::proto {

std::vector<std::uint8_t> encode_frame(const Frame& frame) {
    if (frame.payload.size() > kMaxPayload) {
        throw std::length_error("payload exceeds the protocol maximum");
    }
    std::vector<std::uint8_t> out;
    out.reserve(kHeaderSize + frame.payload.size() + kCrcSize);
    out.push_back(kMagic0);
    out.push_back(kMagic1);
    out.push_back(frame.version);
    out.push_back(static_cast<std::uint8_t>(frame.type));
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>(frame.sequence >> (8 * i)));
    }
    const auto length = static_cast<std::uint16_t>(frame.payload.size());
    out.push_back(static_cast<std::uint8_t>(length & 0xFFU));
    out.push_back(static_cast<std::uint8_t>(length >> 8U));
    out.insert(out.end(), frame.payload.begin(), frame.payload.end());
    const std::uint32_t crc = crc32(out);
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>(crc >> (8 * i)));
    }
    return out;
}

void FrameDecoder::feed(std::span<const std::uint8_t> bytes) {
    buffer_.insert(buffer_.end(), bytes.begin(), bytes.end());
}

void FrameDecoder::skip(std::size_t count) {
    buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(count));
    stats_.bytes_skipped += count;
}

std::optional<Frame> FrameDecoder::next() {
    while (true) {
        // Find the magic sequence.
        std::size_t start = 0;
        while (start + 1 < buffer_.size() &&
               !(buffer_[start] == kMagic0 && buffer_[start + 1] == kMagic1)) {
            ++start;
        }
        if (start > 0) {
            skip(start);
        }
        if (buffer_.size() < kHeaderSize) {
            return std::nullopt;
        }
        const std::uint8_t version = buffer_[2];
        const std::size_t length =
            static_cast<std::size_t>(buffer_[8]) | (static_cast<std::size_t>(buffer_[9]) << 8U);
        if (version != kProtocolVersion || length > kMaxPayload) {
            ++stats_.bad_headers;
            skip(1);  // not a real frame start; look for the next magic
            continue;
        }
        const std::size_t total = kHeaderSize + length + kCrcSize;
        if (buffer_.size() < total) {
            return std::nullopt;
        }
        std::vector<std::uint8_t> bytes(buffer_.begin(),
                                        buffer_.begin() + static_cast<std::ptrdiff_t>(total));
        const std::uint32_t expected = crc32(std::span(bytes).first(total - kCrcSize));
        std::uint32_t received = 0;
        for (std::size_t i = 0; i < 4; ++i) {
            received |= static_cast<std::uint32_t>(bytes[total - kCrcSize + i]) << (8U * i);
        }
        if (expected != received) {
            ++stats_.crc_errors;
            skip(1);
            continue;
        }
        buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(total));
        Frame frame;
        frame.version = version;
        frame.type = static_cast<MessageType>(bytes[3]);
        for (std::size_t i = 0; i < 4; ++i) {
            frame.sequence |= static_cast<std::uint32_t>(bytes[4 + i]) << (8U * i);
        }
        frame.payload.assign(bytes.begin() + kHeaderSize,
                             bytes.begin() + static_cast<std::ptrdiff_t>(kHeaderSize + length));
        ++stats_.frames;
        return frame;
    }
}

}  // namespace est::proto
