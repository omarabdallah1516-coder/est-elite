# ADR 0003: Scores stored and compared as integer tenths

Date: 2026-12-08. Status: accepted.

**Decision.** A decimal score is an integer number of tenths (10.9 → 109) everywhere it is
stored, summed or compared. Coordinates remain double-precision millimetres.

**Consequences.** Totals and rankings are exact (no 0.1 + 0.2 drift). Display code divides
by ten. The database rejects values outside 0–109.
