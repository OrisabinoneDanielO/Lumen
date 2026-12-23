#include "backups.h"

#include "lumen/core/data/repository.h"

#include <QDir>
#include <QFile>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimeZone>

#include <algorithm>

namespace lumen::app {

using namespace core;
using namespace core::data;

namespace {

const QString prefix = QStringLiteral("library-");
const QString timeFormat = QStringLiteral("yyyyMMdd-HHmmss");
const QString stampFormat = QStringLiteral("yyyy-MM-dd-HHmm");

QString pendingFile(const QString &libraryPath)
{
    return libraryPath + QStringLiteral(".restore");
}

// A database file with its write-ahead log and shared-memory files.
QStringList databaseFiles(const QString &path)
{
    return {path, path + QStringLiteral("-wal"), path + QStringLiteral("-shm")};
}

} // namespace

Backups::Backups(Database &db, QString folder, int keep) : m_db(db), m_folder(std::move(folder)), m_keep(keep)
{
    QDir().mkpath(m_folder);
}

void Backups::setFolder(const QString &folder)
{
    m_folder = folder;
    QDir().mkpath(m_folder);
}

QString Backups::intervalName(Interval interval)
{
    switch (interval) {
    case Interval::Daily:
        return QStringLiteral("daily");
    case Interval::Off:
        return QStringLiteral("off");
    case Interval::Weekly:
        break;
    }
    return QStringLiteral("weekly");
}

Backups::Interval Backups::intervalFromName(const QString &name, Interval fallback)
{
    for (Interval i : {Interval::Daily, Interval::Weekly, Interval::Off}) {
        if (name.compare(intervalName(i), Qt::CaseInsensitive) == 0)
            return i;
    }
    return fallback;
}

QString Backups::mediaCopyOf(const QString &backupPath)
{
    return QFileInfo(backupPath).absoluteDir().filePath(QFileInfo(backupPath).completeBaseName() + QStringLiteral(".media"));
}

QString Backups::manifestOf(const QString &backupPath)
{
    return QFileInfo(backupPath).absoluteDir().filePath(QFileInfo(backupPath).completeBaseName() + QStringLiteral(".manifest.json"));
}

std::vector<Backups::Entry> Backups::listFolder(const QString &folder)
{
    static const QRegularExpression named(QStringLiteral("^(auto|manual|before-restore)-(\\d{4}-\\d{2}-\\d{2}-\\d{4})(?:-(\\d+))?\\.sqlite$"));
    std::vector<Entry> entries;
    const QFileInfoList files = QDir(folder).entryInfoList(QDir::Files);
    for (const QFileInfo &file : files) {
        const QString name = file.fileName();
        Entry entry;
        entry.path = file.absoluteFilePath();
        entry.bytes = file.size();
        if (const auto match = named.match(name); match.hasMatch()) {
            const QString type = match.captured(1);
            entry.kind = type == QLatin1String("auto")     ? Kind::Auto
                         : type == QLatin1String("manual") ? Kind::Manual
                                                           : Kind::BeforeRestore;
            QDateTime made = QDateTime::fromString(match.captured(2), stampFormat); // local time
            if (!made.isValid())
                continue;
            entry.made = made.toUTC();
            entry.sequence = match.captured(3).isEmpty() ? 1 : match.captured(3).toInt();
        } else if (name.startsWith(QLatin1String("before-upgrade-")) && name.endsWith(QLatin1String(".sqlite"))) {
            entry.kind = Kind::BeforeUpgrade;
            entry.made = file.lastModified().toUTC();
        } else if (name.startsWith(prefix) && name.endsWith(QLatin1String(".db"))) {
            // Backups from 0.4.0 and before: library-yyyyMMdd-HHmmss.db, UTC.
            QDateTime made = QDateTime::fromString(file.completeBaseName().mid(prefix.size()), timeFormat);
            if (!made.isValid())
                continue;
            made.setTimeZone(QTimeZone::UTC);
            entry.made = made;
        } else {
            continue;
        }
        entries.push_back(entry);
    }
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        return a.made != b.made ? a.made > b.made : a.sequence > b.sequence;
    });
    return entries;
}

std::vector<Backups::Entry> Backups::list() const
{
    return listFolder(m_folder);
}

QDateTime Backups::lastBackup() const
{
    for (const Entry &entry : list()) {
        if (entry.kind == Kind::Auto || entry.kind == Kind::Manual)
            return entry.made;
    }
    return {};
}

int Backups::copyTree(const QString &source, const QString &target)
{
    int copied = 0;
    const QDir root(source);
    if (!root.exists() || !QDir().mkpath(target))
        return 0;
    QDirIterator it(source, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo from(it.next());
        const QString to = QDir(target).filePath(root.relativeFilePath(from.absoluteFilePath()));
        const QFileInfo existing(to);
        if (existing.exists() && existing.size() == from.size() && existing.lastModified() == from.lastModified())
            continue;
        QDir().mkpath(existing.absolutePath());
        QFile::remove(to);
        if (!QFile::copy(from.absoluteFilePath(), to))
            continue;
        QFile copy(to);
        if (copy.open(QIODevice::ReadWrite)) {
            copy.setFileTime(from.lastModified(), QFileDevice::FileModificationTime);
            copy.close();
        }
        ++copied;
    }
    return copied;
}

void Backups::writeManifest(const QString &backupPath) const
{
    QJsonArray files;
    if (auto assets = Repository<MediaAsset>(m_db).list(); assets.ok()) {
        for (const MediaAsset &asset : assets.value()) {
            const QFileInfo info(asset.filePath);
            files.append(QJsonObject{{"path", asset.filePath},
                                     {"hash", asset.hash},
                                     {"size", info.exists() ? info.size() : -1},
                                     {"present", info.exists()}});
        }
    }
    QSaveFile out(manifestOf(backupPath));
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(QJsonObject{{"media", files}}).toJson());
        out.commit();
    }
}

void Backups::removeBackup(const Entry &entry)
{
    for (const QString &file : databaseFiles(entry.path))
        QFile::remove(file);
    QFile::remove(manifestOf(entry.path));
    QDir(mediaCopyOf(entry.path)).removeRecursively();
}

void Backups::copyExtras(const Entry &entry)
{
    m_warning.clear();
    if (m_extraFolder.isEmpty())
        return;
    if (!QFileInfo(m_extraFolder).isDir()) {
        m_warning = QStringLiteral("The backup folder %1 is not available; the backup was kept only on this computer")
                        .arg(QDir::toNativeSeparators(m_extraFolder));
        qWarning("%s", qPrintable(m_warning));
        return;
    }
    const QDir extra(m_extraFolder);
    const QString name = QFileInfo(entry.path).fileName();
    const QString target = extra.filePath(name);
    if (QFileInfo(target) == QFileInfo(entry.path))
        return; // the same place
    QFile::remove(target);
    bool ok = QFile::copy(entry.path, target);
    QFile::remove(manifestOf(target));
    QFile::copy(manifestOf(entry.path), manifestOf(target));
    if (ok && m_includeMedia && QFileInfo(mediaCopyOf(entry.path)).isDir())
        copyTree(mediaCopyOf(entry.path), mediaCopyOf(target));
    if (!ok) {
        m_warning = QStringLiteral("The backup could not be copied to %1").arg(QDir::toNativeSeparators(m_extraFolder));
        qWarning("%s", qPrintable(m_warning));
        return;
    }
    if (entry.kind == Kind::Auto)
        prune(m_extraFolder);
}

Result<Backups::Entry> Backups::backUpNow(Kind kind, const QDateTime &when)
{
    QDir().mkpath(m_folder);
    const QString type = kind == Kind::BeforeRestore ? QStringLiteral("before-restore")
                         : kind == Kind::Auto        ? QStringLiteral("auto")
                                                     : QStringLiteral("manual");
    const QString stamp = when.toLocalTime().toString(stampFormat);
    // More than one in a minute: -2, -3 ...
    QString path;
    for (int n = 1;; ++n) {
        path = QDir(m_folder).filePath(type + u'-' + stamp + (n > 1 ? QStringLiteral("-%1").arg(n) : QString()) + QStringLiteral(".sqlite"));
        if (!QFileInfo::exists(path))
            break;
    }
    const QString partial = path + QStringLiteral(".part");
    QFile::remove(partial);
    if (auto copied = m_db.backupTo(partial); !copied.ok())
        return copied.error();
    // Only complete backups get a backup's name.
    if (!QFile::rename(partial, path)) {
        QFile::remove(partial);
        return Error{Error::Code::Database, QStringLiteral("The backup could not be saved as %1").arg(path)};
    }
    // Recorded on the library, as the data model says.
    const QDateTime made = QDateTime::fromString(stamp, stampFormat).toUTC();
    if (kind != Kind::BeforeRestore) {
        if (auto libraries = Repository<Library>(m_db).list(); libraries.ok()) {
            for (Library library : libraries.value()) {
                library.lastBackup = made;
                (void)Repository<Library>(m_db).update(library);
            }
        }
    }
    writeManifest(path);
    if (m_includeMedia && !m_mediaFolder.isEmpty() && QFileInfo(m_mediaFolder).isDir())
        copyTree(m_mediaFolder, mediaCopyOf(path));
    const QFileInfo info(path);
    Entry entry{info.absoluteFilePath(), made, info.size(), kind, 1};
    copyExtras(entry);
    if (kind == Kind::Auto)
        prune(m_folder);
    return entry;
}

Result<bool> Backups::backUpIfDue(const QDateTime &now)
{
    if (m_interval == Interval::Off)
        return false;
    const QDateTime last = lastBackup();
    const qint64 limit = (m_interval == Interval::Daily ? 24 : 24 * 7) * 3600;
    if (last.isValid() && last.secsTo(now) < limit)
        return false;
    auto made = backUpNow(Kind::Auto, now);
    if (!made.ok())
        return made.error();
    return true;
}

// Only automatic backups are ever deleted: the newest `keep` stay.
void Backups::prune(const QString &folder) const
{
    int seen = 0;
    for (const Entry &entry : listFolder(folder)) {
        if (entry.kind == Kind::Auto && ++seen > std::max(m_keep, 1))
            removeBackup(entry);
    }
}

Status Backups::scheduleRestore(const QString &libraryPath, const QString &backupPath)
{
    auto check = Database::open(backupPath);
    if (!check.ok())
        return Error{Error::Code::Invalid, QStringLiteral("%1 is not a library Lumen can open: %2")
                                              .arg(QFileInfo(backupPath).fileName(), check.error().message)};
    if (auto intact = check.value()->isIntact(); !intact.ok() || !intact.value())
        return Error{Error::Code::Invalid, QStringLiteral("%1 is damaged").arg(QFileInfo(backupPath).fileName())};
    check.value().reset();
    QFile marker(pendingFile(libraryPath));
    if (!marker.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return Error{Error::Code::Database, QStringLiteral("Could not record the restore")};
    marker.write(QFileInfo(backupPath).absoluteFilePath().toUtf8());
    return success();
}

Result<bool> Backups::applyPendingRestore(const QString &libraryPath)
{
    QFile marker(pendingFile(libraryPath));
    if (!marker.exists())
        return false;
    if (!marker.open(QIODevice::ReadOnly))
        return Error{Error::Code::Database, QStringLiteral("Could not read the restore request")};
    const QString backup = QString::fromUtf8(marker.readAll()).trimmed();
    marker.close();
    if (!QFileInfo::exists(backup)) {
        marker.remove();
        return Error{Error::Code::NotFound, QStringLiteral("The backup %1 is gone; nothing was restored").arg(backup)};
    }
    // Keep the current library (with its log files) beside it.
    const QFileInfo library(libraryPath);
    const QString kept = library.dir().filePath(
        QStringLiteral("library-before-restore-%1.db").arg(QDateTime::currentDateTimeUtc().toString(timeFormat)));
    const QStringList from = databaseFiles(libraryPath);
    const QStringList to = databaseFiles(kept);
    for (int i = 0; i < from.size(); ++i) {
        if (QFileInfo::exists(from[i]) && !QFile::rename(from[i], to[i]))
            return Error{Error::Code::Database, QStringLiteral("Could not move the current library aside")};
    }
    if (!QFile::copy(backup, libraryPath)) {
        // Put the library back as it was.
        for (int i = 0; i < from.size(); ++i)
            QFile::rename(to[i], from[i]);
        return Error{Error::Code::Database, QStringLiteral("Could not copy the backup into place")};
    }
    QFile::setPermissions(libraryPath, QFile::ReadOwner | QFile::WriteOwner);
    marker.remove();
    return true;
}

} // namespace lumen::app
