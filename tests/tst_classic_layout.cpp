#include "appearance.h"
#include "operatorharness.h"
#include "rowmodel.h"

#include <lumen/core/show/scene.h>

#include <QJsonObject>
#include <QQuickItem>
#include <QSettings>
#include <QTest>

using lumen::test::OperatorHarness;

// The Classic layout (the default): plan | slides | large Live output on top,
// the library at about half height with its item preview beside the table;
// collections as a sidebar, "N of M songs", sortable columns, draggable
// borders.
class TestClassicLayout : public QObject
{
    Q_OBJECT

    static QRectF rectOf(QQuickItem *item)
    {
        return item ? item->mapRectToScene(QRectF(0, 0, item->width(), item->height())) : QRectF();
    }
    static bool shown(OperatorHarness &ui, const char *name)
    {
        QQuickItem *item = ui.item(QLatin1String(name));
        return item && item->isVisible();
    }
    static void call(OperatorHarness &ui, const char *method, const QVariant &a = {})
    {
        if (a.isValid())
            QVERIFY(QMetaObject::invokeMethod(ui.window, method, Q_ARG(QVariant, a)));
        else
            QVERIFY(QMetaObject::invokeMethod(ui.window, method));
    }
    static QVariantMap preview(OperatorHarness &ui) { return ui.controller->libraryPreview(); }
    static QString text(OperatorHarness &ui, const char *name)
    {
        QQuickItem *item = ui.item(QLatin1String(name));
        return item ? item->property("text").toString() : QString();
    }

    // Every region inside the window, apart from the others; its controls
    // inside it.
    static void checkNothingCut(OperatorHarness &ui)
    {
        const QRectF window(0, 0, ui.window->width(), ui.window->height());
        QList<QPair<QString, QRectF>> regions;
        for (const char *name : {"servicePlan", "slideGrid", "liveOutput", "library", "libraryPreview"}) {
            QVERIFY2(shown(ui, name), name);
            const QRectF r = rectOf(ui.item(QLatin1String(name)));
            QVERIFY2(window.adjusted(-0.5, -0.5, 0.5, 0.5).contains(r), name);
            for (const auto &other : regions)
                QVERIFY2(!r.adjusted(1, 1, -1, -1).intersects(other.second), qPrintable(QLatin1String(name) + other.first));
            regions.append({QLatin1String(name), r});
        }
        const QRectF live = rectOf(ui.item(QStringLiteral("liveOutput")));
        for (const char *name : {"liveOutputFrame", "liveOutputPrevious", "liveOutputNext", "liveOutputCount"}) {
            QVERIFY2(shown(ui, name), name);
            QVERIFY2(live.adjusted(-0.5, -0.5, 0.5, 0.5).contains(rectOf(ui.item(QLatin1String(name)))), name);
        }
        const QRectF side = rectOf(ui.item(QStringLiteral("libraryPreview")));
        for (const char *name : {"libraryPreviewTitle", "libraryPreviewFrame", "libraryPreviewPrevious",
                                 "libraryPreviewNext", "libraryPreviewCount"}) {
            QVERIFY2(shown(ui, name), name);
            QVERIFY2(side.adjusted(-0.5, -0.5, 0.5, 0.5).contains(rectOf(ui.item(QLatin1String(name)))), name);
        }
        const QRectF library = rectOf(ui.item(QStringLiteral("library")));
        for (const char *name : {"songTable", "songCount", "collectionSidebar", "collection-all"}) {
            QVERIFY2(shown(ui, name), name);
            QVERIFY2(library.adjusted(-0.5, -0.5, 0.5, 0.5).contains(rectOf(ui.item(QLatin1String(name)))), name);
        }
        // The library is about half the height.
        QVERIFY2(library.height() >= ui.window->height() * 0.38, qPrintable(QString::number(library.height())));
    }

    // The header sits above the first row of the table: scrolled to the top, clicked as it is.
    static void clickHeader(OperatorHarness &ui, int column)
    {
        QQuickItem *table = ui.item(QStringLiteral("songTable"));
        table->setProperty("contentY", table->property("originY"));
        ui.settle();
        QQuickItem *cell = ui.item(QStringLiteral("songHeader-%1").arg(column));
        QVERIFY(cell && cell->isVisible());
        const QPoint at = cell->mapToScene(QPointF(cell->width() / 2, cell->height() / 2)).toPoint();
        QTest::mouseClick(ui.window, Qt::LeftButton, {}, at);
    }
    static QStringList titles(OperatorHarness &ui)
    {
        auto *songs = qobject_cast<lumen::app::RowModel *>(ui.controller->songs());
        QStringList out;
        for (int i = 0; i < songs->count(); ++i)
            out << songs->get(i).value(QStringLiteral("title")).toString();
        return out;
    }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_classic_layout"));
        cleanup();
    }
    void cleanup()
    {
        QSettings().remove(QLatin1String(lumen::app::Appearance::panelsGroup));
        QSettings().remove(QLatin1String(lumen::app::Appearance::layoutGroup));
        QSettings().remove(QLatin1String(lumen::app::Appearance::layoutsGroup));
        QSettings().remove(QStringLiteral("view/liveVolume"));
    }

    // A fresh profile opens in Classic; a profile that chose a layout keeps it.
    void freshProfileOpensInClassic()
    {
        {
            lumen::app::Appearance appearance;
            QVERIFY(!appearance.hasLayoutChoice());
            OperatorHarness ui;
            ui.classicLayout = true;
            ui.appearance = &appearance;
            QString error;
            QVERIFY2(ui.load(false, &error), qPrintable(error));
            ui.window->resize(1366, 768);
            QTRY_COMPARE(ui.window->size(), QSize(1366, 768));
            ui.settle();
            QVERIFY(shown(ui, "liveOutput") && !shown(ui, "previewLive") && shown(ui, "libraryPreview")
                    && !shown(ui, "miniLive"));
            QVERIFY(ui.window->property("libraryShare").toDouble() >= 0.5 - 1e-6);
            QVERIFY(!appearance.hasLayoutChoice()); // opening it chose nothing
            // The Layout popover ticks Classic.
            QVERIFY(ui.click(QStringLiteral("layoutButton")));
            QVERIFY(ui.item(QStringLiteral("layout-classic"))->property("checked").toBool());
            call(ui, "applyPreset", QStringLiteral("standard"));
        }
        {
            lumen::app::Appearance appearance; // the operator chose Standard
            QVERIFY(appearance.hasLayoutChoice());
            OperatorHarness ui;
            ui.classicLayout = true;
            ui.appearance = &appearance;
            QString error;
            QVERIFY2(ui.load(false, &error), qPrintable(error));
            ui.settle();
            QVERIFY(shown(ui, "previewLive") && !shown(ui, "liveOutput") && !shown(ui, "libraryPreview"));
        }
    }

    // An older saved layout (flags and shares, no Classic keys) stays as it was.
    void earlierChoiceIsKept()
    {
        QSettings().setValue(QLatin1String(lumen::app::Appearance::layoutGroup) + QStringLiteral("/plan"), false);
        lumen::app::Appearance appearance;
        OperatorHarness ui;
        ui.classicLayout = true;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.settle();
        QVERIFY(!shown(ui, "servicePlan") && shown(ui, "previewLive") && !shown(ui, "liveOutput"));
    }

    void presetAndPanels_data()
    {
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("height");
        QTest::newRow("1366x768") << 1366 << 768;
        QTest::newRow("1280x720") << 1280 << 720;
        QTest::newRow("1920x1080") << 1920 << 1080;
    }
    void presetAndPanels()
    {
        QFETCH(int, width);
        QFETCH(int, height);
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(width, height);
        QTRY_COMPARE(ui.window->size(), QSize(width, height));
        call(ui, "applyPreset", QStringLiteral("standard"));
        ui.settle();
        QVERIFY(shown(ui, "previewLive") && !shown(ui, "liveOutput") && !shown(ui, "libraryPreview"));
        call(ui, "applyPreset", QStringLiteral("classic"));
        ui.settle();
        QVERIFY(ui.window->property("showLiveOnly").toBool() && ui.window->property("showLibPreview").toBool());
        checkNothingCut(ui);

        // The panel can be hidden and shown from the Layout popover, in any layout.
        QVERIFY(ui.click(QStringLiteral("layoutButton")));
        QVERIFY(ui.click(QStringLiteral("layoutPanel-libpreview")));
        ui.settle();
        QVERIFY(!shown(ui, "libraryPreview"));
        QVERIFY(ui.click(QStringLiteral("layoutPanel-libpreview")));
        ui.settle();
        QVERIFY(shown(ui, "libraryPreview"));
        call(ui, "applyPreset", QStringLiteral("compact"));
        ui.settle();
        QVERIFY(!shown(ui, "libraryPreview"));
        QVERIFY(QMetaObject::invokeMethod(ui.window, "setPanel", Q_ARG(QVariant, QStringLiteral("libpreview")),
                                          Q_ARG(QVariant, true)));
        ui.settle();
        QVERIFY(shown(ui, "libraryPreview") && shown(ui, "miniLive") && shown(ui, "previewLive"));
        call(ui, "applyPreset", QStringLiteral("classic"));
    }

    // Slide N of M and Previous / Next on the large Live output.
    void liveOutputCountsSlides()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(1366, 768);
        QTRY_COMPARE(ui.window->size(), QSize(1366, 768));
        call(ui, "applyPreset", QStringLiteral("classic"));
        QVERIFY(ui.controller->playSong(0));
        ui.settle();
        const int count = ui.controller->slides()->property("count").toInt();
        QVERIFY(count > 1);
        QCOMPARE(text(ui, "liveOutputCount"), QStringLiteral("Slide 1 of %1").arg(count));
        QVERIFY(ui.click(QStringLiteral("liveOutputNext")));
        QTRY_COMPARE(text(ui, "liveOutputCount"), QStringLiteral("Slide 2 of %1").arg(count));
        QVERIFY(ui.click(QStringLiteral("liveOutputPrevious")));
        QTRY_COMPARE(text(ui, "liveOutputCount"), QStringLiteral("Slide 1 of %1").arg(count));
    }

    void previewPanelPagesWithoutTouchingPreviewOrLive_data() { presetAndPanels_data(); }
    void previewPanelPagesWithoutTouchingPreviewOrLive()
    {
        QFETCH(int, width);
        QFETCH(int, height);
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(width, height);
        QTRY_COMPARE(ui.window->size(), QSize(width, height));
        call(ui, "applyPreset", QStringLiteral("classic"));
        ui.settle();
        QVERIFY(ui.window->property("libPreviewVisible").toBool());
        const quint64 sequence = ui.show.scene().sequence;
        const QString shownTitle = ui.controller->property("itemTitle").toString();
        const int liveSlide = ui.controller->property("liveSlide").toInt();

        const QString title = titles(ui).value(0);
        QVERIFY(ui.click(QStringLiteral("songRow-0")));
        ui.settle();
        QCOMPARE(ui.controller->chosenSong(), 0);
        QCOMPARE(preview(ui).value(QStringLiteral("title")).toString(), title);
        const int slides = preview(ui).value(QStringLiteral("slides")).toList().size();
        QVERIFY(slides > 1);
        QCOMPARE(text(ui, "libraryPreviewTitle"), title);
        QCOMPARE(text(ui, "libraryPreviewCount"), QStringLiteral("Slide 1 of %1").arg(slides));
        QVERIFY(!ui.item(QStringLiteral("libraryPreviewPrevious"))->isEnabled());
        const QString first = ui.item(QStringLiteral("libraryPreviewFrame"))->property("text").toString();
        QVERIFY(!first.isEmpty());
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
            ui.window->grabWindow().save(QStringLiteral("%1/classic-%2x%3.png").arg(dir).arg(width).arg(height));

        QVERIFY(ui.click(QStringLiteral("libraryPreviewNext")));
        QTRY_COMPARE(text(ui, "libraryPreviewCount"), QStringLiteral("Slide 2 of %1").arg(slides));
        QVERIFY(ui.item(QStringLiteral("libraryPreviewFrame"))->property("text").toString() != first);
        QVERIFY(ui.click(QStringLiteral("libraryPreviewPrevious")));
        QTRY_COMPARE(text(ui, "libraryPreviewCount"), QStringLiteral("Slide 1 of %1").arg(slides));
        for (int i = 1; i < slides + 2; ++i)
            ui.click(QStringLiteral("libraryPreviewNext")); // the last stays
        QTRY_COMPARE(text(ui, "libraryPreviewCount"), QStringLiteral("Slide %1 of %1").arg(slides));
        QVERIFY(!ui.item(QStringLiteral("libraryPreviewNext"))->isEnabled());

        // Nothing went to Preview or Live.
        QCOMPARE(ui.show.scene().sequence, sequence);
        QCOMPARE(ui.controller->property("itemTitle").toString(), shownTitle);
        QCOMPARE(ui.controller->property("liveSlide").toInt(), liveSlide);
        QCOMPARE(ui.controller->selectedSong(), -1);

        // Another row: the preview follows, starting at slide 1.
        QVERIFY(ui.click(QStringLiteral("songRow-1")));
        QCOMPARE(preview(ui).value(QStringLiteral("title")).toString(), titles(ui).value(1));
        QTRY_VERIFY(text(ui, "libraryPreviewCount").startsWith(QStringLiteral("Slide 1 of ")));

        // Double-click sends it on, as before.
        QVERIFY(ui.doubleClick(QStringLiteral("songRow-1")));
        QCOMPARE(ui.controller->selectedSong(), 1);
        QVERIFY(ui.show.scene().sequence > sequence);
        checkNothingCut(ui);
    }

    // Enter sends the chosen song on.
    // Classic has every Live control Standard has (it used to lose the
    // transitions, video transport, text size, Message, notes and loop row).
    void classicKeepsEveryLiveControl()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(1366, 768);
        QTRY_COMPARE(ui.window->size(), QSize(1366, 768));
        call(ui, "applyPreset", QStringLiteral("classic"));
        ui.settle();
        QVERIFY(shown(ui, "liveOutput") && !shown(ui, "previewLive") && !shown(ui, "previewFrame"));
        QQuickItem *panel = ui.item(QStringLiteral("liveOutput"));
        QQuickItem *flick = nullptr;
        for (QQuickItem *child : panel->findChildren<QQuickItem *>())
            if (child->inherits("QQuickFlickable"))
                flick = child;
        QVERIFY(flick);
        auto *content = flick->property("contentItem").value<QQuickItem *>();
        // Reachable: shown, and the panel can scroll it into view.
        auto inside = [&](const char *name) {
            QQuickItem *item = ui.item(QLatin1String(name));
            if (!item || !item->isVisible())
                return false;
            const QPointF at = content->mapFromItem(item, QPointF(0, 0));
            const double most = qMax(0.0, flick->property("contentHeight").toDouble() - flick->height());
            flick->setProperty("contentY", qBound(0.0, at.y(), most));
            const QRectF area = rectOf(flick);
            const QRectF box = rectOf(item);
            return area.adjusted(-0.5, -0.5, 0.5, 0.5).contains(box);
        };
        ui.controller->selectItem(7);
        QVERIFY(ui.controller->setSelectedItemNotes(QStringLiteral("Ask for a show of hands")));
        QVERIFY(ui.controller->goLive(0));
        ui.settle();
        for (const char *name : {"transitionBox", "textSizeRow", "showMessageButton", "liveOutputFrame",
                                 "liveOutputCount", "liveOutputNext", "nextSlide"}) {
            if (QByteArray(name) == "nextSlide")
                continue; // its objectName is liveOutputNext in Classic
            QVERIFY2(inside(name), name);
        }
        QVERIFY(inside("liveNotes"));
        QVERIFY(ui.item(QStringLiteral("previewLiveScroll")));

        ui.controller->setShownAutoAdvance(1);
        QVERIFY(ui.controller->startLoop());
        ui.settle();
        QVERIFY(inside("liveLoopRow") && inside("liveLoopStop"));
        QVERIFY(inside("liveLoopStop"));
        QVERIFY(ui.click(QStringLiteral("liveLoopStop")));
        QVERIFY(!ui.controller->loopRunning());

        // The video's transport, once an output reports a video.
        QCOMPARE(ui.controller->importMedia({QUrl::fromLocalFile(QStringLiteral(LUMEN_MEDIA_DIR "/loop-1080p-vp9.webm"))}),
                 QStringLiteral("1 imported"));
        auto *cards = qobject_cast<lumen::app::RowModel *>(ui.controller->media());
        QVERIFY(cards && cards->count() > 0);
        int clip = -1;
        for (int row = 0; row < cards->count(); ++row)
            if (cards->get(row).value(QStringLiteral("title")).toString() == QLatin1String("loop-1080p-vp9"))
                clip = row;
        QVERIFY(clip >= 0);
        QVERIFY(ui.controller->playMedia(clip));
        const QString path = ui.show.scene().layer(lumen::core::show::Layer::Media).content.videoPath;
        ui.controller->setOutputStatus({{"videoPosition", QJsonObject{{"path", path}, {"positionMs", 1000},
                                                                       {"durationMs", 8000}, {"playing", true}}}});
        ui.settle();
        QTRY_VERIFY(ui.controller->liveVideo());
        QTRY_VERIFY(inside("videoTransport") && inside("videoPlayPause") && inside("videoSeekBar"));

        // A transition chosen here is the controller's, as in Standard.
        QVERIFY(inside("transitionBox"));
        QVERIFY(ui.click(QStringLiteral("transitionBox")));
        QTRY_VERIFY(shown(ui, "transitionMenu"));
        QVERIFY(ui.click(QStringLiteral("transition-push")));
        QCOMPARE(ui.controller->transition(), QStringLiteral("push"));
        QVERIFY(ui.click(QStringLiteral("transitionSpeed-1000")));
        QCOMPARE(ui.controller->transitionMs(), 1000);
        QVERIFY(ui.click(QStringLiteral("transitionBox")));
        QVERIFY(ui.click(QStringLiteral("transition-cut")));
        QCOMPARE(ui.controller->transition(), QStringLiteral("cut"));
        QVERIFY(inside("showMessageButton"));
        QVERIFY(ui.click(QStringLiteral("showMessageButton")));
        QTRY_VERIFY(shown(ui, "messagePopover"));
    }

    // Transition, text size and Message need no scrolling in Classic.
    void classicToolsNeedNoScrolling_data() { presetAndPanels_data(); }
    void classicToolsNeedNoScrolling()
    {
        QFETCH(int, width);
        QFETCH(int, height);
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(width, height);
        QTRY_COMPARE(ui.window->size(), QSize(width, height));
        call(ui, "applyPreset", QStringLiteral("classic"));
        ui.controller->selectItem(7);
        QVERIFY(ui.controller->goLive(0));
        ui.settle();
        QQuickItem *flick = nullptr;
        for (QQuickItem *child : ui.item(QStringLiteral("liveOutput"))->findChildren<QQuickItem *>())
            if (child->inherits("QQuickFlickable"))
                flick = child;
        QVERIFY(flick);
        QCOMPARE(flick->property("contentY").toDouble(), 0.0);
        const QRectF view = rectOf(flick).adjusted(-0.5, -0.5, 0.5, 0.5);
        for (const char *name : {"transitionBox", "textBigger", "showMessageButton", "liveOutputNext"}) {
            QQuickItem *item = ui.item(QLatin1String(name));
            QVERIFY2(item && item->isVisible(), name);
            QVERIFY2(view.contains(rectOf(item)), name);
        }
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
            ui.window->grabWindow().save(QStringLiteral("%1/classic-tools-%2x%3.png").arg(dir).arg(width).arg(height));
    }

    // A video on air, as an output reports it (the transport shows).
    static void putVideoLive(OperatorHarness &ui)
    {
        QCOMPARE(ui.controller->importMedia({QUrl::fromLocalFile(QStringLiteral(LUMEN_MEDIA_DIR "/loop-1080p-vp9.webm"))}),
                 QStringLiteral("1 imported"));
        auto *cards = qobject_cast<lumen::app::RowModel *>(ui.controller->media());
        QVERIFY(cards && cards->count() > 0);
        int clip = -1;
        for (int row = 0; row < cards->count(); ++row)
            if (cards->get(row).value(QStringLiteral("title")).toString() == QLatin1String("loop-1080p-vp9"))
                clip = row;
        QVERIFY(clip >= 0);
        QVERIFY(ui.controller->playMedia(clip));
        const QString path = ui.show.scene().layer(lumen::core::show::Layer::Media).content.videoPath;
        ui.controller->setOutputStatus({{"videoPosition", QJsonObject{{"path", path}, {"positionMs", 1000},
                                                                       {"durationMs", 8000}, {"playing", true}}}});
        ui.settle();
        QTRY_VERIFY(ui.controller->liveVideo());
    }
    static double sceneVolume(OperatorHarness &ui)
    {
        const auto json = lumen::core::show::contentToJson(ui.show.scene().layer(lumen::core::show::Layer::Media).content);
        return json.value(QStringLiteral("volume")).toDouble(-1);
    }
    static bool liveFlickAtTop(OperatorHarness &ui, QQuickItem **flickOut = nullptr)
    {
        QQuickItem *flick = nullptr;
        for (QQuickItem *child : ui.item(QStringLiteral("liveOutput"))->findChildren<QQuickItem *>())
            if (child->inherits("QQuickFlickable"))
                flick = child;
        if (flickOut)
            *flickOut = flick;
        return flick && flick->property("contentY").toDouble() == 0.0;
    }

    // A volume slider beside the video transport; it reaches the output at
    // once, without a second send of the video, and is remembered.
    void liveVolumeSliderControlsTheVideo()
    {
        {
            OperatorHarness ui;
            openClassic(ui);
            QVERIFY(!shown(ui, "liveVolume"));
            putVideoLive(ui);
            QTRY_VERIFY(shown(ui, "liveVolume"));
            QCOMPARE(sceneVolume(ui), 1.0);
            const QRectF transport = rectOf(ui.item(QStringLiteral("videoTransport")));
            const QRectF slider = rectOf(ui.item(QStringLiteral("liveVolume")));
            QVERIFY(transport.adjusted(-0.5, -0.5, 0.5, 0.5).contains(slider));
            const QString path = ui.show.scene().layer(lumen::core::show::Layer::Media).content.videoPath;
            const quint64 before = ui.show.scene().sequence;
            // Click half-way along it.
            const QPointF at = slider.center() + QPointF(slider.width() * 0.2, 0);
            QTest::mouseClick(ui.window, Qt::LeftButton, {}, at.toPoint());
            QTRY_VERIFY(ui.controller->liveVolume() > 0.2 && ui.controller->liveVolume() < 0.8);
            QCOMPARE(sceneVolume(ui), ui.controller->liveVolume());
            QVERIFY(ui.show.scene().sequence > before);
            // Same video, same place: only the volume changed.
            QCOMPARE(ui.show.scene().layer(lumen::core::show::Layer::Media).content.videoPath, path);
            QVERIFY(ui.controller->liveVideo());
            QCOMPARE(ui.controller->liveVideoPositionMs(), 1000.0);
            ui.controller->setLiveVolume(0.35);
            QCOMPARE(sceneVolume(ui), 0.35);
            if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
                ui.window->grabWindow().save(QStringLiteral("%1/classic-video-1366x768.png").arg(dir));
        }
        QCOMPARE(QSettings().value(QStringLiteral("view/liveVolume")).toDouble(), 0.35);
        {
            OperatorHarness ui;
            openClassic(ui);
            QCOMPARE(ui.controller->liveVolume(), 0.35);
            putVideoLive(ui);
            QCOMPARE(sceneVolume(ui), 0.35); // the next video starts at it
        }
    }

    // Collections: a tree with counts that opens and closes.
    void collectionsTreeCountsAndCollapses()
    {
        OperatorHarness ui;
        openClassic(ui);
        auto *songs = qobject_cast<lumen::app::RowModel *>(ui.controller->songs());
        const int all = songs->count();
        QVERIFY(all > 3);
        QVERIFY(ui.controller->setSongInCollection(0, QStringLiteral("Christmas"), true));
        QVERIFY(ui.controller->setSongInCollection(1, QStringLiteral("Christmas"), true));
        QVERIFY(ui.controller->setSongInCollection(1, QStringLiteral("Easter"), true));
        ui.settle();
        QCOMPARE(text(ui, "count-All songs"), QString::number(all));
        QCOMPARE(text(ui, "count-Christmas"), QStringLiteral("2"));
        QCOMPARE(text(ui, "count-Easter"), QStringLiteral("1"));
        QVERIFY(shown(ui, "collection-Christmas") && shown(ui, "collection-Easter"));
        // Collapse: the collections go, All songs and the + stay.
        QVERIFY(ui.click(QStringLiteral("sidebarCollectionsHeading")));
        ui.settle();
        QVERIFY(!shown(ui, "collection-Christmas") && !shown(ui, "collection-Easter"));
        QVERIFY(shown(ui, "collection-all") && shown(ui, "collectionAdd"));
        QVERIFY(ui.click(QStringLiteral("collectionAdd"))); // not a collapse/expand click
        ui.settle();
        QVERIFY(shown(ui, "collectionEditor"));
        QVERIFY(!shown(ui, "collection-Christmas"));
        QVERIFY(ui.click(QStringLiteral("sidebarCollectionsHeading")));
        ui.settle();
        QVERIFY(shown(ui, "collection-Christmas"));
        QVERIFY(ui.click(QStringLiteral("collection-Christmas")));
        QCOMPARE(songs->count(), 2);
    }

    // The Next caption sits right under the Live frame, at every size.
    void captionUnderTheFrame_data() { presetAndPanels_data(); }
    void captionUnderTheFrame()
    {
        QFETCH(int, width);
        QFETCH(int, height);
        OperatorHarness ui;
        openClassic(ui, width, height);
        ui.controller->selectItem(7);
        QVERIFY(ui.controller->goLive(0));
        ui.settle();
        QTRY_VERIFY(shown(ui, "liveOutputNextCaption"));
        const QRectF frame = rectOf(ui.item(QStringLiteral("liveOutputFrame")));
        const QRectF count = rectOf(ui.item(QStringLiteral("liveOutputCount")));
        const QRectF caption = rectOf(ui.item(QStringLiteral("liveOutputNextCaption")));
        QVERIFY2(count.top() - frame.bottom() < 12, qPrintable(QString::number(count.top() - frame.bottom())));
        QVERIFY2(caption.top() - frame.bottom() < 12 + count.height() + 6,
                 qPrintable(QString::number(caption.top() - frame.bottom())));
        // No empty strip: the frame is centred and as big as the room allows.
        const QRectF panel = rectOf(ui.item(QStringLiteral("liveOutput")));
        QVERIFY(std::abs(frame.center().x() - panel.center().x()) < 14);
        if (width >= 1920) {
            QVERIFY2(frame.width() > 380, qPrintable(QString::number(frame.width())));
            QVERIFY2(caption.top() - frame.bottom() < 12 + count.height() + 6, "caption right under the frame");
        }
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
            ui.window->grabWindow().save(QStringLiteral("%1/classic-live-%2x%3.png").arg(dir).arg(width).arg(height));
    }

    // A video live, with notes or the loop row: the tools and the transport
    // still need no scrolling (the frame shrinks first).
    void videoLiveWithNotesNeedsNoScrolling_data() { presetAndPanels_data(); }
    void videoLiveWithNotesNeedsNoScrolling()
    {
        QFETCH(int, width);
        QFETCH(int, height);
        OperatorHarness ui;
        openClassic(ui, width, height);
        ui.controller->selectItem(7);
        QVERIFY(ui.controller->goLive(0));
        putVideoLive(ui);
        ui.settle();
        QQuickItem *flick = nullptr;
        QVERIFY(liveFlickAtTop(ui, &flick));
        const QRectF view = rectOf(flick).adjusted(-0.5, -0.5, 0.5, 0.5);
        for (const char *name : {"videoTransport", "videoPlayPause", "videoSeekBar", "liveVolume", "transitionBox",
                                 "textBigger", "showMessageButton", "liveOutputNext", "liveOutputFrame"}) {
            QQuickItem *item = ui.item(QLatin1String(name));
            QVERIFY2(item && item->isVisible(), name);
            QVERIFY2(view.contains(rectOf(item)), name);
        }
        QVERIFY(rectOf(ui.item(QStringLiteral("liveOutputFrame"))).width() >= 199.5);
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
            ui.window->grabWindow().save(QStringLiteral("%1/classic-video-%2x%3.png").arg(dir).arg(width).arg(height));
    }

    void enterSendsTheChosenSong()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        call(ui, "applyPreset", QStringLiteral("classic"));
        ui.settle();
        QVERIFY(ui.click(QStringLiteral("songRow-0")));
        QCOMPARE(ui.controller->selectedSong(), -1);
        ui.key(Qt::Key_Return);
        QTRY_COMPARE(ui.controller->selectedSong(), 0);
    }

    void collectionsSidebarAndCount()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(1366, 768);
        QTRY_COMPARE(ui.window->size(), QSize(1366, 768));
        call(ui, "applyPreset", QStringLiteral("classic"));
        ui.settle();
        auto *songs = qobject_cast<lumen::app::RowModel *>(ui.controller->songs());
        const int all = songs->count();
        QVERIFY(all > 2);
        QVERIFY(shown(ui, "collectionSidebar"));
        QVERIFY(!shown(ui, "collectionBarAll"));
        QCOMPARE(text(ui, "songCount"), QStringLiteral("%1 of %1 songs").arg(all));

        QVERIFY(ui.controller->setSongInCollection(0, QStringLiteral("Christmas"), true));
        ui.settle();
        QVERIFY(shown(ui, "collection-Christmas"));
        QVERIFY(rectOf(ui.item(QStringLiteral("collection-Christmas"))).intersects(rectOf(ui.item(QStringLiteral("collectionSidebar")))));
        QVERIFY(ui.click(QStringLiteral("collection-Christmas")));
        QCOMPARE(songs->count(), 1);
        QTRY_COMPARE(text(ui, "songCount"), QStringLiteral("1 of %1 songs").arg(all));
        QVERIFY(ui.click(QStringLiteral("collection-all")));
        QCOMPARE(songs->count(), all);

        // A search counts too.
        ui.controller->searchSongs(QStringLiteral("holy"));
        ui.settle();
        QTRY_COMPARE(text(ui, "songCount"), QStringLiteral("%1 of %2 songs").arg(songs->count()).arg(all));
        QVERIFY(songs->count() < all);
        ui.controller->searchSongs(QString());
    }

    void sidebarFallsBackToTheBarWhenNarrow()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        call(ui, "applyPreset", QStringLiteral("classic"));
        ui.window->resize(1024, 700);
        QTRY_COMPARE(ui.window->size(), QSize(1024, 700));
        ui.settle();
        QQuickItem *library = ui.item(QStringLiteral("library"));
        QCOMPARE(library->property("sidebarShown").toBool(), library->width() >= 760);
        // Whichever is showing, "collection-all" is the visible, clickable one.
        QVERIFY(shown(ui, "collection-all"));
        QVERIFY(ui.click(QStringLiteral("collection-all")));
    }

    void sortableColumns()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(1366, 768);
        QTRY_COMPARE(ui.window->size(), QSize(1366, 768));
        call(ui, "applyPreset", QStringLiteral("classic"));
        ui.settle();
        QStringList sorted = titles(ui);
        std::sort(sorted.begin(), sorted.end(), [](const QString &a, const QString &b) { return QString::localeAwareCompare(a, b) < 0; });
        QCOMPARE(ui.controller->property("songSortColumn").toInt(), -1);

        clickHeader(ui, 0);
        QTRY_COMPARE(ui.controller->property("songSortColumn").toInt(), 0);
        QVERIFY(!ui.controller->property("songSortDescending").toBool());
        QCOMPARE(titles(ui), sorted);
        ui.settle();
        QVERIFY(text(ui, "songHeader-0").contains(QStringLiteral("▲")));

        clickHeader(ui, 0);
        QTRY_VERIFY(ui.controller->property("songSortDescending").toBool());
        std::reverse(sorted.begin(), sorted.end());
        QCOMPARE(titles(ui), sorted);
        ui.settle();
        QVERIFY(text(ui, "songHeader-0").contains(QStringLiteral("▼")));

        // Another column starts ascending again; the sort holds through a search.
        clickHeader(ui, 1);
        QTRY_COMPARE(ui.controller->property("songSortColumn").toInt(), 1);
        QVERIFY(!ui.controller->property("songSortDescending").toBool());
        ui.controller->searchSongs(QString());
        QCOMPARE(ui.controller->property("songSortColumn").toInt(), 1);
    }


    // Classic window of the given size, with the first song previewed.
    static void openClassic(OperatorHarness &ui, int width = 1366, int height = 768)
    {
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(width, height);
        QTRY_COMPARE(ui.window->size(), QSize(width, height));
        call(ui, "applyPreset", QStringLiteral("classic"));
        ui.settle();
    }

    // The table's header shows above the rows as soon as the window opens (no
    // scrolling first), and clicking it sorts.
    void tableHeaderIsVisibleAndSorts_data() { presetAndPanels_data(); }
    void tableHeaderIsVisibleAndSorts()
    {
        QFETCH(int, width);
        QFETCH(int, height);
        OperatorHarness ui;
        openClassic(ui, width, height);
        QQuickItem *table = ui.item(QStringLiteral("songTable"));
        const QRectF tableRect = rectOf(table);
        for (int column = 0; column < 4; ++column) {
            QVERIFY(shown(ui, QByteArray("songHeader-" + QByteArray::number(column)).constData()));
            const QRectF cell = rectOf(ui.item(QStringLiteral("songHeader-%1").arg(column)));
            QVERIFY(cell.height() > 10 && cell.bottom() <= tableRect.top() + 1);
            QVERIFY(rectOf(ui.item(QStringLiteral("library"))).contains(cell));
        }
        QVERIFY(text(ui, "songHeader-0").startsWith(QStringLiteral("Title")));
        QVERIFY(ui.click(QStringLiteral("songHeader-0")));
        QTRY_COMPARE(ui.controller->property("songSortColumn").toInt(), 0);
        ui.settle();
        QVERIFY(text(ui, "songHeader-0").contains(QStringLiteral("▲")));
        QVERIFY(ui.click(QStringLiteral("songHeader-0")));
        QTRY_VERIFY(ui.controller->property("songSortDescending").toBool());
        ui.settle();
        QVERIFY(text(ui, "songHeader-0").contains(QStringLiteral("▼")));
        // The first row sits right under the header.
        QVERIFY(std::abs(rectOf(ui.item(QStringLiteral("songRow-0"))).top() - tableRect.top()) < 2);
    }

    // The song buttons are in the bar under the table (a "+" and a "⋯" menu)
    // and the rows' right-click menu, not in rows above it.
    void bottomBarAndMenusWork()
    {
        OperatorHarness ui;
        openClassic(ui);
        const QRectF table = rectOf(ui.item(QStringLiteral("songTable")));
        const QRectF library = rectOf(ui.item(QStringLiteral("library")));
        QVERIFY(shown(ui, "libraryAddButton") && shown(ui, "libraryMoreButton") && shown(ui, "songCount"));
        QVERIFY(rectOf(ui.item(QStringLiteral("libraryAddButton"))).top() >= table.bottom() - 1);
        QVERIFY(rectOf(ui.item(QStringLiteral("songCount"))).top() >= table.bottom() - 1);
        QVERIFY(std::abs(rectOf(ui.item(QStringLiteral("libraryMoreButton"))).center().y()
                         - rectOf(ui.item(QStringLiteral("songCount"))).center().y()) < 8);
        // No rows of buttons above the table: the search is the only thing there.
        QVERIFY(table.top() - rectOf(ui.item(QStringLiteral("librarySearch"))).bottom() < 60);
        for (const char *name : {"addToPlan", "importSongs", "importFolder", "newSongButton", "findReplaceButton",
                                 "secondLanguageButton", "editWordsButton", "songCollectionsButton"})
            QVERIFY2(!shown(ui, name), name);
        QVERIFY(library.top() + 120 > rectOf(ui.item(QStringLiteral("librarySearch"))).bottom());

        // "+": new song, import songs, import folder.
        QVERIFY(ui.click(QStringLiteral("libraryAddButton")));
        ui.settle();
        for (const char *name : {"newSongButton", "importSongs", "importFolder"}) {
            QVERIFY2(shown(ui, name), name);
            QVERIFY2(library.adjusted(-1, -400, 1, 1).contains(rectOf(ui.item(QLatin1String(name)))), name);
        }
        QVERIFY(ui.click(QStringLiteral("newSongButton")));
        QTRY_VERIFY(shown(ui, "songWordsDialog"));
        QTest::keyClick(ui.item(QStringLiteral("songWordsDialog"))->window(), Qt::Key_Escape);
        QTRY_VERIFY(!shown(ui, "newSongButton"));
        ui.window->requestActivate();

        // "⋯": the chosen song's actions; off until a song is chosen.
        QVERIFY(ui.click(QStringLiteral("libraryMoreButton")));
        ui.settle();
        QVERIFY(shown(ui, "editWordsButton") && shown(ui, "findReplaceButton"));
        QVERIFY(!ui.item(QStringLiteral("addToPlan"))->isEnabled());
        QVERIFY(ui.click(QStringLiteral("findReplaceButton")));
        ui.settle();
        QVERIFY(shown(ui, "findReplace") && !shown(ui, "findReplaceButton"));
        QVERIFY(ui.click(QStringLiteral("findText"))); // the box stays usable
        call(ui, "closePopovers");

        // Right-click on a row: choose it and open the same actions.
        QQuickItem *row = ui.item(QStringLiteral("songRow-1"));
        const QPoint at = row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint();
        QTest::mouseClick(ui.window, Qt::RightButton, {}, at);
        ui.settle();
        QCOMPARE(ui.controller->chosenSong(), 1);
        QVERIFY(shown(ui, "librarySongMenu") && shown(ui, "addToPlan") && ui.item(QStringLiteral("addToPlan"))->isEnabled());
        const int before = ui.controller->plan()->property("count").toInt();
        QVERIFY(ui.click(QStringLiteral("addToPlan")));
        ui.settle();
        QCOMPARE(ui.controller->plan()->property("count").toInt(), before + 1);
        QVERIFY(!shown(ui, "librarySongMenu"));

        // Second language and Collections for this song open their boxes.
        QVERIFY(ui.click(QStringLiteral("libraryMoreButton")));
        QVERIFY(ui.click(QStringLiteral("secondLanguageButton")));
        ui.settle();
        QVERIFY(shown(ui, "pairEditor"));
        QVERIFY(ui.click(QStringLiteral("libraryMoreButton")));
        QVERIFY(ui.click(QStringLiteral("songCollectionsButton")));
        ui.settle();
        QVERIFY(shown(ui, "collectionEditor"));
        QVERIFY(ui.click(QStringLiteral("libraryMoreButton")));
        QVERIFY(ui.click(QStringLiteral("editWordsButton")));
        QTRY_VERIFY(shown(ui, "songWordsDialog"));
        QTest::keyClick(ui.item(QStringLiteral("songWordsDialog"))->window(), Qt::Key_Escape);
        QTRY_VERIFY(!shown(ui, "songWordsDialog"));
    }

    // SONGS and COLLECTIONS headings, even with no collection yet.
    void sidebarHasHeadings()
    {
        OperatorHarness ui;
        openClassic(ui);
        QVERIFY(ui.controller->songCollections().isEmpty());
        QCOMPARE(text(ui, "sidebarSongsHeading"), QStringLiteral("SONGS"));
        QCOMPARE(text(ui, "sidebarCollectionsHeading"), QStringLiteral("COLLECTIONS"));
        const QRectF side = rectOf(ui.item(QStringLiteral("collectionSidebar")));
        QVERIFY(shown(ui, "sidebarSongsHeading") && shown(ui, "sidebarCollectionsHeading") && shown(ui, "collectionAdd"));
        QVERIFY(side.contains(rectOf(ui.item(QStringLiteral("collectionAdd")))));
        QVERIFY(rectOf(ui.item(QStringLiteral("sidebarSongsHeading"))).top()
                < rectOf(ui.item(QStringLiteral("collection-all"))).top());
        QVERIFY(rectOf(ui.item(QStringLiteral("collection-all"))).top()
                < rectOf(ui.item(QStringLiteral("sidebarCollectionsHeading"))).top());
        // "+" opens the box to name a collection (for the chosen song).
        QVERIFY(ui.click(QStringLiteral("songRow-0")));
        QVERIFY(ui.click(QStringLiteral("collectionAdd")));
        ui.settle();
        QVERIFY(shown(ui, "collectionEditor") && shown(ui, "newCollection"));
        QVERIFY(ui.controller->setSongInCollection(0, QStringLiteral("Easter"), true));
        ui.settle();
        QVERIFY(shown(ui, "collection-Easter"));
        QVERIFY(rectOf(ui.item(QStringLiteral("collection-Easter"))).top()
                > rectOf(ui.item(QStringLiteral("sidebarCollectionsHeading"))).top());
    }

    // The slide row sits right under the frame, then Go live; Go live sends the shown slide.
    void previewRowUnderFrameAndGoLive_data() { presetAndPanels_data(); }
    void previewRowUnderFrameAndGoLive()
    {
        QFETCH(int, width);
        QFETCH(int, height);
        OperatorHarness ui;
        openClassic(ui, width, height);
        QVERIFY(ui.click(QStringLiteral("songRow-0")));
        ui.settle();
        const QRectF frame = rectOf(ui.item(QStringLiteral("libraryPreviewFrame")));
        const QRectF count = rectOf(ui.item(QStringLiteral("libraryPreviewCount")));
        const QRectF go = rectOf(ui.item(QStringLiteral("libraryPreviewGoLive")));
        QVERIFY(count.top() >= frame.bottom() && count.top() - frame.bottom() < 16);
        QVERIFY(go.top() >= count.bottom() && go.top() - count.bottom() < 16);
        QVERIFY(rectOf(ui.item(QStringLiteral("libraryPreview"))).contains(go));
        QCOMPARE(ui.controller->liveItem(), -1);

        QVERIFY(ui.click(QStringLiteral("libraryPreviewNext")));
        QVERIFY(ui.click(QStringLiteral("libraryPreviewNext")));
        QTRY_VERIFY(text(ui, "libraryPreviewCount").startsWith(QStringLiteral("Slide 3 of ")));
        const quint64 sequence = ui.show.scene().sequence;
        QVERIFY(ui.click(QStringLiteral("libraryPreviewGoLive")));
        QTRY_COMPARE(ui.controller->property("liveSlide").toInt(), 2);
        QVERIFY(ui.show.scene().sequence > sequence);
        QCOMPARE(ui.controller->selectedSong(), 0);
        QVERIFY(text(ui, "liveOutputCount").startsWith(QStringLiteral("Slide 3 of ")));
    }

    // Nothing live says so, instead of "Slide – of N".
    void nothingLiveIsSaid()
    {
        OperatorHarness ui;
        openClassic(ui);
        QCOMPARE(text(ui, "liveOutputCount"), QStringLiteral("Nothing live"));
        QVERIFY(ui.click(QStringLiteral("songRow-0"))); // only previewed
        QCOMPARE(text(ui, "liveOutputCount"), QStringLiteral("Nothing live"));
        QVERIFY(ui.controller->playSong(0));
        ui.settle();
        QVERIFY(text(ui, "liveOutputCount").startsWith(QStringLiteral("Slide 1 of ")));
    }

    // Media and Presentations: a click previews in the panel only.
    void mediaClickOnlyPreviews()
    {
        OperatorHarness ui;
        openClassic(ui);
        QVERIFY(ui.controller->mediaAvailable());
        QCOMPARE(ui.controller->importMedia({QUrl::fromLocalFile(QStringLiteral(LUMEN_MEDIA_DIR "/bars-720p.png"))}),
                 QStringLiteral("1 imported"));
        ui.item(QStringLiteral("library"))->setProperty("page", 2);
        ui.settle();
        const quint64 sequence = ui.show.scene().sequence;
        const int liveSlide = ui.controller->property("liveSlide").toInt();
        QVERIFY(ui.click(QStringLiteral("mediaCard-0")));
        ui.settle();
        QCOMPARE(ui.controller->selectedMedia(), -1);
        QCOMPARE(preview(ui).value(QStringLiteral("kind")).toString(), QStringLiteral("media"));
        QCOMPARE(text(ui, "libraryPreviewTitle"), preview(ui).value(QStringLiteral("title")).toString());
        QVERIFY(ui.item(QStringLiteral("mediaCard-0"))->property("selected").toBool());
        QVERIFY(ui.item(QStringLiteral("mediaToPlan"))->isEnabled());
        QCOMPARE(ui.show.scene().sequence, sequence);
        QCOMPARE(ui.controller->property("liveSlide").toInt(), liveSlide);
        QVERIFY(ui.doubleClick(QStringLiteral("mediaCard-0")));
        QVERIFY(ui.show.scene().sequence > sequence);
    }


    static QString status(OperatorHarness &ui, int slide)
    {
        QQuickItem *card = ui.item(QStringLiteral("slide-%1").arg(slide));
        return card ? card->property("status").toString() : QStringLiteral("<none>");
    }
    // The grid card whose status is "next": -1 when none.
    static int nextCard(OperatorHarness &ui, int count)
    {
        for (int i = 0; i < count; ++i)
            if (status(ui, i) == QLatin1String("next"))
                return i;
        return -1;
    }
    // Clicks plan items until one has more than three slides; returns its slide count.
    static int chooseLongItem(OperatorHarness &ui)
    {
        for (int i = 0; i < 8 && ui.item(QStringLiteral("planItem-%1").arg(i)); ++i) {
            if (!ui.click(QStringLiteral("planItem-%1").arg(i)))
                break;
            ui.settle();
            const int count = ui.controller->slides()->property("count").toInt();
            if (count > 3)
                return count;
        }
        return 0;
    }
    // From the last slide, Space: where it ends up (item, slide).
    static QPair<int, int> afterLastSlide(OperatorHarness &ui, int count)
    {
        ui.controller->activateSlide(count - 1);
        ui.settle();
        ui.key(Qt::Key_Space);
        ui.settle();
        return {ui.controller->property("liveItem").toInt(), ui.controller->property("liveSlide").toInt()};
    }

    // Classic has no Preview frame: the plan item's slides fill the grid, NEXT marks what
    // Space sends, a card click sends at once, and the caption says what is next.
    void previewFlowInClassic()
    {
        OperatorHarness ui;
        openClassic(ui);
        const int count = chooseLongItem(ui);
        QVERIFY(count > 3);
        const quint64 sequence = ui.show.scene().sequence;
        // Chosen, not live; NEXT on slide 1, with a visible tag.
        QCOMPARE(ui.controller->property("liveItem").toInt(), -1);
        QCOMPARE(ui.controller->property("liveSlide").toInt(), -1);
        QCOMPARE(ui.show.scene().sequence, sequence);
        QCOMPARE(text(ui, "liveOutputCount"), QStringLiteral("Nothing live"));
        QCOMPARE(nextCard(ui, count), 0);
        QQuickItem *badge = ui.item(QStringLiteral("slide-0"))->findChild<QQuickItem *>(QStringLiteral("statusBadge"));
        QVERIFY(badge && badge->isVisible() && badge->width() > 20 && badge->height() >= 16);
        QVERIFY(shown(ui, "liveOutputNextCaption") && text(ui, "liveOutputNextCaption").startsWith(QStringLiteral("Next: ")));
        QVERIFY(!shown(ui, "previewLive"));

        // Space: slide 1 live, NEXT moves to slide 2.
        ui.key(Qt::Key_Space);
        QTRY_COMPARE(ui.controller->property("liveSlide").toInt(), 0);
        ui.settle();
        QCOMPARE(text(ui, "liveOutputCount"), QStringLiteral("Slide 1 of %1").arg(count));
        QCOMPARE(status(ui, 0), QStringLiteral("live"));
        QCOMPARE(nextCard(ui, count), 1);
        const QString caption = text(ui, "liveOutputNextCaption");
        ui.key(Qt::Key_Space);
        QTRY_COMPARE(ui.controller->property("liveSlide").toInt(), 1);
        ui.settle();
        QCOMPARE(nextCard(ui, count), 2);
        QVERIFY(text(ui, "liveOutputNextCaption") != caption || count < 4);

        // A card click goes live at once; < > step the live slides.
        QVERIFY(ui.click(QStringLiteral("slide-3")));
        QTRY_COMPARE(ui.controller->property("liveSlide").toInt(), 3);
        QVERIFY(ui.click(QStringLiteral("liveOutputPrevious")));
        QTRY_COMPARE(ui.controller->property("liveSlide").toInt(), 2);
        QVERIFY(ui.click(QStringLiteral("liveOutputNext")));
        QTRY_COMPARE(ui.controller->property("liveSlide").toInt(), 3);
        QCOMPARE(text(ui, "liveOutputCount"), QStringLiteral("Slide 4 of %1").arg(count));

        // The library preview panel changes none of this until Go live.
        const int previewSlide = ui.controller->property("previewSlide").toInt();
        const quint64 now = ui.show.scene().sequence;
        QVERIFY(ui.click(QStringLiteral("songRow-1")));
        QVERIFY(ui.click(QStringLiteral("libraryPreviewNext")));
        ui.settle();
        QCOMPARE(ui.show.scene().sequence, now);
        QCOMPARE(ui.controller->property("liveSlide").toInt(), 3);
        QCOMPARE(ui.controller->property("previewSlide").toInt(), previewSlide);
        QCOMPARE(nextCard(ui, count), 4);
        QCOMPARE(status(ui, 3), QStringLiteral("live"));
        QVERIFY(ui.click(QStringLiteral("libraryPreviewGoLive")));
        QTRY_VERIFY(ui.show.scene().sequence > now);
        QCOMPARE(ui.controller->property("liveSlide").toInt(), 1);
    }

    // Past the last slide, Space does what it does in Standard.
    void spaceAfterLastSlideMatchesStandard()
    {
        QPair<int, int> classic, standard;
        for (const char *preset : {"classic", "standard"}) {
            OperatorHarness ui;
            QString error;
            QVERIFY2(ui.load(false, &error), qPrintable(error));
            ui.window->resize(1366, 768);
            QTRY_COMPARE(ui.window->size(), QSize(1366, 768));
            call(ui, "applyPreset", QString::fromLatin1(preset));
            ui.settle();
            const int count = chooseLongItem(ui);
            QVERIFY(count > 3);
            (QLatin1String(preset) == QLatin1String("classic") ? classic : standard) = afterLastSlide(ui, count);
        }
        QCOMPARE(classic, standard);
    }

    // Each border drags, and the sizes are saved with a layout.
    void everyBorderDragsAndIsSaved()
    {
        lumen::app::Appearance appearance;
        OperatorHarness ui;
        ui.classicLayout = true;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(1366, 768);
        QTRY_COMPARE(ui.window->size(), QSize(1366, 768));
        ui.settle();

        auto dragBorder = [&](const char *name, QPointF by) {
            QQuickItem *handle = ui.item(QLatin1String(name));
            QVERIFY2(handle && handle->isVisible(), name);
            const QPoint from = handle->mapToScene(QPointF(handle->width() / 2, handle->height() / 2)).toPoint();
            QTest::mousePress(ui.window, Qt::LeftButton, {}, from);
            for (int i = 1; i <= 5; ++i)
                QTest::mouseMove(ui.window, from + QPoint(int(by.x() * i / 5), int(by.y() * i / 5)));
            QTest::mouseRelease(ui.window, Qt::LeftButton, {}, from + by.toPoint());
            ui.settle();
        };
        const qreal plan = ui.window->property("planShare").toDouble();
        dragBorder("planHandle", {60, 0});
        QVERIFY(ui.window->property("planShare").toDouble() > plan);

        const qreal live = ui.window->property("previewShare").toDouble();
        dragBorder("previewHandle", {-60, 0});
        QVERIFY(ui.window->property("previewShare").toDouble() > live);

        const qreal side = ui.window->property("libPreviewShare").toDouble();
        dragBorder("libraryPreviewHandle", {-60, 0});
        QVERIFY(ui.window->property("libPreviewShare").toDouble() > side);

        const qreal library = ui.window->property("libraryShare").toDouble();
        dragBorder("libraryHandle", {0, 40});
        QVERIFY(ui.window->property("libraryShare").toDouble() < library);

        const int sidebar = ui.item(QStringLiteral("library"))->property("sidebarWidth").toInt();
        dragBorder("sidebarHandle", {30, 0});
        QVERIFY(ui.item(QStringLiteral("library"))->property("sidebarWidth").toInt() > sidebar);

        // Saved with a layout, and back after another layout.
        const qreal dragged = ui.window->property("libPreviewShare").toDouble();
        QVERIFY(QMetaObject::invokeMethod(ui.window, "saveLayoutAs", Q_ARG(QVariant, QStringLiteral("Mine"))));
        call(ui, "applyPreset", QStringLiteral("standard"));
        QVERIFY(!shown(ui, "libraryPreview"));
        QVERIFY(QMetaObject::invokeMethod(ui.window, "applySaved", Q_ARG(QVariant, QStringLiteral("Mine"))));
        ui.settle();
        QVERIFY(shown(ui, "libraryPreview") && shown(ui, "liveOutput"));
        QVERIFY(std::abs(ui.window->property("libPreviewShare").toDouble() - dragged) < 0.002);
        QVERIFY(appearance.hasLayoutChoice());
    }
};

QTEST_MAIN(TestClassicLayout)
#include "tst_classic_layout.moc"
