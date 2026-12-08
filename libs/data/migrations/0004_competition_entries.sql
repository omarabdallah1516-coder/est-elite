-- Competitions are scored under one rule set and one data source; athletes enter with a
-- relay and firing point. A qualification session belongs to its competition through
-- sessions.competition_id and the entry's athlete.
ALTER TABLE competitions ADD COLUMN rule_set_id INTEGER REFERENCES rule_sets(id) ON DELETE RESTRICT;
ALTER TABLE competitions ADD COLUMN data_source TEXT
    CHECK (data_source IS NULL OR data_source IN ('REAL_HARDWARE', 'REPLAY', 'TEST_FIXTURE', 'SIMULATION'));

CREATE TABLE competition_entries (
    id             INTEGER PRIMARY KEY,
    competition_id INTEGER NOT NULL REFERENCES competitions(id) ON DELETE RESTRICT,
    athlete_id     INTEGER NOT NULL REFERENCES athletes(id) ON DELETE RESTRICT,
    bib            TEXT,
    relay          INTEGER NOT NULL CHECK (relay > 0),
    firing_point   INTEGER NOT NULL CHECK (firing_point > 0),
    created_at     TEXT NOT NULL,
    UNIQUE (competition_id, athlete_id),
    UNIQUE (competition_id, relay, firing_point)
) STRICT;

CREATE INDEX sessions_by_competition ON sessions(competition_id, athlete_id);
