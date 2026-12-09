-- Finals: one per competition, finalists taken from the qualification ranking, each with
-- a FINAL session. Ties at an elimination (or for first place) are settled outside the
-- software by a shoot-off; the referee records who is eliminated (append-only).
CREATE TABLE finals (
    id             INTEGER PRIMARY KEY,
    competition_id INTEGER NOT NULL UNIQUE REFERENCES competitions(id) ON DELETE RESTRICT,
    created_at     TEXT NOT NULL
) STRICT;

CREATE TABLE final_entries (
    final_id           INTEGER NOT NULL REFERENCES finals(id) ON DELETE RESTRICT,
    athlete_id         INTEGER NOT NULL REFERENCES athletes(id) ON DELETE RESTRICT,
    start_position     INTEGER NOT NULL CHECK (start_position > 0),
    qualification_rank INTEGER NOT NULL CHECK (qualification_rank > 0),
    session_id         INTEGER NOT NULL UNIQUE REFERENCES sessions(id) ON DELETE RESTRICT,
    PRIMARY KEY (final_id, athlete_id),
    UNIQUE (final_id, start_position)
) STRICT;

CREATE TABLE final_decisions (
    id                    INTEGER PRIMARY KEY,
    final_id              INTEGER NOT NULL REFERENCES finals(id) ON DELETE RESTRICT,
    after_shot            INTEGER NOT NULL CHECK (after_shot > 0),
    eliminated_athlete_id INTEGER NOT NULL REFERENCES athletes(id) ON DELETE RESTRICT,
    referee               TEXT NOT NULL CHECK (length(trim(referee)) > 0),
    reason                TEXT NOT NULL CHECK (length(trim(reason)) > 0),
    decided_at            TEXT NOT NULL
) STRICT;

CREATE TRIGGER final_entries_are_immutable
BEFORE UPDATE ON final_entries
BEGIN
    SELECT RAISE(ABORT, 'final entries cannot change');
END;

CREATE TRIGGER final_entries_cannot_be_deleted
BEFORE DELETE ON final_entries
BEGIN
    SELECT RAISE(ABORT, 'final entries cannot be deleted');
END;

CREATE TRIGGER final_decisions_are_append_only
BEFORE UPDATE ON final_decisions
BEGIN
    SELECT RAISE(ABORT, 'final decisions are append-only');
END;

CREATE TRIGGER final_decisions_cannot_be_deleted
BEFORE DELETE ON final_decisions
BEGIN
    SELECT RAISE(ABORT, 'final decisions cannot be deleted');
END;
