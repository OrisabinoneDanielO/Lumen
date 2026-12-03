#include "operatorharness.h"
#include "outputwindow.h"
#include "rendercheck.h"

#include "lumen/core/data/repository.h"

#include <QDateTime>
#include <QFileInfo>
#include <QQuickItem>
#include <QWheelEvent>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QUrl>

#include <algorithm>
#include <functional>

using namespace lumen;
using namespace lumen::app;
using namespace lumen::core::show;

// Batch 14 "Done when": props persist across slides and clear independently.
// Also: lower thirds and bugs drawn by the renderer, and messages with fields
// (templates) shown as a banner or a ticker.
namespace {

int rowOf(QObject *model, const QString &name)
{
    auto *rows = qobject_cast<RowModel *>(model);
    for (int i = 0; i < rows->rowCount(); ++i) {
        if (rows->get(i).value("name").toString() == name)
            return i;
    }
    return -1;
}

const QString logo = QStringLiteral(LUMEN_MEDIA_DIR "/bars-720p.png");

} // namespace

class TestProps : public QObject
{
    Q_OBJECT

private slots:
    void propsPersistAndClearIndependently()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Ade Johnson"), QStringLiteral("Lead pastor")));
        QVERIFY(!props.addLowerThird(QStringLiteral("  "), QStringLiteral("no name")));
        QVERIFY(props.addBug(QUrl::fromLocalFile(logo), QStringLiteral("topRight")));
        QVERIFY(!props.addBug(QUrl::fromLocalFile(QStringLiteral("/no/such/logo.png")), QStringLiteral("topRight")));
        const int lower = rowOf(props.props(), "Pastor Ade Johnson");
        const int bug = rowOf(props.props(), "bars-720p");
        QVERIFY(lower >= 0 && bug >= 0);

        QVERIFY(props.show(lower));
        QVERIFY(props.show(bug));
        const auto propsLayer = [&] { return ui.show.scene().layer(Layer::Props).content; };
        const Content up = propsLayer();
        QCOMPARE(up.kind, Content::Kind::Prop);
        QCOMPARE(up.prop.value("lowerThird").toObject().value("line1").toString(), QStringLiteral("Pastor Ade Johnson"));
        QVERIFY(up.prop.value("bug").toObject().value("image").toString().startsWith(QStringLiteral("file://")));
        QVERIFY(qobject_cast<RowModel *>(props.props())->get(lower).value("shown").toBool());

        // Through a service: every slide of several items, a video, a
        // message, a timer banner, Clear Slide, Logo and Black.
        auto *plan = qobject_cast<RowModel *>(ui.controller->plan());
        for (int item = 0; item < plan->rowCount(); ++item) {
            ui.controller->selectItem(item);
            for (int slide = 0; slide < ui.controller->slides()->property("count").toInt(); ++slide) {
                QVERIFY(ui.controller->goLive(slide));
                QCOMPARE(propsLayer(), up);
            }
        }
        QVERIFY(ui.controller->showMessage(QStringLiteral("Parent of 42")));
        QVERIFY(ui.timers->show(0));
        ui.controller->clearLayer(QStringLiteral("slide"));
        ui.controller->clearLayer(QStringLiteral("messages"));
        ui.controller->clearLayer(QStringLiteral("background"));
        ui.controller->toggleLogo();
        ui.controller->toggleLogo();
        ui.controller->toggleBlack();
        ui.controller->toggleBlack();
        QCOMPARE(propsLayer(), up);

        // Independently: the bug comes down, the lower third stays.
        ui.controller->selectItem(2);
        QVERIFY(ui.controller->goLive(0));
        const Content slide = ui.show.scene().layer(Layer::Slide).content;
        QVERIFY(props.hide(bug));
        QVERIFY(propsLayer().prop.contains("lowerThird"));
        QVERIFY(!propsLayer().prop.contains("bug"));
        QVERIFY(props.show(bug));
        QVERIFY(props.hide(lower));
        QVERIFY(!propsLayer().prop.contains("lowerThird"));
        QVERIFY(propsLayer().prop.contains("bug"));
        QVERIFY(props.hide(bug));
        QVERIFY(propsLayer().isEmpty());
        QCOMPARE(ui.show.scene().layer(Layer::Slide).content, slide); // untouched

        // F3 clears props only; the slide stays.
        QVERIFY(props.show(lower));
        QVERIFY(props.show(bug));
        QVERIFY(ui.controller->handleKey(Qt::Key_F3, 0));
        QVERIFY(propsLayer().isEmpty());
        QCOMPARE(ui.show.scene().layer(Layer::Slide).content, slide);
        QTRY_VERIFY(!qobject_cast<RowModel *>(props.props())->get(lower).value("shown").toBool());

        // Clear All takes props down with everything else.
        QVERIFY(props.show(lower));
        ui.controller->clearAll();
        QVERIFY(propsLayer().isEmpty());

        // Removing a prop that is up takes it off the screen.
        QVERIFY(props.show(lower));
        QVERIFY(props.remove(lower));
        QVERIFY(propsLayer().isEmpty());
    }

    void rendererDrawsProps()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Background).content = Content::fill(QColor(0x14, 0x21, 0x3D));
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
            {"lowerThird", QJsonObject{{"id", "a"}, {"line1", "Pastor Ade Johnson"}, {"line2", "Lead pastor"}}},
            {"bug", QJsonObject{{"id", "b"}, {"image", QUrl::fromLocalFile(logo).toString()}, {"corner", "topRight"}, {"size", 0.12}}}});
        output.setScene(scene);
        QTRY_VERIFY(output.visibleTexts("lowerThird").value("lowerThirdLine1").toString() == QLatin1String("Pastor Ade Johnson"));
        QCOMPARE(output.visibleTexts("lowerThird").value("lowerThirdLine2").toString(), QStringLiteral("Lead pastor"));
        QImage frame;
        QTRY_VERIFY((frame = output.grab(), !test::near(test::colourAt(frame, 0.93, 0.1), QColor(0x14, 0x21, 0x3D), 20)));
        // LUMEN_PROPS_DUMP=<file.png> keeps the frame, to look at by eye.
        if (const QString dump = qEnvironmentVariable("LUMEN_PROPS_DUMP"); !dump.isEmpty())
            frame.save(dump);
        // The lower third band is dark over the navy background, with text.
        QVERIFY(test::textPixelsBetween(frame, 0.74, 0.9) > 50);
        // Bottom right and top left stay background.
        QVERIFY(test::near(test::colourAt(frame, 0.97, 0.95), QColor(0x14, 0x21, 0x3D), 3));
        QVERIFY(test::near(test::colourAt(frame, 0.03, 0.05), QColor(0x14, 0x21, 0x3D), 3));
    }

    // Prop colours: kept with the prop, checked, passed to the output at once
    // when it is up, and drawn there.
    void propColoursAreKeptAndShown()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Ade Johnson"), QStringLiteral("Lead pastor")));
        QVERIFY(props.addBug(QUrl::fromLocalFile(logo), QStringLiteral("topRight")));
        int lower = rowOf(props.props(), "Pastor Ade Johnson");
        int bug = rowOf(props.props(), "bars-720p");
        QVERIFY(props.show(lower));

        QVERIFY(props.setColour(lower, QStringLiteral("boxColour"), QStringLiteral("#e5484d")));
        QVERIFY(props.setColour(lower, QStringLiteral("textColour"), QStringLiteral("#000000")));
        QVERIFY(props.setColour(lower, QStringLiteral("titleColour"), QStringLiteral("#5B8DEF")));
        QVERIFY(props.setColour(lower, QStringLiteral("accentColour"), QStringLiteral("#70AD47")));
        QVERIFY(!props.setColour(lower, QStringLiteral("shadowColour"), QStringLiteral("#000000"))); // no such colour
        QVERIFY(!props.setColour(lower, QStringLiteral("textColour"), QStringLiteral("not a colour")));
        QVERIFY(!props.setColour(bug, QStringLiteral("textColour"), QStringLiteral("#FFFFFF"))); // a picture has no text
        QVERIFY(props.setColour(bug, QStringLiteral("boxColour"), QStringLiteral("#FFFFFF")));
        QVERIFY(!props.setColour(99, QStringLiteral("boxColour"), QStringLiteral("#FFFFFF")));
        lower = rowOf(props.props(), "Pastor Ade Johnson");
        bug = rowOf(props.props(), "bars-720p");

        // In the library.
        const auto stored = core::data::Repository<core::data::Prop>(ui.database()).list().value();
        const auto it = std::find_if(stored.begin(), stored.end(), [](const auto &p) { return p.kind == core::data::PropKind::LowerThird; });
        QVERIFY(it != stored.end());
        QCOMPARE(it->data.value("boxColour").toString(), QStringLiteral("#E5484D"));
        QCOMPARE(it->data.value("textColour").toString(), QStringLiteral("#000000"));
        QCOMPARE(it->data.value("titleColour").toString(), QStringLiteral("#5B8DEF"));
        QCOMPARE(it->data.value("accentColour").toString(), QStringLiteral("#70AD47"));
        // In the popover's rows.
        QCOMPARE(qobject_cast<RowModel *>(props.props())->get(lower).value("boxColour").toString(), QStringLiteral("#E5484D"));
        QCOMPARE(qobject_cast<RowModel *>(props.props())->get(bug).value("boxColour").toString(), QStringLiteral("#FFFFFF"));

        // Up: on the output at once, and in the Live frame's props.
        const QJsonObject part = ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject();
        QCOMPARE(part.value("boxColour").toString(), QStringLiteral("#E5484D"));
        QCOMPARE(part.value("textColour").toString(), QStringLiteral("#000000"));
        QCOMPARE(ui.controller->liveProps().value("lowerThird").toMap().value("accentColour").toString(), QStringLiteral("#70AD47"));
        // Not up: kept, not shown.
        QVERIFY(!ui.show.scene().layer(Layer::Props).content.prop.contains("bug"));

        // Back to the default.
        QVERIFY(props.setColour(lower, QStringLiteral("boxColour"), QString()));
        QVERIFY(!ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject().contains("boxColour"));

        // Chosen in the popover: Colours, then a swatch.
        QVERIFY(ui.click("propsButton"));
        ui.settle();
        QVERIFY(ui.click(QStringLiteral("propColours-%1").arg(lower)));
        ui.settle();
        QVERIFY(ui.click(QStringLiteral("propColour-%1-boxColour-F08A24").arg(lower)));
        QTRY_COMPARE(ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject().value("boxColour").toString(),
                     QStringLiteral("#F08A24"));
        QVERIFY(ui.click(QStringLiteral("propColourReset-%1-boxColour").arg(lower)));
        QTRY_VERIFY(!ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject().contains("boxColour"));
    }

    // A prop's box can be see-through (75, 50 or 25%) over a picture or video:
    // kept, in the popover's rows, sent to the output, back to solid.
    void boxOpacityIsKeptAndShown()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Ade Johnson"), QStringLiteral("Lead pastor")));
        const int lower = rowOf(props.props(), "Pastor Ade Johnson");
        QVERIFY(props.show(lower));
        QVERIFY(!props.setBoxOpacity(lower, 10)); // not a choice
        QVERIFY(props.setBoxOpacity(lower, 50));
        const auto rowValue = [&](const char *key) {
            return qobject_cast<RowModel *>(props.props())->get(rowOf(props.props(), "Pastor Ade Johnson")).value(key);
        };
        QCOMPARE(rowValue("boxOpacity").toInt(), 50);
        const QJsonObject up = ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject();
        QCOMPARE(up.value("boxOpacity").toInt(), 50); // on the output at once
        QVERIFY(props.setBoxOpacity(lower, 100));
        QCOMPARE(rowValue("boxOpacity").toInt(), 100);
        QVERIFY(!ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject().contains("boxOpacity"));
    }

    // At 50% the background shows through the box on the output.
    void rendererDrawsASeeThroughBox()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Background).content = Content::fill(QColor(0xFF, 0xFF, 0xFF));
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
            {"lowerThird", QJsonObject{{"id", "a"}, {"line1", "Pastor Ade Johnson"}, {"line2", "Lead pastor"},
                                       {"boxColour", "#000000"}, {"boxOpacity", 50}}}});
        output.setScene(scene);
        QTRY_VERIFY(output.visibleTexts("lowerThird").value("lowerThirdLine1").toString() == QLatin1String("Pastor Ade Johnson"));
        QImage frame;
        // Black at 50% over white: mid grey.
        QTRY_VERIFY((frame = output.grab(), test::near(test::colourAt(frame, 0.07, 0.755), QColor(0x80, 0x80, 0x80), 16)));
    }

    // Words that would run into a prop: the prop steps aside until a slide
    // whose words leave it clear goes up (a real request).
    void propsStepAsideFromTheWords()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        // Through the visual tree (the layers come from a Repeater).
        std::function<QQuickItem *(QQuickItem *, const QString &)> find = [&](QQuickItem *at, const QString &name) -> QQuickItem * {
            if (at->objectName() == name)
                return at;
            for (QQuickItem *child : at->childItems())
                if (QQuickItem *found = find(child, name))
                    return found;
            return nullptr;
        };
        const auto findIn = [&](const QString &name) -> QQuickItem * {
            QQuickItem *layer = find(output.window()->contentItem(), QStringLiteral("layerCurrent-props"));
            QQuickItem *item = layer ? find(layer, name) : nullptr;
            return item && item->isVisible() ? item : nullptr;
        };
        Scene scene;
        scene.sequence = 1;
        QJsonObject style{{"size", 72}, {"minSize", 36}, {"maxSize", 72}, {"align", "center"}, {"valign", "middle"}};
        // Short words in the middle: the lower third stays.
        Content shortWords = Content::textContent(QStringLiteral("Amazing grace"));
        shortWords.style = style;
        scene.layer(Layer::Slide).content = shortWords;
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
            {"lowerThird", QJsonObject{{"id", "a"}, {"line1", "Pastor Ade Johnson"}, {"line2", "Lead pastor"}}},
            {"countdown", QJsonObject{{"id", "c"}, {"heading", "Countdown"}, {"corner", "topRight"}, {"size", "m"},
                                      {"timer", QJsonObject{{"mode", "countdown"}, {"durationMs", 60000}}}}}});
        output.setScene(scene);
        QTRY_VERIFY(findIn(QStringLiteral("lowerThird")));
        QQuickItem *lower = findIn(QStringLiteral("lowerThird"));
        QQuickItem *corner = findIn(QStringLiteral("countdownBox"));
        QVERIFY(lower && corner);
        QTest::qWait(400);
        QCOMPARE(lower->opacity(), 1.0);
        QCOMPARE(corner->opacity(), 1.0);
        // Many lines filling the screen: both step aside.
        Content longWords = Content::textContent(QStringLiteral(
            "For God so loved the world, that he gave his only begotten Son,\nthat whosoever believeth in him\n"
            "should not perish,\nbut have everlasting life.\nFor God sent not his Son into the world\n"
            "to condemn the world;\nbut that the world through him might be saved."));
        longWords.style = QJsonObject{{"size", 72}, {"minSize", 60}, {"maxSize", 72}, {"align", "center"}, {"valign", "middle"},
                                      {"safeArea", QJsonObject{{"x", 0.02}, {"y", 0.02}, {"w", 0.96}, {"h", 0.96}}}};
        scene.sequence = 2;
        scene.layer(Layer::Slide).content = longWords;
        output.setScene(scene);
        QTRY_COMPARE(lower->opacity(), 0.0);
        QTRY_COMPARE(corner->opacity(), 0.0);
        // Words that only touch the top of the lower third: it gets smaller
        // (kept at its corner) instead of going.
        Content touching = Content::textContent(QStringLiteral("Amazing grace"));
        touching.style = QJsonObject{{"size", 60}, {"minSize", 60}, {"maxSize", 60}, {"align", "left"}, {"valign", "bottom"},
                                     {"footerPosition", "none"},
                                     {"safeArea", QJsonObject{{"x", 0.03}, {"y", 0.55}, {"w", 0.5}, {"h", 0.205}}}};
        scene.sequence = 4;
        scene.layer(Layer::Slide).content = touching;
        output.setScene(scene);
        QTRY_VERIFY2(lower->scale() < 0.99 && lower->scale() >= 0.69,
                     qPrintable(QStringLiteral("scale %1, opacity %2").arg(lower->scale()).arg(lower->opacity())));
        QTRY_COMPARE(lower->opacity(), 1.0); // shown (it fades back in from stepping aside)
        // Back to short words: they come back.
        scene.sequence = 3;
        scene.layer(Layer::Slide).content = shortWords;
        output.setScene(scene);
        QTRY_COMPARE(lower->opacity(), 1.0);
        QTRY_COMPARE(lower->scale(), 1.0);
        QTRY_COMPARE(corner->opacity(), 1.0);
    }

    void rendererDrawsPropColours()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Background).content = Content::fill(QColor(0x14, 0x21, 0x3D));
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
            {"lowerThird", QJsonObject{{"id", "a"}, {"line1", "Pastor Ade Johnson"}, {"line2", "Lead pastor"},
                                       {"boxColour", "#E5484D"}, {"accentColour", "#70AD47"}}}});
        output.setScene(scene);
        QTRY_VERIFY(output.visibleTexts("lowerThird").value("lowerThirdLine1").toString() == QLatin1String("Pastor Ade Johnson"));
        QImage frame;
        // The band (right of the text, inside the box) is the chosen red.
        QTRY_VERIFY((frame = output.grab(), test::near(test::colourAt(frame, 0.07, 0.755), QColor(0xE5, 0x48, 0x4D), 12)));
    }

    // A corner countdown: a heading, a picture and a live timer in a corner.
    // Kept in the library (and read back), shown on the Props layer and in
    // the Live frame's props, following its timer, down with Clear Props.
    void cornerCountdownIsKeptShownAndCleared()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        QVERIFY(ui.timers->addDateTime(QStringLiteral("New Year"), QStringLiteral("newYear"), QString(),
                                       QStringLiteral("Happy New Year!")));
        QString newYear, sermon;
        for (const QVariant &choice : props.timerChoices()) {
            const QVariantMap t = choice.toMap();
            if (t.value("name") == QLatin1String("New Year"))
                newYear = t.value("id").toString();
            if (t.value("name") == QLatin1String("Sermon"))
                sermon = t.value("id").toString();
        }
        QVERIFY(!newYear.isEmpty() && !sermon.isEmpty());

        // A timer is needed; a picture is not, but must exist if given.
        QVERIFY(!props.addCountdown(QStringLiteral("Countdown"), QString(), QStringLiteral("nope"), "topRight", "m"));
        QVERIFY(!props.message().isEmpty());
        QVERIFY(!props.addCountdown(QStringLiteral("Countdown"), QStringLiteral("/no/such.png"), newYear, "topRight", "m"));
        QVERIFY(!props.addCountdown(QStringLiteral("Countdown"), QString(), newYear, "middle", "m"));
        QVERIFY(!props.addCountdown(QStringLiteral("Countdown"), QString(), newYear, "topRight", "xl"));
        QVERIFY(props.addCountdown(QStringLiteral("Countdown to the New Year"), QUrl::fromLocalFile(logo).toString(),
                                   newYear, "bottomRight", "l"));
        QVERIFY(props.message().isEmpty());
        QVERIFY(props.addCountdown(QStringLiteral("Sermon"), logo, sermon, "topLeft", "s")); // a path will do too
        int row = rowOf(props.props(), "Countdown to the New Year");
        QVERIFY(row >= 0);
        QCOMPARE(qobject_cast<RowModel *>(props.props())->get(row).value("kind").toString(), QStringLiteral("countdown"));
        QVERIFY(qobject_cast<RowModel *>(props.props())->get(row).value("summary").toString().contains("New Year"));

        // Kept in the library, and read back by a new controller.
        const auto stored = core::data::Repository<core::data::Prop>(ui.database()).list().value();
        const auto it = std::find_if(stored.begin(), stored.end(), [](const auto &p) {
            return p.kind == core::data::PropKind::Countdown && p.name == "Countdown to the New Year";
        });
        QVERIFY(it != stored.end());
        QCOMPARE(it->data.value("heading").toString(), QStringLiteral("Countdown to the New Year"));
        QCOMPARE(it->data.value("timerId").toString(), newYear);
        QCOMPARE(it->data.value("corner").toString(), QStringLiteral("bottomRight"));
        QCOMPARE(it->data.value("size").toString(), QStringLiteral("l"));
        QVERIFY(QFileInfo(it->data.value("image").toString()).isFile());
        {
            PropsController again(ui.show);
            again.attach(ui.database());
            again.setTimers(ui.timers.get());
            QVERIFY(rowOf(again.props(), "Countdown to the New Year") >= 0);
        }

        // Up: on the Props layer with its timer as a fixed moment.
        QVERIFY(props.show(row));
        const auto layer = [&] { return ui.show.scene().layer(Layer::Props).content; };
        QJsonObject part = layer().prop.value("countdown").toObject();
        QCOMPARE(part.value("heading").toString(), QStringLiteral("Countdown to the New Year"));
        QVERIFY(part.value("image").toString().startsWith(QStringLiteral("file://")));
        QCOMPARE(part.value("timer").toObject().value("mode").toString(), QStringLiteral("countdownToDateTime"));
        QCOMPARE(part.value("timer").toObject().value("finishText").toString(), QStringLiteral("Happy New Year!"));
        QVERIFY(part.value("timer").toObject().value("endsAtMs").toInteger() > QDateTime::currentMSecsSinceEpoch());
        QCOMPARE(part.value("corner").toString(), QStringLiteral("bottomRight"));
        QVERIFY(qobject_cast<RowModel *>(props.props())->get(row).value("shown").toBool());
        // The scene travels to the render process and back unchanged.
        const Scene scene = ui.show.scene();
        QCOMPARE(sceneFromJson(toJson(scene)).value().layer(Layer::Props).content, layer());
        // In the operator's Live frame.
        QCOMPARE(ui.controller->liveProps().value("countdown").toMap().value("heading").toString(),
                 QStringLiteral("Countdown to the New Year"));
        // Colours: plate, heading and time; a lower third's bar is not one.
        QVERIFY(props.setColour(row, QStringLiteral("boxColour"), QStringLiteral("#0B3D2E")));
        QVERIFY(props.setColour(row, QStringLiteral("titleColour"), QStringLiteral("#FFD166")));
        QVERIFY(props.setColour(row, QStringLiteral("textColour"), QStringLiteral("#FFFFFF")));
        QVERIFY(!props.setColour(row, QStringLiteral("accentColour"), QStringLiteral("#FFFFFF")));
        row = rowOf(props.props(), "Countdown to the New Year");
        QCOMPARE(layer().prop.value("countdown").toObject().value("boxColour").toString(), QStringLiteral("#0B3D2E"));

        // One of each kind: a lower third joins it; the slides do not touch it.
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Ade Johnson"), QStringLiteral("Lead pastor")));
        row = rowOf(props.props(), "Countdown to the New Year");
        QVERIFY(props.show(rowOf(props.props(), "Pastor Ade Johnson")));
        QVERIFY(layer().prop.contains("countdown") && layer().prop.contains("lowerThird"));
        ui.controller->selectItem(0);
        QVERIFY(ui.controller->goLive(0));
        QVERIFY(layer().prop.contains("countdown"));

        // F3: down with the other props.
        QVERIFY(ui.controller->handleKey(Qt::Key_F3, 0));
        QVERIFY(layer().isEmpty());
        QVERIFY(ui.controller->liveProps().isEmpty());
        QTRY_VERIFY(!qobject_cast<RowModel *>(props.props())->get(row).value("shown").toBool());

        // A countdown on a timer that is started and paused follows it.
        const int sermonProp = rowOf(props.props(), "Sermon");
        QVERIFY(props.show(sermonProp));
        QVERIFY(layer().prop.value("countdown").toObject().value("timer").toObject().contains("pausedMs"));
        const int sermonTimer = rowOf(ui.timers->timers(), "Sermon");
        QVERIFY(ui.timers->start(sermonTimer));
        QVERIFY(layer().prop.value("countdown").toObject().value("timer").toObject().contains("endsAtMs"));
        QVERIFY(ui.timers->pause(sermonTimer));
        QVERIFY(layer().prop.value("countdown").toObject().value("timer").toObject().contains("pausedMs"));
        // Its timer removed: it comes down.
        QVERIFY(ui.timers->remove(sermonTimer));
        QVERIFY(layer().isEmpty());
    }

    // Drawn by the render process in the chosen corner, at 16:9 and 5:4,
    // counting on its own clock between frames, inside the overscan margin.
    void rendererDrawsCornerCountdown_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<double>("overscan");
        QTest::newRow("1920x1080") << QSize(1920, 1080) << 0.0;
        QTest::newRow("1280x1024") << QSize(1280, 1024) << 0.0;
        QTest::newRow("1920x1080 overscan") << QSize(1920, 1080) << 5.0;
    }

    void rendererDrawsCornerCountdown()
    {
        QFETCH(QSize, size);
        QFETCH(double, overscan);
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, size);
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        output.setOverscan(overscan);
        const qint64 wall = 1'800'000'000'000;
        output.setWallClock(wall);
        const qint64 left = ((12LL * 24 + 4) * 3600 + 31 * 60 + 9) * 1000;
        const QColor navy(0x14, 0x21, 0x3D);
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Background).content = Content::fill(navy);
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
            {"countdown", QJsonObject{{"id", "c"}, {"heading", "Countdown to the New Year"},
                                      {"image", QUrl::fromLocalFile(logo).toString()},
                                      {"timer", QJsonObject{{"id", "t"}, {"mode", "countdownToDateTime"}, {"endsAtMs", wall + left}}},
                                      {"corner", "bottomRight"}, {"size", "m"}}}});
        output.setScene(scene);
        QTRY_COMPARE(output.visibleTexts("countdown").value("countdownHeading").toString(), QStringLiteral("Countdown to the New Year"));
        QCOMPARE(output.visibleTexts("countdown").value("countdownTime").toString(), QStringLiteral("12d 04:31:09"));

        QImage frame = output.grab(); // laid out (rows are placed when drawn)

        // In the bottom right corner, whole, inside the overscan margin.
        std::function<QQuickItem *(QQuickItem *)> find = [&](QQuickItem *item) -> QQuickItem * {
            if (!item || !item->isVisible())
                return nullptr;
            if (item->objectName() == QLatin1String("countdownBox"))
                return item;
            for (QQuickItem *child : item->childItems())
                if (QQuickItem *found = find(child))
                    return found;
            return nullptr;
        };
        QQuickItem *box = find(output.window()->contentItem());
        QVERIFY(box);
        const QRectF rect = box->mapRectToScene(QRectF(0, 0, box->width(), box->height()));
        const double insetX = size.width() * overscan / 100.0, insetY = size.height() * overscan / 100.0;
        QVERIFY2(rect.left() > size.width() / 2.0 && rect.top() > size.height() / 2.0,
                 qPrintable(QStringLiteral("%1,%2 %3x%4").arg(rect.x()).arg(rect.y()).arg(rect.width()).arg(rect.height())));
        QVERIFY(rect.right() <= size.width() - insetX - 1 && rect.bottom() <= size.height() - insetY - 1);
        QVERIFY(rect.right() > size.width() - insetX - size.width() * 0.06);
        QVERIFY(rect.bottom() > size.height() - insetY - size.height() * 0.06);
        QVERIFY2(rect.width() > size.width() * 0.15 && rect.width() < size.width() * 0.7, qPrintable(QString::number(rect.width())));

        QTRY_VERIFY((frame = output.grab(), !test::near(test::colourAt(frame, rect.center().x() / size.width(),
                                                                           rect.center().y() / size.height()), navy, 10)));
        QVERIFY(test::textPixelsBetween(frame, rect.top() / size.height(), rect.bottom() / size.height()) > 50);
        // The rest of the screen stays background.
        QVERIFY(test::near(test::colourAt(frame, 0.1, 0.1), navy, 3));
        QVERIFY(test::near(test::colourAt(frame, 0.9, 0.1), navy, 3));
        QVERIFY(test::near(test::colourAt(frame, 0.1, 0.9), navy, 3));
        // LUMEN_SCREENSHOT_DIR: how a corner countdown looks on the output.
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
            QVERIFY(frame.save(dir + QStringLiteral("/corner-countdown-%1x%2%3.png").arg(size.width()).arg(size.height())
                                         .arg(overscan > 0 ? QStringLiteral("-overscan") : QString())));

        // The render process counts by itself: a second later, no new scene.
        output.advanceClock(1000);
        QTRY_COMPARE(output.visibleTexts("countdown").value("countdownTime").toString(), QStringLiteral("12d 04:31:08"));
        // Under a day, then at zero.
        output.advanceClock(left - 1000 - 3600 * 1000);
        QTRY_COMPARE(output.visibleTexts("countdown").value("countdownTime").toString(), QStringLiteral("1:00:00"));
        output.advanceClock(3600 * 1000 + 5000);
        QTRY_COMPARE(output.visibleTexts("countdown").value("countdownTime").toString(), QStringLiteral("0:00"));
    }

    // The Props popover: heading, timer, picture, corner and size, then Add;
    // click it to put it up.
    // Scrolling over the Props popover never scrolls Preview and Live behind
    // it (a real report).
    // On a 1024 x 768 screen, with a lower third, a corner picture and a
    // corner countdown listed and every Colours section open, nothing in the
    // Props popover pokes past its edges.
    // Timers, Props and Message open under the button clicked, not over
    // Preview and Live; on a narrow window they stay inside it.
    void popoversOpenUnderTheirButton()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        const auto rectOf = [](QQuickItem *i) { return i->mapRectToScene(QRectF(0, 0, i->width(), i->height())); };
        for (const QSize size : {QSize(1920, 1009), QSize(1024, 697)}) {
            ui.window->resize(size);
            ui.settle();
            for (const auto &[button, popover] : {std::pair{"timersButton", "timersPopover"}, std::pair{"propsButton", "propsPopover"},
                                                 std::pair{"messageButton", "messagePopover"}}) {
                QVERIFY(ui.click(QString::fromLatin1(button)));
                ui.settle();
                QQuickItem *b = ui.item(QString::fromLatin1(button));
                QQuickItem *p = ui.item(QString::fromLatin1(popover));
                QVERIFY(b && p && p->isVisible());
                const QRectF br = rectOf(b), pr = rectOf(p);
                QVERIFY2(QRectF(0, 0, ui.window->width(), ui.window->height()).contains(pr),
                         qPrintable(QStringLiteral("%1 outside the window at %2").arg(QLatin1String(popover)).arg(size.width())));
                QVERIFY2(pr.top() >= br.bottom() - 1, qPrintable(QStringLiteral("%1 not below its button").arg(QLatin1String(popover))));
                // Starts at its button, unless it would then run past the
                // window's edge (a wide one near the right moves left only as
                // far as it must).
                const qreal expected = qMax<qreal>(16, qMin<qreal>(br.left(), ui.window->width() - pr.width() - 16));
                QVERIFY2(qAbs(pr.left() - expected) <= 1,
                         qPrintable(QStringLiteral("%1 at %2, expected %3 (its button at %4)").arg(QLatin1String(popover))
                                        .arg(pr.left()).arg(expected).arg(br.left())));
                if (size.width() >= 1920 && br.left() + pr.width() <= rectOf(ui.item(QStringLiteral("previewLive"))).left()) {
                    const QRectF live = rectOf(ui.item(QStringLiteral("previewLive")));
                    QVERIFY2(pr.right() <= live.left() + 1,
                             qPrintable(QStringLiteral("%1 reaches over Preview/Live (%2 > %3)").arg(QLatin1String(popover)).arg(pr.right()).arg(live.left())));
                }
                QTest::keyClick(ui.window, Qt::Key_Escape);
                ui.settle();
            }
        }
    }

    void popoverContentStaysInside()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(1024, 697);
        PropsController &props = *ui.props;
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Seyi Orisabinone, Senior Pastor of the Church"), QStringLiteral("Lead pastor")));
        QVERIFY(props.addBug(QUrl::fromLocalFile(logo), QStringLiteral("topRight")));
        QVERIFY(ui.timers->addDateTime(QStringLiteral("New Year"), QStringLiteral("newYear"), QString()));
        QString timer;
        for (const QVariant &choice : props.timerChoices())
            if (choice.toMap().value("name") == QLatin1String("New Year"))
                timer = choice.toMap().value("id").toString();
        QVERIFY(props.addCountdown(QStringLiteral("Countdown to the New Year"), QString(), timer, "bottomRight", "m"));
        QVERIFY(ui.click("propsButton"));
        ui.settle();
        for (int row = 0; row < 3; ++row)
            QVERIFY(ui.click(QStringLiteral("propColours-%1").arg(row)));
        ui.settle();
        QQuickItem *popover = ui.item(QStringLiteral("propsPopover"));
        QVERIFY(popover);
        QQuickItem *box = popover->childItems().isEmpty() ? popover : popover->childItems().constFirst();
        const QRectF edge = box->mapRectToScene(QRectF(0, 0, box->width(), box->height()));
        QVERIFY(QRectF(0, 0, ui.window->width(), ui.window->height()).contains(edge));
        int checked = 0;
        std::function<void(QQuickItem *)> check = [&](QQuickItem *item) {
            for (QQuickItem *child : item->childItems()) {
                if (!child->isVisible() || child->width() <= 0 || child->inherits("QQuickFlickable"))
                    continue;
                ++checked;
                const QRectF r = child->mapRectToScene(QRectF(0, 0, child->width(), child->height()));
                QVERIFY2(r.right() <= edge.right() + 0.5 && r.left() >= edge.left() - 0.5,
                         qPrintable(QStringLiteral("%1 (%2) runs past the popover's side: %3..%4 of %5..%6")
                                        .arg(child->objectName(), QString::fromLatin1(child->metaObject()->className()))
                                        .arg(r.left()).arg(r.right()).arg(edge.left()).arg(edge.right())));
                check(child);
            }
        };
        check(box);
        for (QQuickItem *flick : box->findChildren<QQuickItem *>())
            if (flick->inherits("QQuickFlickable"))
                check(flick->property("contentItem").value<QQuickItem *>());
        QVERIFY2(checked > 60, qPrintable(QStringLiteral("only %1 items looked at").arg(checked)));
    }

    void popoverKeepsTheWheel()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        // Short enough that the column behind can scroll (fonts, and so
        // heights, differ between Windows, macOS and Linux).
        for (int height : {700, 640, 600, 560}) {
            ui.window->resize(1280, height);
            ui.settle();
            QTest::qWait(100);
            QQuickItem *c = ui.item(QStringLiteral("previewLive"));
            QQuickItem *f = nullptr;
            for (QQuickItem *child : c->findChildren<QQuickItem *>())
                if (child->inherits("QQuickFlickable")) { f = child; break; }
            if (f && f->property("contentHeight").toReal() > f->height() + 40)
                break;
        }
        QQuickItem *column = ui.item(QStringLiteral("previewLive"));
        QVERIFY(column);
        QQuickItem *behind = nullptr;
        for (QQuickItem *child : column->findChildren<QQuickItem *>())
            if (child->inherits("QQuickFlickable")) { behind = child; break; }
        QVERIFY(behind);
        // The test's wheel does scroll the column when nothing is over it.
        const auto scrollAt = [&](QPointF at) {
            // A mouse wheel, then a touchpad (pixel steps in a begin/update/end gesture).
            for (int i = 0; i < 30; ++i) {
                QWheelEvent wheel(at, ui.window->mapToGlobal(at), QPoint(), QPoint(0, -240), Qt::NoButton,
                                  Qt::NoModifier, Qt::NoScrollPhase, false);
                QGuiApplication::sendEvent(ui.window, &wheel);
            }
            for (int i = 0; i < 40; ++i) {
                const Qt::ScrollPhase phase = i == 0 ? Qt::ScrollBegin : i == 39 ? Qt::ScrollEnd : Qt::ScrollUpdate;
                QWheelEvent pad(at, ui.window->mapToGlobal(at), QPoint(0, phase == Qt::ScrollEnd ? 0 : -60),
                                QPoint(0, phase == Qt::ScrollEnd ? 0 : -120), Qt::NoButton, Qt::NoModifier, phase, false);
                QGuiApplication::sendEvent(ui.window, &pad);
                QTest::qWait(5);
            }
            QTest::qWait(600); // a wheel flick settles
        };
        scrollAt(column->mapToScene(QPointF(column->width() / 2, column->height() / 2)));
        // Where made-up wheel events do not scroll anything (Windows CI's
        // offscreen windows), there is nothing to compare: skip, saying so.
        if (behind->property("contentY").toReal() <= 0)
            QSKIP(qPrintable(QStringLiteral("a made-up wheel does not scroll here (content %1, view %2, window %3)")
                                 .arg(behind->property("contentHeight").toReal()).arg(behind->height()).arg(ui.window->height())));
        behind->setProperty("contentY", 0);
        QVERIFY(ui.click("propsButton"));
        ui.settle();
        QQuickItem *popover = ui.item(QStringLiteral("propsPopover"));
        QVERIFY(popover);
        // It opens under its button; for this test it is moved over the
        // Preview/Live column (where a wide popover can reach).
        popover->setX(column->mapToScene(QPointF(0, 0)).x() - popover->width() / 2);
        ui.settle();
        QQuickItem *guard = popover->findChild<QQuickItem *>(QStringLiteral("popupWheelGuard"));
        QVERIFY(guard && guard->isVisible());
        if (behind->property("contentHeight").toReal() <= behind->height() + 40)
            QSKIP(qPrintable(QStringLiteral("the column fits at %1 px high: nothing to scroll").arg(ui.window->height())));
        const qreal before = behind->property("contentY").toReal();
        // Over the popover's own list, scrolled well past its end, where the
        // popover is over the Preview/Live column.
        const QPointF at = guard->mapToScene(QPointF(guard->width() - 40, guard->height() / 2));
        QVERIFY(column->contains(column->mapFromScene(at)));
        scrollAt(at);
        QCOMPARE(behind->property("contentY").toReal(), before);
    }

    void cornerCountdownPopover()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.timers->addDateTime(QStringLiteral("New Year"), QStringLiteral("newYear"), QString()));
        QVERIFY(ui.click("propsButton"));
        ui.settle();
        QVERIFY(ui.click("countdownHeadingField"));
        for (const char c : QByteArrayLiteral("Countdown to the New Year"))
            QTest::keyClick(ui.window, c);
        QVERIFY(ui.click("countdownCorner-bottomLeft"));
        QVERIFY(ui.click("countdownSize-l"));
        QVERIFY(ui.click("propAddCountdown")); // the New Year timer is chosen first
        ui.settle();
        const int row = rowOf(ui.props->props(), "Countdown to the New Year");
        QVERIFY(row >= 0);
        QVERIFY(ui.click(QStringLiteral("propRow-%1").arg(row)));
        const QJsonObject part = ui.show.scene().layer(Layer::Props).content.prop.value("countdown").toObject();
        QCOMPARE(part.value("corner").toString(), QStringLiteral("bottomLeft"));
        QCOMPARE(part.value("size").toString(), QStringLiteral("l"));
        QCOMPARE(part.value("timer").toObject().value("mode").toString(), QStringLiteral("countdownToDateTime"));
        QCOMPARE(part.value("image").toString(), QString());
        // The Live frame draws it, with the time counting.
        std::function<QStringList(QQuickItem *)> times = [&](QQuickItem *item) {
            QStringList found;
            if (!item || !item->isVisible())
                return found;
            if (item->objectName() == QLatin1String("countdownTime") && !item->property("text").toString().isEmpty())
                found << item->property("text").toString();
            for (QQuickItem *child : item->childItems())
                found << times(child);
            return found;
        };
        QTRY_VERIFY(times(ui.window->contentItem()).size() == 1);
    }

    void tickerScrolls()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        Scene scene;
        scene.sequence = 1;
        Content message = Content::textContent(QStringLiteral("Parent of 42, please come to the nursery"));
        message.style = QJsonObject{{"ticker", true}};
        scene.layer(Layer::Messages).content = message;
        output.setScene(scene);
        // The visible ticker (each layer has an outgoing and an incoming copy).
        std::function<QQuickItem *(QQuickItem *)> find = [&](QQuickItem *item) -> QQuickItem * {
            if (!item || !item->isVisible())
                return nullptr;
            if (item->objectName() == QLatin1String("tickerText") && !item->property("text").toString().isEmpty())
                return item;
            for (QQuickItem *child : item->childItems()) {
                if (QQuickItem *found = find(child))
                    return found;
            }
            return nullptr;
        };
        QQuickItem *ticker = nullptr;
        QTRY_VERIFY((ticker = find(output.window()->contentItem())) != nullptr);
        const qreal first = ticker->x();
        QTRY_VERIFY(ticker->x() < first - 20); // moving left
    }

    void templatesWithFields()
    {
        QCOMPARE(MessageTemplates::fieldsOf(QStringLiteral("Parent of {number}, please come to {room}; {number}")),
                 (QStringList{"number", "room"}));
        QCOMPARE(MessageTemplates::fill(QStringLiteral("Parent of {number}, please come to the nursery"),
                                        {{"number", " 42 "}}),
                 QStringLiteral("Parent of 42, please come to the nursery"));
        QVERIFY(MessageTemplates::fill(QStringLiteral("Parent of {number}"), {}).isEmpty()); // a field left empty

        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        const int nursery = rowOf(ui.templates->templates(), "Nursery");
        QVERIFY(nursery >= 0); // the three built-in ones
        QCOMPARE(ui.templates->fields(nursery), QStringList{"number"});
        QVERIFY(!ui.templates->show(nursery, {}, false));
        // It says which field is missing, and stops saying so once shown.
        QVERIFY2(ui.templates->message().contains(QStringLiteral("number")), qPrintable(ui.templates->message()));
        QVERIFY(ui.templates->show(nursery, {{"number", "42"}}, true));
        QVERIFY(ui.templates->message().isEmpty());
        const Content shown = ui.show.scene().layer(Layer::Messages).content;
        QCOMPARE(shown.text, QStringLiteral("Parent of 42, please come to the nursery"));
        QCOMPARE(shown.style.value("ticker").toBool(), true);

        QVERIFY(ui.templates->add(QStringLiteral("Room"), QStringLiteral("{group} meets in room {room}")));
        const int room = rowOf(ui.templates->templates(), "Room");
        QCOMPARE(ui.templates->fields(room), (QStringList{"group", "room"}));
        QVERIFY(ui.templates->remove(room));
        QCOMPARE(rowOf(ui.templates->templates(), "Room"), -1);

        // In the Message popover: pick the template, fill the field, Show.
        ui.controller->hideMessage();
        QVERIFY(ui.click("messageButton"));
        ui.settle();
        QVERIFY(ui.click(QStringLiteral("messageTemplate-%1").arg(nursery)));
        ui.settle();
        QVERIFY(ui.click("messageField-0"));
        for (const char c : QByteArrayLiteral("17"))
            QTest::keyClick(ui.window, c);
        QVERIFY(ui.click("messageShow"));
        QCOMPARE(ui.show.scene().layer(Layer::Messages).content.text, QStringLiteral("Parent of 17, please come to the nursery"));
        QVERIFY(!ui.show.scene().layer(Layer::Messages).content.style.value("ticker").toBool());
    }

    // A lower third with no name says why it was not added.
    void lowerThirdNeedsAName()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(!ui.props->addLowerThird(QString(), QStringLiteral("Lead pastor")));
        QVERIFY(!ui.props->message().isEmpty());
        QVERIFY(ui.props->addLowerThird(QStringLiteral("Ade Johnson"), QStringLiteral("Lead pastor")));
        QVERIFY(ui.props->message().isEmpty());
    }

    // A corner picture is a copy, so moving or deleting the original does
    // not break it in the middle of a service.
    void cornerPicturesAreCopied()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QTemporaryDir data;
        QVERIFY(data.isValid());
        const QString folder = data.filePath(QStringLiteral("props"));
        ui.props->setPictureFolder(folder);
        QVERIFY(ui.props->addBug(QUrl::fromLocalFile(logo), QStringLiteral("bottomLeft")));
        const int bug = rowOf(ui.props->props(), "bars-720p");
        QVERIFY(bug >= 0);
        QVERIFY(ui.props->show(bug));
        const QString image = QUrl(ui.show.scene().layer(Layer::Props).content.prop.value("bug").toObject().value("image").toString()).toLocalFile();
        QVERIFY2(image.startsWith(folder + u'/'), qPrintable(image));
        QVERIFY(QFileInfo(image).isFile());
        QCOMPARE(QFileInfo(image).size(), QFileInfo(logo).size());
    }

    // Remove asks once more ("Sure?") before a prop goes.
    void removeAsksOnce()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.props->addLowerThird(QStringLiteral("Ade Johnson"), QStringLiteral("Lead pastor")));
        QVERIFY(ui.click("propsButton"));
        QTRY_VERIFY(ui.item("propRemove-0"));
        QVERIFY(ui.click("propRemove-0"));
        QCOMPARE(ui.props->props()->property("count").toInt(), 1); // armed, not gone
        QCOMPARE(ui.item("propRemove-0")->property("text").toString(), QStringLiteral("Sure?"));
        QVERIFY(ui.click("propRemove-0"));
        QTRY_COMPARE(ui.props->props()->property("count").toInt(), 0);
    }

    void propsPopover()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.click("propsButton"));
        ui.settle();
        QVERIFY(ui.click("propLine1"));
        for (const char c : QByteArrayLiteral("Sister Ngozi"))
            QTest::keyClick(ui.window, c);
        QVERIFY(ui.click("propLine2"));
        for (const char c : QByteArrayLiteral("Choir director"))
            QTest::keyClick(ui.window, c);
        QVERIFY(ui.click("propAddLowerThird"));
        ui.settle();
        const int row = rowOf(ui.props->props(), "Sister Ngozi");
        QVERIFY(row >= 0);
        QVERIFY(ui.click(QStringLiteral("propRow-%1").arg(row)));
        QCOMPARE(ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject().value("line2").toString(),
                 QStringLiteral("Choir director"));
        QVERIFY(ui.click(QStringLiteral("propRow-%1").arg(row))); // and down again
        QVERIFY(ui.show.scene().layer(Layer::Props).content.isEmpty());

        // Keyboard only: Enter in the name goes on to the title, Enter adds.
        QVERIFY(ui.click("propLine1"));
        for (const char c : QByteArrayLiteral("Brother Tunde"))
            QTest::keyClick(ui.window, c);
        QTest::keyClick(ui.window, Qt::Key_Return);
        for (const char c : QByteArrayLiteral("Usher"))
            QTest::keyClick(ui.window, c);
        QTest::keyClick(ui.window, Qt::Key_Return);
        QTRY_VERIFY(rowOf(ui.props->props(), "Brother Tunde") >= 0);
    }
};

QTEST_MAIN(TestProps)
#include "tst_props.moc"
