#include "operatorharness.h"
#include "diagnostics.h"

#include "lumen/core/logfile.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using lumen::app::Diagnostics;
using lumen::core::LogFile;

namespace {

bool writeLines(const QString &path, int count, const QString &prefix)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    for (int i = 1; i <= count; ++i)
        file.write(QStringLiteral("2026-12-14 10:00:00.000 [info] default: %1 %2\n").arg(prefix).arg(i).toUtf8());
    return true;
}

int logFileCount(const QString &dir)
{
    return QDir(dir).entryList({QStringLiteral("lumen.log*")}, QDir::Files).size();
}

} // namespace

// "Copy diagnostics" and the rolling log file.
class TestDiagnostics : public QObject
{
    Q_OBJECT

private slots:
    void reportHasEachSectionAndNoHomePath()
    {
        QTemporaryDir home;
        QTemporaryDir logs;
        QVERIFY(home.isValid() && logs.isValid());
        QVERIFY(writeLines(logs.filePath(QStringLiteral("lumen.log")), 700, QStringLiteral("operator line")));
        QVERIFY(writeLines(logs.filePath(QStringLiteral("lumen-render.log")), 3, QStringLiteral("render line")));
        // A warning that names a file under the home folder.
        QFile render(logs.filePath(QStringLiteral("lumen-render.log")));
        QVERIFY(render.open(QIODevice::Append));
        render.write(QStringLiteral("2026-12-14 10:00:01.000 [warning] default: cannot open %1/Music/a.mp4\n"
                                    "2026-12-14 10:00:02.000 [info] default: lumen-render 0.3.2 starting; graphics API Software platform offscreen\n")
                         .arg(home.path())
                         .toUtf8());
        render.close();

        Diagnostics::Options options;
        options.logDirectory = logs.path();
        options.targetDirectory = home.path();
        options.home = home.path();
        Diagnostics diagnostics(options);
        const QString report = diagnostics.report();
        for (const char *heading : {"Lumen", "System", "Graphics", "Screens", "Language", "Outputs", "Recent warnings and errors",
                                    "Log: lumen.log", "Log: lumen-render.log"})
            QVERIFY2(report.contains(QStringLiteral("== %1").arg(QLatin1String(heading))), heading);
        QVERIFY(report.contains(QStringLiteral("Version: ")));
        QVERIFY(report.contains(QStringLiteral("Qt: ")));
        QVERIFY(report.contains(QStringLiteral("CPU architecture: ")));
        QVERIFY(report.contains(QStringLiteral("Operator window graphics API: ")));
        QVERIFY(report.contains(QStringLiteral("graphics API Software")));
        // The last 500 lines only.
        QVERIFY(report.contains(QStringLiteral("operator line 700")));
        QVERIFY(report.contains(QStringLiteral("operator line 201")));
        QVERIFY(!report.contains(QStringLiteral("operator line 200\n")));
        // No home folder anywhere.
        QVERIFY(!report.contains(home.path()));
        QVERIFY(report.contains(QStringLiteral("cannot open ~/Music/a.mp4")));
        QVERIFY(QDir::homePath().size() < 2 || !Diagnostics().report().contains(QDir::homePath()));
    }

    void reportHasVideoDecodeGraphicsAndScaleFields()
    {
        QTemporaryDir logs;
        QVERIFY(logs.isValid());
        const auto reportWith = [&](const QString &line) {
            QFile render(logs.filePath(QStringLiteral("lumen-render.log")));
            if (!render.open(QIODevice::WriteOnly | QIODevice::Truncate))
                return QString();
            render.write(("2026-12-18 10:00:00.000 [info] default: " + line + "\n").toUtf8());
            render.close();
            Diagnostics::Options options;
            options.logDirectory = logs.path();
            options.targetDirectory = logs.path();
            Diagnostics diagnostics(options);
            return diagnostics.report();
        };
        // Nothing logged yet: the section is there, no warning.
        QString report = reportWith(QStringLiteral("lumen-render starting"));
        QVERIFY(!report.isEmpty());
        QVERIFY(report.contains(QStringLiteral("== Video ==")));
        QVERIFY(report.contains(QStringLiteral("Hardware decoder expected here: ")));
        QVERIFY(report.contains(QStringLiteral("no video has been shown yet")));
        QVERIFY(!report.contains(QStringLiteral("WARNING: video is being decoded in software")));
        QVERIFY(report.contains(QStringLiteral("GPU/RHI backend: ")));
        QVERIFY(report.contains(QStringLiteral("Display scale factors: ")));
        // Hardware.
        report = reportWith(QStringLiteral("video decode: hardware (frames arrive as GPU textures)"));
        QVERIFY(report.contains(QStringLiteral("decoded with the graphics card (hardware)")));
        QVERIFY(!report.contains(QStringLiteral("WARNING")));
        // Software: the plain-words warning.
        report = reportWith(QStringLiteral("video decode: software (frames are copied by the CPU)"));
        QVERIFY(report.contains(QStringLiteral("decoded in software")));
        QVERIFY(report.contains(QStringLiteral("WARNING: video is being decoded in software")));
        QCOMPARE(Diagnostics::videoDecodeFromLog(QStringLiteral("x\n[info] video decode: software (a)\n[info] video decode: hardware (b)")),
                 Diagnostics::VideoDecode::Hardware);
        QVERIFY(!Diagnostics::expectedHardwareDecoder().isEmpty());
        QVERIFY(!Diagnostics::rhiBackendName().isEmpty());
        QVERIFY(Diagnostics::scaleFactorsText().contains(QLatin1Char(':')));
    }

    void saveWritesTheFileAndCopiesThePath()
    {
        QTemporaryDir target;
        Diagnostics::Options options;
        options.targetDirectory = target.path();
        Diagnostics diagnostics(options);
        QVERIFY(diagnostics.save());
        QVERIFY(QFile::exists(diagnostics.savedPath()));
        QVERIFY(QFileInfo(diagnostics.savedPath()).fileName().startsWith(QStringLiteral("lumen-diagnostics-")));
        QCOMPARE(QGuiApplication::clipboard()->text(), diagnostics.savedPath());
        QVERIFY(diagnostics.status().contains(diagnostics.savedPath()));
        // An unwritable target says so instead of crashing.
        QFile blocker(target.filePath(QStringLiteral("file")));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        options.targetDirectory = blocker.fileName();
        Diagnostics bad(options);
        QVERIFY(!bad.save());
        QVERIFY(bad.savedPath().isEmpty());
        QVERIFY(!bad.status().isEmpty());
    }

    void logRotatesAtOneMegabyteKeepingFiveFiles()
    {
        QTemporaryDir dir;
        LogFile log(dir.path(), QStringLiteral("lumen.log"));
        const QString line(1000, QLatin1Char('x'));
        for (int i = 0; i < 1100; ++i)
            log.write(line);
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("lumen.log.1"))));
        QVERIFY(QFileInfo(dir.filePath(QStringLiteral("lumen.log"))).size() < 1024 * 1024);
        QVERIFY(QFileInfo(dir.filePath(QStringLiteral("lumen.log.1"))).size() <= 1024 * 1024);
        for (int i = 0; i < 9000; ++i)
            log.write(line);
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("lumen.log.4"))));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("lumen.log.5"))));
        QCOMPARE(logFileCount(dir.path()), 5);
    }

    void logToAnUnwritableFolderDoesNothing()
    {
        QTemporaryDir dir;
        QFile blocker(dir.filePath(QStringLiteral("file")));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        LogFile log(blocker.fileName() + QStringLiteral("/logs"), QStringLiteral("lumen.log"));
        log.write(QStringLiteral("nobody hears this"));
        QVERIFY(!QFile::exists(log.path()));
    }

    void theSettingsButtonSavesTheReport()
    {
        QTemporaryDir target;
        QVERIFY(target.isValid());
        lumen::test::OperatorHarness ui;
        ui.diagnosticsOptions.targetDirectory = target.path();
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));

        QVERIFY(ui.click("planMenuButton"));
        QTRY_VERIFY(ui.item("planUpdates"));
        QVERIFY(ui.click("planUpdates"));
        QTRY_VERIFY(ui.item("copyDiagnostics"));
        QVERIFY(QDir(target.path()).entryList({QStringLiteral("lumen-diagnostics-*.txt")}).isEmpty());
        QVERIFY(ui.click("copyDiagnostics"));
        const QStringList files = QDir(target.path()).entryList({QStringLiteral("lumen-diagnostics-*.txt")});
        QCOMPARE(files.size(), 1);
        const QString path = QDir::toNativeSeparators(target.filePath(files.first()));
        QCOMPARE(QGuiApplication::clipboard()->text(), path);
        QTRY_VERIFY(ui.item("diagnosticsStatus")->isVisible());
        QVERIFY(ui.item("diagnosticsStatus")->property("text").toString().contains(path));
    }

    void upgradeNoticeShowsOnceWithThePath()
    {
        lumen::test::OperatorHarness ui;
        ui.upgradeBackup = QStringLiteral("/data/backups/before-upgrade-7-2026-12-14.sqlite");
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        QTRY_VERIFY(ui.item("upgradeNotice")->isVisible());
        QVERIFY(ui.item("upgradeNoticeText")->property("text").toString().contains(ui.upgradeBackup));
        QVERIFY(ui.click("upgradeNoticeDismiss"));
        QTRY_VERIFY(!ui.item("upgradeNotice")->isVisible());
    }
};

int main(int argc, char *argv[])
{
    QStandardPaths::setTestModeEnabled(true);
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
    QGuiApplication::setApplicationName(QStringLiteral("tst_diagnostics"));
    TestDiagnostics test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_diagnostics.moc"
