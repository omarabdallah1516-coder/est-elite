-- A rescoring correction also decides the inner ten.
ALTER TABLE shot_corrections ADD COLUMN new_inner_ten INTEGER
    CHECK (new_inner_ten IS NULL OR new_inner_ten IN (0, 1));

CREATE INDEX shot_corrections_by_shot ON shot_corrections(shot_id, id);
