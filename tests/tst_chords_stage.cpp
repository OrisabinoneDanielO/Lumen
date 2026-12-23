#include "operatorharness.h"
#include "outputwindow.h"
#include "rendercheck.h"
#include "stagecontroller.h"

#include "lumen/core/data/database.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

using namespace lumen;
using namespace lumen::app;
using core::show::Layer;

// Chords for the band: on the stage display only, transposed and capoed per
// song, never on the main or stream outputs.
namespace {

// Amazing Grace in the sample service: its slides 2 (live) and 3 (next).
void giveChords(test::OperatorHarness &ui)
{
    ui.controller->selectItem(2);
    QVERIFY(ui.controller->editSlideText(2, QStringLiteral("[G]Twas grace that [C]taught my heart to [G]fear")));
    QVERIFY(ui.controller->editSlideText(3, QStringLiteral("And [D]grace my [G]fears relieved")));
}

QJsonObject chordState(bool on)
{
    return QJsonObject{
        {"layout", "default"},
        {"chordsOn", on},
        {"now", "Amazing grace how sweet"},
        {"next", "That saved a wretch"},
        {"nowChordLines", QJsonArray{QJsonObject{{"text", "Amazing grace how sweet"},
                                                 {"chords", QJsonArray{QJsonObject{{"at", 0}, {"name", "G"}},
                                                                       QJsonObject{{"at", 8}, {"name", "C"}}}}}}},
        {"nextChordLines", QJsonArray{QJsonObject{{"text", "That saved a wretch"},
                                                  {"chords", QJsonArray{QJsonObject{{"at", 5}, {"name", "D"}}}}}}},
    };
}

int amberPixels(const QImage &frame)
{
    int n = 0;
    for (int y = 0; y < frame.height(); ++y)
        for (int x = 0; x < frame.width(); ++x) {
            const QColor c = frame.pixelColor(x, y);
            n += c.red() > 200 && c.green() > 150 && c.green() < 220 && c.blue() > 90 && c.blue() < 180 ? 1 : 0;
        }
    return n;
}

} // namespace

class TestChordsStage : public QObject
{
    Q_OBJECT

private slots:
    void offByDefaultThenAboveTheWords()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QList<QJsonObject> sent;
        ui.stage->setSender([&sent](const QJsonObject &state) { sent << state; });
        ui.stage->setConnected(true);
        QVERIFY(!ui.stage->showChords());
        giveChords(ui);
        QVERIFY(ui.controller->goLive(2));

        // Off: the lines are not sent for drawing.
        QVERIFY(!sent.last().value("chordsOn").toBool());
        QVERIFY(!sent.last().contains("nowChordLines"));
        QCOMPARE(sent.last().value("now").toString(), QStringLiteral("Twas grace that taught my heart to fear"));

        ui.stage->setShowChords(true);
        const QJsonObject state = sent.last();
        QVERIFY(state.value("chordsOn").toBool());
        const QJsonObject line = state.value("nowChordLines").toArray().first().toObject();
        QCOMPARE(line.value("text").toString(), QStringLiteral("Twas grace that taught my heart to fear"));
        const QJsonArray chords = line.value("chords").toArray();
        QCOMPARE(chords.size(), 3);
        QCOMPARE(chords[1].toObject().value("name").toString(), QStringLiteral("C"));
        QCOMPARE(chords[1].toObject().value("at").toInt(), 16); // before "taught"
        QCOMPARE(state.value("nextChordLines").toArray().first().toObject().value("chords").toArray().size(), 2);

        // The audience: only the words, on every layer.
        const auto &content = ui.show.scene().layer(Layer::Slide).content;
        QCOMPARE(content.text, QStringLiteral("Twas grace that taught my heart to fear"));
        QVERIFY(!content.text.contains(u'['));
        ui.stage->setShowChords(false);
        QVERIFY(!sent.last().contains("nowChordLines"));
    }

    void bandPresetShowsChords()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QList<QJsonObject> sent;
        ui.stage->setSender([&sent](const QJsonObject &state) { sent << state; });
        ui.stage->setConnected(true);
        giveChords(ui);
        QVERIFY(ui.controller->goLive(2));
        QVERIFY(!sent.last().value("chordsOn").toBool());
        ui.stage->setLayoutKey(QStringLiteral("band"));
        QVERIFY(sent.last().value("chordsOn").toBool());
        QVERIFY(sent.last().contains("nowChordLines"));
        QVERIFY(!ui.stage->showChords()); // the option itself is untouched

        // The "chords" element in a layout of your own.
        QVERIFY(StageController::elementIds().contains(QStringLiteral("chords")));
        ui.stage->setLayoutKey(QStringLiteral("speaker"));
        ui.stage->startDraft();
        ui.stage->setDraftShown(QStringLiteral("chords"), true);
        QVERIFY(ui.stage->saveDraft(QStringLiteral("Guitar")));
        QVERIFY(sent.last().contains("nowChordLines"));
        QVERIFY(!sent.last().value("chordsOn").toBool());
        bool has = false;
        for (const QJsonValue &e : sent.last().value("elements").toArray())
            has = has || e.toObject().value("id").toString() == QLatin1String("chords");
        QVERIFY(has);
    }

    void transposeAndCapoMoveTheStageChords()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QList<QJsonObject> sent;
        ui.stage->setSender([&sent](const QJsonObject &state) { sent << state; });
        ui.stage->setConnected(true);
        ui.stage->setShowChords(true);
        giveChords(ui);
        QVERIFY(ui.controller->goLive(2));
        const auto names = [&sent] {
            QStringList out;
            for (const QJsonValue &c : sent.last().value("nowChordLines").toArray().first().toObject().value("chords").toArray())
                out << c.toObject().value("name").toString();
            return out;
        };
        QCOMPARE(names(), (QStringList{"G", "C", "G"}));
        ui.controller->setShownTranspose(3); // song is in G: Bb, not A#
        QCOMPARE(names(), (QStringList{"Bb", "Eb", "Bb"}));
        ui.controller->setShownCapo(3); // shapes for a capo on 3: back to G
        QCOMPARE(names(), (QStringList{"G", "C", "G"}));
        QCOMPARE(sent.last().value("detail").toString(), QStringLiteral("Key of Bb (written in G) · Capo 3 (shapes in G)"));
        ui.controller->setShownTranspose(0);
        ui.controller->setShownCapo(2);
        QCOMPARE(names(), (QStringList{"F", "Bb", "F"}));
        // Limits.
        ui.controller->setShownCapo(40);
        QCOMPARE(ui.controller->shownCapo(), 9);
        ui.controller->setShownTranspose(-40);
        QCOMPARE(ui.controller->shownTranspose(), -11);
        QVERIFY(ui.controller->slideTextForEdit(2).contains(u'[')); // the words keep their chords as written
    }

    void settingsSurviveARestart()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("lumen.db"));
        {
            auto db = core::data::Database::open(path);
            QVERIFY(db.ok());
            QVERIFY(app::seedSampleService(*db.value()).ok());
            test::OperatorHarness ui;
            QString error;
            QVERIFY2(ui.load(false, &error, std::move(db).value()), qPrintable(error));
            ui.controller->selectItem(2);
            ui.controller->setShownTranspose(-2);
            ui.controller->setShownCapo(4);
        }
        auto db = core::data::Database::open(path);
        QVERIFY(db.ok());
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error, std::move(db).value()), qPrintable(error));
        ui.controller->selectItem(2);
        QCOMPARE(ui.controller->shownTranspose(), -2);
        QCOMPARE(ui.controller->shownCapo(), 4);
    }

    // The stage renderer: chords over the words, in their own colour, only
    // when asked for.
    void rendererDrawsChordsAboveTheWords()
    {
        render::OutputWindow stage(render::OutputWindow::Kind::Stage);
        QVERIFY(stage.create());
        stage.place(QGuiApplication::primaryScreen(), false, QSize(1280, 720));
        QVERIFY(QTest::qWaitForWindowExposed(stage.window()));
        stage.setManualClock(true);
        stage.setStage(chordState(false));
        QVariantMap texts = stage.visibleTexts("stage");
        QVERIFY(!texts.contains("stageNowChords"));
        QVERIFY(texts.value("stageNow").toString().startsWith(QStringLiteral("Amazing")));
        const int plain = amberPixels(stage.grab());

        stage.setStage(chordState(true));
        texts = stage.visibleTexts("stage");
        QCOMPARE(texts.value("stageNowChords").toString(), QStringLiteral("[G]Amazing [C]grace how sweet"));
        QCOMPARE(texts.value("stageNextChords").toString(), QStringLiteral("That [D]saved a wretch"));
        QVERIFY(!texts.contains("stageNow")); // replaced by the chord drawing
        QVERIFY(amberPixels(stage.grab()) > plain + 100);

        // A custom layout's Now box does the same.
        QJsonObject custom = chordState(true);
        custom.insert("layout", "custom");
        custom.insert("elements", QJsonArray{QJsonObject{{"id", "now"}, {"x", 4}, {"y", 10}, {"w", 60}, {"h", 50}},
                                             QJsonObject{{"id", "chords"}, {"x", 4}, {"y", 60}, {"w", 60}, {"h", 30}}});
        stage.setStage(custom);
        texts = stage.visibleTexts("stage");
        QVERIFY(texts.contains("stageNowChords") && texts.contains("stageChordsChords"));
    }
};

QTEST_MAIN(TestChordsStage)
#include "tst_chords_stage.moc"
