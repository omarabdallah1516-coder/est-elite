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
| `est-rules` | Phase 3 | Versioned rule sets with citations |
| `est-locate` | Phase 4 | Signal processing, TDOA solver, uncertainty, calibration |
| `est-proto` | Phase 4 | Frame format, CRC, encoding; shared with firmware |
| `est-device` | Phase 4 | Discovery, connection health, store-and-forward |
| `est-session` | Phase 5–6 | Match state machine, recovery |
| `est-reports` | Phase 7 | PDF, CSV, Excel |
| `est-sim` | Phase 4 | Hardware simulator speaking the real protocol |
| `est-app` | Phase 5 | Qt 6 / QML desktop application |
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
