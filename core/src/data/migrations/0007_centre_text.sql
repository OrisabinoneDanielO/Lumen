-- Schema version 7: the centre text prop.
--
-- Props gain the kind centre: a heading (a topic) over some text, in a box
-- centred across the screen (data: {"heading", "text", "place", "size"}),
-- shown together with a lower third, a corner picture and a corner
-- countdown.
--
-- SQLite cannot change a CHECK constraint, so the table is rebuilt.

CREATE TABLE props_new (
    id   TEXT PRIMARY KEY NOT NULL,
    name TEXT NOT NULL,
    kind TEXT NOT NULL CHECK (kind IN ('lower_third', 'bug', 'countdown', 'centre')),
    data TEXT NOT NULL DEFAULT '{}'
);
INSERT INTO props_new (id, name, kind, data) SELECT id, name, kind, data FROM props;
DROP TABLE props;
ALTER TABLE props_new RENAME TO props;
