# Known limitations

Kept current with every phase. Nothing below is hidden in the code: each item is either
enforced (the software refuses) or reported (status, flag or log message).

## Not yet verified on real hardware

- No real acoustic target has been connected yet. Every localization, calibration and
  device test result so far uses the simulator or test fixtures, and is labelled as such.
- Timing accuracy of the planned Generation A/B hardware is unknown. In simulation,
  1 µs of timing noise per channel gives about 0.6 mm (95 %) of position error, which is
  wider than one pistol decimal step (0.8 mm in radius) and far wider than ISSF's EST
  accuracy requirement (0.40 mm pistol, 0.125 mm rifle). Shots whose uncertainty could
  change the decimal score are stored as `BOUNDARY_UNCERTAIN`, not as clean results.

## Rules

- The rule sets (ISSF 10 m air pistol and air rifle, 2023 edition values) are marked
  `verified: false` until checked against the current ISSF edition; see
  `RULES_TO_VERIFY.md`. This software is not ISSF-certified.

## Device service (Phase 4b)

- Shots that arrive while no session is set are not acknowledged; the target keeps them
  and the desktop asks for them again (ResendUnacked) when a session is set. Shots fired
  while a session is in PREPARATION or PAUSED are stored as INVALID with their position
  and the reason; whether such a shot counts is a referee decision (corrections workflow
  comes with competition management, Phase 6).
- INVALID shots keep their shot number, so a match can show 60 numbers with fewer than
  60 scored shots until the referee resolves them.
- A target whose shot counter restarts produces sequence conflicts that need an operator;
  firmware must persist the counter (see `PROTOCOL.md`).
- Ingest runs on the thread that owns the connection. At the expected rate (one shot
  every few seconds per target) this is fine; it has not been load-tested with many
  targets yet (Phase 6).
- The link has no authentication or encryption; it is meant for an isolated range
  network. Discovery beacons can be spoofed on that network; they only suggest an
  address and never bypass the Hello and data-source checks.

## Localization

- The solver assumes a straight acoustic path and a uniform speed of sound from one
  temperature reading. Humidity is not modelled (< 0.4 % effect on speed).
- Multi-start search covers the sensor frame plus 20 mm; impacts further outside are
  reported as `OUTSIDE_SENSOR_AREA`, never scored.
