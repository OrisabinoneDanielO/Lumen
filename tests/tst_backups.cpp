#include "operatorharness.h"

#include "backups.h"
#include "planstore.h"

#include "lumen/core/data/repository.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QJsonArray>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace lumen;
using namespace lumen::app;
using namespace lumen::core::data;
using lumen::test::OperatorHarness;

namespace {

bool write(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
}

QStringList names(const QString &folder, const QString &pattern)
{
    return QDir(folder).entryList({pattern}, QDir::Files, QDir::Name);
}

} // namespace

// Scheduled backups (0.4.1): consistent copies, the interval, pruning, a
// second folder, media, restoring, and the Settings entries.
class TestBackups : public QObject
{
    Q_OBJECT

private slots:
    void backupWhileOpenIsConsistent()
    {
        QTemporaryDir dir;
        auto db = Database::open(dir.filePath(QStringLiteral("library.db")));
        QVERIFY(db.ok());
        QVERIFY(seedSampleService(*db.value()).ok());
        Backups backups(*db.value(), dir.filePath(QStringLiteral("backups")));
        auto made = backups.backUpNow();
        QVERIFY2(made.ok(), made.ok() ? "" : qPrintable(made.error().message));
        QVERIFY(QFileInfo(made.value().path).fileName().startsWith(QStringLiteral("auto-")));
        QVERIFY(made.value().path.endsWith(QStringLiteral(".sqlite")));
        QVERIFY(db.value()->isIntact().value()); // still open and fine
        auto copy = Database::open(made.value().path);
        QVERIFY(copy.ok());
        QVERIFY(copy.value()->isIntact().value());
        QCOMPARE(Repository<Plan>(*copy.value()).list().value().size(), Repository<Plan>(*db.value()).list().value().size());
        QVERIFY(backups.lastBackup().isValid());
    }

    void intervalLogic()
    {
        QTemporaryDir dir;
        auto db = Database::open(dir.filePath(QStringLiteral("library.db")));
        QVERIFY(db.ok());
        const QDateTime t0(QDate(2026, 6, 1), QTime(10, 0), QTimeZone::UTC);

        Backups off(*db.value(), dir.filePath(QStringLiteral("off")));
        off.setInterval(Backups::Interval::Off);
        QVERIFY(!off.backUpIfDue(t0).value());
        QVERIFY(off.list().empty());

        Backups daily(*db.value(), dir.filePath(QStringLiteral("daily")));
        daily.setInterval(Backups::Interval::Daily);
        QVERIFY(daily.backUpIfDue(t0).value());
        QVERIFY(!daily.backUpIfDue(t0.addSecs(3600)).value());
        QVERIFY(daily.backUpIfDue(t0.addSecs(25 * 3600)).value());

        Backups weekly(*db.value(), dir.filePath(QStringLiteral("weekly")));
        weekly.setInterval(Backups::Interval::Weekly);
        QVERIFY(weekly.backUpIfDue(t0).value());
        QVERIFY(!weekly.backUpIfDue(t0.addDays(6)).value());
        QVERIFY(weekly.backUpIfDue(t0.addDays(8)).value());

        QCOMPARE(Backups::intervalFromName(QStringLiteral("nonsense")), Backups::Interval::Weekly);
        QCOMPARE(Backups::intervalFromName(QStringLiteral("off")), Backups::Interval::Off);
    }

    void pruningKeepsEightAutoAndNothingElse()
    {
        QTemporaryDir dir;
        auto db = Database::open(dir.filePath(QStringLiteral("library.db")));
        QVERIFY(db.ok());
        const QString folder = dir.filePath(QStringLiteral("backups"));
        Backups backups(*db.value(), folder);
        QVERIFY(write(folder + QStringLiteral("/before-upgrade-7-2026-01-01.sqlite"), "x"));
        QVERIFY(backups.backUpNow(Backups::Kind::Manual, QDateTime(QDate(2025, 1, 1), QTime(8, 0), QTimeZone::UTC)).ok());
        QVERIFY(backups.backUpNow(Backups::Kind::BeforeRestore, QDateTime(QDate(2025, 1, 2), QTime(8, 0), QTimeZone::UTC)).ok());
        const QDateTime t0(QDate(2026, 3, 1), QTime(9, 0), QTimeZone::UTC);
        for (int i = 0; i < 12; ++i)
            QVERIFY(backups.backUpNow(Backups::Kind::Auto, t0.addDays(i)).ok());
        QCOMPARE(names(folder, QStringLiteral("auto-*.sqlite")).size(), 8);
        QCOMPARE(names(folder, QStringLiteral("manual-*.sqlite")).size(), 1);
        QCOMPARE(names(folder, QStringLiteral("before-restore-*.sqlite")).size(), 1);
        QCOMPARE(names(folder, QStringLiteral("before-upgrade-*.sqlite")).size(), 1);
        // The newest were kept.
        QCOMPARE(backups.lastBackup(), QDateTime::fromString(t0.addDays(11).toLocalTime().toString(QStringLiteral("yyyy-MM-dd-HHmm")),
                                                             QStringLiteral("yyyy-MM-dd-HHmm")).toUTC());
        // Several in one minute stay apart.
        QVERIFY(backups.backUpNow(Backups::Kind::Auto, t0.addDays(11)).ok());
        QCOMPARE(names(folder, QStringLiteral("auto-*.sqlite")).size(), 8);
    }

    void extraFolderGetsCopiesAndMissingOneWarns()
    {
        QTemporaryDir dir;
        auto db = Database::open(dir.filePath(QStringLiteral("library.db")));
        QVERIFY(db.ok());
        Backups backups(*db.value(), dir.filePath(QStringLiteral("backups")));
        const QString usb = dir.filePath(QStringLiteral("usb"));
        QVERIFY(QDir().mkpath(usb));
        backups.setExtraFolder(usb);
        QVERIFY(backups.backUpNow().ok());
        QCOMPARE(names(usb, QStringLiteral("auto-*.sqlite")).size(), 1);
        QVERIFY(backups.warning().isEmpty());

        // The stick is pulled out: a warning, no failure.
        QVERIFY(QDir(usb).removeRecursively());
        auto made = backups.backUpNow(Backups::Kind::Auto, QDateTime::currentDateTimeUtc().addDays(1));
        QVERIFY(made.ok());
        QVERIFY(!backups.warning().isEmpty());
        QVERIFY(!QFileInfo::exists(usb));
        QCOMPARE(int(backups.list().size()), 2);
    }

    void mediaIsCopiedOnlyWhenAskedAndSkipsSameFiles()
    {
        QTemporaryDir dir;
        auto db = Database::open(dir.filePath(QStringLiteral("library.db")));
        QVERIFY(db.ok());
        QVERIFY(seedSampleService(*db.value()).ok());
        auto library = Repository<Library>(*db.value()).list();
        const QString media = dir.filePath(QStringLiteral("imported"));
        const QString clip = media + QStringLiteral("/sub/clip.bin");
        QVERIFY(write(clip, QByteArray(2048, 'm')));
        QVERIFY(write(media + QStringLiteral("/a.png"), "png"));
        QVERIFY(Repository<MediaAsset>(*db.value()).create({.libraryId = library.value().front().id, .filePath = clip}).ok());

        Backups backups(*db.value(), dir.filePath(QStringLiteral("backups")));
        backups.setMediaFolder(media);
        auto first = backups.backUpNow();
        QVERIFY(first.ok());
        // Off by default: no copy, but a manifest.
        const QString stem = first.value().path.chopped(7);
        QVERIFY(!QFileInfo::exists(stem + QStringLiteral(".media")));
        QFile manifest(stem + QStringLiteral(".manifest.json"));
        QVERIFY(manifest.open(QIODevice::ReadOnly));
        const auto listed = QJsonDocument::fromJson(manifest.readAll()).object().value("media").toArray();
        QCOMPARE(listed.size(), 1);
        QCOMPARE(listed.at(0).toObject().value("size").toInt(), 2048);

        backups.setIncludeMedia(true);
        auto second = backups.backUpNow(Backups::Kind::Auto, QDateTime::currentDateTimeUtc().addDays(1));
        QVERIFY(second.ok());
        const QString copy = second.value().path.chopped(7) + QStringLiteral(".media");
        QVERIFY(QFileInfo::exists(copy + QStringLiteral("/sub/clip.bin")));
        QCOMPARE(QFileInfo(copy + QStringLiteral("/sub/clip.bin")).size(), 2048);
        // The same files are not copied again.
        QCOMPARE(Backups::copyTree(media, copy), 0);
        QVERIFY(write(media + QStringLiteral("/a.png"), "changed!"));
        QCOMPARE(Backups::copyTree(media, copy), 1);
    }

    void restoreMakesASafetyCopyFirst()
    {
        QTemporaryDir dir;
        const QString library = dir.filePath(QStringLiteral("library.db"));
        auto db = Database::open(library);
        QVERIFY(db.ok());
        auto plan = plans::create(*db.value(), QStringLiteral("Before"), QDate(2027, 1, 3));
        QVERIFY(plan.ok());
        Backups backups(*db.value(), dir.filePath(QStringLiteral("backups")));
        auto made = backups.backUpNow();
        QVERIFY(made.ok());
        QVERIFY(plans::create(*db.value(), QStringLiteral("Newer"), QDate(2027, 1, 10)).ok());

        core::show::ShowController show;
        core::songs::SongLibrary songs(*db.value());
        OperatorController controller(show, false);
        controller.attachLibrary(*db.value(), songs);
        controller.attachBackups(backups, library, dir.filePath(QStringLiteral("imported")));
        auto *rows = qobject_cast<RowModel *>(controller.backups());
        QCOMPARE(rows->count(), 1);
        QCOMPARE(rows->get(0).value("kind").toString(), QStringLiteral("Automatic"));
        QSignalSpy restart(&controller, &OperatorController::restartRequested);
        QVERIFY(controller.restoreBackup(0));
        QCOMPARE(restart.count(), 1);
        // The library as it was just before is kept as a backup of its own.
        const QStringList safety = names(dir.filePath(QStringLiteral("backups")), QStringLiteral("before-restore-*.sqlite"));
        QCOMPARE(safety.size(), 1);
        auto kept = Database::open(dir.filePath(QStringLiteral("backups/") + safety.front()));
        QVERIFY(kept.ok());
        QCOMPARE(Repository<Plan>(*kept.value()).list().value().size(), 2);

        // The next start puts the chosen backup in place.
        db.value().reset();
        QVERIFY(Backups::applyPendingRestore(library).value());
        auto restored = Database::open(library);
        QVERIFY(restored.ok());
        const auto plansNow = Repository<Plan>(*restored.value()).list().value();
        QCOMPARE(plansNow.size(), size_t(1));
        QCOMPARE(plansNow.front().name, QStringLiteral("Before"));
    }

    void settingsEntriesWork()
    {
        QTemporaryDir dir;
        const QString library = dir.filePath(QStringLiteral("library.db"));
        auto db = Database::open(library);
        QVERIFY(db.ok());
        QVERIFY(seedSampleService(*db.value()).ok());
        auto harness = std::make_unique<OperatorHarness>();
        OperatorHarness &h = *harness;
        QString error;
        QVERIFY2(h.load(false, &error, std::move(db).value()), qPrintable(error));
        Backups backups(h.database(), dir.filePath(QStringLiteral("backups")));
        backups.setInterval(Backups::Interval::Weekly);
        h.controller->attachBackups(backups, library, dir.filePath(QStringLiteral("imported")));

        QVERIFY(h.click(QStringLiteral("planMenuButton")));
        QVERIFY(h.click(QStringLiteral("planSettings")));
        QTRY_VERIFY(h.item(QStringLiteral("settingBackupInterval")) && h.item(QStringLiteral("settingBackupInterval"))->isVisible());
        QCOMPARE(h.controller->backupInterval(), QStringLiteral("weekly"));
        QVERIFY(h.click(QStringLiteral("settingBackupInterval")));
        QCOMPARE(h.controller->backupInterval(), QStringLiteral("daily"));
        QVERIFY(h.click(QStringLiteral("settingBackupInterval")));
        QCOMPARE(h.controller->backupInterval(), QStringLiteral("off"));
        QVERIFY(h.click(QStringLiteral("settingBackupInterval")));
        QCOMPARE(h.controller->backupInterval(), QStringLiteral("weekly"));

        QVERIFY(h.item(QStringLiteral("settingBackupFolder")));
        const QString usb = dir.filePath(QStringLiteral("usb"));
        QDir().mkpath(usb);
        h.controller->setBackupFolder(usb); // the folder dialog is native: not opened here
        QCOMPARE(h.controller->backupFolder(), usb);
        QVERIFY(h.click(QStringLiteral("settingBackupMedia")));
        QVERIFY(h.controller->backupIncludeMedia());
        QVERIFY(h.click(QStringLiteral("settingBackupMedia")));

        QVERIFY(h.controller->lastBackup().contains(QStringLiteral("No backups")));
        QVERIFY(h.click(QStringLiteral("settingBackupNow")));
        QCOMPARE(int(backups.list().size()), 1);
        QCOMPARE(names(usb, QStringLiteral("auto-*.sqlite")).size(), 1);
        QVERIFY2(h.controller->lastBackup().contains(QStringLiteral("just now")), qPrintable(h.controller->lastBackup()));

        QVERIFY(h.click(QStringLiteral("settingRestore")));
        QTRY_VERIFY(h.item(QStringLiteral("backup-0")) && h.item(QStringLiteral("backup-0"))->isVisible());
        h.controller->setBackupFolder(QString());
        QVERIFY(h.controller->backupFolder().isEmpty());
        harness.reset(); // before the backups and the folder go
    }
};

int main(int argc, char *argv[])
{
    QStandardPaths::setTestModeEnabled(true);
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
    QGuiApplication::setApplicationName(QStringLiteral("tst_backups"));
    TestBackups test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_backups.moc"
