# Target ↔ desktop protocol (version 1)

Implemented in `libs/proto`. Transport: one TCP connection per target (serial/USB uses the
same byte stream). The target only measures; the desktop computes coordinates and scores.

## Frame

All integers are little-endian.

| Offset | Size | Field |
| --- | --- | --- |
| 0 | 2 | Magic `0x45 0x53` ("ES") |
| 2 | 1 | Protocol version, `1` |
| 3 | 1 | Message type |
| 4 | 4 | Sequence number (per device, +1 for each new message) |
| 8 | 2 | Payload length N (0–1024) |
| 10 | N | Payload |
| 10+N | 4 | CRC-32 (IEEE, as zlib) of bytes 0 … 9+N |

The decoder resynchronises on the magic bytes, discards frames with a bad CRC or header,
and counts every discarded byte. Tests check that every single-bit error in a frame is
rejected and that 200 kB of random noise produces no frame.

## Messages

| Type | Name | Direction | Payload |
| --- | --- | --- | --- |
| `0x01` | Hello | target → desktop | device_id (u8 len + 1–64 bytes), firmware_version (u8 len + 1–32 bytes), channel_count u8 (3–16), clock_hz u32 |
| `0x02` | Heartbeat | target → desktop, ~1 s | uptime_ms u32, temperature i16 (0.01 °C), supply_mv u16, wifi_rssi_dbm i8, unacked_shots u32, frame_errors u16, n u8, noise_floor u16 × n |
| `0x10` | ShotEvent | target → desktop | trigger_ticks u64, clock_hz u32, temperature i16 (0.01 °C), flags u16 (bit 0 buffer overflow, bit 1 clipped), n u8 (1–16), then per channel: triggered u8 (0/1), arrival_offset_ticks u32, peak u16 |
| `0x20` | Ack | desktop → target | acked_sequence u32 |
| `0x30` | Command | desktop → target | reserved for Phase 4b (identify, configure, arm, self-test, raw capture, OTA) |

A payload with the wrong length or impossible values is rejected with `DecodeError`.

## Reliability

1. The target stores every ShotEvent in non-volatile memory before sending it.
2. The desktop writes the raw event to `raw_shot_events` (unique on device + sequence)
   in a committed transaction, **then** sends `Ack`.
3. The target deletes a stored shot only after its `Ack`. After a reconnect it resends
   everything unacknowledged.
4. The desktop classifies sequence numbers with `SequenceTracker`: duplicates are
   acknowledged again but not stored twice; gaps are counted and reported.
5. Three missed heartbeats mark the target disconnected.

## Timing

Arrival times are ticks of one clock on the target (all channels share it), so no clock
synchronisation between devices is needed. `to_arrival_set` converts ticks to µs.
