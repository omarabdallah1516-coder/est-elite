# ADR 0002: Target sends raw measurements; the desktop computes coordinates

Date: 2026-12-08. Status: accepted.

**Decision.** Firmware timestamps (and in Generation B, records waveforms of) each event
and sends the raw data with metadata. The desktop runs localization and scoring.

**Consequences.** Raw data is always stored and can be replayed through improved
algorithms (data source `REPLAY`). Firmware stays simple. The protocol must carry larger
messages, and the desktop must be connected to score (the target buffers until then).
