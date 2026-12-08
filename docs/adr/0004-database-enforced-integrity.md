# ADR 0004: Integrity rules enforced in the database

Date: 2026-12-08. Status: accepted.

**Decision.** Immutability of shots and raw measurements, append-only corrections and audit
log, fixed session data source and no mixing of data sources are enforced by SQLite
triggers and constraints, not only by application code.

**Consequences.** An application bug cannot silently rewrite results. Corrections must go
through `shot_corrections`. Tests verify each rule and fail if it is removed. A future
PostgreSQL backend must reproduce the same rules.
