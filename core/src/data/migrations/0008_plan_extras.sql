-- Schema version 8: plan templates and item lengths.
--
-- A plan item may have a planned length in seconds (0: none), for the run
-- sheet. A plan template is a named copy of a plan's items (presentations,
-- arrangements, headers, notes, lengths) kept as JSON, so it never holds a
-- presentation in the library: one deleted since is skipped when a plan is
-- made from the template.

ALTER TABLE plan_items ADD COLUMN duration_seconds INTEGER NOT NULL DEFAULT 0 CHECK (duration_seconds >= 0);

CREATE TABLE plan_templates (
    id    TEXT PRIMARY KEY NOT NULL,
    name  TEXT NOT NULL,
    items TEXT NOT NULL DEFAULT '[]'
);
