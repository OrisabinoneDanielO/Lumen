#include "operatorcontroller.h"
#include "scripturecontroller.h"
#include "language.h"
#include "appearance.h"
#include "extrassettings.h"
#include "servicedata.h"
#include "themecontroller.h"
#include "deckimporter.h"
#include "diagnostics.h"
#include "preservicecheck.h"
#include "themes.h"
#include "editorcontroller.h"
#include "audioplayer.h"
#include "messagetemplates.h"
#include "sharing.h"
#include "sharedscreen.h"
#include "freesongs.h"
#include "cuecontroller.h"
#include "livecontrol.h"
#include "midiinput.h"
#include "oscserver.h"
#include "remoteserver.h"
#include "propscontroller.h"
#include "screensetup.h"
#include "updatechecker.h"
#include "projectorcontroller.h"
#include "stagecontroller.h"
#include "streamcontroller.h"
#include "timercontroller.h"
#include "windowplacement.h"

#include "lumen/core/buildinfo.h"
#include "lumen/core/logfile.h"
#include "lumen/core/data/database.h"
#include "lumen/core/render/protocol.h"
#include "lumen/core/render/renderlink.h"
#include "lumen/core/scripture/biblestore.h"
#include "lumen/core/show/outputbridge.h"
#include "lumen/core/show/showcontroller.h"
#include "lumen/core/show/textstyle.h"
#include "lumen/core/songs/songlibrary.h"

#include <QCommandLineParser>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QQuickWindow>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QScreen>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QSysInfo>
#include <QStandardPaths>
#include <QLocalServer>
#include <QLocalSocket>
#include <QWindow>
#include <QProcess>
#include <QTimer>
#include <QFile>
#include <QtQml/qqmlextensionplugin.h>

#include <cstdio>
#include <functional>
#include <memory>

Q_IMPORT_QML_PLUGIN(Lumen_UiPlugin)
Q_IMPORT_QML_PLUGIN(Lumen_SlidesPlugin)

using namespace lumen;
using namespace lumen::core;

// How long each step of starting up takes, for finding what makes a start
// slow on a church's computer: run with QT_LOGGING_RULES="lumen.startup=true".
Q_LOGGING_CATEGORY(lcStartup, "lumen.startup", QtWarningMsg)

namespace {

constexpr auto outputEnabledKey = "output/enabled"; // on by default since batch 12
constexpr auto stageEnabledKey = "stage/enabled";   // off by default (needs a screen)
constexpr auto stageLayoutKey = "stage/layout";
constexpr auto stageLayoutNameKey = "stage/layoutKey";     // 0.4: by name, as custom layouts come and go
constexpr auto stageCustomKey = "stage/customLayouts";
constexpr auto sharingEnabledKey = "sharing/enabled"; // off by default (batch 18)
constexpr auto remoteEnabledKey = "remote/enabled";   // batch 19, all off by default
constexpr auto remotePortKey = "remote/port";
constexpr auto oscEnabledKey = "osc/enabled";
constexpr auto oscPortKey = "osc/port";
constexpr auto midiEnabledKey = "midi/enabled";
constexpr auto midiMappingKey = "midi/mapping";
// Timecode cues (batch 20): off by default, they confused operators who
// only want slides and videos.
constexpr auto timecodeCuesKey = "experimental/timecodeCues";
constexpr auto streamEnabledKey = "stream/enabled";   // off by default
constexpr auto streamKeyFillKey = "stream/keyFill";
constexpr auto streamNdiKey = "stream/ndi";
constexpr auto streamNdiNameKey = "stream/ndiName";
constexpr auto streamLyricsKey = "stream/lyricsLowerThird"; // off by default
constexpr auto streamThemeKey = "stream/lyricsTheme";
constexpr auto streamBandColourKey = "stream/bandColour";
constexpr auto streamBandOpacityKey = "stream/bandOpacity";
constexpr auto streamTextSizeKey = "stream/textSize";
constexpr auto streamPositionKey = "stream/position";
constexpr auto streamReferenceKey = "stream/showReference";
constexpr auto experimentalNdiKey = "experimental/ndi"; // untested: off by default
// The slide editor: on by default since batch 16 (set to false to hide Edit).
constexpr auto editorKey = "editor/enabled"; // was "experimental/editor", still read
constexpr auto linesPerSlideKey = "songs/linesPerSlide"; // auto-split limit, 2 by default
constexpr auto languageKey = "ui/language";              // "fr", "es", ...; empty: the computer's
constexpr auto draftLanguagesKey = "experimental/draftLanguages"; // unfinished translations too
constexpr auto backupFolderKey = "backups/folder"; // default: "backups" beside the library

// The link to the render process and the bridge that feeds it the scene.
struct Output
{
    std::unique_ptr<render::RenderLink> link;
    std::unique_ptr<show::OutputBridge> bridge;
    bool fresh = false; // a new renderer (not one kept from before a UI restart)
};

// The stage display's renderer (batch 13): on the screen the screen setup
// gives it, else in a window. Returns its link, or null if it could not start.
std::unique_ptr<render::RenderLink> startStage(const QString &executable, const QString &audienceServer, int screen,
                                               const QStringList &extraArguments)
{
    render::RenderLink::Options options;
    options.serverName = (audienceServer.isEmpty() ? render::defaultServerName() : audienceServer) + QStringLiteral("-stage");
    options.executable = executable;
    options.arguments = QStringList{QStringLiteral("--stage"),
                                    screen >= 0 ? QStringLiteral("--screen=%1").arg(screen) : QStringLiteral("--windowed")}
                        + extraArguments;
    auto link = std::make_unique<render::RenderLink>(options);
    if (auto started = link->start(); !started.ok()) {
        qWarning("Stage display not started: %s", qPrintable(started.error().message));
        return nullptr;
    }
    return link;
}

// Starts the render process (or reconnects to one still showing after a UI
// crash) and feeds it the scene.
std::unique_ptr<Output> startOutput(show::ShowController &controller, const QString &serverName,
                                    const QString &executable, const QStringList &renderOptions)
{
    render::RenderLink::Options options;
    if (!serverName.isEmpty())
        options.serverName = serverName;
    options.executable = executable;
    options.arguments = renderOptions;

    auto output = std::make_unique<Output>();
    output->link = std::make_unique<render::RenderLink>(options);
    if (auto started = output->link->start(); !started.ok()) {
        qWarning("Output not started: %s", qPrintable(started.error().message));
        return nullptr;
    }
    output->bridge = std::make_unique<show::OutputBridge>(controller, *output->link);
    QObject::connect(output->bridge.get(), &show::OutputBridge::sendFailed, [](const QString &error) {
        qWarning("Output: %s", qPrintable(error));
    });

    auto onAir = output->bridge->attach();
    if (!onAir.ok()) {
        qWarning("Output not attached: %s", qPrintable(onAir.error().message));
        return nullptr;
    }
    // A fresh renderer starts black (the church's own logo goes up once it
    // is loaded, below). One that kept running while the UI restarted keeps
    // what it is showing.
    if (onAir.value().sequence == 0) {
        output->fresh = true;
        controller.setContent(show::Layer::Background, show::Content::fill(Qt::black));
    }
    return output;
}

// The library database, in the app's data folder. If it cannot be opened the
// app still runs, with an empty in-memory library.
std::unique_ptr<data::Database> openLibrary()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(folder);
    const QString path = QDir(folder).filePath(QStringLiteral("library.db"));
    // A restore chosen before the last restart replaces the library now,
    // before it is opened (batch 11).
    if (auto restored = app::Backups::applyPendingRestore(path); !restored.ok())
        qWarning("Backup not restored: %s", qPrintable(restored.error().message));
    else if (restored.value())
        qInfo("Library restored from a backup");
    auto db = data::Database::open(path);
    // A damaged library: keep it aside and start empty rather than fail
    // during a service; the backups are still there to restore.
    if (db.ok()) {
        if (auto intact = db.value()->isIntact(); intact.ok() && !intact.value()) {
            qWarning("The library is damaged; it was kept as library-damaged.db. Restore a backup from the plan menu.");
            db.value().reset();
            QFile::remove(QDir(folder).filePath(QStringLiteral("library-damaged.db")));
            QFile::rename(path, QDir(folder).filePath(QStringLiteral("library-damaged.db")));
            db = data::Database::open(path);
        }
    }
    if (db.ok())
        return std::move(db).value();
    qWarning("Library not opened: %s", qPrintable(db.error().message));
    auto memory = data::Database::open(data::Database::inMemory());
    if (!memory.ok()) {
        qCritical("No database available: %s", qPrintable(memory.error().message));
        return nullptr;
    }
    return std::move(memory).value();
}

// The Bibles built into the app: bibles.db beside the executable, in the
// install's share folder, or in a macOS bundle's Resources.
QString bundledBibles()
{
    const QDir appDir(QCoreApplication::applicationDirPath());
    for (const QString &candidate : {QStringLiteral("bibles.db"), QStringLiteral("../share/lumen/bibles.db"),
                                     QStringLiteral("../Resources/bibles.db"), QStringLiteral("../../../bibles.db")}) {
        if (QFileInfo::exists(appDir.filePath(candidate)))
            return appDir.filePath(candidate);
    }
    return {};
}

// --check-install: whether the operator window loaded, the bundled Bibles
// open, and the renderer starts and draws. Prints one line per check.
int checkInstallation(QQmlApplicationEngine &engine, scripture::BibleStore *bibles,
                      const std::function<render::RenderLink *()> &startOutput)
{
    int failures = 0;
    const auto report = [&failures](bool ok, const QString &what) {
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", qPrintable(what));
        std::fflush(stdout);
        if (!ok)
            ++failures;
    };
    report(!engine.rootObjects().isEmpty(), QStringLiteral("operator window loaded"));

    std::size_t translations = 0;
    if (bibles) {
        if (auto list = bibles->translations(); list.ok())
            translations = list.value().size();
    }
    report(translations > 0, QStringLiteral("bundled Bibles: %1 translations (%2)")
                                  .arg(translations)
                                  .arg(bundledBibles().isEmpty() ? QStringLiteral("bibles.db not found")
                                                                 : QDir::toNativeSeparators(bundledBibles())));

    const QString renderer = render::RenderLink::findExecutable();
    report(!renderer.isEmpty(), QStringLiteral("renderer: %1").arg(renderer.isEmpty() ? QStringLiteral("not found")
                                                                                      : QDir::toNativeSeparators(renderer)));
    render::RenderLink *link = renderer.isEmpty() ? nullptr : startOutput();
    report(link != nullptr, QStringLiteral("audience output started"));
    qint64 frames = 0;
    if (link) {
        QDeadlineTimer deadline(15000);
        while (frames == 0 && !deadline.hasExpired()) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
            if (auto status = link->request({{QStringLiteral("cmd"), QStringLiteral("status")}}, 2000); status.ok())
                frames = status.value().value(QStringLiteral("frames")).toInteger();
        }
        (void)link->quit();
    }
    report(frames > 0, QStringLiteral("audience output drew %1 frames").arg(frames));
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

} // namespace

int main(int argc, char *argv[])
{
    // Windows display scaling of 125% or 150% is used as it is, not rounded
    // to 100% or 200% (Qt 6's default; set here so it stays that way).
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QElapsedTimer startClock;
    startClock.start();
    const auto startupStep = [&startClock](const char *step) {
        qCInfo(lcStartup, "%6lld ms  %s", static_cast<long long>(startClock.elapsed()), step);
    };
    QGuiApplication app(argc, argv);
    startupStep("application created");
    QGuiApplication::setApplicationName(appName());
    QGuiApplication::setApplicationDisplayName(appName());
    QGuiApplication::setOrganizationName(organisationName());
    QGuiApplication::setApplicationVersion(version());
    show::registerOutputFonts(); // to fit text exactly as the output draws it

    QCommandLineParser parser;
    parser.setApplicationDescription(appName());
    parser.addHelpOption();
    parser.addVersionOption();
    // The output starts with the app (setting output/enabled, on by
    // default); --output starts it even when the setting is off.
    // --experimental-output is the name it had before batch 12.
    const QCommandLineOption outputOption(
        QStringList{QStringLiteral("output"), QStringLiteral("experimental-output")},
        QStringLiteral("Start the audience output (the default)."));
    const QCommandLineOption noOutputOption(QStringLiteral("no-output"),
                                            QStringLiteral("Do not start the audience output."));
    const QCommandLineOption renderServer(QStringLiteral("render-server"),
                                          QStringLiteral("Local socket name of the renderer."),
                                          QStringLiteral("name"));
    const QCommandLineOption renderExecutable(QStringLiteral("render-executable"),
                                              QStringLiteral("Path to lumen-render."),
                                              QStringLiteral("path"));
    const QCommandLineOption renderOption(QStringLiteral("render-option"),
                                          QStringLiteral("Extra argument for lumen-render (repeatable)."),
                                          QStringLiteral("argument"));
    // For automated checks (the offline test): quit normally after a while.
    const QCommandLineOption quitAfter(QStringLiteral("quit-after"),
                                       QStringLiteral("Quit after <ms> milliseconds (for tests)."),
                                       QStringLiteral("ms"));
    // For installers: checks the install works (window, Bibles, renderer and
    // a first output frame), prints what it found and exits.
    const QCommandLineOption logoOption(QStringLiteral("logo"),
                                        QStringLiteral("Use this picture or video as the Logo for this run (not kept)."),
                                        QStringLiteral("file"));
    const QCommandLineOption checkInstall(QStringLiteral("check-install"),
                                          QStringLiteral("Check that this installation works, then exit."));
    parser.addOptions({outputOption, noOutputOption, renderServer, renderExecutable, renderOption, quitAfter, checkInstall, logoOption});
    parser.process(app);
    const bool checking = parser.isSet(checkInstall);
    // A check uses Qt's test folders, never the user's library or settings.
    if (checking)
        QStandardPaths::setTestModeEnabled(true);
    // A rolling log in the app's data folder (lumen.log), for "Copy diagnostics".
    installLogFile(QStringLiteral("lumen.log"));
    // A check never connects to the output of a Lumen that is already running.
    const QString outputServer = checking && !parser.isSet(renderServer)
                                     ? QStringLiteral("lumen-check-%1").arg(QCoreApplication::applicationPid())
                                     : parser.value(renderServer);

    // One Lumen at a time (per output): a second start brings the running
    // window forward and quits, rather than share (and later close) the same
    // audience output.
    const QString instanceName = (outputServer.isEmpty() ? render::defaultServerName() : outputServer) + QStringLiteral("-ui");
    QLocalServer instance;
    if (!checking) {
        QLocalSocket running;
        running.connectToServer(instanceName);
        if (running.waitForConnected(300)) {
            running.write("show\n");
            running.flush();
            running.waitForBytesWritten(300);
            std::printf("Lumen Presenter is already running; its window was brought forward.\n");
            return EXIT_SUCCESS;
        }
        QLocalServer::removeServer(instanceName); // left by a crash
        if (!instance.listen(instanceName))
            qWarning("Single-instance check unavailable: %s", qPrintable(instance.errorString()));
    }

    const QSettings settings;
    show::ShowController show;
    auto library = openLibrary();
    if (!library)
        return EXIT_FAILURE;
    // Set when this start upgraded an older library (shown once, in the window).
    const QString upgradeBackup = library->upgradeBackup();
    if (!upgradeBackup.isEmpty())
        qInfo("Library upgraded; copy kept at %s", qPrintable(upgradeBackup));
    startupStep("library opened");

    if (auto themed = app::ensureDefaultThemes(*library); !themed.ok())
        qWarning("Default themes not set up: %s", qPrintable(themed.error().message));

    if (auto themed = app::ensureStreamTheme(*library); !themed.ok())
        qWarning("Stream lower third theme not set up: %s", qPrintable(themed.error().message));

    app::OperatorController controller(
        show, settings.value(QLatin1String(editorKey), settings.value(QStringLiteral("experimental/editor"), true)).toBool());
    songs::SongLibrary songLibrary(*library, settings.value(QLatin1String(linesPerSlideKey), 2).toInt());
    songLibrary.setOfficeConverter(app::DeckImporter::findLibreOffice()); // old Word .doc songs
    // Slide size "fit": what fits the song theme at a size the back of the
    // room reads (at least halfway between its smallest and largest text).
    songLibrary.setFitCheck([db = library.get()](const QStringList &lines) {
        const auto theme = app::defaultTheme(*db, data::ThemeTarget::Song);
        const show::TextStyle style = theme ? theme->style : show::TextStyle{};
        const show::Fit fit = show::fitText(lines.join(u'\n'), style, true);
        return fit.fits && fit.pixelSize >= (style.minSize + style.maxSize) / 2;
    });
    if (auto indexed = songLibrary.indexMissing(); !indexed.ok())
        qWarning("Song search index not updated: %s", qPrintable(indexed.error().message));
    // Once: songs from before the rule play the chorus after every verse
    // (unless their order was set by hand).
    if (settings.value(QStringLiteral("songs/chorusAfterVerse"), 0).toInt() < 1) {
        if (auto expanded = songLibrary.chorusAfterEveryVerseInDefaultOrders(); !expanded.ok())
            qWarning("Play orders not updated: %s", qPrintable(expanded.error().message));
        else if (library->path() != data::Database::inMemory())
            QSettings().setValue(QStringLiteral("songs/chorusAfterVerse"), 1);
    }
    startupStep("song index checked");
    controller.attachLibrary(*library, songLibrary);
    startupStep("song list loaded");

    // Backups (weekly by default, the newest 8 automatic ones kept) and the session saved every 30 s. An
    // in-memory library (the user's could not be opened) has neither.
    const QString dataFolder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    std::unique_ptr<app::Backups> backups;
    QTimer backupTimer;
    if (library->path() != data::Database::inMemory()) {
        backups = std::make_unique<app::Backups>(
            *library, settings.value(QLatin1String(backupFolderKey), QDir(dataFolder).filePath(QStringLiteral("backups"))).toString());
        backups->setInterval(app::Backups::intervalFromName(settings.value(QStringLiteral("backups/interval")).toString(),
                                                            app::Backups::Interval::Weekly));
        backups->setExtraFolder(settings.value(QStringLiteral("backups/extraFolder")).toString());
        backups->setIncludeMedia(settings.value(QStringLiteral("backups/includeMedia"), false).toBool());
        controller.attachBackups(*backups, library->path(), QDir(dataFolder).filePath(QStringLiteral("imported")));
        const auto backUpIfDue = [&backups, &controller] {
            if (auto made = backups->backUpIfDue(); !made.ok())
                qWarning("Scheduled backup failed: %s", qPrintable(made.error().message));
            else if (made.value())
                controller.refreshBackups();
        };
        backUpIfDue();
        backupTimer.setInterval(3600 * 1000); // checks hourly; backs up when the chosen interval has passed
        QObject::connect(&backupTimer, &QTimer::timeout, &app, backUpIfDue);
        backupTimer.start();
    }
    if (!controller.restoreSession()) {
        if (auto plan = app::loadLatestPlan(*library); plan.ok())
            controller.setPlan(plan.value());
        else
            qWarning("Plan not loaded: %s", qPrintable(plan.error().message));
        controller.refreshSavedPlans();
    }
    // Restoring a backup restarts the app, which puts the backup in place.
    QObject::connect(&controller, &app::OperatorController::restartRequested, &app, [&app, &controller] {
        controller.saveSession();
        QProcess::startDetached(QCoreApplication::applicationFilePath(), QCoreApplication::arguments().mid(1));
        app.quit();
    });

    // Scripture: the bundled Bibles (read-only) and any the user adds.
    std::unique_ptr<scripture::BibleStore> bundledBibleStore;
    if (const QString path = bundledBibles(); !path.isEmpty()) {
        if (auto store = scripture::BibleStore::open(path, true); store.ok())
            bundledBibleStore = std::move(store).value();
        else
            qWarning("Bundled Bibles not opened: %s", qPrintable(store.error().message));
    } else {
        qWarning("Bundled Bibles not found (bibles.db)");
    }
    std::unique_ptr<scripture::BibleStore> userBibleStore;
    {
        const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (auto store = scripture::BibleStore::open(QDir(folder).filePath(QStringLiteral("user-bibles.db")), false); store.ok())
            userBibleStore = std::move(store).value();
    }
    startupStep("Bibles opened");
    app::ScriptureController scriptureController(controller);
    scriptureController.setStores(bundledBibleStore.get(), userBibleStore.get());
    // The copyright line on scripture slides (public-domain Bibles may leave
    // it out), remembered.
    scriptureController.setShowCopyright(settings.value(QStringLiteral("scripture/showCopyright"), true).toBool());
    QObject::connect(&scriptureController, &app::ScriptureController::changed, &app, [&scriptureController] {
        if (QSettings().value(QStringLiteral("scripture/showCopyright"), true).toBool() != scriptureController.showCopyright())
            QSettings().setValue(QStringLiteral("scripture/showCopyright"), scriptureController.showCopyright());
    });
    app::ThemeController themeController(controller);
    app::TimerController timerController(controller, show);
    timerController.attach(*library);
    app::PropsController propsController(show);
    propsController.attach(*library);
    propsController.setTimers(&timerController);
    propsController.setPictureFolder(QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("props")));
    app::MessageTemplates messageTemplates(controller);
    messageTemplates.attach(*library);
    // The audio player strip: off unless audio/enabled is on (0.4).
    app::AudioPlayer audioPlayer;
    audioPlayer.attach(*library);
    app::EditorController editorController(controller);
    editorController.attach(*library, &songLibrary);

    // Sharing with other Lumen computers on the local network (batch 18):
    // off unless the operator turned it on (remembered).
    // The code is kept, so the other computer's stays right after a restart.
    app::Sharing::Options sharingOptions;
    sharingOptions.code = settings.value(QStringLiteral("sharing/code")).toString();
    app::Sharing sharing(*library, QSysInfo::machineHostName(),
                         QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("imported")),
                         sharingOptions);
    QObject::connect(&sharing, &app::Sharing::codeChanged, &app,
                     [](const QString &code) { QSettings().setValue(QStringLiteral("sharing/code"), code); });
    if (settings.value(QLatin1String(sharingEnabledKey), false).toBool())
        sharing.setEnabled(true);
    QObject::connect(&sharing, &app::Sharing::changed, &app, [&sharing] {
        QSettings().setValue(QLatin1String(sharingEnabledKey), sharing.enabled());
        QSettings().setValue(QStringLiteral("sharing/takesScreen"), sharing.takesScreen());
    });

    // Two operators, one screen (sharedscreen.h). Here: another computer may
    // send to this screen when allowed (off by default, remembered).
    app::ScreenHost screenHost(show, QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                                         .filePath(QStringLiteral("screen-files")));
    sharing.setTakesScreen(settings.value(QStringLiteral("sharing/takesScreen"), false).toBool());
    sharing.setScreenHandler([&screenHost](const QString &cmd, const QJsonObject &request, const QByteArray &payload) {
        return screenHost.handle(cmd, request, payload);
    });
    screenHost.setExtraState([&controller, &show] {
        if (!controller.liveVideo())
            return QJsonObject{};
        return QJsonObject{{"videoPosition",
                            QJsonObject{{"path", show.scene().layer(show::Layer::Media).content.videoPath},
                                        {"positionMs", qint64(controller.liveVideoPositionMs())},
                                        {"durationMs", qint64(controller.liveVideoDurationMs())},
                                        {"playing", controller.liveVideoPlaying()}}}};
    });
    // Its operator pauses or jumps along a video: this output does it.
    QObject::connect(&screenHost, &app::ScreenHost::videoControlRequested, &controller,
                     &app::OperatorController::videoControlRequested);
    // Or: this computer sends to another's screen.
    app::ScreenLink screenLink(show);
    QObject::connect(&screenLink, &app::ScreenLink::changed, &controller, [&] {
        controller.setRemoteScreen(screenLink.active() ? screenLink.target() : QString(), screenLink.active() ? screenLink.problem() : QString());
    });
    QObject::connect(&controller, &app::OperatorController::videoControlRequested, &screenLink, &app::ScreenLink::videoControl);
    QObject::connect(&screenLink, &app::ScreenLink::remoteStatus, &controller, &app::OperatorController::setOutputStatus);
    QObject::connect(&sharing, &app::Sharing::imported, &controller, &app::OperatorController::refreshLibrary);

    // Remote control (batch 19): the phone remote, OSC and MIDI, each off
    // until turned on (remembered), all through the same live commands.
    // Timecode cues (batch 20).
    app::CueController cueController(controller);
    cueController.attach(*library);

    app::LiveControl liveControl(controller);
    liveControl.setScripture(&scriptureController); // the phone remote can look up and show passages
    app::RemoteServer remote(liveControl, quint16(settings.value(QLatin1String(remotePortKey), 8180).toInt()));
    app::OscServer osc(liveControl, quint16(settings.value(QLatin1String(oscPortKey), 8000).toInt()));
    app::MidiInput midi(liveControl);
    midi.setMappingsJson(QJsonDocument::fromJson(settings.value(QLatin1String(midiMappingKey)).toByteArray()).array());
    // Its code is kept, so phones stay connected after a restart.
    remote.setKeptCode(settings.value(QStringLiteral("remote/code")).toString());
    QObject::connect(&remote, &app::RemoteServer::codeChanged, &app,
                     [](const QString &code) { QSettings().setValue(QStringLiteral("remote/code"), code); });
    remote.setEnabled(settings.value(QLatin1String(remoteEnabledKey), false).toBool());
    osc.setEnabled(settings.value(QLatin1String(oscEnabledKey), false).toBool());
    midi.setEnabled(settings.value(QLatin1String(midiEnabledKey), false).toBool());
    QObject::connect(&remote, &app::RemoteServer::changed, &app, [&remote] {
        QSettings().setValue(QLatin1String(remoteEnabledKey), remote.enabled());
    });
    QObject::connect(&osc, &app::OscServer::changed, &app, [&osc] {
        QSettings().setValue(QLatin1String(oscEnabledKey), osc.enabled());
    });
    QObject::connect(&midi, &app::MidiInput::changed, &app, [&midi] {
        QSettings().setValue(QLatin1String(midiEnabledKey), midi.enabled());
    });
    QObject::connect(&midi, &app::MidiInput::mappingsChanged, &app, [&midi] {
        QSettings().setValue(QLatin1String(midiMappingKey), QJsonDocument(midi.mappingsJson()).toJson(QJsonDocument::Compact));
    });
    themeController.attach(*library);

    // Media: thumbnails go beside the library.
    const QString thumbnailFolder =
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("thumbnails"));
    // Lumen's own copies of imported pictures, videos and audio.
    const QString mediaFolder =
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("media"));
    app::MediaLibrary mediaLibrary(*library, thumbnailFolder, mediaFolder);
    // Once: Lumen keeps its own copy of media imported before it did, so a
    // picture later deleted from where it came from still shows.
    if (settings.value(QStringLiteral("media/keptCopies"), 0).toInt() < 1 && library->path() != data::Database::inMemory()) {
        mediaLibrary.keepCopiesOfOlderMedia();
        QSettings().setValue(QStringLiteral("media/keptCopies"), 1);
    }
    controller.attachMedia(mediaLibrary);

    // Slide decks: one picture per slide, in a folder per deck.
    const QString slideFolder =
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("slides"));
    app::PresentationLibrary presentationLibrary(*library, slideFolder);
    controller.attachPresentations(presentationLibrary);
    startupStep("media and presentations listed");

    // Which screen shows what (the Screens setup): remembered for each set of
    // screens; a set seen for the first time opens the setup.
    app::ScreenSetup screenSetup;
    // Where the screen setup puts an output: fullscreen on its screen, or a
    // window when several screens are connected but none has the role.
    const auto screenArguments = [&screenSetup](int index) -> QStringList {
        if (index >= 0)
            return {QStringLiteral("--screen=%1").arg(index)};
        return screenSetup.count() > 1 ? QStringList{QStringLiteral("--windowed")} : QStringList{};
    };
    // The overscan margin of the screen an output is on (0 when windowed).
    const auto overscanCommand = [&screenSetup](int index) {
        return QJsonObject{{QStringLiteral("cmd"), QStringLiteral("overscan")},
                           {QStringLiteral("percent"), screenSetup.overscan(index)}};
    };
    const auto screenCommand = [&screenSetup](int index) {
        return index >= 0 ? QJsonObject{{QStringLiteral("cmd"), QStringLiteral("screen")}, {QStringLiteral("index"), index}}
                          : QJsonObject{{QStringLiteral("cmd"), QStringLiteral("screen")}, {QStringLiteral("windowed"), true}};
    };

    std::unique_ptr<Output> output;
    const auto turnOutputOn = [&] {
        if (output)
            return;
        // The setup's screen first, so a --render-option=--screen=N given by
        // hand still wins.
        output = startOutput(show, outputServer, parser.value(renderExecutable),
                             screenArguments(screenSetup.mainScreen()) + screenSetup.rendererArguments()
                                 + parser.values(renderOption));
        // A renderer that kept running from before may be on another screen.
        if (output && !parser.isSet(renderOption) && (screenSetup.mainScreen() >= 0 || screenSetup.count() > 1))
            (void)output->link->send(screenCommand(screenSetup.mainScreen()));
        if (output)
            (void)output->link->send(overscanCommand(screenSetup.mainScreen()));
        controller.setOutputConnected(output != nullptr);
        // The video Space would send next is opened ahead of time, so it
        // starts at once when it goes live.
        if (output) {
            QObject::connect(&controller, &app::OperatorController::previewVideoChanged, output->bridge.get(),
                             &show::OutputBridge::preload);
            // Pause, play and seek from the Live column.
            QObject::connect(&controller, &app::OperatorController::videoControlRequested, output->bridge.get(),
                             &show::OutputBridge::videoControl);
        }
    };
    const bool outputWanted = parser.isSet(noOutputOption) ? false
                              : parser.isSet(outputOption)  ? true
                              : settings.value(QLatin1String(outputEnabledKey), true).toBool();
    if (outputWanted)
        turnOutputOn();
    startupStep(output ? "output started" : "no output");
    // The Main light in the toolbar turns the output off and on (and is
    // remembered for the next start).
    QObject::connect(&controller, &app::OperatorController::outputToggleRequested, &app, [&](bool on) {
        if (on) {
            turnOutputOn();
        } else if (output) {
            (void)output->link->quit();
            output.reset();
            controller.setOutputConnected(false);
        }
        QSettings().setValue(QLatin1String(outputEnabledKey), on);
    });

    // Projector control (PJLink, 0.3.3). Turning projectors on when Lumen
    // starts and off when it closes are both off unless the operator asked.
    app::ProjectorController projectorController;
    if (projectorController.onAtStart())
        projectorController.startAll();
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [&projectorController] {
        if (projectorController.offAtClose())
            projectorController.shutdownAll();
    });

    // The stage display (batch 13): off by default; the Stage popover turns
    // it on and picks its layout.
    app::StageController stageController(controller, timerController);
    stageController.setLayout(settings.value(QLatin1String(stageLayoutKey), 0).toInt());
    stageController.setCustomLayoutsJson(settings.value(QLatin1String(stageCustomKey)).toByteArray());
    if (const QString key = settings.value(QLatin1String(stageLayoutNameKey)).toString(); !key.isEmpty())
        stageController.setLayoutKey(key);
    stageController.setShowChords(settings.value(QStringLiteral("stage/showChords"), false).toBool());
    QObject::connect(&stageController, &app::StageController::changed, &app, [&stageController] {
        QSettings().setValue(QLatin1String(stageLayoutKey), stageController.layout());
        QSettings().setValue(QLatin1String(stageLayoutNameKey), stageController.layoutKey());
        QSettings().setValue(QLatin1String("stage/showChords"), stageController.showChords());
    });
    QObject::connect(&stageController, &app::StageController::customLayoutsChanged, &app, [&stageController] {
        QSettings().setValue(QLatin1String(stageCustomKey), stageController.customLayoutsJson());
    });
    std::unique_ptr<render::RenderLink> stage;
    const auto turnStageOn = [&] {
        if (stage)
            return;
        stage = startStage(parser.value(renderExecutable), parser.value(renderServer), screenSetup.stageScreen(),
                           screenSetup.rendererArguments());
        if (stage) {
            (void)stage->send(screenCommand(screenSetup.stageScreen()));
            (void)stage->send(overscanCommand(screenSetup.stageScreen()));
            render::RenderLink *link = stage.get();
            stageController.setSender([link](const QJsonObject &state) {
                (void)link->send({{QStringLiteral("cmd"), QStringLiteral("stage")}, {QStringLiteral("stage"), state}});
            });
        }
        stageController.setConnected(stage != nullptr);
    };
    if (settings.value(QLatin1String(stageEnabledKey), false).toBool())
        turnStageOn();
    QObject::connect(&stageController, &app::StageController::toggleRequested, &app, [&](bool on) {
        if (on) {
            turnStageOn();
        } else if (stage) {
            stageController.setConnected(false);
            stageController.setSender({});
            (void)stage->quit();
            stage.reset();
        }
        QSettings().setValue(QLatin1String(stageEnabledKey), on);
    });

    // The stream output (batch 15): Slide and Props on transparency, as key
    // and fill and/or NDI, from a render process of its own that follows the
    // show (it never hands its scene back).
    app::StreamController streamController(settings.value(QLatin1String(experimentalNdiKey), false).toBool());
    streamController.setKeyFill(settings.value(QLatin1String(streamKeyFillKey), true).toBool());
    streamController.setNdi(settings.value(QLatin1String(streamNdiKey), false).toBool());
    streamController.setNdiName(settings.value(QLatin1String(streamNdiNameKey), QStringLiteral("Lumen Presenter")).toString());
    streamController.setBandColour(settings.value(QLatin1String(streamBandColourKey), QStringLiteral("#000000")).toString());
    streamController.setBandOpacity(settings.value(QLatin1String(streamBandOpacityKey), 60).toInt());
    streamController.setTextSize(settings.value(QLatin1String(streamTextSizeKey), 44).toInt());
    streamController.setPosition(settings.value(QLatin1String(streamPositionKey), QStringLiteral("bottom")).toString());
    streamController.setShowReference(settings.value(QLatin1String(streamReferenceKey), true).toBool());
    streamController.setThemeId(settings.value(QLatin1String(streamThemeKey)).toString());
    streamController.setLyricsLowerThird(settings.value(QLatin1String(streamLyricsKey), false).toBool());
    // The lower third themes to choose from, and the chosen one's look.
    const auto lyricsThemes = [&]() -> std::vector<app::ThemeView> {
        std::vector<app::ThemeView> found;
        if (auto all = app::listThemes(*library); all.ok()) {
            for (const auto &theme : all.value()) {
                if (theme.appliesTo == data::ThemeTarget::LowerThird)
                    found.push_back(theme);
            }
        }
        return found;
    };
    struct Stream
    {
        std::unique_ptr<render::RenderLink> link;
        std::unique_ptr<show::OutputBridge> bridge;
    };
    std::unique_ptr<Stream> stream;
    const auto stopStream = [&] {
        if (!stream)
            return;
        stream->bridge.reset();
        (void)stream->link->quit();
        stream.reset();
        streamController.setConnected(false);
    };
    // Tells the stream renderer how to show lyrics (live: no restart).
    const auto sendLyrics = [&] {
        QJsonObject style = app::builtInTheme(data::ThemeTarget::LowerThird).style.toJson();
        const auto themes = lyricsThemes();
        QVariantList names;
        const app::ThemeView *chosen = nullptr;
        for (const auto &theme : themes) {
            names << QVariantMap{{QStringLiteral("id"), theme.id}, {QStringLiteral("name"), theme.name}};
            if (theme.id == streamController.themeId() || (!chosen && theme.name == app::streamThemeName))
                chosen = &theme;
        }
        if (chosen)
            style = chosen->style.toJson();
        if (streamController.themes() != names)
            streamController.setThemes(names); // tells the popover; the same list does not repeat
        if (stream)
            (void)stream->link->request({{QStringLiteral("cmd"), QStringLiteral("lyrics")},
                                         {QStringLiteral("lyrics"), streamController.lyricsOptions(style)}});
    };
    const auto startStream = [&] {
        if (stream)
            return;
        render::RenderLink::Options options;
        options.serverName = (parser.value(renderServer).isEmpty() ? render::defaultServerName() : parser.value(renderServer))
                             + QStringLiteral("-stream");
        options.executable = parser.value(renderExecutable);
        options.arguments = streamController.renderArguments();
        const QList<QScreen *> screens = QGuiApplication::screens();
        QList<int> others;
        for (int i = 0; i < screens.size(); ++i) {
            if (screens.at(i) != QGuiApplication::primaryScreen())
                others << i;
        }
        // Key and fill go fullscreen on two spare screens if there are any
        // (after the audience output's and the stage's), else in windows.
        if (streamController.keyFill() && others.size() >= 4)
            options.arguments << QStringLiteral("--fill-screen=%1").arg(others.at(2)) << QStringLiteral("--key-screen=%1").arg(others.at(3));
        auto started = std::make_unique<Stream>();
        started->link = std::make_unique<render::RenderLink>(options);
        if (auto ok = started->link->start(); !ok.ok()) {
            streamController.setConnected(false, QObject::tr("The stream output did not start: %1").arg(ok.error().message));
            return;
        }
        started->bridge = std::make_unique<show::OutputBridge>(show, *started->link);
        started->bridge->follow();
        auto status = started->link->request({{QStringLiteral("cmd"), QStringLiteral("status")}});
        stream = std::move(started);
        sendLyrics();
        streamController.setConnected(true, status.ok() ? status.value().value(QStringLiteral("stream")).toString() : QString());
    };
    if (settings.value(QLatin1String(streamEnabledKey), false).toBool())
        startStream();
    QObject::connect(&streamController, &app::StreamController::toggleRequested, &app, [&](bool on) {
        on ? startStream() : stopStream();
        QSettings().setValue(QLatin1String(streamEnabledKey), on);
    });
    QObject::connect(&streamController, &app::StreamController::restartRequested, &app, [&] {
        stopStream();
        startStream();
    });
    QObject::connect(&streamController, &app::StreamController::changed, &app, [&] {
        QSettings stored;
        stored.setValue(QLatin1String(streamKeyFillKey), streamController.keyFill());
        stored.setValue(QLatin1String(streamNdiKey), streamController.ndi());
        stored.setValue(QLatin1String(streamNdiNameKey), streamController.ndiName());
    });
    QObject::connect(&streamController, &app::StreamController::lyricsChanged, &app, [&] {
        QSettings stored;
        stored.setValue(QLatin1String(streamLyricsKey), streamController.lyricsLowerThird());
        stored.setValue(QLatin1String(streamThemeKey), streamController.themeId());
        stored.setValue(QLatin1String(streamBandColourKey), streamController.bandColour());
        stored.setValue(QLatin1String(streamBandOpacityKey), streamController.bandOpacity());
        stored.setValue(QLatin1String(streamTextSizeKey), streamController.textSize());
        stored.setValue(QLatin1String(streamPositionKey), streamController.position());
        stored.setValue(QLatin1String(streamReferenceKey), streamController.showReference());
        sendLyrics();
    });
    sendLyrics(); // fills the theme list for the popover

    // The Screens setup: labels on every screen while it is open, and the
    // outputs follow the roles as they change.
    const auto showLabels = [&] {
        screenSetup.setRunning(output != nullptr, stage != nullptr);
        const bool open = screenSetup.isOpen();
        if (output) {
            (void)output->link->send({{QStringLiteral("cmd"), QStringLiteral("identify")},
                                      {QStringLiteral("identify"),
                                       open ? screenSetup.label(screenSetup.mainScreen()) : QJsonObject()}});
        }
        if (stage) {
            (void)stage->send({{QStringLiteral("cmd"), QStringLiteral("identify")},
                               {QStringLiteral("identify"),
                                open ? screenSetup.label(screenSetup.stageScreen()) : QJsonObject()}});
        }
    };
    int stageScreenBefore = screenSetup.stageScreen();
    QObject::connect(&screenSetup, &app::ScreenSetup::rolesChanged, &app, [&] {
        if (output) {
            (void)output->link->send(screenCommand(screenSetup.mainScreen()));
            (void)output->link->send(overscanCommand(screenSetup.mainScreen()));
        }
        const int stageScreen = screenSetup.stageScreen();
        if (stageScreen >= 0 && !stage) {
            // Giving a screen the stage role turns the stage display on.
            turnStageOn();
            QSettings().setValue(QLatin1String(stageEnabledKey), true);
        } else if (stageScreen >= 0 && stage) {
            (void)stage->send(screenCommand(stageScreen));
            (void)stage->send(overscanCommand(stageScreen));
        } else if (stageScreen < 0 && stageScreenBefore >= 0 && stage) {
            // Its screen was given to something else: the stage display goes off.
            stageController.setConnected(false);
            stageController.setSender({});
            (void)stage->quit();
            stage.reset();
            QSettings().setValue(QLatin1String(stageEnabledKey), false);
        }
        stageScreenBefore = stageScreen;
        showLabels();
    });
    QObject::connect(&screenSetup, &app::ScreenSetup::openChanged, &app, showLabels);
    // A new overscan margin: the output on that screen takes it at once.
    QObject::connect(&screenSetup, &app::ScreenSetup::overscanChanged, &app, [&](int index) {
        if (output && index == screenSetup.mainScreen())
            (void)output->link->send(overscanCommand(index));
        if (stage && index == screenSetup.stageScreen())
            (void)stage->send(overscanCommand(index));
    });
    QObject::connect(&controller, &app::OperatorController::stateChanged, &app, [&] {
        screenSetup.setRunning(output != nullptr, stage != nullptr);
    });
    QObject::connect(&stageController, &app::StageController::changed, &app, [&] {
        screenSetup.setRunning(output != nullptr, stage != nullptr);
    });
    // Through XWayland or not: the outputs start again to take it.
    QObject::connect(&screenSetup, &app::ScreenSetup::placementModeChanged, &app, [&] {
        if (output) {
            (void)output->link->quit();
            output.reset();
            turnOutputOn();
        }
        if (stage) {
            stageController.setConnected(false);
            stageController.setSender({});
            (void)stage->quit();
            stage.reset();
            turnStageOn();
        }
        showLabels();
    });
    // How the outputs are doing, asked once a second without ever waiting:
    // videos they could not play, and the screens they are really on.
    QString actualMain;
    QString actualStage;
    bool lostMain = false;
    bool lostStage = false;
    QTimer outputHealth;
    outputHealth.setInterval(1000);
    QObject::connect(&outputHealth, &QTimer::timeout, &app, [&] {
        if (output) {
            (void)output->link->ask({{QStringLiteral("cmd"), QStringLiteral("status")}}, [&](const QJsonObject &status) {
                controller.setOutputStatus(status);
                actualMain = status.value(QStringLiteral("screen")).toString();
                lostMain = status.value(QStringLiteral("screenLost")).toBool();
                screenSetup.setActualScreens(actualMain, actualStage);
                screenSetup.setLostScreens(lostMain, lostStage);
            });
        } else {
            actualMain.clear();
            lostMain = false;
            if (!screenLink.active()) // its status comes from the other screen
                controller.setOutputStatus({});
        }
        if (stage) {
            (void)stage->ask({{QStringLiteral("cmd"), QStringLiteral("status")}}, [&](const QJsonObject &status) {
                actualStage = status.value(QStringLiteral("screen")).toString();
                lostStage = status.value(QStringLiteral("screenLost")).toBool();
                screenSetup.setActualScreens(actualMain, actualStage);
                screenSetup.setLostScreens(lostMain, lostStage);
            });
        } else {
            actualStage.clear();
            lostStage = false;
        }
        screenSetup.setActualScreens(actualMain, actualStage);
        screenSetup.setLostScreens(lostMain, lostStage);
    });
    if (!checking)
        outputHealth.start();

    // A screen plugged in or out: a new set of screens opens the setup.
    const auto screensChanged = [&] {
        screenSetup.refresh();
        if (!checking && screenSetup.needsSetup())
            screenSetup.openSetup();
        showLabels();
    };
    QObject::connect(&app, &QGuiApplication::screenAdded, &app, screensChanged);
    QObject::connect(&app, &QGuiApplication::screenRemoved, &app, screensChanged);

    // A normal quit closes the outputs; a crash leaves them showing.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [&output, &stage, &stream] {
        if (stream)
            (void)stream->link->quit();
        if (stage)
            (void)stage->quit();
        if (output)
            (void)output->link->quit();
    });

    // Optional update checks: none unless the operator turned on "Check when
    // Lumen starts" (then once, a little after starting) or checks by hand.
    app::UpdateChecker updates;
    if (!checking && updates.automatic())
        QTimer::singleShot(10000, &updates, &app::UpdateChecker::check);

    // The window's language: the operator's choice, else the computer's if
    // Lumen has it (before the window loads, so it opens in it).
    app::Language language(settings.value(QLatin1String(draftLanguagesKey), false).toBool());
    language.choose(language.startLanguage(settings.value(QLatin1String(languageKey)).toString()));
    QObject::connect(&language, &app::Language::changed, &app, [&language, &controller, &stageController] {
        QSettings().setValue(QLatin1String(languageKey), language.current());
        controller.refreshTexts(); // words made in C++ (menus, messages)
        stageController.retranslate();
    });

    // System, Light or Dark (Plan > Appearance); saved as it changes.
    app::Appearance appearance;

    // Plan > Settings (Show advanced options), and the Extras page on the very
    // first launch: not in checks or short test runs, and not for a library
    // that already has the free songs (it has been used before).
    app::ExtrasSettings extras;
    extras.setFirstStartAllowed(!checking && !parser.isSet(quitAfter) && library->path() != data::Database::inMemory()
                                && settings.value(QStringLiteral("songs/freeCollection"), 0).toInt() == 0);
    QObject::connect(&extras, &app::ExtrasSettings::extrasChosen, &app, [&](bool bibles, bool samples, bool stage) {
        if (samples) {
            if (const auto added = app::addSampleThemes(*library); !added.ok())
                qWarning("Sample themes not added: %s", qPrintable(added.error().message));
            if (const auto added = app::addFreeSongs(*library, songLibrary, app::builtInFreeSongs()); !added.ok())
                qWarning("Free songs not added: %s", qPrintable(added.error().message));
            themeController.refresh();
            controller.refreshLibrary();
        }
        if (stage && !stageController.connected()) {
            turnStageOn();
            QSettings().setValue(QLatin1String(stageEnabledKey), true);
        }
        if (bibles)
            controller.scriptureRequested(); // the Scripture window, where a Bible can be added
    });

    app::Diagnostics::Options diagnosticsOptions;
    diagnosticsOptions.language = [&language] { return language.current(); };
    app::Diagnostics diagnostics(diagnosticsOptions);

    // "Check before the service" (Plan menu): reads the live state when run.
    app::PreServiceCheck::Inputs checkInputs;
    checkInputs.items = [&controller] { return controller.planItems(); };
    checkInputs.outputs = [&] {
        const auto make = [&](const QString &name, bool on, int screen, bool lost) {
            app::PreServiceCheck::Output o;
            o.name = name;
            o.on = on;
            o.screen = screen;
            o.lost = lost;
            o.onOperatorScreen = screen >= 0 && screen == screenSetup.operatorScreen();
            return o;
        };
        QList<app::PreServiceCheck::Output> outputs;
        outputs << make(QStringLiteral("Main"), output != nullptr, screenSetup.mainScreen(), lostMain);
        outputs << make(QStringLiteral("Stage"), stage != nullptr, screenSetup.stageScreen(), lostStage);
        app::PreServiceCheck::Output streamOutput;
        streamOutput.name = QStringLiteral("Stream");
        streamOutput.on = stream != nullptr;
        streamOutput.needsScreen = false;
        outputs << streamOutput;
        return outputs;
    };
    checkInputs.libraryFolder = [&library] {
        return library->path() == data::Database::inMemory() ? QString() : QFileInfo(library->path()).absolutePath();
    };
    checkInputs.videoDecode = [&diagnostics] { return diagnostics.lastVideoDecode(); };
    checkInputs.backupsAvailable = [&controller] { return controller.backupsAvailable(); };
    checkInputs.lastBackup = [&backups] {
        if (!backups)
            return QDateTime();
        const auto entries = backups->list();
        return entries.empty() ? QDateTime() : entries.front().made;
    };
    checkInputs.renderState = [&output] {
        if (!output)
            return -1;
        return output->link->request({{QStringLiteral("cmd"), QStringLiteral("status")}}, 1500).ok() ? 1 : 0;
    };
    app::PreServiceCheck preServiceCheck(checkInputs);

    QQmlApplicationEngine engine;
    language.setEngine(&engine);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(EXIT_FAILURE); }, Qt::QueuedConnection);
    engine.setInitialProperties({{QStringLiteral("controller"), QVariant::fromValue<QObject *>(&controller)},
                                 {QStringLiteral("scripture"), QVariant::fromValue<QObject *>(&scriptureController)},
                                 {QStringLiteral("themes"), QVariant::fromValue<QObject *>(&themeController)},
                                 {QStringLiteral("timerController"), QVariant::fromValue<QObject *>(&timerController)},
                                 {QStringLiteral("stageController"), QVariant::fromValue<QObject *>(&stageController)},
                                 {QStringLiteral("projectorController"), QVariant::fromValue<QObject *>(&projectorController)},
                                 {QStringLiteral("propsController"), QVariant::fromValue<QObject *>(&propsController)},
                                 {QStringLiteral("messageTemplates"), QVariant::fromValue<QObject *>(&messageTemplates)},
                                 {QStringLiteral("audioPlayer"), QVariant::fromValue<QObject *>(&audioPlayer)},
                                 {QStringLiteral("streamController"), QVariant::fromValue<QObject *>(&streamController)},
                                 {QStringLiteral("editorController"), QVariant::fromValue<QObject *>(&editorController)},
                                 {QStringLiteral("sharing"), QVariant::fromValue<QObject *>(&sharing)},
                                 {QStringLiteral("screenLink"), QVariant::fromValue<QObject *>(&screenLink)},
                                 {QStringLiteral("remote"), QVariant::fromValue<QObject *>(&remote)},
                                 {QStringLiteral("osc"), QVariant::fromValue<QObject *>(&osc)},
                                 {QStringLiteral("midi"), QVariant::fromValue<QObject *>(&midi)},
                                 // Timecode cues: kept, but out of the way unless turned on.
                                 {QStringLiteral("cues"), settings.value(QLatin1String(timecodeCuesKey), false).toBool()
                                                              ? QVariant::fromValue<QObject *>(&cueController)
                                                              : QVariant::fromValue<QObject *>(nullptr)},
                                 {QStringLiteral("screenSetup"), QVariant::fromValue<QObject *>(&screenSetup)},
                                 {QStringLiteral("updates"), QVariant::fromValue<QObject *>(&updates)},
                                 {QStringLiteral("diagnostics"), QVariant::fromValue<QObject *>(&diagnostics)},
                                 {QStringLiteral("preServiceCheck"), QVariant::fromValue<QObject *>(&preServiceCheck)},
                                 {QStringLiteral("language"), QVariant::fromValue<QObject *>(&language)},
                                 {QStringLiteral("upgradeBackup"), QDir::toNativeSeparators(upgradeBackup)},
                                 {QStringLiteral("extras"), QVariant::fromValue<QObject *>(&extras)},
                                 {QStringLiteral("appearance"), QVariant::fromValue<QObject *>(&appearance)}});
    startupStep("starting the window");
    engine.loadFromModule("Lumen.Ui", "Main");
    startupStep("window loaded");
    if (lcStartup().isInfoEnabled() && !engine.rootObjects().isEmpty()) {
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first())) {
            QObject::connect(window, &QQuickWindow::frameSwapped, &app, [startupStep] { startupStep("first frame shown"); },
                             Qt::SingleShotConnection);
        }
    }
    // Inside the screen's usable area (not under the taskbar), where it was
    // last time, or maximized on a screen too small for its default size.
    if (!engine.rootObjects().isEmpty())
        app::placeWindow(qobject_cast<QWindow *>(engine.rootObjects().first()), settings);

    // Another start of Lumen asked for this window.
    QObject::connect(&instance, &QLocalServer::newConnection, &app, [&] {
        while (QLocalSocket *other = instance.nextPendingConnection()) {
            QObject::connect(other, &QLocalSocket::disconnected, other, &QObject::deleteLater);
            if (auto *window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QWindow *>(engine.rootObjects().first())) {
                window->show();
                window->raise();
                window->requestActivate();
            }
        }
    });

    // Screens seen for the first time: ask which is which.
    if (!checking && screenSetup.needsSetup())
        screenSetup.openSetup();

    if (checking)
        return checkInstallation(engine, bundledBibleStore.get(), [&]() -> render::RenderLink * {
            turnOutputOn();
            return output ? output->link.get() : nullptr;
        });

    // A printout (Plan > Print) opens in the system's viewer, to print.
    QObject::connect(&controller, &app::OperatorController::openFileRequested, &app,
                     [](const QUrl &file) { QDesktopServices::openUrl(file); });

    // The Logo (F6): a picture or video the operator chose, kept.
    controller.setLogoMedia(parser.isSet(logoOption) ? parser.value(logoOption)
                                                     : settings.value(QStringLiteral("show/logoMedia")).toString());
    QObject::connect(&controller, &app::OperatorController::logoMediaChanged, &app,
                     [](const QString &path) { QSettings().setValue(QStringLiteral("show/logoMedia"), path); });
    // A new output starts on the church's own logo, if it has one (F6
    // takes it off); else it stays black.
    if (output && output->fresh && !controller.logoMedia().isEmpty())
        show.setLogo(true);

    // The free songs (songs/README.md): added to the library once for each
    // version of the collection, a moment after the window is up (about
    // three seconds; songs already there are left alone). Not in short test
    // runs.
    const int freeSongsVersion = app::builtInFreeSongsVersion();
    if (!parser.isSet(quitAfter) && settings.value(QStringLiteral("songs/freeCollection"), 0).toInt() < freeSongsVersion) {
        QTimer::singleShot(1500, &app, [&, freeSongsVersion] {
            const auto added = app::addFreeSongs(*library, songLibrary, app::builtInFreeSongs());
            if (!added.ok()) {
                qWarning("Free songs not added: %s", qPrintable(added.error().message));
                return;
            }
            QSettings().setValue(QStringLiteral("songs/freeCollection"), freeSongsVersion);
            controller.refreshLibrary();
            qInfo("Free songs added to the library: %d", added.value());
        });
    }

    if (parser.isSet(quitAfter))
        QTimer::singleShot(parser.value(quitAfter).toInt(), &app, &QCoreApplication::quit);
    return QGuiApplication::exec();
}
