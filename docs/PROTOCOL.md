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
| `0x01` | Hello | target → desktop | kind u8 (0 hardware target, 1 simulator), device_id (u8 len + 1–64 bytes), firmware_version (u8 len + 1–32 bytes), channel_count u8 (3–16), clock_hz u32 |
| `0x03` | Beacon | target → UDP broadcast, ~2 s | kind u8, device_id (u8 len + 1–64 bytes), firmware_version (u8 len + 1–32 bytes), tcp_port u16 (≠ 0) |
| `0x02` | Heartbeat | target → desktop, ~1 s | uptime_ms u32, temperature i16 (0.01 °C), supply_mv u16, wifi_rssi_dbm i8, unacked_shots u32, frame_errors u16, n u8, noise_floor u16 × n |
| `0x10` | ShotEvent | target → desktop | trigger_ticks u64, clock_hz u32, temperature i16 (0.01 °C), flags u16 (bit 0 buffer overflow, bit 1 clipped), n u8 (1–16), then per channel: triggered u8 (0/1), arrival_offset_ticks u32, peak u16 |
| `0x20` | Ack | desktop → target | acked_sequence u32 |
| `0x30` | Command | desktop → target | code u8: `0x01` ResendUnacked (send all stored, unacknowledged shots again, in sequence order). Other codes (identify, configure, self-test, raw capture, OTA) are reserved and rejected until specified. |

A payload with the wrong length or impossible values is rejected with `DecodeError`.

## Sequence numbers

Only ShotEvent frames carry a meaningful sequence number; Hello, Heartbeat and Beacon
frames from the target use 0, and the desktop's Ack carries the acknowledged number in
its payload. The target's shot counter starts at 1, increases by one per shot and **must
survive resets and power loss** (it is stored in non-volatile memory together with the
unacknowledged shots). A counter that restarts would reuse numbers: the desktop detects
this (same device and sequence, different bytes) as a *conflict*, stores nothing and does
not acknowledge, so the shot stays on the target until an operator resolves it. It is
never silently treated as a duplicate.

## Discovery

Each target broadcasts a Beacon frame (one frame per UDP datagram, default port 5556)
about every 2 s. The desktop's `DiscoveryListener` accepts a datagram only if it holds
exactly one CRC-valid Beacon frame and nothing else, lists the target with the sender's
address and the advertised TCP port, and drops it after 6.5 s without a beacon.
Discovery is a convenience only: a target can always be configured by address.

## Reliability

1. The target stores every ShotEvent in non-volatile memory before sending it.
2. The desktop writes the raw event to `raw_shot_events` (unique on device + sequence)
   in a committed transaction, **then** sends `Ack`.
3. The target deletes a stored shot only after its `Ack`. After a reconnect it resends
   everything unacknowledged.
4. The database is the authority on duplicates (unique device + sequence): a resend
   with identical bytes is acknowledged again but not stored twice; different bytes
   are a conflict (see above). `SequenceTracker` is available for gap statistics.
5. A shot is not acknowledged, and so stays on the target, when no session is active,
   when the device kind does not match the session's data source (a simulator can
   never feed a real-hardware session), or when storage fails. Held shots are resent
   on the next connection.
6. The desktop drops a connection that is silent for 3.5 s (about three heartbeats)
   and reconnects with exponential backoff (0.25 s doubling to 5 s; reset once a
   Hello arrives). Shot events before the Hello close the connection.

These rules are tested over real localhost sockets in `tests/device`: lost acks plus a
dropped connection deliver every shot exactly once, a silent target is detected and
reconnected, garbage on the stream is skipped, and simulator shots are refused in a
real-hardware session.

## Timing

Arrival times are ticks of one clock on the target (all channels share it), so no clock
synchronisation between devices is needed. `to_arrival_set` converts ticks to µs.
