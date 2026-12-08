#include <gtest/gtest.h>

#include <random>
#include <string_view>

#include "est/proto/crc32.hpp"
#include "est/proto/frame.hpp"
#include "est/proto/messages.hpp"
#include "est/proto/sequence.hpp"

using namespace est::proto;

namespace {

ShotEvent sample_shot() {
    ShotEvent shot;
    shot.trigger_ticks = 0x0123456789ABCDEFULL;
    shot.clock_hz = 80'000'000;
    shot.temperature_centi_c = 2137;
    shot.flags = 0;
    shot.channels = {{true, 0, 812}, {true, 24'000, 640}, {false, 0, 0}, {true, 9'000, 701}};
    return shot;
}

std::vector<std::uint8_t> shot_frame(std::uint32_t seq) {
    return encode_frame({kProtocolVersion, MessageType::ShotEvent, seq, encode(sample_shot())});
}

}  // namespace

TEST(Crc32, StandardCheckValue) {
    const std::string_view text = "123456789";
    const std::span bytes(reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
    EXPECT_EQ(crc32(bytes), 0xCBF43926U);
}

TEST(Frame, RoundTrip) {
    FrameDecoder decoder;
    decoder.feed(shot_frame(77));
    const auto frame = decoder.next();
    ASSERT_TRUE(frame.has_value());
    EXPECT_EQ(frame->type, MessageType::ShotEvent);
    EXPECT_EQ(frame->sequence, 77U);
    const auto shot = decode_shot_event(frame->payload);
    EXPECT_EQ(shot.trigger_ticks, sample_shot().trigger_ticks);
    EXPECT_EQ(shot.temperature_centi_c, 2137);
    ASSERT_EQ(shot.channels.size(), 4U);
    EXPECT_FALSE(shot.channels[2].triggered);
    EXPECT_EQ(shot.channels[1].arrival_offset_ticks, 24'000U);
    EXPECT_FALSE(decoder.next().has_value());
}

TEST(Frame, ByteByByteDelivery) {
    FrameDecoder decoder;
    const auto bytes = shot_frame(1);
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        EXPECT_FALSE(decoder.next().has_value());
        decoder.feed(std::span(bytes).subspan(i, 1));
    }
    EXPECT_TRUE(decoder.next().has_value());
}

TEST(Frame, GarbageBetweenFramesIsSkipped) {
    FrameDecoder decoder;
    const std::vector<std::uint8_t> junk = {0x00, 0x45, 0x12, 0x45, 0x53, 0x99, 0xFF};
    decoder.feed(junk);
    decoder.feed(shot_frame(1));
    decoder.feed(junk);
    decoder.feed(shot_frame(2));
    const auto a = decoder.next();
    const auto b = decoder.next();
    ASSERT_TRUE(a && b);
    EXPECT_EQ(a->sequence, 1U);
    EXPECT_EQ(b->sequence, 2U);
    EXPECT_GT(decoder.stats().bytes_skipped, 0U);
}

TEST(Frame, EverySingleBitFlipIsRejected) {
    const auto good = shot_frame(5);
    for (std::size_t byte = 0; byte < good.size(); ++byte) {
        for (int bit = 0; bit < 8; ++bit) {
            auto bad = good;
            bad[byte] = static_cast<std::uint8_t>(bad[byte] ^ (1U << bit));
            FrameDecoder decoder;
            decoder.feed(bad);
            ASSERT_FALSE(decoder.next().has_value()) << "byte " << byte << " bit " << bit;
        }
    }
}

TEST(Frame, CorruptedFrameDoesNotHideTheNextOne) {
    auto bad = shot_frame(1);
    bad[15] ^= 0x10;
    FrameDecoder decoder;
    decoder.feed(bad);
    decoder.feed(shot_frame(2));
    const auto frame = decoder.next();
    ASSERT_TRUE(frame.has_value());
    EXPECT_EQ(frame->sequence, 2U);
    EXPECT_FALSE(decoder.next().has_value());
}

TEST(Frame, RandomNoiseNeverProducesFrames) {
    std::mt19937 rng(1);
    std::uniform_int_distribution<int> byte(0, 255);
    FrameDecoder decoder;
    std::vector<std::uint8_t> noise(200'000);
    for (auto& b : noise) {
        b = static_cast<std::uint8_t>(byte(rng));
    }
    decoder.feed(noise);
    int frames = 0;
    while (decoder.next()) {
        ++frames;
    }
    EXPECT_EQ(frames, 0);
}

TEST(Frame, OversizedPayloadIsRefused) {
    Frame frame;
    frame.payload.resize(kMaxPayload + 1);
    EXPECT_THROW((void)encode_frame(frame), std::length_error);
}

TEST(Messages, HelloHeartbeatAckRoundTrip) {
    const Hello hello{DeviceKind::Simulator, "esp32-a1b2c3", "0.1.0", 4, 80'000'000};
    const auto h = decode_hello(encode(hello));
    EXPECT_EQ(h.device_id, "esp32-a1b2c3");
    EXPECT_EQ(h.clock_hz, 80'000'000U);
    EXPECT_EQ(h.kind, DeviceKind::Simulator);

    Heartbeat beat;
    beat.uptime_ms = 123456;
    beat.temperature_centi_c = -512;
    beat.wifi_rssi_dbm = -67;
    beat.channel_noise_floor = {10, 11, 12, 13};
    const auto b = decode_heartbeat(encode(beat));
    EXPECT_EQ(b.temperature_centi_c, -512);
    EXPECT_EQ(b.wifi_rssi_dbm, -67);
    EXPECT_EQ(b.channel_noise_floor, beat.channel_noise_floor);

    EXPECT_EQ(decode_ack(encode(Ack{42})).acked_sequence, 42U);
}

TEST(Messages, MalformedPayloadsAreRejected) {
    auto payload = encode(sample_shot());
    auto truncated = payload;
    truncated.pop_back();
    EXPECT_THROW((void)decode_shot_event(truncated), DecodeError);
    auto extra = payload;
    extra.push_back(0);
    EXPECT_THROW((void)decode_shot_event(extra), DecodeError);
    auto bad_flag = payload;
    bad_flag[17] = 2;  // first channel's trigger flag
    EXPECT_THROW((void)decode_shot_event(bad_flag), DecodeError);
    EXPECT_THROW((void)decode_hello(encode(Hello{DeviceKind::HardwareTarget, "id", "fw", 2, 1000})),
                 DecodeError);
    auto bad_kind = encode(Hello{DeviceKind::Simulator, "id", "fw", 4, 1000});
    bad_kind[0] = 7;
    EXPECT_THROW((void)decode_hello(bad_kind), DecodeError);
}

TEST(Messages, BeaconRoundTripAndValidation) {
    const est::proto::Beacon beacon{DeviceKind::Simulator, "SIM-7", "est-sim-1", 5555};
    const auto back = est::proto::decode_beacon(encode(beacon));
    EXPECT_EQ(back.kind, DeviceKind::Simulator);
    EXPECT_EQ(back.device_id, "SIM-7");
    EXPECT_EQ(back.firmware_version, "est-sim-1");
    EXPECT_EQ(back.tcp_port, 5555);
    EXPECT_THROW((void)encode(est::proto::Beacon{DeviceKind::Simulator, "x", "y", 0}),
                 std::length_error);
    auto bytes = encode(beacon);
    bytes[0] = 7;  // unknown kind
    EXPECT_THROW((void)est::proto::decode_beacon(bytes), est::proto::DecodeError);
    bytes = encode(beacon);
    bytes.push_back(0);  // trailing byte
    EXPECT_THROW((void)est::proto::decode_beacon(bytes), est::proto::DecodeError);
    bytes = encode(beacon);
    bytes[bytes.size() - 1] = 0;
    bytes[bytes.size() - 2] = 0;  // port 0
    EXPECT_THROW((void)est::proto::decode_beacon(bytes), est::proto::DecodeError);
}

TEST(Messages, CommandRoundTripAndUnknownCodes) {
    const auto bytes = encode(est::proto::Command{est::proto::CommandCode::ResendUnacked});
    EXPECT_EQ(bytes, (std::vector<std::uint8_t>{0x01}));
    EXPECT_EQ(est::proto::decode_command(bytes).code, est::proto::CommandCode::ResendUnacked);
    EXPECT_THROW((void)est::proto::decode_command({0x00}), est::proto::DecodeError);
    EXPECT_THROW((void)est::proto::decode_command({0x7f}), est::proto::DecodeError);
    EXPECT_THROW((void)est::proto::decode_command({}), est::proto::DecodeError);
    EXPECT_THROW((void)est::proto::decode_command({0x01, 0x00}), est::proto::DecodeError);
}

TEST(Messages, TicksConvertToMicroseconds) {
    const auto set = to_arrival_set(sample_shot());
    ASSERT_EQ(set.arrival_us.size(), 4U);
    EXPECT_DOUBLE_EQ(*set.arrival_us[0], 0.0);
    EXPECT_DOUBLE_EQ(*set.arrival_us[1], 300.0);  // 24,000 ticks at 80 MHz
    EXPECT_FALSE(set.arrival_us[2].has_value());
}

TEST(Sequence, DuplicatesAfterReconnectAreDetected) {
    SequenceTracker tracker;
    for (std::uint32_t s = 1; s <= 5; ++s) {
        EXPECT_EQ(tracker.classify(s), SequenceClass::New);
    }
    // Connection drops; the target resends 4 and 5, which were not yet acknowledged.
    EXPECT_EQ(tracker.classify(4), SequenceClass::Duplicate);
    EXPECT_EQ(tracker.classify(5), SequenceClass::Duplicate);
    EXPECT_EQ(tracker.classify(6), SequenceClass::New);
}

TEST(Sequence, GapsAreCountedAndFilled) {
    SequenceTracker tracker;
    tracker.classify(1);
    tracker.classify(4);  // 2 and 3 missing
    EXPECT_EQ(tracker.gaps(), 2U);
    EXPECT_EQ(tracker.classify(2), SequenceClass::New);
    EXPECT_EQ(tracker.gaps(), 1U);
}
