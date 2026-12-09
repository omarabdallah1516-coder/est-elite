-- Calibration profiles are measurement results: never changed or deleted. A newer profile
-- for the same target supersedes an older one, and each session records the profile its
-- shots were located with, so old results stay reproducible.
CREATE TRIGGER calibration_profiles_are_immutable
BEFORE UPDATE ON calibration_profiles
BEGIN
    SELECT RAISE(ABORT, 'calibration profiles are immutable; store a new profile instead');
END;

CREATE TRIGGER calibration_profiles_cannot_be_deleted
BEFORE DELETE ON calibration_profiles
BEGIN
    SELECT RAISE(ABORT, 'calibration profiles cannot be deleted');
END;

CREATE TRIGGER sessions_calibration_is_fixed
BEFORE UPDATE OF calibration_profile_id ON sessions
WHEN OLD.calibration_profile_id IS NOT NULL
     AND NEW.calibration_profile_id IS NOT OLD.calibration_profile_id
BEGIN
    SELECT RAISE(ABORT, 'the calibration profile of a session cannot change');
END;

CREATE INDEX calibration_profiles_by_device ON calibration_profiles(device_id, id);
