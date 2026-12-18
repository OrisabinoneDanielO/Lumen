#include "lumen/core/data/database.h"
#include "lumen/core/data/repository.h"

#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

using namespace lumen::core;
using namespace lumen::core::data;

namespace {

template <typename T>
QByteArray why(const Result<T> &result)
{
    return result.ok() ? QByteArray() : result.error().message.toUtf8();
}

QVariant scalar(Database &db, const QString &sql)
{
    QSqlQuery query(db.connection());
    if (!query.exec(sql) || !query.next())
        return {};
    return query.value(0);
}

} // namespace

// Opening, configuring and migrating the SQLite database.
class TestDatabase : public QObject
{
    Q_OBJECT

private slots:
    void upgradeKeepsACopyFirst()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("library.db"));
        {
            auto db = Database::open(path);
            QVERIFY2(db.ok(), why(db));
            QVERIFY(db.value()->upgradeBackup().isEmpty()); // a new library needs none
            // Make it look like schema 7 (before plan lengths and templates).
            QSqlQuery query(db.value()->connection());
            QVERIFY(query.exec(QStringLiteral("DROP TABLE plan_templates")));
            QVERIFY(query.exec(QStringLiteral("ALTER TABLE plan_items DROP COLUMN duration_seconds")));
            QVERIFY(query.exec(QStringLiteral("DROP TABLE audio_tracks")));
            QVERIFY(query.exec(QStringLiteral("DROP TABLE audio_playlists"))); // schema 9
            QVERIFY(query.exec(QStringLiteral("PRAGMA user_version = 7")));
        }
        auto db = Database::open(path);
        QVERIFY2(db.ok(), why(db));
        QCOMPARE(db.value()->schemaVersion(), Database::latestSchemaVersion());
        const QString backup = db.value()->upgradeBackup();
        QVERIFY(!backup.isEmpty());
        QVERIFY(QFileInfo::exists(backup));
        QVERIFY(backup.contains(QStringLiteral("/backups/before-upgrade-7-")));
        QVERIFY(backup.endsWith(QStringLiteral(".sqlite")));
        // The copy is the old schema, untouched by the migration.
        QVERIFY(QFile::copy(backup, backup + QStringLiteral(".check")));
        {
            QSqlDatabase raw = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("upgradecheck"));
            raw.setDatabaseName(backup + QStringLiteral(".check"));
            QVERIFY(raw.open());
            QSqlQuery query(raw);
            QVERIFY(query.exec(QStringLiteral("PRAGMA user_version")) && query.next());
            QCOMPARE(query.value(0).toInt(), 7);
            raw.close();
        }
        QSqlDatabase::removeDatabase(QStringLiteral("upgradecheck"));
        // Opening again (already current) makes no second copy.
        db.value().reset();
        auto again = Database::open(path);
        QVERIFY2(again.ok(), why(again));
        QVERIFY(again.value()->upgradeBackup().isEmpty());
    }

    void opensInMemoryAtLatestSchema()
    {
        auto db = Database::open(Database::inMemory());
        QVERIFY2(db.ok(), why(db));
        QVERIFY(Database::latestSchemaVersion() >= 1);
        QCOMPARE(db.value()->schemaVersion(), Database::latestSchemaVersion());
    }

    void enablesForeignKeysAndWal()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto db = Database::open(dir.filePath(QStringLiteral("library.db")));
        QVERIFY2(db.ok(), why(db));
        QCOMPARE(scalar(*db.value(), QStringLiteral("PRAGMA foreign_keys")).toInt(), 1);
        QCOMPARE(scalar(*db.value(), QStringLiteral("PRAGMA journal_mode")).toString(),
                 QStringLiteral("wal"));
    }

    void createsEveryTable()
    {
        auto db = Database::open(Database::inMemory());
        QVERIFY2(db.ok(), why(db));
        QStringList tables;
        QSqlQuery query(db.value()->connection());
        QVERIFY(query.exec(QStringLiteral(
            "SELECT name FROM sqlite_master WHERE type = 'table' ORDER BY name")));
        while (query.next())
            tables << query.value(0).toString();
        const QStringList expected{
            "arrangement_groups", "arrangements",
            "audio_playlists", "audio_tracks", // schema version 9
            "elements", "libraries",
            "media_assets",       "messages",     "outputs",  "plan_items",
            "plan_templates", // schema version 8
            "plans",              "presentations",
            "props", // batch 14
            "slide_groups", "slides",
            "song_index", // batch 6
            "song_usage", // CCLI reporting
            "stage_layouts",      "themes",       "timers"};
        QCOMPARE(tables, expected);
    }

    void reopeningKeepsDataAndVersion()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("library.db"));
        QString id;
        {
            auto db = Database::open(path);
            QVERIFY2(db.ok(), why(db));
            auto library = Repository<Library>(*db.value()).create({.name = "Main library"});
            QVERIFY2(library.ok(), why(library));
            id = library.value().id;
        }
        auto db = Database::open(path);
        QVERIFY2(db.ok(), why(db));
        QCOMPARE(db.value()->schemaVersion(), Database::latestSchemaVersion());
        auto library = Repository<Library>(*db.value()).get(id);
        QVERIFY2(library.ok(), why(library));
        QCOMPARE(library.value().name, QStringLiteral("Main library"));
    }

    // An older Lumen must not touch a library written by a newer one.
    void refusesNewerSchema()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("library.db"));
        const int future = Database::latestSchemaVersion() + 1;
        {
            auto db = Database::open(path);
            QVERIFY2(db.ok(), why(db));
            QSqlQuery query(db.value()->connection());
            QVERIFY(query.exec(QStringLiteral("PRAGMA user_version = %1").arg(future)));
        }
        auto db = Database::open(path);
        QVERIFY(!db.ok());
        QCOMPARE(db.error().code, Error::Code::SchemaTooNew);
        QVERIFY(db.error().message.contains(QString::number(future)));
    }

    void connectionsAreIndependent()
    {
        auto first = Database::open(Database::inMemory());
        auto second = Database::open(Database::inMemory());
        QVERIFY(first.ok() && second.ok());
        QVERIFY(Repository<Library>(*first.value()).create({.name = "Only in first"}).ok());
        auto inSecond = Repository<Library>(*second.value()).list();
        QVERIFY2(inSecond.ok(), why(inSecond));
        QVERIFY(inSecond.value().empty());
    }

    void reportsUnopenablePath()
    {
        QTemporaryDir dir;
        // A directory cannot be opened as a database file.
        auto db = Database::open(dir.path());
        QVERIFY(!db.ok());
        QVERIFY(!db.error().message.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestDatabase)
#include "tst_database.moc"
