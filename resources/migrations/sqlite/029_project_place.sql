-- Schema v29: a reference tree's regions.
--
-- project_place: every region a tree is built for, in the order they were
-- added (position 0 first) -- Victoria and South Australia, say: the tree
-- holds the species recorded in any of them. project.place_inat_id stays the
-- first region, so whatever looks up "the tree's place" (threatened status,
-- introduced marks, tree files) is unchanged. A tree with one region or none
-- needs no rows here; rows that don't start with project.place_inat_id are
-- stale (the tree was rebuilt another way) and are ignored.
--
-- Same authoring rules as earlier migrations: statement terminators at
-- end-of-line, no ';' inside string literals, no triggers.
CREATE TABLE project_place (
    project_id    INTEGER NOT NULL REFERENCES project(id) ON DELETE CASCADE,
    place_inat_id INTEGER NOT NULL,
    position      INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (project_id, place_inat_id)
);
