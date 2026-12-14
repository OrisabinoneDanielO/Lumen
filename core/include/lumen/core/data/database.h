#pragma once

#include "lumen/core/result.h"

#include <QSqlDatabase>
#include <QString>

#include <functional>
#include <memory>

namespace lumen::core::data {

// One open SQLite database: the local library index and plans.
//
// Opening turns on foreign keys and WAL journalling, then brings the schema
// up to date. A database written by a newer Lumen is refused rather than
// touched. Use from one thread at a time.
class Database
{
public:
    static QString inMemory() { return QStringLiteral(":memory:"); }

    static Result<std::unique_ptr<Database>> open(const QString &path);

    // Highest schema version this build knows how to create.
    static int latestSchemaVersion();

    ~Database();
    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    QString path() const { return m_path; }
    // When opening found an older schema, the copy made before migrating
    // (backups/before-upgrade-<oldschema>-<date>.sqlite beside the library);
    // empty otherwise.
    QString upgradeBackup() const { return m_upgradeBackup; }
    int schemaVersion() const;

    // The Qt connection, for repositories and tests.
    QSqlDatabase connection() const;

    // Runs work all-or-nothing. Calls nest (savepoints), so work may use
    // repositories that make their own all-or-nothing changes.
    Status inTransaction(const std::function<Status()> &work);

    // Writes a complete copy of the library to `file` (which must not exist
    // yet), while it stays open.
    Status backupTo(const QString &file);

    // False if SQLite finds the file damaged.
    Result<bool> isIntact() const;

private:
    Database(QString connectionName, QString path);
    Status configure();
    Status migrate();
    Status backupBeforeUpgrade(int oldVersion);

    QString m_connectionName;
    QString m_path;
    QString m_upgradeBackup;
};

} // namespace lumen::core::data
