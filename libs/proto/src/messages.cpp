#include "est/proto/messages.hpp"

#include <bit>

namespace est::proto {
namespace {

class Writer {
public:
    template <typename T>
    void put(T value) {
        using U = std::make_unsigned_t<T>;
        const auto u = static_cast<U>(value);
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            bytes.push_back(static_cast<std::uint8_t>(u >> (8U * i)));
        }
    }
    void put_string(const std::string& text, std::size_t max_length) {
        if (text.empty() || text.size() > max_length) {
            throw std::length_error("string field length out of range");
        }
        put(static_cast<std::uint8_t>(text.size()));
        bytes.insert(bytes.end(), text.begin(), text.end());
    }
    std::vector<std::uint8_t> bytes;
};

class Reader {
public:
    explicit Reader(const std::vector<std::uint8_t>& data) : data_(data) {}

    template <typename T>
    T get() {
        using U = std::make_unsigned_t<T>;
        need(sizeof(T));
        U u = 0;
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            u = static_cast<U>(u | (static_cast<U>(data_[pos_ + i]) << (8U * i)));
        }
        pos_ += sizeof(T);
        return static_cast<T>(u);
    }
    std::string get_string(std::size_t max_length) {
        const auto length = get<std::uint8_t>();
        if (length == 0 || length > max_length) {
            throw DecodeError("string field length out of range");
        }
        need(length);
        std::string text(data_.begin() + static_cast<std::ptrdiff_t>(pos_),
                         data_.begin() + static_cast<std::ptrdiff_t>(pos_ + length));
        pos_ += length;
        return text;
    }
    void finish() const {
        if (pos_ != data_.size()) {
            throw DecodeError("payload has " + std::to_string(data_.size() - pos_) +
                              " unexpected trailing bytes");
        }
    }

private:
    void need(std::size_t count) const {
        if (pos_ + count > data_.size()) {
            throw DecodeError("payload too short");
        }
    }
    const std::vector<std::uint8_t>& data_;
    std::size_t pos_ = 0;
};

constexpr std::size_t kMaxChannels = 16;

}  // namespace

std::vector<std::uint8_t> encode(const Hello& m) {
    Writer w;
    w.put(static_cast<std::uint8_t>(m.kind));
    w.put_string(m.device_id, 64);
    w.put_string(m.firmware_version, 32);
    w.put(m.channel_count);
    w.put(m.clock_hz);
    return w.bytes;
}

std::vector<std::uint8_t> encode(const Heartbeat& m) {
    if (m.channel_noise_floor.size() > kMaxChannels) {
        throw std::length_error("too many channels");
    }
    Writer w;
    w.put(m.uptime_ms);
    w.put(m.temperature_centi_c);
    w.put(m.supply_mv);
    w.put(m.wifi_rssi_dbm);
    w.put(m.unacked_shots);
    w.put(m.frame_errors);
    w.put(static_cast<std::uint8_t>(m.channel_noise_floor.size()));
    for (const auto value : m.channel_noise_floor) {
        w.put(value);
    }
    return w.bytes;
}

std::vector<std::uint8_t> encode(const ShotEvent& m) {
    if (m.channels.empty() || m.channels.size() > kMaxChannels) {
        throw std::length_error("shot event channel count out of range");
    }
    Writer w;
    w.put(m.trigger_ticks);
    w.put(m.clock_hz);
    w.put(m.temperature_centi_c);
    w.put(m.flags);
    w.put(static_cast<std::uint8_t>(m.channels.size()));
    for (const auto& ch : m.channels) {
        w.put(static_cast<std::uint8_t>(ch.triggered ? 1 : 0));
        w.put(ch.arrival_offset_ticks);
        w.put(ch.peak);
    }
    return w.bytes;
}

std::vector<std::uint8_t> encode(const Ack& m) {
    Writer w;
    w.put(m.acked_sequence);
    return w.bytes;
}

std::vector<std::uint8_t> encode(const Beacon& m) {
    if (m.tcp_port == 0) {
        throw std::length_error("beacon needs a TCP port");
    }
    Writer w;
    w.put(static_cast<std::uint8_t>(m.kind));
    w.put_string(m.device_id, 64);
    w.put_string(m.firmware_version, 32);
    w.put(m.tcp_port);
    return w.bytes;
}

Beacon decode_beacon(const std::vector<std::uint8_t>& payload) {
    Reader r(payload);
    Beacon m;
    const auto kind = r.get<std::uint8_t>();
    if (kind > 1) {
        throw DecodeError("unknown device kind");
    }
    m.kind = static_cast<DeviceKind>(kind);
    m.device_id = r.get_string(64);
    m.firmware_version = r.get_string(32);
    m.tcp_port = r.get<std::uint16_t>();
    r.finish();
    if (m.tcp_port == 0) {
        throw DecodeError("beacon has TCP port 0");
    }
    return m;
}

std::vector<std::uint8_t> encode(const Command& m) {
    Writer w;
    w.put(static_cast<std::uint8_t>(m.code));
    return w.bytes;
}

Command decode_command(const std::vector<std::uint8_t>& payload) {
    Reader r(payload);
    const auto code = r.get<std::uint8_t>();
    r.finish();
    if (code != static_cast<std::uint8_t>(CommandCode::ResendUnacked)) {
        throw DecodeError("unknown command code");
    }
    return Command{static_cast<CommandCode>(code)};
}

Hello decode_hello(const std::vector<std::uint8_t>& payload) {
    Reader r(payload);
    Hello m;
    const auto kind = r.get<std::uint8_t>();
    if (kind > 1) {
        throw DecodeError("unknown device kind");
    }
    m.kind = static_cast<DeviceKind>(kind);
    m.device_id = r.get_string(64);
    m.firmware_version = r.get_string(32);
    m.channel_count = r.get<std::uint8_t>();
    m.clock_hz = r.get<std::uint32_t>();
    r.finish();
    if (m.channel_count < 3 || m.channel_count > kMaxChannels || m.clock_hz == 0) {
        throw DecodeError("hello has an impossible channel count or clock rate");
    }
    return m;
}

Heartbeat decode_heartbeat(const std::vector<std::uint8_t>& payload) {
    Reader r(payload);
    Heartbeat m;
    m.uptime_ms = r.get<std::uint32_t>();
    m.temperature_centi_c = r.get<std::int16_t>();
    m.supply_mv = r.get<std::uint16_t>();
    m.wifi_rssi_dbm = r.get<std::int8_t>();
    m.unacked_shots = r.get<std::uint32_t>();
    m.frame_errors = r.get<std::uint16_t>();
    const auto count = r.get<std::uint8_t>();
    if (count > kMaxChannels) {
        throw DecodeError("heartbeat channel count out of range");
    }
    for (std::uint8_t i = 0; i < count; ++i) {
        m.channel_noise_floor.push_back(r.get<std::uint16_t>());
    }
    r.finish();
    return m;
}

ShotEvent decode_shot_event(const std::vector<std::uint8_t>& payload) {
    Reader r(payload);
    ShotEvent m;
    m.trigger_ticks = r.get<std::uint64_t>();
    m.clock_hz = r.get<std::uint32_t>();
    m.temperature_centi_c = r.get<std::int16_t>();
    m.flags = r.get<std::uint16_t>();
    const auto count = r.get<std::uint8_t>();
    if (count == 0 || count > kMaxChannels) {
        throw DecodeError("shot event channel count out of range");
    }
    for (std::uint8_t i = 0; i < count; ++i) {
        ShotEvent::Channel ch;
        const auto triggered = r.get<std::uint8_t>();
        if (triggered > 1) {
            throw DecodeError("shot event trigger flag must be 0 or 1");
        }
        ch.triggered = triggered == 1;
        ch.arrival_offset_ticks = r.get<std::uint32_t>();
        ch.peak = r.get<std::uint16_t>();
        m.channels.push_back(ch);
    }
    r.finish();
    if (m.clock_hz == 0) {
        throw DecodeError("shot event clock rate is zero");
    }
    return m;
}

Ack decode_ack(const std::vector<std::uint8_t>& payload) {
    Reader r(payload);
    Ack m;
    m.acked_sequence = r.get<std::uint32_t>();
    r.finish();
    return m;
}

locate::ArrivalSet to_arrival_set(const ShotEvent& event) {
    if (event.clock_hz == 0) {
        throw DecodeError("clock rate is zero");
    }
    const double us_per_tick = 1e6 / static_cast<double>(event.clock_hz);
    locate::ArrivalSet set;
    for (const auto& ch : event.channels) {
        if (ch.triggered) {
            set.arrival_us.emplace_back(static_cast<double>(ch.arrival_offset_ticks) * us_per_tick);
        } else {
            set.arrival_us.emplace_back(std::nullopt);
        }
    }
    return set;
}

}  // namespace est::proto
