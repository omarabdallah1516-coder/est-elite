# ADR 0005: Scoring rules are versioned, cited data files

Date: 2026-12-08. Status: accepted.

**Decision.** Target dimensions and scoring parameters live in JSON rule-set files
(`libs/rules/rulesets/`), each with a code, version, sources and open questions, compiled
into the application. The scoring engine takes a validated `TargetSpec` and contains no
ring sizes. The parser rejects unknown fields, missing fields and inconsistent geometry.

**Consequences.** A rules change is a new file and version, so past sessions keep the
rules they were scored with (`sessions.rule_set_id`). A rule set stays `verified: false`
until every open question is closed against the current ISSF text.
