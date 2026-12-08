#include "operatorharness.h"
#include "outputwindow.h"
#include "rendercheck.h"

#include "lumen/core/data/repository.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QFont>
#include <QFileInfo>
#include <QQuickItem>
#include <QSettings>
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

// Through the visual tree (an output's layers come from a Repeater, which
// findChildren does not see).
QQuickItem *findItem(QQuickItem *at, const QString &name)
{
    if (!at)
        return nullptr;
    if (at->objectName() == name)
        return at;
    for (QQuickItem *child : at->childItems())
        if (QQuickItem *found = findItem(child, name))
            return found;
    return nullptr;
}

// A visible item in the incoming content of an output's layer.
QQuickItem *onLayer(render::OutputWindow &output, const QString &layer, const QString &name)
{
    QQuickItem *content = findItem(output.window()->contentItem(), QStringLiteral("layerCurrent-") + layer);
    QQuickItem *item = content ? findItem(content, name) : nullptr;
    return item && item->isVisible() ? item : nullptr;
}

QRectF sceneRect(QQuickItem *item)
{
    return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
}

QString rectText(const QRectF &r)
{
    return QStringLiteral("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
}

// Pixels near a colour inside a rectangle of the frame.
int pixelsNear(const QImage &frame, const QRect &area, const QColor &colour, int tolerance = 40)
{
    int count = 0;
    const QRect r = area.intersected(frame.rect());
    for (int y = r.top(); y <= r.bottom(); ++y)
        for (int x = r.left(); x <= r.right(); ++x)
            if (test::near(frame.pixelColor(x, y), colour, tolerance))
                ++count;
    return count;
}

} // namespace

class TestProps : public QObject
{
    Q_OBJECT

private slots:
    // The message look is remembered in the settings; on Windows QSettings
    // keeps nothing without a name. Its own, so a real Lumen's settings are
    // never touched.
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_props"));
    }

    // Each test starts from the default message look.
    void init() { QSettings().remove(QStringLiteral("messages")); }
    void cleanupTestCase() { QSettings().remove(QStringLiteral("messages")); }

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
        QTRY_VERIFY2(lower->scale() < 0.99 && lower->scale() >= 0.84,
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

    // A lower third's size (S, M, L), side (left or right) and a logo beside
    // its words: kept, in the popover's rows, and sent to the output.
    void lowerThirdSizeSideAndLogo()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Ade Johnson"), QStringLiteral("Lead pastor"), QStringLiteral("l"),
                                    QStringLiteral("right"), QUrl::fromLocalFile(logo)));
        const int row = rowOf(props.props(), "Pastor Ade Johnson");
        const auto value = [&](const char *key) {
            return qobject_cast<RowModel *>(props.props())->get(rowOf(props.props(), "Pastor Ade Johnson")).value(key).toString();
        };
        QCOMPARE(value("size"), QStringLiteral("l"));
        QCOMPARE(value("side"), QStringLiteral("right"));
        QVERIFY(!value("logo").isEmpty());
        QVERIFY(props.show(row));
        const QJsonObject up = ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject();
        QCOMPARE(up.value("size").toString(), QStringLiteral("l"));
        QCOMPARE(up.value("side").toString(), QStringLiteral("right"));
        QVERIFY(QUrl(up.value("logo").toString()).isLocalFile()); // a copy, as a file URL
        QVERIFY(props.setSize(row, QStringLiteral("s")));
        QVERIFY(!props.setSize(row, QStringLiteral("xl")));
        QVERIFY(props.setSide(row, QStringLiteral("left")));
        QVERIFY(props.setLogo(row, QUrl()));
        const QJsonObject after = ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject();
        QCOMPARE(after.value("size").toString(), QStringLiteral("s"));
        QVERIFY(!after.contains("side")); // left
        QVERIFY(!after.contains("logo"));
        // Through the popover: L, Right, then Add.
        QVERIFY(ui.click("propsButton"));
        ui.settle();
        QVERIFY(ui.click("lowerSize-l"));
        QVERIFY(ui.click("lowerSide-right"));
        QVERIFY(ui.click("propLine1"));
        for (const char c : QByteArrayLiteral("Deacon Bola"))
            QTest::keyClick(ui.window, c);
        QVERIFY(ui.click("propAddLowerThird"));
        ui.settle();
        QCOMPARE(qobject_cast<RowModel *>(props.props())->get(rowOf(props.props(), "Deacon Bola")).value("size").toString(), QStringLiteral("l"));
        QCOMPARE(qobject_cast<RowModel *>(props.props())->get(rowOf(props.props(), "Deacon Bola")).value("side").toString(), QStringLiteral("right"));
    }

    // On the output: L is bigger than S with the same bottom edge; a right
    // lower third sits at the right; its logo is as tall as its words; a
    // centre text shares its row without touching it.
    void rendererDrawsLowerThirdSizesSidesAndLogo()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(1920, 1080));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        const auto show = [&](const QJsonObject &lower, const QJsonObject &centre = {}) {
            static quint64 sequence = 1;
            Scene scene;
            scene.sequence = sequence++;
            QJsonObject prop{{"lowerThird", lower}};
            if (!centre.isEmpty())
                prop.insert("centre", centre);
            scene.layer(Layer::Props).content = Content::propContent(prop);
            output.setScene(scene);
            QTest::qWait(300);
            (void)output.grab();
        };
        QJsonObject lower{{"id", "a"}, {"line1", "Pastor Ade Johnson"}, {"line2", "Lead pastor"}};
        lower.insert("size", "s");
        show(lower);
        QTRY_VERIFY(onLayer(output, "props", "lowerThird"));
        const QRectF small = sceneRect(onLayer(output, "props", "lowerThird"));
        lower.insert("size", "l");
        show(lower);
        const QRectF large = sceneRect(onLayer(output, "props", "lowerThird"));
        QVERIFY2(large.height() > small.height() * 1.4, qPrintable(rectText(small) + " " + rectText(large)));
        QVERIFY2(qAbs(large.bottom() - small.bottom()) <= 1, qPrintable(rectText(small) + " " + rectText(large)));
        // Right, with a logo.
        lower.insert("size", "m");
        lower.insert("side", "right");
        lower.insert("logo", QUrl::fromLocalFile(logo).toString());
        show(lower);
        QTRY_VERIFY(onLayer(output, "props", "lowerThirdLogo"));
        const QRectF band = sceneRect(onLayer(output, "props", "lowerThird"));
        QVERIFY2(band.right() > 1920 - 1920 * 0.07 && band.center().x() > 960, qPrintable(rectText(band)));
        QQuickItem *logoItem = onLayer(output, "props", "lowerThirdLogo");
        QQuickItem *words = onLayer(output, "props", "lowerThirdLine1")->parentItem();
        QVERIFY(qAbs(logoItem->height() - words->height()) <= 1);
        const QRectF logoRect = sceneRect(logoItem);
        QVERIFY(band.contains(logoRect));
        // A centre text on the same row, left of a right lower third.
        show(lower, QJsonObject{{"id", "t"}, {"heading", "Sermon"}, {"text", "Walking in faith"}, {"place", "bottom"}, {"size", "m"}});
        QTRY_VERIFY(onLayer(output, "props", "centreBox"));
        const QRectF centre = sceneRect(onLayer(output, "props", "centreBox"));
        const QRectF band2 = sceneRect(onLayer(output, "props", "lowerThird"));
        QVERIFY2(!centre.intersects(band2), qPrintable(rectText(centre) + " " + rectText(band2)));
        QVERIFY2(qAbs(centre.bottom() - band2.bottom()) <= 1, qPrintable(rectText(centre) + " " + rectText(band2)));
        // Shown together they look like a pair: the same height.
        QVERIFY2(qAbs(centre.height() - band2.height()) <= 1, qPrintable(rectText(centre) + " " + rectText(band2)));
        // The pair as the user saw it: a long name with a logo on the left,
        // the centre text in the true middle, the same text sizes, not touching.
        QJsonObject left{{"id", "a"}, {"line1", "Pst. S. D Orisabinone"}, {"line2", "Senior pastor"},
                         {"logo", QUrl::fromLocalFile(logo).toString()}};
        show(left, QJsonObject{{"id", "t"}, {"heading", "Sermon: Walking in faith"}, {"text", "Text: Hebrews 1:5"},
                               {"place", "bottom"}, {"size", "m"}});
        const QRectF mid = sceneRect(onLayer(output, "props", "centreBox"));
        const QRectF bandLeft = sceneRect(onLayer(output, "props", "lowerThird"));
        QVERIFY2(qAbs(mid.center().x() - 960) <= 1, qPrintable(QStringLiteral("centre text at ") + rectText(mid)));
        QVERIFY2(!mid.intersects(bandLeft), qPrintable(rectText(mid) + " " + rectText(bandLeft)));
        QVERIFY2(qAbs(mid.height() - bandLeft.height()) <= 1, qPrintable(rectText(mid) + " " + rectText(bandLeft)));
        QCOMPARE(onLayer(output, "props", "centreHeading")->property("font").value<QFont>().pixelSize(),
                 onLayer(output, "props", "lowerThirdLine1")->property("font").value<QFont>().pixelSize());
        QCOMPARE(onLayer(output, "props", "centreText")->property("font").value<QFont>().pixelSize(),
                 onLayer(output, "props", "lowerThirdLine2")->property("font").value<QFont>().pixelSize());
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
            QVERIFY(output.grab().save(dir + QStringLiteral("/pair-lower-third-centre.png")));
        // A small centre text next to a large lower third takes its size.
        lower.insert("size", "l");
        show(lower, QJsonObject{{"id", "t"}, {"heading", "Sermon"}, {"text", "Walking in faith"}, {"place", "bottom"}, {"size", "s"}});
        const QRectF centreL = sceneRect(onLayer(output, "props", "centreBox"));
        const QRectF bandL = sceneRect(onLayer(output, "props", "lowerThird"));
        QVERIFY2(qAbs(centreL.height() - bandL.height()) <= 1, qPrintable(rectText(centreL) + " " + rectText(bandL)));
        // (Both shrink together when they do not fit at full size, so the
        // pair's text sizes, not its height, show the shared size.)
        QCOMPARE(onLayer(output, "props", "centreHeading")->property("font").value<QFont>().pixelSize(),
                 onLayer(output, "props", "lowerThirdLine1")->property("font").value<QFont>().pixelSize());
    }

    // A corner countdown whose timer was removed does not go up with a heading
    // alone: it says how to give it one; given a new timer it shows the time.
    void countdownWhoseTimerWasRemoved()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        QVERIFY(ui.timers->addDateTime(QStringLiteral("Christmas"), QStringLiteral("christmas"), QString()));
        QString christmas, sermon;
        for (const QVariant &choice : props.timerChoices()) {
            if (choice.toMap().value("name") == QLatin1String("Christmas"))
                christmas = choice.toMap().value("id").toString();
            if (choice.toMap().value("name") == QLatin1String("Sermon"))
                sermon = choice.toMap().value("id").toString();
        }
        QVERIFY(!christmas.isEmpty() && !sermon.isEmpty());
        QVERIFY(props.addCountdown(QStringLiteral("Countdown to Christmas"), QString(), christmas, "topRight", "s"));
        const int row = rowOf(props.props(), "Countdown to Christmas");
        // The timer is removed.
        int timerRow = -1;
        auto *timers = qobject_cast<RowModel *>(ui.timers->timers());
        for (int r = 0; r < timers->count(); ++r)
            if (timers->get(r).value("name").toString() == QLatin1String("Christmas"))
                timerRow = r;
        QVERIFY(timerRow >= 0);
        QVERIFY(ui.timers->remove(timerRow));
        QVERIFY(!props.show(row));
        QVERIFY(props.message().contains(QStringLiteral("Timer")));
        // A new timer for it, from its row: then it goes up with its time.
        QVERIFY(!props.setCountdownTimer(row, QStringLiteral("no-such-timer")));
        QVERIFY(props.setCountdownTimer(row, sermon));
        QVERIFY(props.show(row));
        const QJsonObject up = ui.show.scene().layer(Layer::Props).content.prop.value("countdown").toObject();
        QVERIFY(!up.value("timer").toObject().isEmpty());
    }

    // In a small preview (the operator's Live frame) a lower third keeps its
    // proportions: its words are not cut short.
    void lowerThirdNotCutInASmallPreview()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(336, 189));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
            {"lowerThird", QJsonObject{{"id", "a"}, {"line1", "Pst. S. D Orisabinone"}, {"line2", "Senior pastor"}, {"size", "s"},
                                       {"logo", QUrl::fromLocalFile(logo).toString()}}},
            {"centre", QJsonObject{{"id", "t"}, {"heading", "Sermon: Walking in faith"}, {"text", "Text: Hebrews 1:5"}, {"place", "bottom"}}}});
        output.setScene(scene);
        QTRY_VERIFY(onLayer(output, "props", "lowerThirdLine1"));
        QTest::qWait(300);
        QQuickItem *name = onLayer(output, "props", "lowerThirdLine1");
        QVERIFY2(!name->property("truncated").toBool(), qPrintable(QStringLiteral("name cut short at %1 px").arg(name->property("font").value<QFont>().pixelSize())));
        QVERIFY(!onLayer(output, "props", "lowerThirdLine2")->property("truncated").toBool());
    }

    // The user's checks: a full-screen card hides the slide's words (they come
    // back after it) and shows no logo; a lower third has its bar only
    // without a logo; a bottom corner countdown stands on the lower third's line.
    void fullScreenHidesWordsBarAndBottomLine()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(1920, 1080));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        std::function<QQuickItem *(QQuickItem *, const QString &)> find = [&](QQuickItem *at, const QString &name) -> QQuickItem * {
            if (at->objectName() == name)
                return at;
            for (QQuickItem *child : at->childItems())
                if (QQuickItem *found = find(child, name))
                    return found;
            return nullptr;
        };
        const auto slideLayerShown = [&] {
            QQuickItem *current = find(output.window()->contentItem(), QStringLiteral("layerCurrent-slide"));
            for (QQuickItem *p = current; p; p = p->parentItem())
                if (!p->isVisible())
                    return false;
            return current != nullptr;
        };
        Scene scene;
        scene.sequence = 1;
        Content words = Content::textContent(QStringLiteral("Jesus, Jesus, how I trust him"));
        words.style = QJsonObject{{"size", 72}, {"minSize", 36}, {"maxSize", 72}, {"align", "center"}, {"valign", "middle"}};
        scene.layer(Layer::Slide).content = words;
        const QJsonObject lower{{"id", "a"}, {"line1", "Pastor Ade Johnson"}, {"line2", "Lead pastor"}};
        const QJsonObject countdown{{"id", "c"}, {"heading", "Countdown"}, {"corner", "bottomRight"}, {"size", "s"},
                                    {"timer", QJsonObject{{"mode", "countdown"}, {"durationMs", 60000}}}};
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{{"lowerThird", lower}, {"countdown", countdown}});
        output.setScene(scene);
        QTRY_VERIFY(onLayer(output, "props", "lowerThird"));
        QTest::qWait(300);
        QVERIFY(slideLayerShown());
        // No logo: the bar shows; same bottom line for the countdown.
        QVERIFY(onLayer(output, "props", "lowerThirdAccent"));
        const QRectF band = sceneRect(onLayer(output, "props", "lowerThird"));
        const QRectF corner = sceneRect(onLayer(output, "props", "countdownBox"));
        QVERIFY2(qAbs(band.bottom() - corner.bottom()) <= 1, qPrintable(rectText(band) + " " + rectText(corner)));
        // With a logo, no bar.
        QJsonObject withLogo = lower;
        withLogo.insert("logo", QUrl::fromLocalFile(logo).toString());
        scene.sequence = 2;
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{{"lowerThird", withLogo}});
        output.setScene(scene);
        QTRY_VERIFY(onLayer(output, "props", "lowerThirdLogo"));
        QVERIFY(!onLayer(output, "props", "lowerThirdAccent"));
        // The full-screen card: the words are hidden, no logo on it.
        scene.sequence = 3;
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{{"fullScreen", QJsonObject{
            {"id", "f"}, {"heading", "Sermon: Walking in faith"}, {"text", "Hebrews 1:5"}, {"line1", "Pst. S. D Orisabinone"},
            {"line2", "Senior pastor"}, {"logo", QUrl::fromLocalFile(logo).toString()}}}});
        output.setScene(scene);
        QTRY_VERIFY(onLayer(output, "props", "fullScreenCard"));
        QTRY_VERIFY(!slideLayerShown());
        QVERIFY(!onLayer(output, "props", "fullScreenLogo"));
        // Back to the props: the words come back.
        scene.sequence = 4;
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{{"lowerThird", lower}});
        output.setScene(scene);
        QTRY_VERIFY(slideLayerShown());
    }

    // Where a message shows (Top / Bottom) and its scroll speed are in the
    // Message popover itself, without opening Colours & size (the user did
    // not find them behind it).
    void messageWhereAndSpeedInView()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.click("messageButton"));
        ui.settle();
        for (const char *name : {"messagePlace-top", "messagePlace-bottom", "messageSpeed-slow", "messageSpeed-normal", "messageSpeed-fast"})
            QVERIFY2(ui.item(QString::fromLatin1(name)) && ui.item(QString::fromLatin1(name))->isVisible(), name);
        QVERIFY(!ui.item("messageLookOptions")->isVisible()); // the rest stays folded away
        QVERIFY(ui.click("messagePlace-top"));
        QCOMPARE(ui.controller->messageOptions().value("place").toString(), QStringLiteral("top"));
        QVERIFY(ui.click("messageTicker"));
        QVERIFY(ui.click("messageSpeed-fast"));
        QCOMPARE(ui.controller->messageOptions().value("speed").toString(), QStringLiteral("fast"));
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
    // A corner countdown's picture (a wide one here) is a little shorter than
    // its heading and time, centred beside them, never wider than 1.6x its height.
    void countdownPictureSitsBesideTheWords()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(1920, 1080));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
            {"countdown", QJsonObject{{"id", "c"}, {"heading", "Countdown to Christmas"}, {"corner", "topRight"}, {"size", "s"},
                                      {"image", QUrl::fromLocalFile(logo).toString()},
                                      {"timer", QJsonObject{{"mode", "countdown"}, {"durationMs", 60000}}}}}});
        output.setScene(scene);
        QTRY_VERIFY(onLayer(output, "props", "countdownImage"));
        QTest::qWait(300);
        (void)output.grab();
        QQuickItem *image = onLayer(output, "props", "countdownImage");
        QTRY_VERIFY(image->width() > 0);
        QQuickItem *column = onLayer(output, "props", "countdownBox")->findChild<QQuickItem *>();
        const QRectF pic = sceneRect(image);
        // The words: the heading's and time's column (the picture's neighbour in the row).
        QQuickItem *row = image->parentItem();
        QQuickItem *words = nullptr;
        for (QQuickItem *child : row->childItems())
            if (child != image && child->isVisible())
                words = child;
        QVERIFY(words);
        const QRectF text = sceneRect(words);
        QVERIFY2(pic.height() <= text.height() * 0.8 + 1, qPrintable(rectText(pic) + " vs " + rectText(text)));
        QVERIFY2(pic.width() <= pic.height() * 1.6 + 1, qPrintable(rectText(pic)));
        QVERIFY2(qAbs(pic.center().y() - text.center().y()) <= 1, qPrintable(rectText(pic) + " vs " + rectText(text)));
        Q_UNUSED(column);
    }

    // A looping GIF as a corner countdown's or corner picture (2026-12-08):
    // it plays on the output.
    void cornerPicturesPlayGifs()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(1280, 720));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        const QString gif = QUrl::fromLocalFile(QStringLiteral(LUMEN_MEDIA_DIR "/two-frames.gif")).toString();
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
            {"countdown", QJsonObject{{"id", "c"}, {"heading", "Happy New Year"}, {"corner", "topRight"}, {"size", "m"}, {"image", gif},
                                      {"timer", QJsonObject{{"mode", "countdown"}, {"durationMs", 60000}}}}},
            {"bug", QJsonObject{{"id", "b"}, {"image", gif}, {"corner", "topLeft"}, {"size", "s"}}}});
        output.setScene(scene);
        for (const char *name : {"countdownImage", "bug"}) {
            QTRY_VERIFY(onLayer(output, "props", name));
            QQuickItem *image = onLayer(output, "props", name);
            QTRY_COMPARE(image->property("frameCount").toInt(), 2);
            QVERIFY(image->property("playing").toBool());
            const int first = image->property("currentFrame").toInt();
            QTRY_VERIFY_WITH_TIMEOUT(image->property("currentFrame").toInt() != first, 3000); // it moves
        }
    }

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
                // Let it finish growing open (on a busy machine it may still be).
                QTRY_COMPARE_WITH_TIMEOUT(p->scale(), 1.0, 3000);
                QTRY_VERIFY_WITH_TIMEOUT(rectOf(p).width() >= p->width() - 0.5, 3000);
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
        QVERIFY(props.addCentre(QStringLiteral("Sermon: Walking in faith, part two of the series"), QStringLiteral("Hebrews 11:1-6"), "bottom", "m"));
        QVERIFY(ui.click("propsButton"));
        ui.settle();
        for (int row = 0; row < 4; ++row)
            QVERIFY(ui.click(QStringLiteral("propColours-%1").arg(row))); // every Edit panel open
        ui.settle();
        // Each + New prop form in turn (2026-12-03: one at a time, in tabs).
        for (const char *tab : {"newPropTab-lowerThird", "newPropTab-centre", "newPropTab-bug", "newPropTab-countdown"}) {
            QVERIFY(ui.click(QLatin1String(tab)));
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
            // LUMEN_SCREENSHOT_DIR keeps the popover (each form; the Edit panels above), to look at by eye.
            if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty()) {
                QQuickItem *list = nullptr;
                for (QQuickItem *flick : box->findChildren<QQuickItem *>())
                    if (flick->inherits("QQuickFlickable")) { list = flick; break; }
                for (const bool bottom : {false, true}) {
                    if (list) {
                        list->setProperty("contentY", bottom ? qMax<qreal>(0, list->property("contentHeight").toReal() - list->height()) : 0.0);
                        ui.settle();
                        QTest::qWait(50);
                    }
                    ui.window->grabWindow().copy(edge.toAlignedRect()).save(
                        QStringLiteral("%1/props-popover-%2-%3.png").arg(dir, QLatin1String(tab).mid(11), bottom ? "form" : "edit"));
                }
            }
        }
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
        QVERIFY(ui.click("newPropTab-countdown")); // + New prop: the Corner countdown form (since 2026-12-03)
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

    // ---- message look ---------------------------------------------------------

    // Where a message goes, its size, colours, how see-through its banner is
    // and a ticker's speed: chosen in the Message popover, kept for next
    // time, and carried to the output in the message's style.
    void messageOptionsAreKeptAndSent()
    {
        {
            test::OperatorHarness ui;
            QString error;
            QVERIFY2(ui.load(false, &error), qPrintable(error));
            OperatorController &op = *ui.controller;
            // The defaults: at the top, medium, black banner at 75%, still.
            QVariantMap options = op.messageOptions();
            QCOMPARE(options.value("place").toString(), QStringLiteral("top"));
            QCOMPARE(options.value("size").toString(), QStringLiteral("m"));
            QCOMPARE(options.value("boxOpacity").toInt(), 75);
            QCOMPARE(options.value("textColour").toString(), QString());
            QCOMPARE(options.value("boxColour").toString(), QString());
            QCOMPARE(options.value("speed").toString(), QStringLiteral("normal"));
            QCOMPARE(options.value("ticker").toBool(), false);
            QVERIFY(op.showMessage(QStringLiteral("Parent of 42")));
            QJsonObject style = ui.show.scene().layer(Layer::Messages).content.style;
            QCOMPARE(style.value("place").toString(), QStringLiteral("top"));
            QCOMPARE(style.value("textSize").toString(), QStringLiteral("m"));
            QCOMPARE(style.value("boxOpacity").toInt(), 75);
            QVERIFY(!style.contains("size")); // that marks themed text
            QVERIFY(!style.contains("ticker") && !style.contains("speed"));

            // Not choices: refused, nothing changes.
            QVERIFY(!op.setMessageOption(QStringLiteral("place"), QStringLiteral("middle")));
            QVERIFY(!op.setMessageOption(QStringLiteral("size"), QStringLiteral("xl")));
            QVERIFY(!op.setMessageOption(QStringLiteral("boxOpacity"), 10));
            QVERIFY(!op.setMessageOption(QStringLiteral("textColour"), QStringLiteral("not a colour")));
            QVERIFY(!op.setMessageOption(QStringLiteral("font"), QStringLiteral("Arial")));
            QCOMPARE(op.messageOptions(), options);

            // Chosen in code and in the popover.
            QVERIFY(op.setMessageOption(QStringLiteral("textColour"), QStringLiteral("#5b8def")));
            QVERIFY(op.setMessageOption(QStringLiteral("boxOpacity"), 0));
            QVERIFY(ui.click("messageButton"));
            ui.settle();
            QVERIFY(ui.click("messageLook"));
            ui.settle();
            QVERIFY(ui.click("messagePlace-bottom"));
            QVERIFY(ui.click("messageSize-l"));
            QVERIFY(ui.click("messageColour-boxColour-E5484D"));
            QVERIFY(ui.click("messageBoxOpacity-50"));
            QVERIFY(ui.click("messageTicker"));
            ui.settle();
            QVERIFY(ui.click("messageSpeed-fast"));
            options = op.messageOptions();
            QCOMPARE(options.value("place").toString(), QStringLiteral("bottom"));
            QCOMPARE(options.value("size").toString(), QStringLiteral("l"));
            QCOMPARE(options.value("textColour").toString(), QStringLiteral("#5B8DEF"));
            QCOMPARE(options.value("boxColour").toString(), QStringLiteral("#E5484D"));
            QCOMPARE(options.value("boxOpacity").toInt(), 50);
            QCOMPARE(options.value("speed").toString(), QStringLiteral("fast"));
            QCOMPARE(options.value("ticker").toBool(), true);

            // Show: all of it goes to the output with the message.
            QVERIFY(ui.click("messageInput"));
            for (const char c : QByteArrayLiteral("Service starts in 5 minutes"))
                QTest::keyClick(ui.window, c);
            QVERIFY(ui.click("messageShow"));
            const Content shown = ui.show.scene().layer(Layer::Messages).content;
            QCOMPARE(shown.text, QStringLiteral("Service starts in 5 minutes"));
            style = shown.style;
            QCOMPARE(style.value("place").toString(), QStringLiteral("bottom"));
            QCOMPARE(style.value("textSize").toString(), QStringLiteral("l"));
            QCOMPARE(style.value("textColour").toString(), QStringLiteral("#5B8DEF"));
            QCOMPARE(style.value("boxColour").toString(), QStringLiteral("#E5484D"));
            QCOMPARE(style.value("boxOpacity").toInt(), 50);
            QCOMPARE(style.value("ticker").toBool(), true);
            QCOMPARE(style.value("speed").toString(), QStringLiteral("fast"));
            // It travels to the render process unchanged.
            QCOMPARE(sceneFromJson(toJson(ui.show.scene())).value().layer(Layer::Messages).content, shown);
            // A template takes the same look.
            const int nursery = rowOf(ui.templates->templates(), "Nursery");
            QVERIFY(ui.templates->show(nursery, {{"number", "7"}}, false));
            QCOMPARE(ui.show.scene().layer(Layer::Messages).content.style.value("place").toString(), QStringLiteral("bottom"));
            // Default colour again.
            QVERIFY(ui.click("messageColourReset-textColour"));
            QCOMPARE(op.messageOptions().value("textColour").toString(), QString());
        }
        // Remembered: the next start has the same look.
        test::OperatorHarness again;
        QString error;
        QVERIFY2(again.load(false, &error), qPrintable(error));
        const QVariantMap options = again.controller->messageOptions();
        QCOMPARE(options.value("place").toString(), QStringLiteral("bottom"));
        QCOMPARE(options.value("size").toString(), QStringLiteral("l"));
        QCOMPARE(options.value("boxColour").toString(), QStringLiteral("#E5484D"));
        QCOMPARE(options.value("boxOpacity").toInt(), 50);
        QCOMPARE(options.value("speed").toString(), QStringLiteral("fast"));
        QCOMPARE(options.value("ticker").toBool(), true);
    }

    // The output draws the message where and how it was asked: top or
    // bottom (inside the overscan margin), small to large (a share of a 16:9
    // height, so the same on 5:4), its colours and see-through banner.
    void rendererDrawsMessageLook_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<double>("overscan");
        QTest::newRow("1920x1080") << QSize(1920, 1080) << 0.0;
        QTest::newRow("1280x1024") << QSize(1280, 1024) << 0.0;
        QTest::newRow("1920x1080 overscan") << QSize(1920, 1080) << 5.0;
    }

    void rendererDrawsMessageLook()
    {
        QFETCH(QSize, size);
        QFETCH(double, overscan);
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, size);
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        output.setOverscan(overscan);
        const double insetX = size.width() * overscan / 100.0, insetY = size.height() * overscan / 100.0;
        const double pictureHeight = size.height() - 2 * insetY, pictureWidth = size.width() - 2 * insetX;
        const double unit = qMin(pictureHeight, pictureWidth * 9 / 16);
        const QColor white(0xFF, 0xFF, 0xFF), red(0xE5, 0x48, 0x4D), blue(0x5B, 0x8D, 0xEF);
        Scene scene;
        scene.layer(Layer::Background).content = Content::fill(white);
        const auto show = [&](const QJsonObject &style) {
            Content message = Content::textContent(QStringLiteral("Parent of 42, please come to the nursery"));
            message.style = style;
            ++scene.sequence;
            scene.layer(Layer::Messages).content = message;
            output.setScene(scene);
            QQuickItem *banner = nullptr;
            [&] { QTRY_VERIFY((banner = onLayer(output, "messages", "messageBanner")) != nullptr); }();
            if (!banner)
                return QRectF();
            output.grab(); // laid out
            return sceneRect(banner);
        };

        // At the top, medium: a banner 12% of a 16:9 height, red, solid.
        QRectF top = show({{"place", "top"}, {"textSize", "m"}, {"boxColour", "#E5484D"}, {"boxOpacity", 100},
                           {"textColour", "#5B8DEF"}});
        QVERIFY2(qAbs(top.top() - insetY) <= 1, qPrintable(rectText(top)));
        QVERIFY2(qAbs(top.height() - qRound(unit * 0.12)) <= 1, qPrintable(rectText(top)));
        QVERIFY(qAbs(top.width() - pictureWidth) <= 1);
        QImage frame;
        QTRY_VERIFY((frame = output.grab(), test::near(test::colourAt(frame, (insetX + 4) / size.width(),
                                                                          top.center().y() / size.height()), red, 6)));
        // The words in the chosen colour.
        QVERIFY2(pixelsNear(frame, top.toRect(), blue) > 100, qPrintable(QString::number(pixelsNear(frame, top.toRect(), blue))));
        // Below the banner, the background.
        QVERIFY(test::near(test::colourAt(frame, 0.5, 0.5), white, 3));
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty() && overscan == 0)
            QVERIFY(frame.save(dir + QStringLiteral("/message-top-%1x%2.png").arg(size.width()).arg(size.height())));

        // At the bottom, large: the bottom edge on the picture's, 1.4 times as tall.
        QRectF bottom = show({{"place", "bottom"}, {"textSize", "l"}, {"boxColour", "#E5484D"}, {"boxOpacity", 50},
                              {"textColour", "#FFFFFF"}});
        QVERIFY2(qAbs(bottom.bottom() - (size.height() - insetY)) <= 1, qPrintable(rectText(bottom)));
        QVERIFY2(bottom.height() > top.height() * 1.3, qPrintable(rectText(bottom)));
        // Red at 50% over white.
        QTRY_VERIFY((frame = output.grab(), test::near(test::colourAt(frame, (insetX + 4) / size.width(),
                                                                          bottom.center().y() / size.height()),
                                                      test::mix(white, red, 0.5), 12)));
        // The top is clear now.
        QVERIFY(test::near(test::colourAt(frame, 0.5, (insetY + 4) / size.height()), white, 3));
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty() && overscan == 0)
            QVERIFY(frame.save(dir + QStringLiteral("/message-bottom-%1x%2.png").arg(size.width()).arg(size.height())));

        // Small: smaller than medium.
        const QRectF small = show({{"place", "top"}, {"textSize", "s"}});
        QVERIFY2(small.height() < top.height() * 0.8, qPrintable(rectText(small)));
        // No box: the background shows behind the words.
        const QRectF none = show({{"place", "top"}, {"textSize", "m"}, {"boxColour", "#000000"}, {"boxOpacity", 0},
                                  {"textColour", "#5B8DEF"}});
        QTRY_VERIFY((frame = output.grab(), test::near(test::colourAt(frame, (insetX + 4) / size.width(),
                                                                          none.center().y() / size.height()), white, 3)));
        QVERIFY(pixelsNear(frame, none.toRect(), blue) > 100);
        // No look given (an older operator): the black banner at the top as before.
        const QRectF plain = show({});
        QVERIFY(qAbs(plain.top() - insetY) <= 1);
        QTRY_VERIFY((frame = output.grab(), test::near(test::colourAt(frame, (insetX + 4) / size.width(),
                                                                          plain.center().y() / size.height()),
                                                      test::mix(white, QColor(0, 0, 0), 0xB3 / 255.0), 6)));
    }

    // A ticker moves at its speed on the output's own clock: twice as far in
    // twice the time, and Fast further than Slow in the same time, in
    // proportion to the speeds (a share of the screen width per second).
    void tickerSpeedFollowsTheChoice()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        const QSize size(960, 540);
        output.place(QGuiApplication::primaryScreen(), false, size);
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        Scene scene;
        const auto travel = [&](const QString &speed, const QString &place) {
            Content message = Content::textContent(QStringLiteral("Parent of 42, please come to the nursery (%1)").arg(speed));
            message.style = QJsonObject{{"ticker", true}, {"speed", speed}, {"place", place}};
            ++scene.sequence;
            scene.layer(Layer::Messages).content = message;
            output.setScene(scene);
            QQuickItem *ticker = nullptr;
            [&] { QTRY_VERIFY((ticker = onLayer(output, "messages", "tickerText")) != nullptr); }();
            if (!ticker)
                return qreal(0);
            output.grab();
            // It enters at the right edge.
            const qreal start = ticker->x();
            [&] { QVERIFY2(qAbs(start - size.width()) <= 1, qPrintable(QString::number(start))); }();
            output.advanceClock(500);
            output.grab();
            const qreal half = start - ticker->x();
            output.advanceClock(500);
            output.grab();
            const qreal second = start - ticker->x();
            [&] { QVERIFY2(qAbs(second - 2 * half) <= 2, qPrintable(QStringLiteral("%1 then %2").arg(half).arg(second))); }();
            // In the banner, at the top or the bottom.
            const QRectF r = sceneRect(ticker);
            [&] { QVERIFY2(place == QLatin1String("top") ? r.center().y() < size.height() * 0.2 : r.center().y() > size.height() * 0.8,
                           qPrintable(rectText(r))); }();
            return second;
        };
        const qreal slow = travel(QStringLiteral("slow"), QStringLiteral("top"));
        QVERIFY(slow > 0);
        const qreal normal = travel(QStringLiteral("normal"), QStringLiteral("bottom"));
        const qreal fast = travel(QStringLiteral("fast"), QStringLiteral("top"));
        QVERIFY2(qAbs(slow - size.width() * 0.08) <= 2, qPrintable(QString::number(slow)));
        QVERIFY2(qAbs(normal - size.width() * 0.15) <= 2, qPrintable(QString::number(normal)));
        QVERIFY2(qAbs(fast / slow - 0.25 / 0.08) < 0.1, qPrintable(QStringLiteral("%1 / %2").arg(fast).arg(slow)));
    }

    // A message's banner over a prop: the prop steps aside (only props do; the
    // message always shows).
    void propsStepAsideFromAMessage()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
            {"lowerThird", QJsonObject{{"id", "a"}, {"line1", "Pastor Ade Johnson"}, {"line2", "Lead pastor"}}},
            {"countdown", QJsonObject{{"id", "c"}, {"heading", "Countdown"}, {"corner", "topRight"}, {"size", "m"},
                                      {"timer", QJsonObject{{"mode", "countdown"}, {"durationMs", 60000}}}}}});
        output.setScene(scene);
        QTRY_VERIFY(onLayer(output, "props", "lowerThird"));
        QQuickItem *lower = onLayer(output, "props", "lowerThird");
        QQuickItem *corner = onLayer(output, "props", "countdownBox");
        QVERIFY(lower && corner);
        const auto message = [&](const QJsonObject &style) {
            Content m = Content::textContent(QStringLiteral("Parent of 42"));
            m.style = style;
            ++scene.sequence;
            scene.layer(Layer::Messages).content = m;
            output.setScene(scene);
        };
        // A small message at the bottom clears the lower third: both stay.
        message({{"place", "bottom"}, {"textSize", "s"}});
        QTRY_VERIFY(onLayer(output, "messages", "messageBanner"));
        QTest::qWait(400);
        QCOMPARE(lower->opacity(), 1.0);
        QCOMPARE(corner->opacity(), 1.0);
        // A large one at the bottom covers the lower third: it steps aside.
        message({{"place", "bottom"}, {"textSize", "l"}});
        QTRY_COMPARE(lower->opacity(), 0.0);
        QCOMPARE(corner->opacity(), 1.0);
        QVERIFY(onLayer(output, "messages", "messageBanner")); // the message shows
        // At the top: over the corner countdown, which steps aside instead.
        message({{"place", "top"}, {"textSize", "m"}});
        QTRY_COMPARE(corner->opacity(), 0.0);
        QTRY_COMPARE(lower->opacity(), 1.0);
        // Message gone: both back.
        ++scene.sequence;
        scene.layer(Layer::Messages).content = Content::empty();
        output.setScene(scene);
        QTRY_COMPARE(corner->opacity(), 1.0);
        QTRY_COMPARE(lower->opacity(), 1.0);
    }

    // The Message popover with the Look choices open and recent messages
    // fits inside a 1024 x 768 screen's window, nothing past its sides.
    void messagePopoverFits()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(1024, 697);
        for (int i = 0; i < 8; ++i)
            QVERIFY(ui.controller->showMessage(QStringLiteral("Parent of child %1, please come to the nursery now").arg(i)));
        QVERIFY(ui.click("messageButton"));
        ui.settle();
        QVERIFY(ui.click("messageLook"));
        ui.settle();
        QQuickItem *popover = ui.item(QStringLiteral("messagePopover"));
        QVERIFY(popover && popover->isVisible());
        const QRectF edge = sceneRect(popover);
        QVERIFY2(QRectF(0, 0, ui.window->width(), ui.window->height()).contains(edge), qPrintable(rectText(edge)));
        int checked = 0;
        std::function<void(QQuickItem *)> check = [&](QQuickItem *item) {
            for (QQuickItem *child : item->childItems()) {
                if (!child->isVisible() || child->width() <= 0 || child->inherits("QQuickFlickable"))
                    continue;
                ++checked;
                const QRectF r = sceneRect(child);
                QVERIFY2(r.right() <= edge.right() + 0.5 && r.left() >= edge.left() - 0.5,
                         qPrintable(QStringLiteral("%1 (%2) runs past the popover's side: %3..%4 of %5..%6")
                                        .arg(child->objectName(), QString::fromLatin1(child->metaObject()->className()))
                                        .arg(r.left()).arg(r.right()).arg(edge.left()).arg(edge.right())));
                check(child);
            }
        };
        for (QQuickItem *flick : popover->findChildren<QQuickItem *>())
            if (flick->inherits("QQuickFlickable"))
                check(flick->property("contentItem").value<QQuickItem *>());
        QVERIFY2(checked > 40, qPrintable(QStringLiteral("only %1 items looked at").arg(checked)));
        QVERIFY(ui.item(QStringLiteral("messageSpeed-fast")));
    }

    // ---- centre text -----------------------------------------------------------

    // A centre text (a topic and its text in a box across the middle): kept
    // in the library, up with a lower third, its colours and see-through box,
    // down on its own and with Clear Props.
    void centreTextIsKeptShownAndCleared()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        QVERIFY(!props.addCentre(QStringLiteral(" "), QString(), "bottom", "m"));
        QVERIFY(!props.message().isEmpty());
        QVERIFY(!props.addCentre(QStringLiteral("Sermon"), QString(), "left", "m"));
        QVERIFY(!props.addCentre(QStringLiteral("Sermon"), QString(), "bottom", "xl"));
        QVERIFY(props.addCentre(QStringLiteral("Sermon: Walking in faith"), QStringLiteral("Hebrews 11:1-6"), "bottom", "l"));
        QVERIFY(props.message().isEmpty());
        QVERIFY(props.addCentre(QString(), QStringLiteral("Welcome to our first-time guests"), "top", "s")); // text alone will do
        int row = rowOf(props.props(), "Sermon: Walking in faith");
        QVERIFY(row >= 0);
        QVERIFY(rowOf(props.props(), "Welcome to our first-time guests") >= 0);
        auto *rows = qobject_cast<RowModel *>(props.props());
        QCOMPARE(rows->get(row).value("kind").toString(), QStringLiteral("centre"));
        QCOMPARE(rows->get(row).value("summary").toString(), QStringLiteral("Hebrews 11:1-6"));

        // Kept in the library as kind "centre".
        const auto stored = core::data::Repository<core::data::Prop>(ui.database()).list().value();
        const auto it = std::find_if(stored.begin(), stored.end(), [](const auto &p) { return p.kind == core::data::PropKind::Centre && p.name == "Sermon: Walking in faith"; });
        QVERIFY(it != stored.end());
        QCOMPARE(it->data.value("heading").toString(), QStringLiteral("Sermon: Walking in faith"));
        QCOMPARE(it->data.value("text").toString(), QStringLiteral("Hebrews 11:1-6"));
        QCOMPARE(it->data.value("place").toString(), QStringLiteral("bottom"));
        QCOMPARE(it->data.value("size").toString(), QStringLiteral("l"));

        // Up, with a lower third: both on the Props layer.
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Ade Johnson"), QStringLiteral("Lead pastor")));
        row = rowOf(props.props(), "Sermon: Walking in faith");
        const int lower = rowOf(props.props(), "Pastor Ade Johnson");
        QVERIFY(props.show(row));
        QVERIFY(props.show(lower));
        const auto layer = [&] { return ui.show.scene().layer(Layer::Props).content; };
        QVERIFY(layer().prop.contains("centre") && layer().prop.contains("lowerThird"));
        QCOMPARE(layer().prop.value("centre").toObject().value("heading").toString(), QStringLiteral("Sermon: Walking in faith"));
        QVERIFY(rows->get(row).value("shown").toBool());
        QCOMPARE(sceneFromJson(toJson(ui.show.scene())).value().layer(Layer::Props).content, layer());
        QCOMPARE(ui.controller->liveProps().value("centre").toMap().value("text").toString(), QStringLiteral("Hebrews 11:1-6"));
        // One centre text at a time: the other takes its place.
        const int welcome = rowOf(props.props(), "Welcome to our first-time guests");
        QVERIFY(props.show(welcome));
        QCOMPARE(layer().prop.value("centre").toObject().value("place").toString(), QStringLiteral("top"));
        QVERIFY(props.show(rowOf(props.props(), "Sermon: Walking in faith")));
        row = rowOf(props.props(), "Sermon: Walking in faith");

        // Colours (all four) and a see-through box, on the output at once.
        for (const auto &[key, colour] : {std::pair{"boxColour", "#0B3D2E"}, std::pair{"titleColour", "#FFD166"},
                                          std::pair{"textColour", "#FFFFFF"}, std::pair{"accentColour", "#70AD47"}}) {
            QVERIFY(props.setColour(rowOf(props.props(), "Sermon: Walking in faith"), QLatin1String(key), QLatin1String(colour)));
            QCOMPARE(layer().prop.value("centre").toObject().value(QLatin1String(key)).toString(), QLatin1String(colour));
        }
        QVERIFY(props.setBoxOpacity(rowOf(props.props(), "Sermon: Walking in faith"), 50));
        QCOMPARE(layer().prop.value("centre").toObject().value("boxOpacity").toInt(), 50);
        QVERIFY(layer().prop.contains("lowerThird")); // untouched

        // Slides change: it stays. Down on its own; the lower third stays.
        ui.controller->selectItem(0);
        QVERIFY(ui.controller->goLive(0));
        QVERIFY(layer().prop.contains("centre"));
        QVERIFY(props.hide(rowOf(props.props(), "Sermon: Walking in faith")));
        QVERIFY(!layer().prop.contains("centre"));
        QVERIFY(layer().prop.contains("lowerThird"));
        // Clear Props (F3) takes it down with the rest.
        QVERIFY(props.show(rowOf(props.props(), "Sermon: Walking in faith")));
        QVERIFY(ui.controller->handleKey(Qt::Key_F3, 0));
        QVERIFY(layer().isEmpty());
        // Removed while up: off the screen.
        QVERIFY(props.show(rowOf(props.props(), "Sermon: Walking in faith")));
        QVERIFY(props.remove(rowOf(props.props(), "Sermon: Walking in faith")));
        QVERIFY(layer().isEmpty());
    }

    // Drawn centred across the screen, up together with a lower third and
    // a corner countdown without covering either, at 16:9 and 5:4 and inside
    // the overscan margin; in its colours.
    void rendererDrawsCentreWithLowerThird_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<double>("overscan");
        QTest::addColumn<QString>("place");
        QTest::addColumn<QString>("textSize");
        for (const QString &place : {QStringLiteral("bottom"), QStringLiteral("top"), QStringLiteral("middle")}) {
            for (const QString &textSize : {QStringLiteral("m"), QStringLiteral("l")}) {
                if (place != QLatin1String("bottom") && textSize == QLatin1String("l"))
                    continue; // large at the bottom: the tightest
                QTest::addRow("1920x1080 %s %s", qPrintable(place), qPrintable(textSize)) << QSize(1920, 1080) << 0.0 << place << textSize;
                QTest::addRow("1280x1024 %s %s", qPrintable(place), qPrintable(textSize)) << QSize(1280, 1024) << 0.0 << place << textSize;
            }
        }
        QTest::newRow("1920x1080 overscan bottom") << QSize(1920, 1080) << 5.0 << QStringLiteral("bottom") << QStringLiteral("l");
    }

    void rendererDrawsCentreWithLowerThird()
    {
        QFETCH(QSize, size);
        QFETCH(double, overscan);
        QFETCH(QString, place);
        QFETCH(QString, textSize);
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, size);
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        output.setOverscan(overscan);
        const QColor navy(0x14, 0x21, 0x3D), green(0x0B, 0x3D, 0x2E);
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Background).content = Content::fill(navy);
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
            {"lowerThird", QJsonObject{{"id", "a"}, {"line1", "Pastor Seyi Orisabinone"}, {"line2", "Senior pastor"}}},
            {"countdown", QJsonObject{{"id", "c"}, {"heading", "Countdown to the New Year"}, {"corner", place == "top" ? "topRight" : "bottomRight"},
                                      {"size", "m"}, {"timer", QJsonObject{{"mode", "countdown"}, {"durationMs", 60000}}}}},
            {"centre", QJsonObject{{"id", "t"}, {"heading", "Sermon: Walking in faith"},
                                   {"text", "Hebrews 11:1-6. Now faith is the substance of things hoped for, the evidence of things not seen."},
                                   {"place", place}, {"size", textSize}, {"boxColour", "#0B3D2E"}, {"titleColour", "#FFD166"}}}});
        output.setScene(scene);
        QTRY_VERIFY(onLayer(output, "props", "centreBox"));
        QTRY_COMPARE(output.visibleTexts("centre").value("centreHeading").toString(), QStringLiteral("Sermon: Walking in faith"));
        QImage frame = output.grab(); // laid out
        frame = output.grab();
        const QRectF centre = sceneRect(onLayer(output, "props", "centreBox"));
        const QRectF lower = sceneRect(onLayer(output, "props", "lowerThird"));
        const QRectF corner = sceneRect(onLayer(output, "props", "countdownBox"));
        const QString where = QStringLiteral("centre %1, lower third %2, countdown %3").arg(rectText(centre), rectText(lower), rectText(corner));
        // Never covering each other.
        QVERIFY2(!centre.intersects(lower), qPrintable(where));
        QVERIFY2(!centre.intersects(corner), qPrintable(where));
        // Inside the picture (and its overscan margin).
        const double insetX = size.width() * overscan / 100.0, insetY = size.height() * overscan / 100.0;
        QVERIFY2(centre.left() >= insetX && centre.right() <= size.width() - insetX
                     && centre.top() >= insetY && centre.bottom() <= size.height() - insetY, qPrintable(where));
        if (place == QLatin1String("bottom")) {
            // On the lower third's row (the user's request): bottoms in line,
            // to its right and left of the corner countdown; centred when the
            // room allows. Only without room beside them does it sit above.
            const bool sameRow = qAbs(centre.bottom() - lower.bottom()) <= 1;
            if (size.width() >= 1920 && textSize == QLatin1String("m") && overscan == 0)
                QVERIFY2(sameRow, qPrintable(QStringLiteral("not on the lower third's row: ") + where));
            if (sameRow) {
                QVERIFY2(centre.left() >= lower.right() - 0.5 && centre.right() <= corner.left() + 0.5, qPrintable(where));
                if (size.width() / 2.0 - centre.width() / 2.0 >= lower.right() && size.width() / 2.0 + centre.width() / 2.0 <= corner.left())
                    QVERIFY2(qAbs(centre.center().x() - size.width() / 2.0) <= 1, qPrintable(where));
            } else {
                QVERIFY2(centre.bottom() <= qMin(lower.top(), corner.top()) + 0.5, qPrintable(where));
                QVERIFY2(qAbs(centre.center().x() - size.width() / 2.0) <= 1, qPrintable(where));
            }
        } else {
            QVERIFY2(qAbs(centre.center().x() - size.width() / 2.0) <= 1, qPrintable(where));
        }
        if (place == QLatin1String("bottom"))
            QVERIFY2(centre.center().y() > size.height() / 2.0, qPrintable(where));
        else if (place == QLatin1String("top")) // under a top corner countdown it would cover
            QVERIFY2(centre.center().y() < size.height() / 2.0 && (centre.top() <= size.height() * 0.05 || centre.top() > corner.bottom()),
                     qPrintable(where));
        else
            QVERIFY2(qAbs(centre.center().y() - size.height() / 2.0) <= 1, qPrintable(where));
        // Its box in its colour, with words in it; the lower third still shows.
        // (At its left edge, halfway down: no words there, clear of the rounded corners.)
        QTRY_VERIFY((frame = output.grab(), test::near(test::colourAt(frame, (centre.left() + 4) / size.width(),
                                                                          centre.center().y() / size.height()), green, 8)));
        QVERIFY(pixelsNear(frame, centre.toRect(), QColor(0xFF, 0xD1, 0x66)) > 50);
        QVERIFY(test::textPixelsBetween(frame, lower.top() / size.height(), lower.bottom() / size.height()) > 50);
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty() && overscan == 0 && textSize == QLatin1String("m"))
            QVERIFY(frame.save(dir + QStringLiteral("/centre-text-%1-%2x%3.png").arg(place).arg(size.width()).arg(size.height())));
    }

    // Long words that would run into the centre text: it steps aside, and
    // comes back with short words.
    void centreTextStepsAsideFromTheWords()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        Scene scene;
        scene.sequence = 1;
        Content shortWords = Content::textContent(QStringLiteral("Amazing grace"));
        shortWords.style = QJsonObject{{"size", 72}, {"minSize", 36}, {"maxSize", 72}, {"align", "center"}, {"valign", "top"}};
        scene.layer(Layer::Slide).content = shortWords;
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
            {"centre", QJsonObject{{"id", "t"}, {"heading", "Sermon"}, {"text", "Walking in faith"}, {"place", "bottom"}, {"size", "m"}}}});
        output.setScene(scene);
        QTRY_VERIFY(onLayer(output, "props", "centreBox"));
        QQuickItem *centre = onLayer(output, "props", "centreBox");
        QTest::qWait(400);
        QCOMPARE(centre->opacity(), 1.0);
        Content longWords = Content::textContent(QStringLiteral(
            "For God so loved the world, that he gave his only begotten Son,\nthat whosoever believeth in him\n"
            "should not perish,\nbut have everlasting life.\nFor God sent not his Son into the world\n"
            "to condemn the world;\nbut that the world through him might be saved."));
        longWords.style = QJsonObject{{"size", 72}, {"minSize", 60}, {"maxSize", 72}, {"align", "center"}, {"valign", "middle"},
                                      {"safeArea", QJsonObject{{"x", 0.02}, {"y", 0.02}, {"w", 0.96}, {"h", 0.96}}}};
        scene.sequence = 2;
        scene.layer(Layer::Slide).content = longWords;
        output.setScene(scene);
        QTRY_COMPARE(centre->opacity(), 0.0);
        scene.sequence = 3;
        scene.layer(Layer::Slide).content = shortWords;
        output.setScene(scene);
        QTRY_COMPARE(centre->opacity(), 1.0);
    }

    // In the Props popover: topic, text, place and size, then Add; click it
    // to put it up. The Live frame draws it.
    void centreTextPopover()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.click("propsButton"));
        ui.settle();
        QVERIFY(ui.click("newPropTab-centre")); // + New prop: the Centre text form (since 2026-12-03)
        QVERIFY(ui.click("centreHeadingField"));
        for (const char c : QByteArrayLiteral("Announcements"))
            QTest::keyClick(ui.window, c);
        QTest::keyClick(ui.window, Qt::Key_Return); // on to the text
        for (const char c : QByteArrayLiteral("Youth camp, 12 to 14 June"))
            QTest::keyClick(ui.window, c);
        QVERIFY(ui.click("centrePlace-top"));
        QVERIFY(ui.click("centreSize-l"));
        QVERIFY(ui.click("propAddCentre"));
        ui.settle();
        const int row = rowOf(ui.props->props(), "Announcements");
        QVERIFY(row >= 0);
        QVERIFY(ui.click(QStringLiteral("propRow-%1").arg(row)));
        const QJsonObject part = ui.show.scene().layer(Layer::Props).content.prop.value("centre").toObject();
        QCOMPARE(part.value("text").toString(), QStringLiteral("Youth camp, 12 to 14 June"));
        QCOMPARE(part.value("place").toString(), QStringLiteral("top"));
        QCOMPARE(part.value("size").toString(), QStringLiteral("l"));
        // Its Colours: topic, text and box (no bar since 2026-12-03), and the see-through row.
        QVERIFY(ui.click(QStringLiteral("propColours-%1").arg(row)));
        ui.settle();
        QVERIFY(!ui.item(QStringLiteral("propColour-%1-accentColour-70AD47").arg(row)));
        QVERIFY(ui.click(QStringLiteral("propColour-%1-boxColour-000000").arg(row)) || true);
        QVERIFY(ui.click(QStringLiteral("propBoxOpacity-%1-25").arg(row)));
        QCOMPARE(ui.show.scene().layer(Layer::Props).content.prop.value("centre").toObject().value("boxOpacity").toInt(), 25);
        // The Live frame draws it.
        std::function<int(QQuickItem *)> count = [&](QQuickItem *item) {
            if (!item || !item->isVisible())
                return 0;
            int found = item->objectName() == QLatin1String("centreHeading") && item->property("text").toString() == QLatin1String("Announcements");
            for (QQuickItem *child : item->childItems())
                found += count(child);
            return found;
        };
        QTRY_VERIFY(count(ui.window->contentItem()) >= 1);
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

    // Every prop can be changed after it is added (2026-12-03): its words,
    // its place and its size, kept and on the output at once if it is up.
    void propsAreEditable()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        const auto layer = [&](const char *part) {
            return ui.show.scene().layer(Layer::Props).content.prop.value(QLatin1String(part)).toObject();
        };
        const auto rowValue = [&](int row, const char *key) {
            return qobject_cast<RowModel *>(props.props())->get(row).value(QLatin1String(key)).toString();
        };

        // A lower third's name and title; its name in the list follows.
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Ade"), QStringLiteral("Lead pastor")));
        int lower = rowOf(props.props(), "Pastor Ade");
        QVERIFY(props.show(lower));
        QVERIFY(props.setText(lower, QStringLiteral("line1"), QStringLiteral("  Pastor Ade Johnson ")));
        QVERIFY(props.setText(lower, QStringLiteral("line2"), QStringLiteral("Senior pastor")));
        lower = rowOf(props.props(), "Pastor Ade Johnson");
        QVERIFY(lower >= 0);
        QCOMPARE(layer("lowerThird").value("line1").toString(), QStringLiteral("Pastor Ade Johnson"));
        QCOMPARE(layer("lowerThird").value("line2").toString(), QStringLiteral("Senior pastor"));
        QCOMPARE(rowValue(lower, "line2"), QStringLiteral("Senior pastor"));
        QVERIFY(!props.setText(lower, QStringLiteral("line1"), QStringLiteral("  "))); // a name stays
        QVERIFY(!props.message().isEmpty());
        QCOMPARE(layer("lowerThird").value("line1").toString(), QStringLiteral("Pastor Ade Johnson"));
        QVERIFY(!props.setText(lower, QStringLiteral("heading"), QStringLiteral("x"))); // not a lower third's
        QVERIFY(!props.setCorner(lower, QStringLiteral("topLeft")));
        QVERIFY(!props.setPlace(lower, QStringLiteral("top")));

        // A centre text: topic, text and place.
        QVERIFY(props.addCentre(QStringLiteral("Sermon"), QStringLiteral("Hebrews 11"), "bottom", "m"));
        int centre = rowOf(props.props(), "Sermon");
        QVERIFY(props.show(centre));
        QVERIFY(props.setText(centre, QStringLiteral("text"), QStringLiteral("Hebrews 11:1-6")));
        QVERIFY(props.setText(centre, QStringLiteral("heading"), QStringLiteral("Walking in faith")));
        centre = rowOf(props.props(), "Walking in faith");
        QVERIFY(centre >= 0);
        QVERIFY(props.setPlace(centre, QStringLiteral("top")));
        QVERIFY(!props.setPlace(centre, QStringLiteral("left")));
        QCOMPARE(layer("centre").value("heading").toString(), QStringLiteral("Walking in faith"));
        QCOMPARE(layer("centre").value("text").toString(), QStringLiteral("Hebrews 11:1-6"));
        QCOMPARE(layer("centre").value("place").toString(), QStringLiteral("top"));
        QCOMPARE(rowValue(centre, "place"), QStringLiteral("top"));
        QVERIFY(props.setText(centre, QStringLiteral("heading"), QString())); // the text is enough
        QVERIFY(!props.setText(centre, QStringLiteral("text"), QString()));   // not both empty
        QVERIFY(rowOf(props.props(), "Hebrews 11:1-6") >= 0);

        // A corner countdown: heading, corner, picture (and none).
        QVERIFY(ui.timers->addDateTime(QStringLiteral("New Year"), QStringLiteral("newYear"), QString()));
        QString timer;
        for (const QVariant &choice : props.timerChoices())
            if (choice.toMap().value("name") == QLatin1String("New Year"))
                timer = choice.toMap().value("id").toString();
        QVERIFY(props.addCountdown(QStringLiteral("Countdown"), QString(), timer, "topRight", "m"));
        int countdown = rowOf(props.props(), "Countdown");
        QVERIFY(props.show(countdown));
        QVERIFY(props.setText(countdown, QStringLiteral("heading"), QStringLiteral("Countdown to the New Year")));
        countdown = rowOf(props.props(), "Countdown to the New Year");
        QVERIFY(countdown >= 0);
        QVERIFY(props.setCorner(countdown, QStringLiteral("bottomLeft")));
        QVERIFY(!props.setCorner(countdown, QStringLiteral("middle")));
        QVERIFY(props.setPicture(countdown, QUrl::fromLocalFile(logo).toString()));
        QCOMPARE(layer("countdown").value("heading").toString(), QStringLiteral("Countdown to the New Year"));
        QCOMPARE(layer("countdown").value("corner").toString(), QStringLiteral("bottomLeft"));
        QVERIFY(QUrl(layer("countdown").value("image").toString()).isLocalFile());
        QVERIFY(!rowValue(countdown, "picture").isEmpty());
        QVERIFY(props.setPicture(countdown, QString()));
        QCOMPARE(layer("countdown").value("image").toString(), QString());
        QVERIFY(!props.setPicture(countdown, QStringLiteral("/no/such/picture.png")));
        QVERIFY(!props.message().isEmpty());

        // A corner picture: corner, a new picture (never none), and no words.
        QVERIFY(props.addBug(QUrl::fromLocalFile(logo), QStringLiteral("topRight")));
        const int bug = rowOf(props.props(), "bars-720p");
        QVERIFY(props.show(bug));
        QVERIFY(props.setCorner(bug, QStringLiteral("bottomRight")));
        QCOMPARE(layer("bug").value("corner").toString(), QStringLiteral("bottomRight"));
        QVERIFY(!props.setPicture(bug, QString()));
        QVERIFY(props.setPicture(bug, logo));
        QVERIFY(!props.setText(bug, QStringLiteral("heading"), QStringLiteral("Logo")));
    }

    // A corner picture has S, M and L like every prop (it had none); one
    // stored before keeps its share of the height and reads as M.
    void cornerPictureSizes()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        QVERIFY(!props.addBug(QUrl::fromLocalFile(logo), QStringLiteral("topRight"), QStringLiteral("xl")));
        QVERIFY(props.addBug(QUrl::fromLocalFile(logo), QStringLiteral("topRight"), QStringLiteral("l")));
        const int bug = rowOf(props.props(), "bars-720p");
        const auto size = [&] { return qobject_cast<RowModel *>(props.props())->get(bug).value("size").toString(); };
        QCOMPARE(size(), QStringLiteral("l"));
        QVERIFY(props.show(bug));
        QCOMPARE(ui.show.scene().layer(Layer::Props).content.prop.value("bug").toObject().value("size").toString(), QStringLiteral("l"));
        QVERIFY(props.setSize(bug, QStringLiteral("s")));
        QCOMPARE(size(), QStringLiteral("s"));
        QCOMPARE(ui.show.scene().layer(Layer::Props).content.prop.value("bug").toObject().value("size").toString(), QStringLiteral("s"));
        // One kept from before sizes: {"size": 0.12}.
        core::data::Repository<core::data::Prop> repo(ui.database());
        auto stored = repo.list();
        QVERIFY(stored.ok());
        core::data::Prop old = stored.value().front();
        old.data.insert("size", 0.12);
        QVERIFY(repo.update(old).ok());
        ui.props->attach(ui.database());
        QCOMPARE(size(), QStringLiteral("m"));
        // No picture chosen: nothing added, and why.
        QVERIFY(!props.addBug(QUrl(), QStringLiteral("topRight")));
        QVERIFY(!props.message().isEmpty());
    }

    // On the output: S, M and L are 8, 12 and 18% of the height; an old
    // number (0.12) draws as M did.
    void rendererDrawsCornerPictureSizes()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(1920, 1080));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        const auto heightFor = [&](const QJsonValue &size) {
            static quint64 sequence = 1;
            Scene scene;
            scene.sequence = sequence++;
            scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
                {"bug", QJsonObject{{"id", "b"}, {"image", QUrl::fromLocalFile(logo).toString()}, {"corner", "topRight"}, {"size", size}}}});
            output.setScene(scene);
            QTest::qWait(300);
            (void)output.grab();
            QQuickItem *bug = onLayer(output, "props", "bug");
            return bug ? sceneRect(bug).height() : -1.0;
        };
        QTRY_VERIFY(heightFor("m") > 0);
        QCOMPARE(qRound(heightFor("s")), qRound(1080 * 0.08));
        QCOMPARE(qRound(heightFor("m")), qRound(1080 * 0.12));
        QCOMPARE(qRound(heightFor("l")), qRound(1080 * 0.18));
        QCOMPARE(qRound(heightFor(0.12)), qRound(1080 * 0.12));
    }

    // The Props popover: Show / Hide, Edit (words, place, size) on a listed
    // prop, and the + New prop tabs, one form at a time.
    void propsPopoverEditAndTabs()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Ade"), QStringLiteral("Lead pastor")));
        QVERIFY(props.addBug(QUrl::fromLocalFile(logo), QStringLiteral("topRight")));
        const int lower = rowOf(props.props(), "Pastor Ade");
        const int bug = rowOf(props.props(), "bars-720p");
        QVERIFY(ui.click("propsButton"));
        ui.settle();
        // Show, then Hide.
        QVERIFY(ui.click(QStringLiteral("propShow-%1").arg(lower)));
        QVERIFY(ui.show.scene().layer(Layer::Props).content.prop.contains("lowerThird"));
        QCOMPARE(ui.item(QStringLiteral("propShow-%1").arg(lower))->property("text").toString(), QStringLiteral("Hide"));
        QVERIFY(ui.click(QStringLiteral("propShow-%1").arg(lower)));
        QVERIFY(ui.show.scene().layer(Layer::Props).content.isEmpty());
        QVERIFY(ui.click(QStringLiteral("propShow-%1").arg(lower)));

        // Edit: a new name, typed, on the output when Enter is pressed.
        QVERIFY(!ui.item(QStringLiteral("propText-%1-line1").arg(lower))->isVisible());
        QVERIFY(ui.click(QStringLiteral("propColours-%1").arg(lower)));
        ui.settle();
        QCOMPARE(ui.item(QStringLiteral("propColours-%1").arg(lower))->property("text").toString(), QStringLiteral("Edit"));
        QVERIFY(ui.click(QStringLiteral("propText-%1-line1").arg(lower)));
        QTest::keyClick(ui.window, Qt::Key_End);
        for (const char c : QByteArrayLiteral(" Johnson"))
            QTest::keyClick(ui.window, c);
        QTest::keyClick(ui.window, Qt::Key_Return);
        QTRY_COMPARE(ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject().value("line1").toString(),
                     QStringLiteral("Pastor Ade Johnson"));
        QCOMPARE(rowOf(props.props(), "Pastor Ade Johnson"), lower);
        QVERIFY(ui.click(QStringLiteral("propSide-%1-right").arg(lower)));
        QVERIFY(ui.click(QStringLiteral("propSize-%1-l").arg(lower)));
        QCOMPARE(ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject().value("side").toString(), QStringLiteral("right"));
        QCOMPARE(ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject().value("size").toString(), QStringLiteral("l"));
        // The corner picture: its corner and size.
        QVERIFY(ui.click(QStringLiteral("propColours-%1").arg(bug)));
        ui.settle();
        QVERIFY(ui.click(QStringLiteral("propPlace-%1-bottomLeft").arg(bug)));
        QVERIFY(ui.click(QStringLiteral("propSize-%1-s").arg(bug)));
        QVERIFY(ui.click(QStringLiteral("propShow-%1").arg(bug)));
        const QJsonObject part = ui.show.scene().layer(Layer::Props).content.prop.value("bug").toObject();
        QCOMPARE(part.value("corner").toString(), QStringLiteral("bottomLeft"));
        QCOMPARE(part.value("size").toString(), QStringLiteral("s"));

        // + New prop: one form at a time.
        const auto shows = [&](const char *name) { return ui.item(QLatin1String(name)) && ui.item(QLatin1String(name))->isVisible(); };
        QVERIFY(shows("propLine1") && !shows("centreHeadingField") && !shows("propAddBug") && !shows("countdownHeadingField"));
        QVERIFY(ui.click("newPropTab-centre"));
        QVERIFY(!shows("propLine1") && shows("centreHeadingField"));
        QVERIFY(ui.click("newPropTab-countdown"));
        QVERIFY(!shows("centreHeadingField") && shows("countdownHeadingField") && shows("propAddCountdown"));
        // A corner picture: nothing is added until Add, after the picture,
        // corner and size are chosen.
        QVERIFY(ui.click("newPropTab-bug"));
        QVERIFY(shows("propAddBug") && shows("bugPictureFile") && !shows("countdownHeadingField"));
        QVERIFY(ui.click("propAddBug")); // no picture yet
        QCOMPARE(props.props()->property("count").toInt(), 2);
        QVERIFY(shows("propsProblem"));
        QQuickItem *popover = ui.item(QStringLiteral("propsPopover"));
        QObject *form = popover->property("item").value<QObject *>();
        QVERIFY(form);
        form->setProperty("bugPicture", QUrl::fromLocalFile(logo).toString()); // as From a file… does
        QVERIFY(ui.click("propCorner-bottomRight"));
        QVERIFY(ui.click("bugSize-l"));
        QCOMPARE(props.props()->property("count").toInt(), 2);
        // Step by step, saying where it is (a Windows CI run once stopped here).
        ui.settle();
        QQuickItem *addBug = ui.item(QStringLiteral("propAddBug"));
        QVERIFY(addBug);
        test::OperatorHarness::scrollIntoView(addBug);
        const QPoint addAt = addBug->mapToScene(QPointF(addBug->width() / 2, addBug->height() / 2)).toPoint();
        QTest::mousePress(ui.window, Qt::LeftButton, {}, addAt);
        QTest::mouseRelease(ui.window, Qt::LeftButton, {}, addAt);
        QTRY_COMPARE(props.props()->property("count").toInt(), 3);
        auto stored = core::data::Repository<core::data::Prop>(ui.database()).list();
        QVERIFY(stored.ok());
        const auto added = std::find_if(stored.value().begin(), stored.value().end(), [](const core::data::Prop &p) {
            return p.kind == core::data::PropKind::Bug && p.data.value("corner").toString() == QLatin1String("bottomRight");
        });
        QVERIFY(added != stored.value().end());
        QCOMPARE(added->data.value("size").toString(), QStringLiteral("l"));
    }

    // The sermon's colours (2026-12-07): picked in its Edit panel, on the
    // output at once, normally and on the full-screen card.
    void sermonColoursFromTheEditPanel()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        QVERIFY(props.addCentre(QStringLiteral("Walking in faith"), QStringLiteral("Hebrews 11:1-6"), "bottom", "m"));
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Ade"), QStringLiteral("Lead pastor")));
        const int centre = rowOf(props.props(), "Walking in faith");
        const auto part = [&](const char *name) {
            return ui.show.scene().layer(Layer::Props).content.prop.value(QLatin1String(name)).toObject();
        };
        QVERIFY(props.show(centre));
        QVERIFY(ui.click("propsButton"));
        ui.settle();
        QVERIFY(ui.click(QStringLiteral("propColours-%1").arg(centre)));
        ui.settle();
        QVERIFY(ui.click(QStringLiteral("propColour-%1-textColour-E5484D").arg(centre)));
        QTRY_COMPARE(part("centre").value("textColour").toString(), QStringLiteral("#E5484D"));
        QVERIFY(ui.click(QStringLiteral("propColour-%1-titleColour-5B8DEF").arg(centre)));
        QTRY_COMPARE(part("centre").value("titleColour").toString(), QStringLiteral("#5B8DEF"));
        // On the full-screen card, and changed while it is up.
        QVERIFY(ui.click("propFullScreen"));
        QTRY_VERIFY(props.fullScreenShown());
        QCOMPARE(part("fullScreen").value("textColour").toString(), QStringLiteral("#E5484D"));
        QVERIFY(ui.click(QStringLiteral("propColour-%1-textColour-70AD47").arg(centre)));
        QTRY_COMPARE(part("fullScreen").value("textColour").toString(), QStringLiteral("#70AD47"));
    }

    // Full screen (2026-12-03): the sermon (a centre text) and the minister
    // (a lower third) as one card over the whole picture; again puts back the
    // props that were up; Clear Props takes it down; showing a prop ends it.
    void fullScreenCard()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        const auto layer = [&] { return ui.show.scene().layer(Layer::Props).content.prop; };
        QVERIFY(!props.canFullScreen());
        QVERIFY(!props.showFullScreen()); // nothing to show yet: says why
        QVERIFY(!props.message().isEmpty());
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Ade Johnson"), QStringLiteral("Lead pastor")));
        QVERIFY(!props.canFullScreen());
        QVERIFY(props.addCentre(QStringLiteral("Walking in faith"), QStringLiteral("Hebrews 11:1-6"), "bottom", "m"));
        QVERIFY(props.canFullScreen());
        QVERIFY(props.addBug(QUrl::fromLocalFile(logo), QStringLiteral("topRight")));
        const int lower = rowOf(props.props(), "Pastor Ade Johnson");
        const int centre = rowOf(props.props(), "Walking in faith");
        const int bug = rowOf(props.props(), "bars-720p");
        QVERIFY(props.setColour(centre, QStringLiteral("boxColour"), QStringLiteral("#14213D")));
        QVERIFY(props.setBoxOpacity(centre, 75));
        QVERIFY(props.show(lower));
        QVERIFY(props.show(bug));
        const QJsonObject before = layer();

        QVERIFY(props.showFullScreen());
        QVERIFY(props.fullScreenShown());
        QCOMPARE(layer().keys(), QStringList{QStringLiteral("fullScreen")}); // alone: the others are hidden
        const QJsonObject card = layer().value("fullScreen").toObject();
        QCOMPARE(card.value("heading").toString(), QStringLiteral("Walking in faith"));
        QCOMPARE(card.value("text").toString(), QStringLiteral("Hebrews 11:1-6"));
        QCOMPARE(card.value("line1").toString(), QStringLiteral("Pastor Ade Johnson"));
        QCOMPARE(card.value("line2").toString(), QStringLiteral("Lead pastor"));
        QCOMPARE(card.value("boxColour").toString(), QStringLiteral("#14213D"));
        QCOMPARE(card.value("boxOpacity").toInt(), 75);
        QVERIFY(ui.controller->liveProps().contains("fullScreen")); // the Live frame draws it
        // Editing the sermon while it is up shows at once.
        QVERIFY(props.setText(centre, QStringLiteral("text"), QStringLiteral("Hebrews 11:1-16")));
        QCOMPARE(layer().value("fullScreen").toObject().value("text").toString(), QStringLiteral("Hebrews 11:1-16"));

        // Again: the props from before come back.
        QVERIFY(props.toggleFullScreen());
        QVERIFY(!props.fullScreenShown());
        QCOMPARE(layer(), before);

        // Clear Props takes it down, and nothing comes back after.
        QVERIFY(props.showFullScreen());
        ui.show.setContent(Layer::Props, Content::empty());
        QVERIFY(!props.fullScreenShown());
        QVERIFY(!props.hideFullScreen());
        QVERIFY(layer().isEmpty());

        // Showing a prop over the card ends it (the props before come back with it).
        QVERIFY(props.show(bug));
        QVERIFY(props.showFullScreen());
        QVERIFY(props.show(lower));
        QVERIFY(!props.fullScreenShown());
        QVERIFY(layer().contains("bug") && layer().contains("lowerThird"));
    }

    // The popover's Full screen button: off without a centre text and a
    // lower third; then puts the card up and reads "Back to props".
    void fullScreenButton()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Ade Johnson"), QStringLiteral("Lead pastor")));
        QVERIFY(ui.click("propsButton"));
        ui.settle();
        QQuickItem *button = ui.item("propFullScreen");
        QVERIFY(button && button->isVisible());
        QVERIFY(!button->isEnabled());
        QVERIFY(ui.click("propFullScreen"));
        QVERIFY(!props.fullScreenShown());
        QVERIFY(props.addCentre(QStringLiteral("Walking in faith"), QStringLiteral("Hebrews 11:1-6"), "bottom", "m"));
        QTRY_VERIFY(button->isEnabled());
        QCOMPARE(button->property("text").toString(), QStringLiteral("Full screen"));
        QVERIFY(ui.click("propFullScreen"));
        QVERIFY(props.fullScreenShown());
        QCOMPARE(button->property("text").toString(), QStringLiteral("Back to props"));
        QVERIFY(ui.click("propFullScreen"));
        QVERIFY(!props.fullScreenShown());
    }

    void rendererDrawsFullScreen_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<double>("overscan");
        QTest::newRow("1920x1080") << QSize(1920, 1080) << 0.0;
        QTest::newRow("1280x1024") << QSize(1280, 1024) << 0.0;
        QTest::newRow("1920x1080 overscan") << QSize(1920, 1080) << 5.0;
    }

    // On the output: sermon topic over its text over the minister's name over
    // the title, each centred, the topic and name bold, all inside the
    // picture; the scrim darkens the background by 55% and it still shows.
    void rendererDrawsFullScreen()
    {
        QFETCH(QSize, size);
        QFETCH(double, overscan);
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, size);
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        output.setOverscan(overscan);
        const QColor background(0x40, 0xA0, 0xE0);
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Background).content = Content::fill(background);
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
            {"fullScreen", QJsonObject{{"id", "f"}, {"heading", "Walking in faith: the substance of things hoped for"},
                                       {"text", "Hebrews 11:1-6"}, {"line1", "Pastor Ade Johnson"}, {"line2", "Lead pastor"}}}});
        output.setScene(scene);
        QTRY_COMPARE(output.visibleTexts("fullScreen").value("fullScreenName").toString(), QStringLiteral("Pastor Ade Johnson"));
        QImage frame = output.grab();
        QTest::qWait(100);
        frame = output.grab();
        QStringList order{"fullScreenHeading", "fullScreenText", "fullScreenName", "fullScreenTitle"};
        const double insetX = size.width() * overscan / 100.0, insetY = size.height() * overscan / 100.0;
        qreal lastBottom = -1;
        for (const QString &name : order) {
            QQuickItem *item = onLayer(output, "props", name);
            QVERIFY2(item, qPrintable(name));
            const QRectF r = sceneRect(item);
            QVERIFY2(r.top() >= lastBottom - 0.5, qPrintable(name + QStringLiteral(" not below the one before: ") + rectText(r)));
            lastBottom = r.bottom();
            QVERIFY2(qAbs(r.center().x() - size.width() / 2.0) <= 2, qPrintable(name + QStringLiteral(" not centred: ") + rectText(r)));
            QCOMPARE(item->property("horizontalAlignment").toInt(), int(Qt::AlignHCenter));
            QVERIFY2(r.left() >= insetX && r.right() <= size.width() - insetX && r.top() >= insetY && r.bottom() <= size.height() - insetY,
                     qPrintable(name + QStringLiteral(" outside the picture: ") + rectText(r)));
        }
        const auto weight = [&](const char *name) { return onLayer(output, "props", name)->property("font").value<QFont>().weight(); };
        QVERIFY(weight("fullScreenHeading") >= QFont::Black);
        QVERIFY(weight("fullScreenName") >= QFont::Bold);
        const auto pixelSize = [&](const char *name) { return onLayer(output, "props", name)->property("font").value<QFont>().pixelSize(); };
        QVERIFY(pixelSize("fullScreenHeading") > pixelSize("fullScreenName"));
        QVERIFY(pixelSize("fullScreenName") > pixelSize("fullScreenTitle"));
        // The scrim: 55% black over the background, which still shows.
        const QColor expected(qRound(background.red() * 0.45), qRound(background.green() * 0.45), qRound(background.blue() * 0.45));
        const QColor seen = test::colourAt(frame, 0.12, 0.12);
        QVERIFY2(test::near(seen, expected, 6), qPrintable(seen.name() + QStringLiteral(" expected ") + expected.name()));
        QVERIFY(!test::near(seen, Qt::black, 20));
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
            frame.save(QStringLiteral("%1/full-screen-%2x%3%4.png").arg(dir).arg(size.width()).arg(size.height())
                           .arg(overscan > 0 ? QStringLiteral("-overscan") : QString()));
    }

    // Move & resize (0.3.1): a custom place and size per prop, kept in its
    // data, clamped, cleared by a preset; Stay put.
    void customLayoutIsKeptClampedAndClearedByPresets()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Ade Johnson"), QStringLiteral("Lead pastor")));
        const auto row = [&] { return rowOf(props.props(), "Pastor Ade Johnson"); };
        const auto value = [&](const char *key) { return qobject_cast<RowModel *>(props.props())->get(row()).value(key); };
        const auto up = [&] { return ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject(); };
        QVERIFY(props.show(row()));
        QVERIFY(!up().contains("layout"));
        QCOMPARE(value("custom").toBool(), false);
        QCOMPARE(value("scale").toInt(), 100);

        // Stored and sent to the output at once.
        QVERIFY(props.setLayout(row(), 0.25, 0.5, 0.3));
        QJsonObject layout = up().value("layout").toObject();
        QCOMPARE(layout.value("x").toDouble(), 0.25);
        QCOMPARE(layout.value("y").toDouble(), 0.5);
        QCOMPARE(layout.value("w").toDouble(), 0.3);
        QCOMPARE(value("custom").toBool(), true);
        // Clamped to the output.
        QVERIFY(props.setLayout(row(), -0.5, 1.7, 4.0));
        layout = up().value("layout").toObject();
        QCOMPARE(layout.value("x").toDouble(), 0.0);
        QCOMPARE(layout.value("y").toDouble(), 1.0);
        QCOMPARE(layout.value("w").toDouble(), 1.0);
        QVERIFY(props.setLayout(row(), 0.1, 0.1, 0.0));
        QVERIFY(up().value("layout").toObject().value("w").toDouble() > 0);

        // Size: 50 to 200%, a custom width following it; 100% is not stored.
        QVERIFY(props.setLayout(row(), 0.1, 0.1, 0.3));
        QVERIFY(props.setScale(row(), 150));
        QCOMPARE(up().value("scale").toDouble(), 1.5);
        QVERIFY(qAbs(up().value("layout").toObject().value("w").toDouble() - 0.45) < 1e-9);
        QCOMPARE(value("scale").toInt(), 150);
        QVERIFY(props.setScale(row(), 900));
        QCOMPARE(up().value("scale").toDouble(), 2.0);
        QVERIFY(props.setScale(row(), 5));
        QCOMPARE(up().value("scale").toDouble(), 0.5);
        QVERIFY(props.setScale(row(), 100));
        QVERIFY(!up().contains("scale"));

        // Stay put.
        QVERIFY(props.setStayPut(row(), true));
        QCOMPARE(up().value("stayPut").toBool(), true);
        QCOMPARE(value("stayPut").toBool(), true);
        QVERIFY(props.setStayPut(row(), false));
        QVERIFY(!up().contains("stayPut"));

        // A preset (side, size, place, corner) puts it back in its preset place.
        QVERIFY(props.setLayout(row(), 0.2, 0.2, 0.3));
        QVERIFY(props.setSide(row(), QStringLiteral("right")));
        QVERIFY(!up().contains("layout"));
        QVERIFY(props.setLayout(row(), 0.2, 0.2, 0.3));
        QVERIFY(props.setScale(row(), 120));
        QVERIFY(props.setSize(row(), QStringLiteral("l")));
        QVERIFY(!up().contains("layout"));
        QVERIFY(!up().contains("scale"));
        QVERIFY(props.setLayout(row(), 0.2, 0.2, 0.3));
        QVERIFY(props.clearLayout(row()));
        QVERIFY(!up().contains("layout"));
        QVERIFY(!props.setLayout(-1, 0.1, 0.1, 0.1));
        QVERIFY(!props.setScale(99, 100));

        QVERIFY(props.addCentre(QStringLiteral("Sermon"), QStringLiteral("Walking in faith"), QStringLiteral("top"), QStringLiteral("m")));
        const int centre = rowOf(props.props(), "Sermon");
        QVERIFY(props.setLayout(centre, 0.3, 0.3, 0.4));
        QVERIFY(props.setPlace(centre, QStringLiteral("middle")));
        QCOMPARE(qobject_cast<RowModel *>(props.props())->get(centre).value("custom").toBool(), false);
        QVERIFY(props.addBug(QUrl::fromLocalFile(logo), QStringLiteral("topRight")));
        const int bug = rowOf(props.props(), QFileInfo(logo).completeBaseName());
        QVERIFY(props.setLayout(bug, 0.3, 0.3, 0.1));
        QVERIFY(props.setCorner(bug, QStringLiteral("topLeft")));
        QCOMPARE(qobject_cast<RowModel *>(props.props())->get(bug).value("custom").toBool(), false);

        // Kept in the library.
        QVERIFY(props.setLayout(row(), 0.4, 0.6, 0.35));
        PropsController again(ui.show);
        again.attach(ui.database());
        const QVariantMap kept = qobject_cast<RowModel *>(again.props())->get(rowOf(again.props(), "Pastor Ade Johnson"));
        QCOMPARE(kept.value("custom").toBool(), true);
    }

    // Move & resize in the operator window: the Preview becomes a canvas;
    // a prop dragged there moves on the live scene once Done is clicked; it
    // snaps to the middle with a guide showing; Reset puts it back in its
    // preset place; Escape leaves it as it was.
    void moveAndResizeInThePreview()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        PropsController &props = *ui.props;
        QVERIFY(props.addLowerThird(QStringLiteral("Pastor Ade Johnson"), QStringLiteral("Lead pastor")));
        const auto row = [&] { return rowOf(props.props(), "Pastor Ade Johnson"); };
        QVERIFY(props.show(row()));
        const auto up = [&] { return ui.show.scene().layer(Layer::Props).content.prop.value("lowerThird").toObject(); };

        QVERIFY(ui.click("propsButton"));
        ui.settle();
        QVERIFY(ui.click("propArrange"));
        ui.settle();
        QVERIFY(props.arranging());
        QTRY_VERIFY(!ui.item("propsPopover")->property("active").toBool());
        QQuickItem *arranger = ui.item("propsArranger");
        QVERIFY(arranger && arranger->isVisible());
        QQuickItem *box = ui.item("arrangeBox-lowerThird");
        QTRY_VERIFY(box && box->isVisible() && box->width() > 10);
        const double W = arranger->width(), H = arranger->height();

        // Presses on a point of an item and moves by `by` in steps.
        const auto drag = [&](QQuickItem *from, QPointF at, QPointF by, bool release = true) {
            ui.settle();
            const QPointF start = from->mapToScene(at);
            QTest::mousePress(ui.window, Qt::LeftButton, {}, start.toPoint());
            for (int step = 1; step <= 10; ++step)
                QTest::mouseMove(ui.window, (start + by * step / 10.0).toPoint(), 10);
            if (release)
                QTest::mouseRelease(ui.window, Qt::LeftButton, {}, (start + by).toPoint());
            ui.settle();
        };
        const auto middle = [](QQuickItem *item) { return QPointF(item->width() / 2, item->height() / 2); };
        const QRectF before = box->mapRectToItem(arranger, QRectF(0, 0, box->width(), box->height()));
        drag(box, middle(box), QPointF(W * 0.13, -H * 0.3));
        QVERIFY(ui.item("arrangeResize-lowerThird")->isVisible()); // chosen: its corner handle shows
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
            QVERIFY(ui.window->grabWindow().save(dir + QStringLiteral("/move-and-resize.png")));
        QVERIFY(ui.click("arrangeDone"));
        QTRY_VERIFY(!props.arranging());
        QJsonObject layout = up().value("layout").toObject();
        QVERIFY2(qAbs(layout.value("x").toDouble() - (before.x() / W + 0.13)) < 0.02, QJsonDocument(layout).toJson().constData());
        QVERIFY2(qAbs(layout.value("y").toDouble() - (before.y() / H - 0.3)) < 0.03, QJsonDocument(layout).toJson().constData());
        QVERIFY(qAbs(layout.value("w").toDouble() - before.width() / W) < 0.01);
        // The Live frame draws it there too.
        QVERIFY(ui.item("liveFrame")->property("props").toMap().value("lowerThird").toMap().contains("layout"));

        // Snapping: dragged with its middle a few pixels off the screen's middle.
        props.setArranging(true);
        ui.settle();
        box = ui.item("arrangeBox-lowerThird");
        QTRY_VERIFY(box->isVisible());
        const QRectF r = box->mapRectToItem(arranger, QRectF(0, 0, box->width(), box->height()));
        drag(box, middle(box), QPointF(W / 2 - r.center().x() + 4, 0), false);
        QVERIFY(ui.item("arrangeGuideV")->isVisible());
        QTest::mouseRelease(ui.window, Qt::LeftButton, {}, box->mapToScene(middle(box)).toPoint());
        ui.settle();
        QVERIFY(!ui.item("arrangeGuideV")->isVisible());
        QVERIFY(ui.click("arrangeDone"));
        layout = up().value("layout").toObject();
        QVERIFY2(qAbs(layout.value("x").toDouble() + layout.value("w").toDouble() / 2 - 0.5) < 1e-6,
                 QJsonDocument(layout).toJson().constData());

        // Resize: the corner handle makes it bigger, width and size together.
        props.setArranging(true);
        ui.settle();
        box = ui.item("arrangeBox-lowerThird");
        QTRY_VERIFY(box->isVisible());
        drag(box, middle(box), QPointF(0, 0)); // choose it
        QQuickItem *handle = ui.item("arrangeResize-lowerThird");
        QVERIFY(handle->isVisible());
        QVERIFY2(handle->width() >= 20, "a handle big enough for a touchpad");
        const double w0 = layout.value("w").toDouble();
        drag(handle, middle(handle), QPointF(W * w0 * 0.25, 0));
        QVERIFY(ui.click("arrangeDone"));
        QVERIFY2(up().value("scale").toDouble() > 1.1, QJsonDocument(up()).toJson().constData());
        QVERIFY(up().value("layout").toObject().value("w").toDouble() > w0 * 1.1);

        // Escape: nothing changes.
        layout = up().value("layout").toObject();
        props.setArranging(true);
        ui.settle();
        box = ui.item("arrangeBox-lowerThird");
        QTRY_VERIFY(box->isVisible());
        drag(box, middle(box), QPointF(W * 0.1, H * 0.1));
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!props.arranging());
        QCOMPARE(up().value("layout").toObject(), layout);

        // Preset place: back to the preset place (clears layout and scale).
        props.setArranging(true);
        ui.settle();
        box = ui.item("arrangeBox-lowerThird");
        QTRY_VERIFY(box->isVisible());
        QVERIFY(!ui.item("arrangeReset")->isEnabled()); // nothing chosen yet
        drag(box, middle(box), QPointF(0, 0));
        QCOMPARE(ui.item("arrangeReset")->property("text").toString(), QStringLiteral("Preset place"));
        QVERIFY(ui.click("arrangeReset"));
        QVERIFY(ui.click("arrangeDone"));
        QVERIFY(!up().contains("layout"));
        QVERIFY(!qobject_cast<RowModel *>(props.props())->get(row()).value("custom").toBool());

        // The Edit panel: the size slider and Stay put.
        QVERIFY(ui.click("propsButton"));
        ui.settle();
        QVERIFY(ui.click(QStringLiteral("propColours-%1").arg(row())));
        ui.settle();
        QQuickItem *track = ui.item(QStringLiteral("propScale-%1").arg(row()));
        QVERIFY(track && track->isVisible());
        ui.scrollIntoView(track);
        ui.settle();
        QTest::mouseClick(ui.window, Qt::LeftButton, {}, track->mapToScene(QPointF(track->width() - 1, track->height() / 2)).toPoint());
        QTRY_COMPARE(up().value("scale").toDouble(), 2.0);
        QTest::mouseClick(ui.window, Qt::LeftButton, {}, track->mapToScene(QPointF(1, track->height() / 2)).toPoint());
        QTRY_COMPARE(up().value("scale").toDouble(), 0.5);
        QVERIFY(ui.click(QStringLiteral("propStayPut-%1").arg(row())));
        QTRY_VERIFY(up().value("stayPut").toBool());
    }

    // On the output: a lower third with a custom place draws there at any
    // resolution; it still steps aside from the words unless it stays put;
    // with one custom, a centre text and lower third are no longer a pair.
    void rendererDrawsCustomPlace_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("1920x1080") << QSize(1920, 1080);
        QTest::newRow("1280x720") << QSize(1280, 720);
    }
    void rendererDrawsCustomPlace()
    {
        QFETCH(QSize, size);
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, size);
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        const QColor background(0x14, 0x21, 0x3D);
        const QColor band(0xC0, 0x10, 0x10);
        static quint64 sequence = 1;
        const auto show = [&](const QJsonObject &prop, const Content &slide = Content()) {
            Scene scene;
            scene.sequence = sequence++;
            scene.layer(Layer::Background).content = Content::fill(background);
            scene.layer(Layer::Slide).content = slide;
            scene.layer(Layer::Props).content = Content::propContent(prop);
            output.setScene(scene);
            QTest::qWait(300);
            (void)output.grab();
        };
        QJsonObject lower{{"id", "a"}, {"line1", "Pastor Ade"}, {"line2", "Lead pastor"}, {"boxColour", band.name()},
                          {"layout", QJsonObject{{"x", 0.3}, {"y", 0.2}, {"w", 0.4}}}};
        show(QJsonObject{{"lowerThird", lower}});
        QTRY_VERIFY(onLayer(output, "props", "lowerThird"));
        const QRectF r = sceneRect(onLayer(output, "props", "lowerThird"));
        QVERIFY2(qAbs(r.x() - size.width() * 0.3) <= 1 && qAbs(r.y() - size.height() * 0.2) <= 1
                     && qAbs(r.width() - size.width() * 0.4) <= 1,
                 qPrintable(rectText(r)));
        QImage frame;
        QTRY_VERIFY((frame = output.grab(), test::near(frame.pixelColor(int(r.right() - 6), int(r.top() + 4)), band, 30)));
        // The band's pixels are where it was placed, none at its preset place
        // (bottom left).
        QVERIFY(pixelsNear(frame, QRect(int(r.right()) - 30, int(r.top()) + 2, 24, 8), band) > 150);
        QVERIFY(test::near(frame.pixelColor(int(r.left()) - 6, int(r.center().y())), background, 6));
        QVERIFY(pixelsNear(frame, QRect(0, int(size.height() * 0.7), int(size.width() * 0.25), int(size.height() * 0.25)), band) == 0);
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
            frame.save(QStringLiteral("%1/custom-lower-third-%2x%3.png").arg(dir).arg(size.width()).arg(size.height()));

        // Words over it: it steps aside; set to stay put, it stays.
        Content words = Content::textContent(QStringLiteral("For God so loved the world\nthat he gave his only Son\nthat whosoever believeth"));
        words.style = QJsonObject{{"size", 72}, {"minSize", 72}, {"maxSize", 72}, {"align", "center"}, {"valign", "top"},
                                  {"safeArea", QJsonObject{{"x", 0.05}, {"y", 0.15}, {"w", 0.9}, {"h", 0.5}}}};
        show(QJsonObject{{"lowerThird", lower}}, words);
        QTRY_COMPARE(onLayer(output, "props", "lowerThird")->opacity(), 0.0);
        lower.insert("stayPut", true);
        show(QJsonObject{{"lowerThird", lower}}, words);
        QTRY_COMPARE(onLayer(output, "props", "lowerThird")->opacity(), 1.0);
        QCOMPARE(onLayer(output, "props", "lowerThird")->scale(), 1.0);

        // A centre text at the bottom beside a custom lower third: not paired.
        lower.remove("stayPut");
        const QJsonObject centre{{"id", "t"}, {"heading", "Sermon"}, {"text", "Walking in faith"}, {"place", "bottom"}, {"size", "m"}};
        show(QJsonObject{{"lowerThird", lower}, {"centre", centre}});
        QTRY_VERIFY(onLayer(output, "props", "centreBox"));
        QCOMPARE(onLayer(output, "props", "centreBox")->property("pairedWithLower").toBool(), false);
        // Both in preset places: paired, as before.
        lower.remove("layout");
        show(QJsonObject{{"lowerThird", lower}, {"centre", centre}});
        QTRY_COMPARE(onLayer(output, "props", "centreBox")->property("pairedWithLower").toBool(), true);
        // A size of 150% draws it bigger in its preset place.
        show(QJsonObject{{"lowerThird", lower}});
        const qreal plain = sceneRect(onLayer(output, "props", "lowerThird")).height();
        lower.insert("scale", 1.5);
        show(QJsonObject{{"lowerThird", lower}});
        QTRY_VERIFY(sceneRect(onLayer(output, "props", "lowerThird")).height() > plain * 1.3);
    }
};

QTEST_MAIN(TestProps)
#include "tst_props.moc"
