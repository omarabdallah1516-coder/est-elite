# Architecture

Full analysis: the Phase 1 document "EST ELITE — Phase 1: Feasibility, Architecture and
Roadmap" (shared in the project). This file is the short version that lives with the code.

## Principles

1. Every scoring and coordinate calculation lives in pure C++ libraries with no UI,
   database or hardware dependency, so it can be tested in isolation.
2. The target hardware sends raw per-channel measurements. The desktop computes
   coordinates, so raw data is always preserved and algorithms improve without reflashing.
3. Every session and shot carries a data source (`REAL_HARDWARE`, `REPLAY`,
   `TEST_FIXTURE`, `SIMULATION`). The database refuses to mix them.
4. A shot is committed to the database before it is acknowledged to the target or shown.
5. Recorded results are never overwritten. Corrections are appended with a reason.

## Modules

| Module | Status | Responsibility |
| --- | --- | --- |
| `libs/core` (`est::core`) | Started | Units, data sources, timestamps; later geometry, scoring, statistics |
| `libs/data` (`est::data`) | Implemented (v1) | SQLite connection, migrations, transactions, backups |
| `libs/scoring` (`est::scoring`) | Implemented (v1) | Target geometry, decimal/integer/inner-ten scoring, score uncertainty range, shot statistics |
| `libs/rules` (`est::rules`) | Implemented (v1) | Versioned, cited rule-set JSON files embedded at build time, strict parser and validation |
| `libs/locate` (`est::locate`) | Implemented (v1) | Time-of-arrival solver, 95 % uncertainty, calibration of sensor positions and channel delays |
| `libs/proto` (`est::proto`) | Implemented (v1) | Frame format, CRC-32, messages, duplicate detection; see PROTOCOL.md |
| `libs/sim` (`est::sim`) | Implemented (v1) | Physical forward model of an acoustic target (SIMULATION data only) |
| `libs/pipeline` (`est::pipeline`) | Implemented (v1) | Device registration; one transaction per shot: raw event, localization, score, numbering; duplicate and conflict detection |
| `libs/session` (`est::session`) | Implemented (v1) | Athletes, session state machine (PREPARATION → RUNNING ⇄ PAUSED → COMPLETED, ABORTED), rule-set traceability, audit log, session summary; referee corrections (append-only, latest wins); competitions, entries and qualification ranking with rule-set tie-breaks; finals (eliminations, referee decisions after shoot-offs) |
| `libs/device` (`est::device`) | Implemented (v1) | Qt 6 Network: `TargetLink` (TCP, watchdog, backoff), `StationService` (ack only after commit), `DiscoveryListener` (UDP beacons), `SimulatedTarget` |
| `libs/app` (`est::app`) | Implemented (v1) | `RangeController` (several stations on one database and one discovery listener, one target per station), `StationController` (connection, session, qualification start, referee corrections), `CompetitionController` (competitions, start list, live ranking), `ShotListModel`; Qt Core only, tested headless against the simulator |
| `apps/est-desktop` | Implemented (v1) | Qt Quick UI: station tabs (target view, shot list, totals, session controls, referee decision dialog), competition page (start list), live results page; English and Arabic (right to left, translations in `libs/app/i18n`); permanent SIMULATION / unverified-rules / uncalibrated banners |
| `libs/validation` (`est::validation`) | Implemented (v1) | Accuracy metrics against reference positions (error percentiles, uncertainty coverage, score agreement, wrong-and-unflagged rate), Monte Carlo studies; `apps/est-validate` CLI |
| `libs/calibration` (`est::calibration`) | Implemented (v1) | Calibration profiles: fit from a recorded session plus reference positions (each shot's own temperature), leave-one-out check, model uncertainty from its 95 % upper bound, append-only storage, binding to sessions; `apps/est-calibrate` CLI |
| `apps/est-simulator` | Implemented (v1) | Command-line simulated target speaking the real protocol (SIMULATION data only) |
| `libs/reports` (`est::reports`) | Implemented (v1) | One table model built from the database (session, qualification, final) rendered as CSV (RFC 4180, UTF-8 BOM, formula-safe), Excel .xlsx (own stored-ZIP writer) and A4 PDF (QPdfWriter, target plot); every report states the data source and rule-set status |
| `firmware/` | Phase 1b / 4 | ESP-IDF target firmware |

Modules are added when their phase starts, not as empty placeholders.

## Database

- SQLite, WAL journal, `synchronous=FULL`, foreign keys on.
- Schema changes only through numbered migrations in `libs/data/migrations`. Applied
  migrations are checksummed; an edited or unknown migration stops the application.
- An existing database is backed up (and the backup verified) before any migration.
- Scores are integer tenths (10.9 is stored as 109). Coordinates are millimetres from the
  target centre, +x right and +y up as seen by the shooter.
- Integrity rules enforced by triggers: shots immutable and undeletable; shot data source
  must equal session data source; no shots in completed sessions; completed sessions
  cannot reopen; raw measurements, corrections and audit log are append-only.

## Scoring

- Rule sets live in `libs/rules/rulesets/*.json`: ring diameters, projectile diameter,
  inner-ten method, maximum decimal, sources and open questions. Code never hard-codes
  ring sizes. A rule set with open questions cannot be marked verified.
- Scoring radius of ring k = ring diameter / 2 + projectile radius. The integer score is
  the highest ring the projectile reaches (touching scores higher). Each ring's span is
  split into ten equal decimal zones (rule 6.3.3.1); the 10 ring's span runs from the
  centre, capped at 10.9.
- `score_range` reports the scores reachable within a measurement uncertainty and flags
  boundary-uncertain shots; the stored score is never altered by that flag.
- The reference dataset `tests/reference/scoring_reference.csv` (2,022 cases at every
  ring and decimal line, on the line and 0.001 mm / 0.000001 mm either side) is produced
  by an independent exact-arithmetic Python implementation:
  `python3 tools/reference/generate_scoring_reference.py tests/reference/scoring_reference.csv`.

## Localization

Model: `t_i = t0 + |p - s_i| / c(T) + delay_i + noise`, unknowns `p = (x, y)` and `t0`.
The start point comes from the closed-form linearisation (differences of squared ranges),
then Gauss-Newton with step halving refines it. The result carries a status (never a
silent guess), the RMS residual, a covariance from the timing noise and geometry, and a
conservative 95 % radius. Measured in simulation (4 sensors on a 200 mm square, 0.5 µs
noise, 4,000 trials): the 95 % ellipse contained the truth in 94.8 % of trials.

Calibration fits sensor positions and channel delays to reference shots with known
positions. In simulation (sensors misplaced by up to 1.5 mm, delays up to 1.8 µs,
0.05 µs noise, 49 reference shots) the worst localization error fell from 1.42 mm to
0.033 mm. Delays and positions partly trade off when reference shots only cover the
centre, so each fitted value is reported with its own uncertainty.

In the product, `est-calibrate` reads the raw arrival times a session stored and the
reference positions measured from the paper cards, fits a profile, checks it by locating
each reference shot with a fit made without that shot, and refuses to store it when the
residual or sensor shifts point to wrong shot numbers or wiring. Profiles are append-only;
each session records the profile its shots were located with (migration 0006).

These are **simulation results**. They show the mathematics is right; they say nothing
about real sensors, which is what Phase 1b measures.
