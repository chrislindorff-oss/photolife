-- Schema v30: photos rejected in the library (R in the photo grids or the
-- viewer). A reject is hidden wherever photos are shown -- the tree's counts,
-- the photo grids, the Life List, Statistics -- but keeps everything else
-- (its match, iNaturalist link, best-shot star), so keeping it again brings
-- it all back. renamed_from: the base name it had before its files were
-- renamed "REJECT - ...", so keeping it can name them back; NULL when its
-- files weren't renamed. Global to the catalogue, like best_shot.
--
-- Same authoring rules as earlier migrations: statement terminators at
-- end-of-line, no ';' inside string literals, no triggers.

CREATE TABLE rejected_capture (
    capture_id   INTEGER PRIMARY KEY REFERENCES capture(id) ON DELETE CASCADE,
    renamed_from TEXT,
    created_at   TEXT NOT NULL DEFAULT (to_char(now() at time zone 'utc', 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'))
);
