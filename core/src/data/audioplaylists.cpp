#include "lumen/core/data/audioplaylists.h"

#include "sqlhelpers.h"

#include <QFileInfo>
#include <QUuid>

#include <algorithm>

namespace lumen::core::data {

using namespace detail;

namespace {

QString newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

// Numbers a playlist's tracks 0..n-1 in the given id order.
Status renumber(QSqlDatabase db, const QStringList &ids)
{
    for (qsizetype i = 0; i < ids.size(); ++i) {
        QSqlQuery query(db);
        if (auto s = exec(query, QStringLiteral("UPDATE audio_tracks SET position = ? WHERE id = ?"),
                          {int(i), ids.at(i)}, QStringLiteral("renumber audio tracks"));
            !s.ok())
            return s;
    }
    return success();
}

Result<QStringList> trackIds(QSqlDatabase db, const QString &playlistId)
{
    QSqlQuery query(db);
    if (auto s = exec(query, QStringLiteral("SELECT id FROM audio_tracks WHERE playlist_id = ? ORDER BY position, rowid"),
                      {playlistId}, QStringLiteral("list audio tracks"));
        !s.ok())
        return s.error();
    QStringList ids;
    while (query.next())
        ids << query.value(0).toString();
    return ids;
}

} // namespace

Result<AudioPlaylist> AudioPlaylists::create(const QString &name)
{
    AudioPlaylist playlist{newId(), name.trimmed(), 0, {}};
    if (playlist.name.isEmpty())
        return Error{Error::Code::Invalid, QStringLiteral("A playlist needs a name")};
    QSqlQuery query(m_db.connection());
    if (auto s = exec(query, QStringLiteral("SELECT COALESCE(MAX(position) + 1, 0) FROM audio_playlists"), {},
                      QStringLiteral("count playlists"));
        !s.ok())
        return s.error();
    playlist.position = query.next() ? query.value(0).toInt() : 0;
    QSqlQuery insert(m_db.connection());
    if (auto s = exec(insert, QStringLiteral("INSERT INTO audio_playlists (id, name, position) VALUES (?, ?, ?)"),
                      {playlist.id, playlist.name, playlist.position}, QStringLiteral("create playlist"));
        !s.ok())
        return s.error();
    return playlist;
}

Status AudioPlaylists::rename(const QString &id, const QString &name)
{
    if (name.trimmed().isEmpty())
        return Error{Error::Code::Invalid, QStringLiteral("A playlist needs a name")};
    QSqlQuery query(m_db.connection());
    if (auto s = exec(query, QStringLiteral("UPDATE audio_playlists SET name = ? WHERE id = ?"), {name.trimmed(), id},
                      QStringLiteral("rename playlist"));
        !s.ok())
        return s;
    if (query.numRowsAffected() == 0)
        return Error{Error::Code::NotFound, QStringLiteral("No such playlist")};
    return success();
}

Status AudioPlaylists::remove(const QString &id)
{
    QSqlQuery query(m_db.connection());
    if (auto s = exec(query, QStringLiteral("DELETE FROM audio_playlists WHERE id = ?"), {id},
                      QStringLiteral("delete playlist"));
        !s.ok())
        return s;
    if (query.numRowsAffected() == 0)
        return Error{Error::Code::NotFound, QStringLiteral("No such playlist")};
    return success();
}

Result<std::vector<AudioPlaylist>> AudioPlaylists::list() const
{
    QSqlQuery query(m_db.connection());
    if (auto s = exec(query, QStringLiteral("SELECT id, name, position FROM audio_playlists ORDER BY position, rowid"),
                      {}, QStringLiteral("list playlists"));
        !s.ok())
        return s.error();
    std::vector<AudioPlaylist> all;
    while (query.next())
        all.push_back({query.value(0).toString(), query.value(1).toString(), query.value(2).toInt(), {}});
    return all;
}

Result<AudioPlaylist> AudioPlaylists::get(const QString &id) const
{
    QSqlQuery query(m_db.connection());
    if (auto s = exec(query, QStringLiteral("SELECT id, name, position FROM audio_playlists WHERE id = ?"), {id},
                      QStringLiteral("get playlist"));
        !s.ok())
        return s.error();
    if (!query.next())
        return Error{Error::Code::NotFound, QStringLiteral("No such playlist")};
    AudioPlaylist playlist{query.value(0).toString(), query.value(1).toString(), query.value(2).toInt(), {}};
    QSqlQuery tracks(m_db.connection());
    if (auto s = exec(tracks,
                      QStringLiteral("SELECT id, playlist_id, path, title, position FROM audio_tracks "
                                     "WHERE playlist_id = ? ORDER BY position, rowid"),
                      {id}, QStringLiteral("get tracks"));
        !s.ok())
        return s.error();
    while (tracks.next())
        playlist.tracks.push_back({tracks.value(0).toString(), tracks.value(1).toString(), tracks.value(2).toString(),
                                   tracks.value(3).toString(), tracks.value(4).toInt()});
    return playlist;
}

Result<AudioTrack> AudioPlaylists::addTrack(const QString &playlistId, const QString &path, const QString &title)
{
    if (path.isEmpty())
        return Error{Error::Code::Invalid, QStringLiteral("A track needs a file")};
    AudioTrack track{newId(), playlistId, path,
                     title.trimmed().isEmpty() ? QFileInfo(path).completeBaseName() : title.trimmed(), 0};
    QSqlQuery count(m_db.connection());
    if (auto s = exec(count, QStringLiteral("SELECT COALESCE(MAX(position) + 1, 0) FROM audio_tracks WHERE playlist_id = ?"),
                      {playlistId}, QStringLiteral("count tracks"));
        !s.ok())
        return s.error();
    track.position = count.next() ? count.value(0).toInt() : 0;
    QSqlQuery insert(m_db.connection());
    // A missing playlist fails the foreign key (Constraint).
    if (auto s = exec(insert,
                      QStringLiteral("INSERT INTO audio_tracks (id, playlist_id, path, title, position) VALUES (?, ?, ?, ?, ?)"),
                      {track.id, track.playlistId, track.path, track.title, track.position},
                      QStringLiteral("add track"));
        !s.ok())
        return s.error();
    return track;
}

Status AudioPlaylists::removeTrack(const QString &trackId)
{
    return inTransaction(m_db.connection(), [&]() -> Status {
        QSqlQuery find(m_db.connection());
        if (auto s = exec(find, QStringLiteral("SELECT playlist_id FROM audio_tracks WHERE id = ?"), {trackId},
                          QStringLiteral("find track"));
            !s.ok())
            return s;
        if (!find.next())
            return Error{Error::Code::NotFound, QStringLiteral("No such track")};
        const QString playlistId = find.value(0).toString();
        QSqlQuery del(m_db.connection());
        if (auto s = exec(del, QStringLiteral("DELETE FROM audio_tracks WHERE id = ?"), {trackId},
                          QStringLiteral("delete track"));
            !s.ok())
            return s;
        auto ids = trackIds(m_db.connection(), playlistId);
        if (!ids.ok())
            return ids.error();
        return renumber(m_db.connection(), ids.value());
    });
}

Status AudioPlaylists::moveTrack(const QString &trackId, int newPosition)
{
    return inTransaction(m_db.connection(), [&]() -> Status {
        QSqlQuery find(m_db.connection());
        if (auto s = exec(find, QStringLiteral("SELECT playlist_id FROM audio_tracks WHERE id = ?"), {trackId},
                          QStringLiteral("find track"));
            !s.ok())
            return s;
        if (!find.next())
            return Error{Error::Code::NotFound, QStringLiteral("No such track")};
        auto ids = trackIds(m_db.connection(), find.value(0).toString());
        if (!ids.ok())
            return ids.error();
        QStringList order = ids.value();
        order.removeAll(trackId);
        order.insert(std::clamp(newPosition, 0, int(order.size())), trackId);
        return renumber(m_db.connection(), order);
    });
}

} // namespace lumen::core::data
