#include "operatorharness.h"
#include "outputwindow.h"

#include "lumen/core/data/repository.h"
#include "lumen/core/scripture/biblestore.h"
#include "lumen/core/show/emphasis.h"
#include "lumen/core/show/scene.h"

#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QTest>

using namespace lumen;
using namespace lumen::core::show;
using lumen::test::OperatorHarness;

// Scripture extras (docs/decisions.md, 2026-12-03):
// - emphasis: words of a passage made bold, underlined or coloured, on the
//   output and stage display at once, kept with the passage or plan item,
//   carried as spans and escaped when drawn (never as markup);
// - verse-by-verse auto-advance: a pace per slide, Pause/Resume, stops at
//   the last slide and when the operator takes over.
class TestScriptureExtras : public QObject
{
    Q_OBJECT

    std::unique_ptr<core::scripture::BibleStore> m_store;

    static QQuickItem *findItem(QQuickItem *item, const QString &name)
    {
        if (!item)
            return nullptr;
        if (item->objectName() == name)
            return item;
        for (QQuickItem *child : item->childItems()) {
            if (QQuickItem *found = findItem(child, name))
                return found;
        }
        return nullptr;
    }

    // John 3:16-18 in the World English Bible, a verse a slide, in Preview.
    bool lookUpJohn(OperatorHarness &ui, const QString &reference = QStringLiteral("John 3:16-18"))
    {
        const QVariantList translations = ui.scripture->translations();
        for (int i = 0; i < translations.size(); ++i) {
            if (translations.at(i).toMap().value("id").toString() == QLatin1String("engwebp"))
                ui.scripture->setTranslation(i);
        }
        ui.scripture->setVersesPerSlide(1);
        ui.scripture->setSecondTranslation(-1);
        ui.scripture->lookup(reference);
        return ui.scripture->error().isEmpty() && !ui.scripture->item().slides.empty();
    }

    static QJsonArray slideEmphasis(OperatorHarness &ui)
    {
        return ui.show.scene().layer(Layer::Slide).content.emphasis;
    }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_scripture_extras"));
        QSettings().remove(QStringLiteral("scripture"));
        auto store = core::scripture::BibleStore::open(QStringLiteral(LUMEN_BIBLES_DB), true);
        QVERIFY2(store.ok(), store.ok() ? "" : qPrintable(store.error().message));
        m_store = std::move(store).value();
    }

    // Spans: on, off again, colours, clear; normalised and clamped.
    void emphasisSpans()
    {
        const QString text = QStringLiteral("For God so loved the world");
        QJsonArray spans = applyEmphasis({}, int(text.size()), 4, 3, QStringLiteral("bold"));
        QCOMPARE(spans.size(), 1);
        QCOMPARE(spans.at(0).toObject().value("start").toInt(), 4);
        QCOMPARE(spans.at(0).toObject().value("length").toInt(), 3);
        QVERIFY(spans.at(0).toObject().value("bold").toBool());
        // Underline across part of it: split into runs, in order.
        spans = applyEmphasis(spans, int(text.size()), 6, 4, QStringLiteral("underline"));
        QCOMPARE(spans.size(), 3);
        QCOMPARE(spans.at(1).toObject().value("start").toInt(), 6);
        QVERIFY(spans.at(1).toObject().value("bold").toBool() && spans.at(1).toObject().value("underline").toBool());
        // Bold again on all-bold: off.
        spans = applyEmphasis(spans, int(text.size()), 4, 3, QStringLiteral("bold"));
        QCOMPARE(spans.size(), 1);
        QVERIFY(!spans.at(0).toObject().contains("bold"));
        // A colour; an invalid one does nothing.
        spans = applyEmphasis(spans, int(text.size()), 21, 5, QStringLiteral("colour"), QColor("#ffd24a"));
        QCOMPARE(spans.last().toObject().value("colour").toString(), QStringLiteral("#FFD24A"));
        QCOMPARE(applyEmphasis(spans, int(text.size()), 0, 3, QStringLiteral("colour"), QColor()), spans);
        // Out of range is clamped; clear with no length clears everything.
        spans = applyEmphasis(spans, int(text.size()), 20, 500, QStringLiteral("bold"));
        QCOMPARE(spans.last().toObject().value("start").toInt() + spans.last().toObject().value("length").toInt(),
                 int(text.size()));
        QVERIFY(applyEmphasis(spans, int(text.size()), 0, 0, QStringLiteral("clear")).isEmpty());
        // Unreadable spans are dropped.
        const QJsonArray junk{QJsonObject{{"start", -3}, {"length", 2}, {"bold", true}},
                              QJsonObject{{"start", 2}, {"length", 0}, {"bold", true}},
                              QJsonObject{{"start", 1}, {"length", 2}, {"colour", "not a colour"}},
                              QJsonObject{{"start", 24}, {"length", 50}, {"underline", true}}};
        const QJsonArray kept = normalisedEmphasis(junk, int(text.size()));
        QCOMPARE(kept.size(), 1);
        QCOMPARE(kept.at(0).toObject().value("start").toInt(), 24);
        QCOMPARE(kept.at(0).toObject().value("length").toInt(), 2);
    }

    // Markup is built from the spans with the words escaped: text that
    // looks like markup stays literal.
    void emphasisMarkupEscapes()
    {
        const QString text = QStringLiteral("a <b>x</b> & \"y\"\n<font color='red'>z</font>");
        QCOMPARE(emphasisMarkup(text, {}),
                 QStringLiteral("a &lt;b&gt;x&lt;/b&gt; &amp; &quot;y&quot;<br>&lt;font color='red'&gt;z&lt;/font&gt;"));
        const QJsonArray spans = applyEmphasis({}, int(text.size()), 0, 1, QStringLiteral("bold"));
        const QString marked = emphasisMarkup(text, spans);
        QVERIFY2(marked.startsWith(QStringLiteral("<b>a</b> &lt;b&gt;x&lt;/b&gt;")), qPrintable(marked));
        QVERIFY(!marked.contains(QStringLiteral("<font color='red'>")));
        // Bold, underline and a colour; a colour is left out for a shadow;
        // tags close before a line break.
        const QString two = QStringLiteral("one two\nthree");
        QJsonArray more = applyEmphasis({}, int(two.size()), 4, 9, QStringLiteral("colour"), QColor("#7CC4FF"));
        more = applyEmphasis(more, int(two.size()), 4, 9, QStringLiteral("underline"));
        QCOMPARE(emphasisMarkup(two, more),
                 QStringLiteral("one <font color=\"#7cc4ff\"><u>two</u></font><br><font color=\"#7cc4ff\"><u>three</u></font>"));
        QCOMPARE(emphasisMarkup(two, more, false), QStringLiteral("one <u>two</u><br><u>three</u>"));
        // Runs of spaces are kept.
        QCOMPARE(emphasisMarkup(QStringLiteral("a  b"), {}), QStringLiteral("a &nbsp;b"));
        // The scene carries the spans (and drops unreadable ones).
        Content c = Content::styledText(text, QJsonObject{{"size", 72}});
        c.emphasis = spans;
        Scene scene;
        scene.layer(Layer::Slide).content = c;
        const auto back = sceneFromJson(toJson(scene));
        QVERIFY(back.has_value());
        QCOMPARE(back->layer(Layer::Slide).content.emphasis, spans);
    }

    // Emphasis while the passage shows: on the output and stage display at
    // once; shown again, it is still there; added to the plan, it is kept
    // with the plan item.
    void emphasisLiveAndKeptOnReshow()
    {
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(lookUpJohn(ui));
        QCOMPARE(int(ui.scripture->item().slides.size()), 3);
        // Before showing: on the preview's first slide.
        QCOMPARE(ui.scripture->emphasisWhere(), QStringLiteral("preview"));
        const QString first = ui.scripture->emphasisText();
        const int god = int(first.indexOf(QStringLiteral("God")));
        QVERIFY(god >= 0);
        QVERIFY(ui.scripture->emphasise(god, 3, QStringLiteral("bold")));
        QCOMPARE(ui.scripture->previewSlide().value("emphasis").toList().size(), 1);

        // Shown: on the output with it.
        QVERIFY(ui.scripture->showNow());
        QCOMPARE(slideEmphasis(ui).size(), 1);
        QCOMPARE(slideEmphasis(ui).at(0).toObject().value("start").toInt(), god);
        QCOMPARE(ui.scripture->emphasisWhere(), QStringLiteral("live"));
        // More while it shows: a colour on "world", at once.
        const int world = int(first.indexOf(QStringLiteral("world")));
        QVERIFY(ui.scripture->emphasise(world, 5, QStringLiteral("colour"), QStringLiteral("#FFD24A")));
        QCOMPARE(slideEmphasis(ui).size(), 2);
        QCOMPARE(slideEmphasis(ui).at(1).toObject().value("colour").toString(), QStringLiteral("#FFD24A"));
        QCOMPARE(ui.controller->liveEmphasis().size(), 2);
        // The stage display has it too.
        QCOMPARE(ui.controller->stageState().value("nowEmphasis").toArray(), slideEmphasis(ui));
        // On the second slide: emphasis goes to it.
        QVERIFY(ui.controller->next());
        QCOMPARE(slideEmphasis(ui).size(), 0);
        QVERIFY(ui.scripture->emphasise(0, 2, QStringLiteral("underline")));
        QCOMPARE(slideEmphasis(ui).size(), 1);

        // Another passage, then this one again: kept.
        QVERIFY(lookUpJohn(ui, QStringLiteral("Romans 8:28")));
        QVERIFY(ui.scripture->showNow());
        QVERIFY(slideEmphasis(ui).isEmpty());
        QVERIFY(lookUpJohn(ui));
        QVERIFY(ui.scripture->showNow());
        QCOMPARE(slideEmphasis(ui).size(), 2);
        QVERIFY(ui.controller->next());
        QCOMPARE(slideEmphasis(ui).size(), 1);

        // Added to the plan: kept with the plan item, also after the plan is
        // read again from the library.
        QVERIFY(ui.scripture->addToPlan());
        const int row = ui.controller->planCount() - 1;
        QVERIFY(ui.controller->playItem(row));
        QCOMPARE(slideEmphasis(ui).size(), 2);
        // Changed on the plan item while it shows: stored.
        QVERIFY(ui.scripture->emphasise(0, 0, QStringLiteral("clear")));
        QVERIFY(slideEmphasis(ui).isEmpty());
        QVERIFY(ui.scripture->emphasise(god, 3, QStringLiteral("underline")));
        auto plan = app::loadLatestPlan(*ui.controller->database());
        QVERIFY(plan.ok());
        ui.controller->setPlan(plan.value());
        QVERIFY(ui.controller->playItem(row));
        QCOMPARE(slideEmphasis(ui).size(), 1);
        QVERIFY(slideEmphasis(ui).at(0).toObject().value("underline").toBool());
        QVERIFY(ui.controller->next());
        QCOMPARE(slideEmphasis(ui).size(), 1); // the second slide's, from the window
    }

    // The renderer draws emphasis as styled text built from the spans, the
    // words escaped (text that looks like markup stays literal).
    void rendererDrawsEmphasis()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(1280, 720));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        const QString text = QStringLiteral("For God <b>so</b> loved");
        Content c = Content::styledText(text, QJsonObject{{"size", 72}, {"font", "Noto Sans"}});
        c.emphasis = applyEmphasis({}, int(text.size()), 4, 3, QStringLiteral("bold"));
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Slide).content = c;
        output.setScene(scene);
        QQuickItem *body = nullptr;
        QTRY_VERIFY((body = findItem(findItem(output.window()->contentItem(), QStringLiteral("layerCurrent-slide")),
                                     QStringLiteral("bodyText")))
                    != nullptr);
        QTRY_COMPARE(body->property("textFormat").toInt(), 4); // Text.StyledText
        const QString drawn = body->property("text").toString();
        QVERIFY2(drawn.contains(QStringLiteral("<b>God</b>")), qPrintable(drawn));
        QVERIFY2(drawn.contains(QStringLiteral("&lt;b&gt;so&lt;/b&gt;")), qPrintable(drawn));
        // Without emphasis: plain text, as before.
        scene.sequence = 2;
        scene.layer(Layer::Slide).content.emphasis = {};
        output.setScene(scene);
        QTRY_COMPARE(body->property("textFormat").toInt(), 0); // Text.PlainText
        QCOMPARE(body->property("text").toString(), text);
    }

    void readingPace()
    {
        QCOMPARE(app::OperatorController::readingSecondsFor(QString()), 5);
        QCOMPARE(app::OperatorController::readingSecondsFor(QStringLiteral("one two three")), 5);
        QCOMPARE(app::OperatorController::readingSecondsFor(QString(QStringLiteral("word ")).repeated(25)), 10);
        QCOMPARE(app::OperatorController::readingSecondsFor(QString(QStringLiteral("word ")).repeated(1000)), 60);
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->setReadingPace(2);
        QCOMPARE(ui.controller->readingPace(), 5);
        ui.controller->setReadingPace(100);
        QCOMPARE(ui.controller->readingPace(), 60);
        ui.controller->setReadingPace(0);
        QCOMPARE(ui.controller->readingPace(), 0);
        // By length: the slide on air's words.
        QVERIFY(lookUpJohn(ui));
        QVERIFY(ui.scripture->showNow());
        QCOMPARE(ui.controller->readingSlideSeconds(),
                 app::OperatorController::readingSecondsFor(ui.scripture->item().slides.front().text));
        ui.controller->setReadingPace(20);
        QCOMPARE(ui.controller->readingSlideSeconds(), 20);
        ui.controller->setReadingPace(0);
    }

    // Auto-advance moves on by itself and stops at the last slide.
    void readingStopsAtTheLastSlide()
    {
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->setReadingIntervalForTesting(150);
        // Nothing on air: it cannot start.
        QVERIFY(!ui.controller->readingCanStart());
        QVERIFY(!ui.controller->startReading());
        QVERIFY(lookUpJohn(ui));
        QVERIFY(ui.scripture->showNow());
        QVERIFY(ui.controller->readingCanStart());
        QVERIFY(ui.controller->startReading());
        QVERIFY(ui.controller->readingOn());
        QCOMPARE(ui.controller->liveSlide(), 0);
        QTRY_COMPARE(ui.controller->liveSlide(), 1);
        QTRY_COMPARE(ui.controller->liveSlide(), 2);
        QTRY_VERIFY(!ui.controller->readingOn());
        QTest::qWait(400);
        QCOMPARE(ui.controller->liveSlide(), 2);
        QVERIFY(!ui.controller->readingCanStart()); // already at the last
    }

    // Pause holds the slide; Resume carries on.
    void readingPauseAndResume()
    {
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->setReadingIntervalForTesting(200);
        QVERIFY(lookUpJohn(ui));
        QVERIFY(ui.scripture->showNow());
        QVERIFY(ui.controller->startReading());
        ui.controller->pauseReading();
        QVERIFY(ui.controller->readingPaused());
        QTest::qWait(500);
        QCOMPARE(ui.controller->liveSlide(), 0);
        QVERIFY(ui.controller->readingOn());
        ui.controller->resumeReading();
        QVERIFY(!ui.controller->readingPaused());
        QTRY_COMPARE(ui.controller->liveSlide(), 1);
        QVERIFY(ui.controller->readingProgress() >= 0.0 && ui.controller->readingProgress() <= 1.0);
    }

    // The operator taking over stops it: Next, Black, another item.
    void readingStopsWhenTheOperatorTakesOver()
    {
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->setReadingIntervalForTesting(250);
        QVERIFY(lookUpJohn(ui));
        QVERIFY(ui.scripture->showNow());

        // Next.
        QVERIFY(ui.controller->startReading());
        QVERIFY(ui.controller->next());
        QVERIFY(!ui.controller->readingOn());
        QTest::qWait(600);
        QCOMPARE(ui.controller->liveSlide(), 1);

        // Black.
        QVERIFY(ui.controller->goLive(0));
        QVERIFY(ui.controller->startReading());
        ui.controller->toggleBlack();
        QVERIFY(!ui.controller->readingOn());
        QTest::qWait(600);
        QCOMPARE(ui.controller->liveSlide(), 0);
        ui.controller->toggleBlack();

        // Clear Slide.
        QVERIFY(ui.controller->startReading());
        ui.controller->clearLayer(QStringLiteral("slide"));
        QVERIFY(!ui.controller->readingOn());

        // Another item (a song from the plan).
        QVERIFY(ui.scripture->showNow());
        QVERIFY(ui.controller->startReading());
        QVERIFY(ui.controller->playItem(0) || ui.controller->playItem(1));
        QVERIFY(!ui.controller->readingOn());
        // Emphasis while reading does not stop it.
        QVERIFY(ui.scripture->showNow());
        QVERIFY(ui.controller->startReading());
        QVERIFY(ui.scripture->emphasise(0, 3, QStringLiteral("bold")));
        QVERIFY(ui.controller->readingOn());
        QTRY_COMPARE(ui.controller->liveSlide(), 1);
    }

    // The Scripture window: select words, Bold, a colour, Clear emphasis;
    // Auto-advance and Pause; all inside the window at its smallest size.
    void scriptureWindowControls()
    {
        QTest::failOnWarning(QRegularExpression(QStringLiteral("\\.qml:")));
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->setReadingIntervalForTesting(60000);
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(ui.item("scriptureDialog"));
        QQuickWindow *window = ui.item("scriptureDialog")->window();
        QVERIFY(lookUpJohn(ui));
        ui.settle();
        QQuickItem *edit = ui.item("emphasisText");
        QVERIFY(edit && edit->isVisible());
        QCOMPARE(edit->property("text").toString(), ui.scripture->emphasisText());
        const int god = int(ui.scripture->emphasisText().indexOf(QStringLiteral("God")));
        QVERIFY(QMetaObject::invokeMethod(edit, "select", Q_ARG(int, god), Q_ARG(int, god + 3)));
        QVERIFY(ui.click("emphasisBold"));
        QTRY_COMPARE(ui.scripture->emphasisSpans().size(), 1);
        QVERIFY(ui.scripture->emphasisSpans().at(0).toMap().value("bold").toBool());
        QVERIFY(ui.click("emphasisColour-FFD24A"));
        QCOMPARE(ui.scripture->emphasisSpans().at(0).toMap().value("colour").toString(), QStringLiteral("#FFD24A"));
        // The window's preview draws it.
        QQuickItem *preview = ui.item("scriptureSlidePreview");
        QVERIFY(preview);
        QCOMPARE(preview->property("emphasis").toList().size(), 1);
        QVERIFY(ui.click("emphasisClear"));
        QVERIFY(ui.scripture->emphasisSpans().isEmpty());

        // Auto-advance: off until a passage of several slides shows.
        QVERIFY(!ui.item("readingToggle")->isEnabled());
        QVERIFY(ui.scripture->showNow());
        ui.settle();
        QVERIFY(ui.item("readingToggle")->isEnabled());
        QVERIFY(ui.click("readingToggle"));
        QVERIFY(ui.controller->readingOn());
        ui.settle();
        QVERIFY(ui.item("readingProgress")->isVisible());
        QVERIFY(ui.click("readingPause"));
        QVERIFY(ui.controller->readingPaused());
        QCOMPARE(ui.item("readingPause")->property("text").toString(), QStringLiteral("Resume"));
        QVERIFY(ui.click("readingPaceUp"));
        QVERIFY(ui.controller->readingPace() > 0);
        QVERIFY(ui.click("readingPaceAuto"));
        QCOMPARE(ui.controller->readingPace(), 0);
        QVERIFY(ui.click("readingToggle"));
        QTRY_VERIFY(!ui.controller->readingOn()); // (a slow macOS runner took a moment)

        // Nothing spills sideways at the smallest and the usual size.
        for (const QSize size : {QSize(640, 420), QSize(900, 660)}) {
            window->resize(size);
            ui.settle();
            QQuickItem *column = ui.item("scripturePreviewColumn");
            const QRectF area = column->mapRectToScene(QRectF(0, 0, column->width(), column->height()));
            for (const char *name : {"emphasisText", "emphasisBold", "emphasisUnderline", "emphasisClear", "readingToggle",
                                     "readingPaceAuto", "readingPaceDown", "readingPaceUp", "emphasisColour-8FD694"}) {
                QQuickItem *item = ui.item(QString::fromLatin1(name));
                QVERIFY2(item, name);
                const QRectF r = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
                QVERIFY2(r.left() >= area.left() - 0.5 && r.right() <= area.right() + 0.5,
                         qPrintable(QStringLiteral("%1 at %2..%3 outside %4..%5 (%6x%7)")
                                        .arg(QLatin1String(name)).arg(r.left()).arg(r.right())
                                        .arg(area.left()).arg(area.right()).arg(size.width()).arg(size.height())));
            }
        }
    }
};

QTEST_MAIN(TestScriptureExtras)
#include "tst_scripture_extras.moc"
