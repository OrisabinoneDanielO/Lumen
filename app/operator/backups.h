#pragma once

#include "lumen/core/data/database.h"
#include "lumen/core/result.h"

#include <QDateTime>
#include <QString>

#include <vector>

namespace lumen::app {

// Scheduled local backups of the library (batch 11). A backup is a complete
// copy of the library database in a folder of the user's choosing (by
// default "backups" beside the library; a USB stick or second drive is
// better). One is made when a day has passed since the last; the newest
// `keep` are kept.
//
// Backups hold the library index and plans. Media files stay where they
// are, referenced by path and content hash; a .lumen export bundles them.
class Backups
{
public:
    // `keep` is how many automatic backups are kept (0.4.1: 8).
    Backups(core::data::Database &db, QString folder, int keep = 8);

    // Auto: auto-YYYY-MM-DD-HHmm.sqlite (and the older library-*.db); pruned.
    // Manual, BeforeUpgrade and BeforeRestore are never pruned or deleted.
    enum class Kind { Auto, Manual, BeforeUpgrade, BeforeRestore };
    enum class Interval { Daily, Weekly, Off };

    struct Entry
    {
        QString path;
        QDateTime made; // UTC
        qint64 bytes = 0;
        Kind kind = Kind::Auto;
        int sequence = 0; // 1, or 2, 3.. for further backups in the same minute
    };

    // Newest first.
    std::vector<Entry> list() const;

    // `when` is the clock (tests inject it). Copies go to the extra folder
    // too, if one is set and present.
    core::Result<Entry> backUpNow(Kind kind = Kind::Auto, const QDateTime &when = QDateTime::currentDateTimeUtc());

    // Backs up if the interval has passed since the last backup (or there is
    // none); never when the interval is Off. Returns true if one was made.
    core::Result<bool> backUpIfDue(const QDateTime &now = QDateTime::currentDateTimeUtc());

    // The newest automatic or manual backup; invalid if none.
    QDateTime lastBackup() const;

    Interval interval() const { return m_interval; }
    void setInterval(Interval interval) { m_interval = interval; }
    // The default is Daily here; the app's setting defaults to Weekly.
    static QString intervalName(Interval interval);
    static Interval intervalFromName(const QString &name, Interval fallback = Interval::Weekly);

    // An optional second place (a USB stick, a synced folder). A missing one
    // is not an error: warning() says so quietly.
    QString extraFolder() const { return m_extraFolder; }
    void setExtraFolder(const QString &folder) { m_extraFolder = folder; }
    QString warning() const { return m_warning; }

    // With includeMedia, the media folder is copied beside each backup into
    // "<backup>.media/", skipping files already there with the same size and
    // time. A manifest of the media files the library refers to
    // ("<backup>.manifest.json") is always written.
    bool includeMedia() const { return m_includeMedia; }
    void setIncludeMedia(bool on) { m_includeMedia = on; }
    QString mediaFolder() const { return m_mediaFolder; }
    void setMediaFolder(const QString &folder) { m_mediaFolder = folder; }
    // Copies `source` into `target` (made if needed), leaving alone files
    // that are already there with the same size and time. Returns the number
    // of files copied.
    static int copyTree(const QString &source, const QString &target);

    QString folder() const { return m_folder; }
    void setFolder(const QString &folder);

    // Restoring replaces the open library, so it happens on the next start:
    // scheduleRestore() records the choice beside the library and
    // applyPendingRestore(), called before the library is opened, puts the
    // backup in place (the replaced library is kept as
    // "library-before-restore-<time>.db").
    static core::Status scheduleRestore(const QString &libraryPath, const QString &backupPath);
    // Returns true if a restore was applied.
    static core::Result<bool> applyPendingRestore(const QString &libraryPath);

private:
    static std::vector<Entry> listFolder(const QString &folder);
    static QString mediaCopyOf(const QString &backupPath);
    static QString manifestOf(const QString &backupPath);
    static void removeBackup(const Entry &entry);
    void prune(const QString &folder) const;
    void writeManifest(const QString &backupPath) const;
    void copyExtras(const Entry &entry);

    core::data::Database &m_db;
    QString m_folder;
    int m_keep;
    Interval m_interval = Interval::Daily;
    QString m_extraFolder;
    QString m_warning;
    bool m_includeMedia = false;
    QString m_mediaFolder;
};

} // namespace lumen::app
