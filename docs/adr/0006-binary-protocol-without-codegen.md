# ADR 0006: Hand-specified binary protocol instead of Protocol Buffers

Date: 2026-12-08. Status: accepted (supersedes the Protocol Buffers suggestion in the
Phase 1 document).

**Context.** Messages are few, small and fixed-layout. Firmware will be C on ESP32/STM32.

**Decision.** A documented little-endian frame with CRC-32 and a version byte
(`docs/PROTOCOL.md`), encoded and decoded by hand in `libs/proto`, with exhaustive tests.

**Consequences.** No code generator or runtime library on either side, and the byte
layout is easy to read in a logic analyser. Schema evolution is manual: a new field means
a new protocol version or message type, and the desktop must keep decoding version 1.
