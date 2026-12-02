-- Schema version 6: countdowns to a date and time, and the corner countdown
-- prop.
--
-- Timers gain the mode countdown_to_date_time (a New Year countdown spans
-- days): target_at_ms is the moment it reaches zero, in milliseconds since
-- 1970 UTC (so summer time changes on the way do not move it), and
-- finish_text is shown instead of 0:00 once it is over. Props gain the kind
-- countdown: a picture, a heading and a live timer in a corner (data:
-- {"image", "heading", "timerId", "corner", "size"}).
--
-- SQLite cannot change a CHECK constraint, so both tables are rebuilt.

CREATE TABLE timers_new (
    id           TEXT PRIMARY KEY NOT NULL,
    name         TEXT NOT NULL,
    mode         TEXT NOT NULL DEFAULT 'countdown'
                 CHECK (mode IN ('countdown', 'countdown_to_time', 'elapsed', 'countdown_to_date_time')),
    duration_ms  INTEGER NOT NULL DEFAULT 0 CHECK (duration_ms >= 0),
    target_time  TEXT,                                 -- local time of day, HH:mm:ss.zzz
    target_at_ms INTEGER,                              -- countdown_to_date_time: ms since 1970 UTC
    finish_text  TEXT NOT NULL DEFAULT ''
);
INSERT INTO timers_new (id, name, mode, duration_ms, target_time)
    SELECT id, name, mode, duration_ms, target_time FROM timers;
DROP TABLE timers;
ALTER TABLE timers_new RENAME TO timers;

CREATE TABLE props_new (
    id   TEXT PRIMARY KEY NOT NULL,
    name TEXT NOT NULL,
    kind TEXT NOT NULL CHECK (kind IN ('lower_third', 'bug', 'countdown')),
    data TEXT NOT NULL DEFAULT '{}'
);
INSERT INTO props_new (id, name, kind, data) SELECT id, name, kind, data FROM props;
DROP TABLE props;
ALTER TABLE props_new RENAME TO props;
