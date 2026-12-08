-- EST ELITE schema v1.
-- Conventions:
--   * Timestamps are UTC ISO-8601 text with a 'Z' suffix (written by the application).
--   * Scores are stored as integer tenths (10.9 -> 109) so comparisons are exact.
--   * Coordinates are millimetres from the target centre; +x right, +y up (shooter's view).
--   * data_source is one of REAL_HARDWARE, REPLAY, TEST_FIXTURE, SIMULATION.

CREATE TABLE clubs (
    id          INTEGER PRIMARY KEY,
    name        TEXT NOT NULL UNIQUE,
    created_at  TEXT NOT NULL
) STRICT;

CREATE TABLE athletes (
    id           INTEGER PRIMARY KEY,
    athlete_code TEXT UNIQUE,
    first_name   TEXT NOT NULL,
    last_name    TEXT NOT NULL,
    club_id      INTEGER REFERENCES clubs(id) ON DELETE RESTRICT,
    category     TEXT,
    discipline   TEXT CHECK (discipline IN ('AIR_PISTOL_10M', 'AIR_RIFLE_10M')),
    created_at   TEXT NOT NULL,
    updated_at   TEXT NOT NULL
) STRICT;

CREATE TABLE devices (
    id               INTEGER PRIMARY KEY,
    hardware_id      TEXT NOT NULL UNIQUE,
    display_name     TEXT,
    kind             TEXT NOT NULL CHECK (kind IN ('ACOUSTIC_TARGET', 'OPTICAL_TARGET', 'SIMULATOR')),
    firmware_version TEXT,
    first_seen_at    TEXT NOT NULL,
    last_seen_at     TEXT NOT NULL
) STRICT;

CREATE TABLE calibration_profiles (
    id                   INTEGER PRIMARY KEY,
    device_id            INTEGER NOT NULL REFERENCES devices(id) ON DELETE RESTRICT,
    created_at           TEXT NOT NULL,
    method               TEXT NOT NULL,
    parameters_json      TEXT NOT NULL CHECK (json_valid(parameters_json)),
    rms_residual_mm      REAL CHECK (rms_residual_mm IS NULL OR rms_residual_mm >= 0),
    reference_shot_count INTEGER CHECK (reference_shot_count IS NULL OR reference_shot_count >= 0),
    notes                TEXT
) STRICT;

-- Versioned scoring rule sets. Every rule set must cite its source.
CREATE TABLE rule_sets (
    id              INTEGER PRIMARY KEY,
    code            TEXT NOT NULL,
    version         TEXT NOT NULL,
    discipline      TEXT NOT NULL CHECK (discipline IN ('AIR_PISTOL_10M', 'AIR_RIFLE_10M')),
    source_citation TEXT NOT NULL CHECK (length(source_citation) > 0),
    verified        INTEGER NOT NULL DEFAULT 0 CHECK (verified IN (0, 1)),
    content_json    TEXT NOT NULL CHECK (json_valid(content_json)),
    created_at      TEXT NOT NULL,
    UNIQUE (code, version)
) STRICT;

CREATE TABLE competitions (
    id          INTEGER PRIMARY KEY,
    name        TEXT NOT NULL,
    discipline  TEXT NOT NULL CHECK (discipline IN ('AIR_PISTOL_10M', 'AIR_RIFLE_10M')),
    venue       TEXT,
    starts_at   TEXT,
    created_at  TEXT NOT NULL
) STRICT;

CREATE TABLE sessions (
    id                     INTEGER PRIMARY KEY,
    kind                   TEXT NOT NULL CHECK (kind IN ('TRAINING', 'QUALIFICATION', 'FINAL', 'CUSTOM')),
    discipline             TEXT NOT NULL CHECK (discipline IN ('AIR_PISTOL_10M', 'AIR_RIFLE_10M')),
    athlete_id             INTEGER NOT NULL REFERENCES athletes(id) ON DELETE RESTRICT,
    device_id              INTEGER REFERENCES devices(id) ON DELETE RESTRICT,
    competition_id         INTEGER REFERENCES competitions(id) ON DELETE RESTRICT,
    rule_set_id            INTEGER REFERENCES rule_sets(id) ON DELETE RESTRICT,
    calibration_profile_id INTEGER REFERENCES calibration_profiles(id) ON DELETE RESTRICT,
    data_source            TEXT NOT NULL CHECK (data_source IN ('REAL_HARDWARE', 'REPLAY', 'TEST_FIXTURE', 'SIMULATION')),
    state                  TEXT NOT NULL CHECK (state IN ('PREPARATION', 'RUNNING', 'PAUSED', 'COMPLETED', 'ABORTED')),
    planned_shots          INTEGER CHECK (planned_shots IS NULL OR planned_shots > 0),
    created_at             TEXT NOT NULL,
    started_at             TEXT,
    ended_at               TEXT
) STRICT;

-- Raw measurement packets exactly as received, preserved for investigation and replay.
CREATE TABLE raw_shot_events (
    id             INTEGER PRIMARY KEY,
    device_id      INTEGER NOT NULL REFERENCES devices(id) ON DELETE RESTRICT,
    device_seq     INTEGER NOT NULL,
    received_at    TEXT NOT NULL,
    payload_format TEXT NOT NULL,
    payload        BLOB NOT NULL,
    UNIQUE (device_id, device_seq)
) STRICT;

CREATE TABLE shots (
    id                INTEGER PRIMARY KEY,
    session_id        INTEGER NOT NULL REFERENCES sessions(id) ON DELETE RESTRICT,
    raw_event_id      INTEGER REFERENCES raw_shot_events(id) ON DELETE RESTRICT,
    is_sighter        INTEGER NOT NULL DEFAULT 0 CHECK (is_sighter IN (0, 1)),
    shot_number       INTEGER NOT NULL CHECK (shot_number > 0),
    series_number     INTEGER NOT NULL CHECK (series_number > 0),
    x_mm              REAL,
    y_mm              REAL,
    decimal_tenths    INTEGER CHECK (decimal_tenths IS NULL OR decimal_tenths BETWEEN 0 AND 109),
    integer_score     INTEGER CHECK (integer_score IS NULL OR integer_score BETWEEN 0 AND 10),
    inner_ten         INTEGER CHECK (inner_ten IS NULL OR inner_ten IN (0, 1)),
    shot_at           TEXT NOT NULL,
    confidence        REAL CHECK (confidence IS NULL OR confidence BETWEEN 0 AND 1),
    uncertainty_mm    REAL CHECK (uncertainty_mm IS NULL OR uncertainty_mm >= 0),
    data_source       TEXT NOT NULL CHECK (data_source IN ('REAL_HARDWARE', 'REPLAY', 'TEST_FIXTURE', 'SIMULATION')),
    validation_status TEXT NOT NULL CHECK (validation_status IN ('VALID', 'BOUNDARY_UNCERTAIN', 'INVALID')),
    CHECK ((x_mm IS NULL) = (y_mm IS NULL)),
    CHECK (validation_status = 'INVALID' OR (x_mm IS NOT NULL AND decimal_tenths IS NOT NULL AND integer_score IS NOT NULL)),
    UNIQUE (session_id, is_sighter, shot_number)
) STRICT;

CREATE INDEX shots_by_session ON shots(session_id, is_sighter, shot_number);

-- Manual corrections never overwrite a shot; they are appended here with a reason.
CREATE TABLE shot_corrections (
    id                 INTEGER PRIMARY KEY,
    shot_id            INTEGER NOT NULL REFERENCES shots(id) ON DELETE RESTRICT,
    corrected_at       TEXT NOT NULL,
    operator           TEXT NOT NULL CHECK (length(operator) > 0),
    reason             TEXT NOT NULL CHECK (length(reason) > 0),
    new_x_mm           REAL,
    new_y_mm           REAL,
    new_decimal_tenths INTEGER CHECK (new_decimal_tenths IS NULL OR new_decimal_tenths BETWEEN 0 AND 109),
    new_integer_score  INTEGER CHECK (new_integer_score IS NULL OR new_integer_score BETWEEN 0 AND 10),
    new_validation_status TEXT CHECK (new_validation_status IS NULL OR new_validation_status IN ('VALID', 'BOUNDARY_UNCERTAIN', 'INVALID'))
) STRICT;

CREATE TABLE audit_log (
    id           INTEGER PRIMARY KEY,
    at           TEXT NOT NULL,
    actor        TEXT NOT NULL,
    action       TEXT NOT NULL,
    entity       TEXT NOT NULL,
    entity_id    INTEGER,
    details_json TEXT CHECK (details_json IS NULL OR json_valid(details_json))
) STRICT;

CREATE TABLE system_log (
    id        INTEGER PRIMARY KEY,
    at        TEXT NOT NULL,
    level     TEXT NOT NULL CHECK (level IN ('DEBUG', 'INFO', 'WARNING', 'ERROR', 'CRITICAL')),
    component TEXT NOT NULL,
    message   TEXT NOT NULL
) STRICT;

-- Integrity rules enforced by the database itself, so no application bug can bypass them.

CREATE TRIGGER shots_source_must_match_session
BEFORE INSERT ON shots
WHEN NEW.data_source IS NOT (SELECT data_source FROM sessions WHERE id = NEW.session_id)
BEGIN
    SELECT RAISE(ABORT, 'shot data_source must match its session data_source');
END;

CREATE TRIGGER shots_only_in_open_sessions
BEFORE INSERT ON shots
WHEN (SELECT state FROM sessions WHERE id = NEW.session_id) IN ('COMPLETED', 'ABORTED')
BEGIN
    SELECT RAISE(ABORT, 'cannot add shots to a completed or aborted session');
END;

CREATE TRIGGER shots_are_immutable
BEFORE UPDATE ON shots
BEGIN
    SELECT RAISE(ABORT, 'shots are immutable; record a shot_correction instead');
END;

CREATE TRIGGER shots_cannot_be_deleted
BEFORE DELETE ON shots
BEGIN
    SELECT RAISE(ABORT, 'shots cannot be deleted');
END;

CREATE TRIGGER sessions_source_is_fixed
BEFORE UPDATE OF data_source ON sessions
WHEN NEW.data_source IS NOT OLD.data_source
BEGIN
    SELECT RAISE(ABORT, 'a session data_source cannot change');
END;

CREATE TRIGGER sessions_final_state_is_final
BEFORE UPDATE OF state ON sessions
WHEN OLD.state IN ('COMPLETED', 'ABORTED') AND NEW.state IS NOT OLD.state
BEGIN
    SELECT RAISE(ABORT, 'a completed or aborted session cannot be reopened');
END;

CREATE TRIGGER raw_events_are_immutable
BEFORE UPDATE ON raw_shot_events
BEGIN
    SELECT RAISE(ABORT, 'raw measurements are immutable');
END;

CREATE TRIGGER raw_events_cannot_be_deleted
BEFORE DELETE ON raw_shot_events
BEGIN
    SELECT RAISE(ABORT, 'raw measurements cannot be deleted');
END;

CREATE TRIGGER corrections_are_append_only_update
BEFORE UPDATE ON shot_corrections
BEGIN
    SELECT RAISE(ABORT, 'shot corrections are append-only');
END;

CREATE TRIGGER corrections_are_append_only_delete
BEFORE DELETE ON shot_corrections
BEGIN
    SELECT RAISE(ABORT, 'shot corrections are append-only');
END;

CREATE TRIGGER audit_is_append_only_update
BEFORE UPDATE ON audit_log
BEGIN
    SELECT RAISE(ABORT, 'audit log is append-only');
END;

CREATE TRIGGER audit_is_append_only_delete
BEFORE DELETE ON audit_log
BEGIN
    SELECT RAISE(ABORT, 'audit log is append-only');
END;
