-- Schema version 9: audio playlists.
--
-- Background music before the service and walk-in music: a playlist is a
-- named, ordered list of audio files on this computer. The player runs
-- apart from the slides. A track keeps the file's path and the title shown
-- in the player; the files themselves stay where they are. Deleting a
-- playlist deletes its tracks.

CREATE TABLE audio_playlists (
    id       TEXT PRIMARY KEY NOT NULL,
    name     TEXT NOT NULL,
    position INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE audio_tracks (
    id          TEXT PRIMARY KEY NOT NULL,
    playlist_id TEXT NOT NULL REFERENCES audio_playlists (id) ON DELETE CASCADE,
    path        TEXT NOT NULL,
    title       TEXT NOT NULL DEFAULT '',
    position    INTEGER NOT NULL DEFAULT 0
);
CREATE INDEX audio_tracks_by_playlist ON audio_tracks (playlist_id, position);
