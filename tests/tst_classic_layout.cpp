#include "appearance.h"
#include "operatorharness.h"
#include "rowmodel.h"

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
