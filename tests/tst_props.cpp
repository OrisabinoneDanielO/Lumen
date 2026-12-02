#include "operatorharness.h"
#include "outputwindow.h"
#include "rendercheck.h"

#include "lumen/core/data/repository.h"

#include <QFileInfo>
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
