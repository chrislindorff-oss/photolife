-- Schema v31 (Postgres port of sqlite/031_inat_photo_different.sql):
-- which library photo an iNaturalist photo is
-- not, by the user's own word (Different, on Download My Observations), so
-- the two aren't suggested as the same photo again. The opposite answer
-- needs no table: Same Photo sets the capture's inat_photo_id.
--
-- Same authoring rules as earlier migrations: statement terminators at
-- end-of-line, no ';' inside string literals, no triggers.

CREATE TABLE inat_photo_different (
    inat_photo_id BIGINT NOT NULL,
    capture_id    INTEGER NOT NULL REFERENCES capture(id) ON DELETE CASCADE,
    PRIMARY KEY (inat_photo_id, capture_id)
);
CREATE INDEX idx_inat_photo_different_capture ON inat_photo_different(capture_id);
