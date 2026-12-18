#pragma once

#include "lumen/core/data/database.h"
#include "lumen/core/result.h"

#include <QString>

#include <vector>

namespace lumen::core::data {

struct AudioTrack
{
    QString id;
    QString playlistId;
    QString path;  // the audio file on this computer
    QString title; // shown in the player (the file name when none is given)
    int position = 0;
};

struct AudioPlaylist
{
    QString id;
    QString name;
    int position = 0;
    std::vector<AudioTrack> tracks; // filled by get(), not by list()
};

// Audio playlists in the library (background music, walk-in). Tracks are
// kept in order; positions are always 0..n-1 after any change here.
class AudioPlaylists
{
public:
    explicit AudioPlaylists(Database &db) : m_db(db) {}

    Result<AudioPlaylist> create(const QString &name);
    Status rename(const QString &id, const QString &name);
    // Also deletes the playlist's tracks.
    Status remove(const QString &id);
    // Every playlist, in order, without tracks.
    Result<std::vector<AudioPlaylist>> list() const;
    // One playlist with its tracks in order.
    Result<AudioPlaylist> get(const QString &id) const;

    // Adds to the end. An empty title becomes the file name without its extension.
    Result<AudioTrack> addTrack(const QString &playlistId, const QString &path, const QString &title = {});
    Status removeTrack(const QString &trackId);
    // Moves a track to `newPosition` (clamped) within its playlist.
    Status moveTrack(const QString &trackId, int newPosition);

private:
    Database &m_db;
};

} // namespace lumen::core::data
