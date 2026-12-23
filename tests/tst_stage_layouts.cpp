#include "operatorharness.h"
#include "outputwindow.h"
#include "rendercheck.h"
#include "screensetup.h"
#include "stagecontroller.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>

using namespace lumen;
using namespace lumen::app;

// 0.4: custom stage layouts (which elements show, and where) and screen sets
// (the outputs' screens saved under a name and recalled in one click), on
// three virtual screens.
namespace {

const char *const screensFile = "lumen-stage-layouts-screens.json";

void writeScreens()
{
    QFile config(QString::fromLatin1(screensFile));
    if (!config.open(QIODevice::WriteOnly | QIODevice::Truncate))
        qFatal("cannot write %s", screensFile);
    config.write(R"({"screens": [
        {"name": "Laptop", "x": 0, "y": 0, "width": 1440, "height": 900, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1},
        {"name": "Projector", "x": 1440, "y": 0, "width": 1920, "height": 1080, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1},
        {"name": "Stage TV", "x": 3360, "y": 0, "width": 1280, "height": 720, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1}
    ]})");
}

void forget()
{
    QSettings().remove(QStringLiteral("screens/setups"));
    QSettings().remove(QStringLiteral("screens/sets"));
}

QStringList ids(const QJsonArray &elements)
{
    QStringList out;
    for (const QJsonValue &e : elements)
        out << e.toObject().value("id").toString();
    return out;
}

QJsonObject fullState(const QJsonArray &elements)
{
    return QJsonObject{
        {"layout", "custom"},
        {"elements", elements},
        {"item", "Amazing Grace"},
        {"now", "'Twas grace that taught my heart to fear"},
        {"next", "How precious did that grace appear"},
        {"notes", "Capo 2"},
        {"message", "Repeat the last verse"},
        {"timer", QJsonObject{{"label", "Service timer"},
                              {"spec", QJsonObject{{"mode", "countdown"}, {"endsAtMs", qint64(1) << 41}}}}},
    };
}

} // namespace

class TestStageLayouts : public QObject
{
    Q_OBJECT

private slots:
    void init() { forget(); }
    void cleanupTestCase() { forget(); }

    void presetsRoundTrip()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.stage->setConnected(true);
        QList<QJsonObject> sent;
        ui.stage->setSender([&sent](const QJsonObject &state) { sent << state; });

        // The old layouts are still drawn by the renderer, with no elements.
        QCOMPARE(sent.last().value("layout").toString(), QStringLiteral("default"));
        QVERIFY(!sent.last().contains("elements"));

        for (const QString &key : {QStringLiteral("speaker"), QStringLiteral("band"), QStringLiteral("notes")}) {
            ui.stage->setLayoutKey(key);
            QCOMPARE(ui.stage->layoutKey(), key);
            QCOMPARE(sent.last().value("layout").toString(), QStringLiteral("custom"));
            const QJsonArray elements = sent.last().value("elements").toArray();
            QVERIFY(elements.size() >= 3);
            for (const QJsonValue &e : elements) { // every box is on the screen
                const QJsonObject o = e.toObject();
                QVERIFY(o.value("x").toInt() >= 0 && o.value("y").toInt() >= 0);
                QVERIFY(o.value("x").toInt() + o.value("w").toInt() <= 100);
                QVERIFY(o.value("y").toInt() + o.value("h").toInt() <= 100);
            }
        }
        QVERIFY(ids(sent.last().value("elements").toArray()).contains("notes"));
        ui.stage->setLayoutKey(QStringLiteral("lyrics"));
        QCOMPARE(sent.last().value("layout").toString(), QStringLiteral("lyrics"));
        ui.stage->setLayoutKey(QStringLiteral("nonsense")); // ignored
        QCOMPARE(ui.stage->layoutKey(), QStringLiteral("lyrics"));
    }

    void customLayoutSavesAndLoads()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QList<QJsonObject> sent;
        ui.stage->setConnected(true);
        ui.stage->setSender([&sent](const QJsonObject &state) { sent << state; });

        ui.stage->setLayoutKey(QStringLiteral("speaker"));
        ui.stage->startDraft();
        QCOMPARE(ui.stage->draft()->property("count").toInt(), 7); // 0.4.1: the Chords element joined the six
        ui.stage->setDraftShown(QStringLiteral("clock"), false);
        ui.stage->setDraftShown(QStringLiteral("next"), true);
        ui.stage->setDraftPlace(QStringLiteral("next"), 60, 50, 50, 60); // too big: kept on the screen
        QVERIFY(!ui.stage->saveDraft(QString()));                         // a name is needed
        QVERIFY(ui.stage->saveDraft(QStringLiteral("  Pastor  ")));
        QCOMPARE(ui.stage->layoutKey(), QStringLiteral("custom:Pastor"));
        QVERIFY(ui.stage->layoutIsCustom());
        const QJsonArray saved = sent.last().value("elements").toArray();
        QVERIFY(!ids(saved).contains("clock"));
        QVERIFY(ids(saved).contains("next") && ids(saved).contains("timer"));
        for (const QJsonValue &e : saved) {
            const QJsonObject o = e.toObject();
            QVERIFY(o.value("x").toInt() + o.value("w").toInt() <= 100);
            QVERIFY(o.value("y").toInt() + o.value("h").toInt() <= 100);
        }

        // Nothing shown is not a layout.
        ui.stage->startDraft();
        for (const QString &id : app::StageController::elementIds())
            ui.stage->setDraftShown(id, false);
        QVERIFY(!ui.stage->saveDraft(QStringLiteral("Empty")));

        // Another run of the app: the layouts come back from the settings.
        const QByteArray json = ui.stage->customLayoutsJson();
        app::StageController again(*ui.controller, *ui.timers);
        again.setCustomLayoutsJson(json);
        again.setLayoutKey(QStringLiteral("custom:Pastor"));
        QCOMPARE(again.layoutKey(), QStringLiteral("custom:Pastor"));
        QCOMPARE(again.state().value("elements").toArray(), saved);
        // Garbage is ignored.
        again.setCustomLayoutsJson("[{\"name\":\"X\",\"elements\":[{\"id\":\"bogus\"}]}, 7]");
        QCOMPARE(again.layoutKey(), QStringLiteral("default"));

        // Built-in layouts cannot be deleted; a custom one can.
        QVERIFY(!ui.stage->deleteLayout(0));
        QVERIFY(ui.stage->deleteLayout(ui.stage->layout()));
        QCOMPARE(ui.stage->layoutKey(), QStringLiteral("default"));
        QCOMPARE(sent.last().value("layout").toString(), QStringLiteral("default"));
        QVERIFY(ui.stage->customLayoutsJson() == "[]");
    }

    void stageDrawsOnlyTheChosenElements()
    {
        render::OutputWindow stage(render::OutputWindow::Kind::Stage);
        QVERIFY(stage.create());
        stage.place(QGuiApplication::primaryScreen(), false, QSize(1280, 720));
        QVERIFY(QTest::qWaitForWindowExposed(stage.window()));
        stage.setManualClock(true);
        stage.setWallClock(QDateTime(QDate::currentDate(), QTime(10, 15)).toMSecsSinceEpoch());

        const auto element = [](const QString &id, int x, int y, int w, int h) {
            return QJsonObject{{"id", id}, {"x", x}, {"y", y}, {"w", w}, {"h", h}};
        };
        stage.setStage(fullState({element("now", 5, 10, 90, 50), element("clock", 70, 2, 25, 10)}));
        QVariantMap texts = stage.visibleTexts("stage");
        QVERIFY(texts.value("stageNow").toString().startsWith(QStringLiteral("'Twas grace")));
        QVERIFY(texts.contains("stageClock"));
        // The state has a next slide, notes, a message and a timer; none were chosen.
        for (const char *absent : {"stageNext", "stageNotes", "stageMessage", "stageTimer", "stageGroup", "stageItem"})
            QVERIFY2(!texts.contains(QString::fromLatin1(absent)), absent);
        QImage frame = stage.grab();
        QVERIFY(test::pixelsBrighterThan(frame, 200) > 500);
        // No message bar where the Default layout has it.
        QVERIFY(!test::near(test::colourAt(frame, 0.5, 0.93), QColor(0x3A, 0x2A, 0x1E), 12));

        // Choosing others shows them, where the operator put them.
        stage.setStage(fullState({element("next", 0, 0, 50, 40), element("message", 0, 80, 100, 15),
                                  element("timer", 60, 0, 40, 30), element("notes", 0, 45, 100, 30)}));
        texts = stage.visibleTexts("stage");
        QVERIFY(texts.contains("stageNext") && texts.contains("stageMessage") && texts.contains("stageTimer")
                && texts.contains("stageNotes"));
        QVERIFY(!texts.contains("stageNow") && !texts.contains("stageClock"));

        // An element with nothing to show (no message) draws nothing.
        QJsonObject quiet = fullState({element("message", 0, 80, 100, 15)});
        quiet.remove("message");
        stage.setStage(quiet);
        QVERIFY(!stage.visibleTexts("stage").contains("stageMessage"));
    }

    void screenSetSavesAndRecallsWithAMissingScreen()
    {
        ScreenSetup setup;
        QCOMPARE(setup.count(), 3);
        QVERIFY(setup.setNames().isEmpty());
        QVERIFY(!setup.recallSet(QStringLiteral("Sunday"))); // unknown
        QVERIFY(!setup.saveSet(QStringLiteral("  ")));

        // Sunday: the projector (2) is main, the TV (3) the stage.
        setup.setRole(1, QStringLiteral("main"));
        setup.setRole(2, QStringLiteral("stage"));
        QVERIFY(setup.saveSet(QStringLiteral("Sunday")));
        // Midweek: no stage, the TV is main.
        setup.setRole(2, QStringLiteral("main"));
        setup.setRole(1, QStringLiteral("none"));
        QCOMPARE(setup.mainScreen(), 2);
        QCOMPARE(setup.stageScreen(), -1);
        QVERIFY(setup.saveSet(QStringLiteral("Midweek")));
        QCOMPARE(setup.setNames(), QStringList({QStringLiteral("Midweek"), QStringLiteral("Sunday")}));

        // One click each way.
        QVERIFY(setup.recallSet(QStringLiteral("Sunday")));
        QCOMPARE(setup.mainScreen(), 1);
        QCOMPARE(setup.stageScreen(), 2);
        QVERIFY(setup.setMessage().isEmpty());
        QVERIFY(setup.recallSet(QStringLiteral("Midweek")));
        QCOMPARE(setup.mainScreen(), 2);
        QCOMPARE(setup.stageScreen(), -1);
        // Remembered for the next start, like the setup's own choices.
        ScreenSetup restarted;
        QCOMPARE(restarted.mainScreen(), 2);

        // The set is kept in the settings; the stage TV of "Sunday" is now one
        // that is not connected.
        QSettings settings;
        QJsonObject sets = QJsonDocument::fromJson(settings.value("screens/sets").toByteArray()).object();
        QJsonObject sunday = sets.value("Sunday").toObject();
        sunday.insert("stage", QJsonObject{{"key", "HDMI-9|Chapel TV||1920x1080"}, {"name", "Chapel TV"}});
        sets.insert("Sunday", sunday);
        settings.setValue("screens/sets", QJsonDocument(sets).toJson(QJsonDocument::Compact));

        QSignalSpy sets2(&setup, &ScreenSetup::setsChanged);
        QVERIFY(setup.recallSet(QStringLiteral("Sunday")));
        QCOMPARE(setup.mainScreen(), 1);          // the projector is back as main
        QCOMPARE(setup.stageScreen(), -1);        // the missing screen: left as it was (none)
        QVERIFY(setup.setMessage().contains(QStringLiteral("Chapel TV")));
        QVERIFY(!sets2.isEmpty());

        // Gone when deleted.
        setup.deleteSet(QStringLiteral("Sunday"));
        QCOMPARE(setup.setNames(), QStringList({QStringLiteral("Midweek")}));
        QVERIFY(!setup.recallSet(QStringLiteral("Sunday")));
    }
};

int main(int argc, char *argv[])
{
    writeScreens();
    // A relative path: Qt splits platform options at ':' (Windows drive letters).
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen:configfile=") + screensFile);
    QStandardPaths::setTestModeEnabled(true);
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
    QGuiApplication::setApplicationName(QStringLiteral("tst_stage_layouts"));
    TestStageLayouts test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_stage_layouts.moc"
