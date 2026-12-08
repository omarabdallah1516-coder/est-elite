-- Why a shot is INVALID or BOUNDARY_UNCERTAIN (e.g. localization status, or fired while
-- the session was paused), so the referee sees the reason next to the shot.
ALTER TABLE shots ADD COLUMN status_reason TEXT;

CREATE INDEX sessions_by_athlete ON sessions(athlete_id, created_at);
