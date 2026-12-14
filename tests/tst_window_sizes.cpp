#include "appearance.h"
#include "operatorharness.h"

#include <QRegularExpression>
#include "rowmodel.h"

#include <QSettings>
#include <QTest>

using lumen::test::OperatorHarness;

// The operator window on the screens churches actually have, mostly Windows
// PCs: each size is the window's inside (less the taskbar and the title bar)
// on a 1024x768, 1280x720, 1280x1024, 1366x768 or 1920x1080 monitor, and a
// 1920x1080 monitor at 125% and 150% display scaling (1536x864, 1280x720).
// Every main control is inside the window, and the controls of each bar do
// not overlap (a real test on a 1280x1024 Windows PC, 2026-12-02, found the
// toolbar cut off and the library under the taskbar).
class TestWindowSizes : public QObject
{
    Q_OBJECT

    static QString media(const char *name) { return QStringLiteral(LUMEN_MEDIA_DIR "/") + QLatin1String(name); }

    static QRectF rectOf(QQuickItem *item)
    {
        return item ? item->mapRectToScene(QRectF(0, 0, item->width(), item->height())) : QRectF();
    }

    // Each named item visible, inside `area`, and (when `apart`) not
    // overlapping another of them.
    static bool checkBar(OperatorHarness &ui, const QStringList &names, const QRectF &area, bool apart,
                         QString *problem)
    {
        QList<QPair<QString, QRectF>> placed;
        for (const QString &name : names) {
            QQuickItem *item = ui.item(name);
            if (!item || !item->isVisible()) {
                *problem = name + QStringLiteral(" is missing or hidden");
                return false;
            }
            const QRectF r = rectOf(item);
            if (!area.adjusted(-0.5, -0.5, 0.5, 0.5).contains(r)) {
                *problem = QStringLiteral("%1 at %2,%3 %4x%5 is outside %6,%7 %8x%9")
                               .arg(name).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())
                               .arg(area.x()).arg(area.y()).arg(area.width()).arg(area.height());
                return false;
            }
            if (apart) {
                for (const auto &other : placed) {
                    if (r.adjusted(0.5, 0.5, -0.5, -0.5).intersects(other.second)) {
                        *problem = name + QStringLiteral(" overlaps ") + other.first;
                        return false;
                    }
                }
            }
            placed.append({name, r});
        }
        return true;
    }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_window_sizes"));
        QSettings().remove(QStringLiteral("view"));
        QSettings().remove(QLatin1String(lumen::app::Appearance::panelsGroup));
    }
    void cleanup() { QSettings().remove(QLatin1String(lumen::app::Appearance::panelsGroup)); }

    void init()
    {
        // A QML warning (bad binding, binding loop) fails the test; video
        // decoding notes (no GPU offscreen) do not.
        QTest::failOnWarning(QRegularExpression(QStringLiteral("\\.qml:")));
    }

    void everythingFits_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("1024x768 monitor") << QSize(1024, 697);
        QTest::newRow("1280x720 monitor, or 1920x1080 at 150%") << QSize(1280, 650);
        QTest::newRow("1280x1024 monitor") << QSize(1280, 953);
        QTest::newRow("1366x768 monitor") << QSize(1366, 697);
        QTest::newRow("1920x1080 at 125%") << QSize(1536, 793);
        QTest::newRow("1920x1080 monitor") << QSize(1920, 1009);
    }
    void everythingFits()
    {
        QFETCH(QSize, size);
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(size);
        QTRY_COMPARE(ui.window->size(), size);

        // The longest bars: a song with a key (transpose), a video chosen
        // (When it ends), a logo of the church's own (Reset logo).
        ui.controller->importMedia({QUrl::fromLocalFile(media("clip-360p-h264.mp4")),
                                    QUrl::fromLocalFile(media("bars-720p.png"))});
        ui.controller->setLogoMedia(media("bars-720p.png"));
        // Lengths on every item, a start and an end time that is passed: the
        // foot of the plan (red) and each item's length must fit.
        for (int i = 0; i < ui.controller->planCount(); ++i)
            QVERIFY(ui.controller->setItemLength(i, QStringLiteral("1:05:00")));
        QVERIFY(ui.controller->setPlanTimes(QStringLiteral("10:30"), QStringLiteral("11:00")));
        QVERIFY(ui.controller->planOverrun());
        QVERIFY(ui.click(QStringLiteral("planItem-2")));
        ui.settle();

        const QRectF window(0, 0, ui.window->width(), ui.window->height());
        QString problem;
        const QStringList toolbar{"showMode", "timersButton", "propsButton", "messageButton", "clearAll", "logo",
                                  "black", "output-0", "output-1", "output-2"};
        QVERIFY2(checkBar(ui, toolbar, window, true, &problem), qPrintable(problem));
        // Each Clear button, on the bar or in the Clear menu.
        if (!ui.item(QStringLiteral("clearMenuButton"))->isVisible())
            QVERIFY2(checkBar(ui, {"clearBackground", "clearSlide", "clearProps", "clearMessages", "clearAll"}, window,
                              true, &problem),
                     qPrintable(problem));

        const QRectF plan = rectOf(ui.item(QStringLiteral("servicePlan")));
        QVERIFY2(checkBar(ui, {"planMenuButton", "planItem-0"}, plan, false, &problem), qPrintable(problem));
        QVERIFY2(checkBar(ui, {"planTotal", "planLength-0"}, plan, false, &problem), qPrintable(problem));
        const QRectF grid = rectOf(ui.item(QStringLiteral("slideGrid")));
        QVERIFY2(checkBar(ui, {"tileSizeRow", "slide-0"}, grid, false, &problem), qPrintable(problem));
        const QRectF column = rectOf(ui.item(QStringLiteral("previewLive")));
        QVERIFY2(checkBar(ui, {"previewFrame", "liveFrame", "previousSlide", "nextSlide"}, column, false, &problem),
                 qPrintable(problem));
        for (const QRectF &region : {plan, grid, column})
            QVERIFY(window.contains(region));
        QVERIFY2(grid.width() >= 280, qPrintable(QString::number(grid.width())));

        // The library: each tab's bar.
        QQuickItem *library = ui.item(QStringLiteral("library"));
        const QRectF libraryArea = rectOf(library);
        QVERIFY(window.contains(libraryArea));
        QVERIFY2(libraryArea.height() >= 120, qPrintable(QString::number(libraryArea.height())));
        const QStringList tabs{"libraryTab-0", "libraryTab-1", "libraryTab-2", "libraryTab-3", "libraryTab-4"};

        library->setProperty("page", 0);
        ui.settle();
        QVERIFY2(checkBar(ui, tabs + QStringList{"addToPlan", "importSongs", "importFolder", "librarySearch"},
                          libraryArea, true, &problem),
                 qPrintable(QStringLiteral("Songs: ") + problem));
        // The row under it: collections and the song tools (New song…, Edit words…).
        QVERIFY2(checkBar(ui, {"collection-all", "findReplaceButton", "secondLanguageButton", "newSongButton",
                               "editWordsButton", "songCollectionsButton"},
                          libraryArea, true, &problem),
                 qPrintable(QStringLiteral("Songs tools: ") + problem));

        library->setProperty("page", 2);
        int clip = -1;
        auto *model = qobject_cast<lumen::app::RowModel *>(ui.controller->media());
        for (int row = 0; row < model->count(); ++row)
            if (model->get(row).value(QStringLiteral("title")).toString() == QLatin1String("clip-360p-h264"))
                clip = row;
        QVERIFY(ui.controller->showMedia(clip));
        ui.settle();
        QVERIFY(ui.controller->shownIsVideo());
        QVERIFY2(checkBar(ui, tabs + QStringList{"mediaToPlan", "useAsBackground", "useForAllSongs", "useForAllScriptures",
                                                 "mediaTabSize", "mediaVideoEnd", "cameraButton",
                                                 "useAsLogo", "resetLogo", "removeMedia", "mediaSizeRow", "importMedia"},
                          libraryArea, true, &problem),
                 qPrintable(QStringLiteral("Media: ") + problem));

        library->setProperty("page", 3);
        ui.settle();
        QVERIFY2(checkBar(ui, tabs + QStringList{"deckToPlan", "importDecks", "mediaSizeRow"}, libraryArea, true,
                          &problem),
                 qPrintable(QStringLiteral("Presentations: ") + problem));

        // The Message popover's Look choices and the Props popover's centre
        // text row: inside the popover's sides (it scrolls up and down) and
        // apart, the popover inside the window.
        const auto popoverRows = [&](const QString &button, const QString &popoverName, const QStringList &opens,
                                     const QList<QStringList> &rows) {
            QVERIFY(ui.click(button));
            ui.settle();
            for (const QString &name : opens) {
                QVERIFY(ui.click(name));
                ui.settle();
            }
            QQuickItem *popover = ui.item(popoverName);
            QVERIFY(popover && popover->isVisible());
            const QRectF edge = rectOf(popover);
            QVERIFY2(window.adjusted(-0.5, -0.5, 0.5, 0.5).contains(edge), qPrintable(popoverName + QStringLiteral(" outside the window")));
            const QRectF sides(edge.left(), -1e6, edge.width(), 2e6);
            for (const QStringList &row : rows)
                QVERIFY2(checkBar(ui, row, sides, true, &problem), qPrintable(popoverName + QStringLiteral(": ") + problem));
            QTest::keyClick(ui.window, Qt::Key_Escape);
            ui.settle();
        };
        popoverRows(QStringLiteral("messageButton"), QStringLiteral("messagePopover"), {QStringLiteral("messageLook")},
                    {{"messageStill", "messageTicker", "messageLook", "messageHide", "messageShow"},
                     {"messagePlace-top", "messagePlace-bottom"},
                     {"messageSize-s", "messageSize-m", "messageSize-l"},
                     {"messageColour-textColour-FFFFFF", "messageColour-textColour-000000"},
                     {"messageColour-boxColour-FFFFFF", "messageColour-boxColour-000000"},
                     {"messageBoxOpacity-100", "messageBoxOpacity-75", "messageBoxOpacity-50", "messageBoxOpacity-25",
                      "messageBoxOpacity-0"},
                     {"messageSpeed-slow", "messageSpeed-normal", "messageSpeed-fast"}});
        // The Props popover's + New prop forms, one tab at a time (2026-12-03).
        const QStringList propTabs{"newPropTab-lowerThird", "newPropTab-centre", "newPropTab-bug", "newPropTab-countdown"};
        popoverRows(QStringLiteral("propsButton"), QStringLiteral("propsPopover"), {QStringLiteral("newPropTab-lowerThird")},
                    {{"propArrange", "propFullScreen"}, propTabs, {"propLine1"}, {"propLine2"}, {"lowerLogo"}, {"lowerSide-left", "lowerSide-right"},
                     {"lowerSize-s", "lowerSize-m", "lowerSize-l"}, {"propAddLowerThird"}});
        popoverRows(QStringLiteral("propsButton"), QStringLiteral("propsPopover"), {QStringLiteral("newPropTab-centre")},
                    {propTabs, {"centreHeadingField"}, {"centreTextField"},
                     {"centrePlace-top", "centrePlace-middle", "centrePlace-bottom"},
                     {"centreSize-s", "centreSize-m", "centreSize-l"}, {"propAddCentre"}});
        popoverRows(QStringLiteral("propsButton"), QStringLiteral("propsPopover"), {QStringLiteral("newPropTab-bug")},
                    {propTabs, {"bugPictureFile"},
                     {"propCorner-topLeft", "propCorner-topRight", "propCorner-bottomLeft", "propCorner-bottomRight"},
                     {"bugSize-s", "bugSize-m", "bugSize-l"}, {"propAddBug"}});
        popoverRows(QStringLiteral("propsButton"), QStringLiteral("propsPopover"), {QStringLiteral("newPropTab-countdown")},
                    {propTabs, {"countdownHeadingField"}, {"countdownNoPicture", "countdownPictureFile"},
                     {"countdownCorner-topLeft", "countdownCorner-topRight", "countdownCorner-bottomLeft",
                      "countdownCorner-bottomRight"},
                     {"countdownSize-s", "countdownSize-m", "countdownSize-l"}, {"propAddCountdown"}});
        // Move & resize (0.3.1): a prop's Edit panel (size slider, Stay put)
        // fits the popover; the Preview's Reset, Cancel and Done fit the column.
        QVERIFY(ui.props->addLowerThird(QStringLiteral("Pastor Ade Johnson"), QStringLiteral("Lead pastor")));
        int lowerRow = -1;
        if (auto *rows = qobject_cast<lumen::app::RowModel *>(ui.props->props()))
            for (int i = 0; i < rows->rowCount() && lowerRow < 0; ++i)
                if (rows->get(i).value("name") == QLatin1String("Pastor Ade Johnson"))
                    lowerRow = i;
        QVERIFY(lowerRow >= 0);
        const auto ofRow = [lowerRow](const char *name) { return QStringLiteral("%1-%2").arg(QLatin1String(name)).arg(lowerRow); };
        popoverRows(QStringLiteral("propsButton"), QStringLiteral("propsPopover"), {ofRow("propColours")},
                    {{"propArrange", "propFullScreen"}, {ofRow("propScale"), ofRow("propScaleValue")}, {ofRow("propStayPut")}});
        ui.props->setArranging(true);
        ui.settle();
        QVERIFY2(checkBar(ui, {"arrangeReset", "arrangeCancel", "arrangeDone"}, column, true, &problem), qPrintable(problem));
        QVERIFY2(checkBar(ui, {"previewFrame", "arrangeBox-lowerThird"}, column, false, &problem), qPrintable(problem));
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!ui.props->arranging());
        // The Timers popover: a timer's buttons (they wrap under its name and time).
        int sermon = -1;
        if (auto *rows = qobject_cast<lumen::app::RowModel *>(ui.timers->timers()))
            for (int i = 0; i < rows->rowCount() && sermon < 0; ++i)
                if (rows->get(i).value("name") == QLatin1String("Sermon"))
                    sermon = i;
        QVERIFY(sermon >= 0);
        const auto at = [sermon](const char *name) { return QStringLiteral("%1-%2").arg(QLatin1String(name)).arg(sermon); };
        popoverRows(QStringLiteral("timersButton"), QStringLiteral("timersPopover"), {},
                    {{"timerHide"}, {at("timerDisplay"), at("timerRemove")},
                     {at("timerStart"), at("timerReset"), at("timerShow"), at("timerCorner")},
                     {"timerMode-countdown", "timerMode-countdownToTime", "timerMode-countdownToDateTime", "timerMode-elapsed"},
                     {"timerName", "timerValue", "timerAdd"}, {"countdownAdd", "countdownShow"}});

        // The theme editor (2026-12-03): inside the window; the list's buttons,
        // the form, the preview and Save apart inside it; each form row's
        // choices inside the form's sides (it scrolls up and down) and apart.
        QVERIFY(ui.click(QStringLiteral("libraryTab-4")));
        QQuickItem *themeDialog = ui.item(QStringLiteral("themeDialog"));
        QTRY_VERIFY(themeDialog->isVisible());
        ui.settle();
        const QRectF dialogArea = rectOf(themeDialog);
        QVERIFY(window.contains(dialogArea));
        QVERIFY2(checkBar(ui, {"newTheme", "duplicateTheme", "deleteTheme", "themeForm", "themePreview", "revertTheme",
                               "saveTheme"},
                          dialogArea, true, &problem),
                 qPrintable(QStringLiteral("Theme editor: ") + problem));
        QVERIFY2(rectOf(ui.item(QStringLiteral("themePreview"))).width() >= 240,
                 qPrintable(QString::number(rectOf(ui.item(QStringLiteral("themePreview"))).width())));
        const QRectF formEdge = rectOf(ui.item(QStringLiteral("themeForm")));
        const QRectF formSides(formEdge.left(), -1e6, formEdge.width(), 2e6);
        for (const QStringList &row : QList<QStringList>{
                 {"themeFor-song", "themeFor-scripture", "themeFor-lower_third"},
                 {"themeBold", "themeItalic", "themeUppercase"},
                 {"themeLineHeight"},
                 {"themeBackgroundNone", "themeBackground-000000", "themeBackground-2E1F3A"},
                 {"themeBackgroundMedia-0", "themeBackgroundMedia-1", "themeBackgroundFile", "themeBackgroundName"},
                 {"themeFooter-below", "themeFooter-above", "themeFooter-none"},
                 {"themeFollows-on", "themeFollows-off"},
                 {"themeFooterSize"},
                 {"themeFooterColour-C9CED6", "themeFooterColour-FFE7A3"}})
            QVERIFY2(checkBar(ui, row, formSides, true, &problem), qPrintable(QStringLiteral("Theme form: ") + problem));
        const QRectF previewEdge = rectOf(ui.item(QStringLiteral("themePreviewColumn")));
        QVERIFY2(checkBar(ui, {"themeSample-0", "themeSample-1", "themeSample-2"},
                          QRectF(previewEdge.left(), -1e6, previewEdge.width(), 2e6), true, &problem),
                 qPrintable(QStringLiteral("Theme preview: ") + problem));
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
            ui.window->grabWindow().save(QStringLiteral("%1/theme-editor-%2x%3.png").arg(dir).arg(size.width()).arg(size.height()));
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!themeDialog->isVisible());

        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty()) {
            library->setProperty("page", 2);
            ui.settle();
            ui.window->grabWindow().save(QStringLiteral("%1/size-%2x%3.png").arg(dir).arg(size.width()).arg(size.height()));
        }
    }

    // Panel sizes the operator drags are kept for the next start (2026-12-06).
    void draggedPanelSizesKept()
    {
        const auto drag = [](OperatorHarness &ui, const char *handleName, QPointF by) {
            QQuickItem *handle = ui.item(QLatin1String(handleName));
            QVERIFY(handle);
            const QPointF start = handle->mapToScene(QPointF(handle->width() / 2, handle->height() / 2));
            QTest::mousePress(ui.window, Qt::LeftButton, {}, start.toPoint());
            for (int step = 1; step <= 10; ++step)
                QTest::mouseMove(ui.window, (start + by * step / 10).toPoint());
            QTest::mouseRelease(ui.window, Qt::LeftButton, {}, (start + by).toPoint());
        };
        qreal plan = 0, preview = 0, library = 0;
        {
            lumen::app::Appearance appearance;
            OperatorHarness ui;
            ui.appearance = &appearance;
            QString error;
            QVERIFY2(ui.load(false, &error), qPrintable(error));
            ui.window->resize(1440, 900);
            QTRY_COMPARE(ui.window->size(), QSize(1440, 900));
            ui.settle();
            const qreal planBefore = ui.item(QStringLiteral("servicePlan"))->width();
            const qreal previewBefore = ui.item(QStringLiteral("previewLive"))->width();
            const qreal libraryBefore = ui.item(QStringLiteral("library"))->height();
            drag(ui, "planHandle", QPointF(60, 0));
            ui.settle();
            drag(ui, "previewHandle", QPointF(-50, 0));
            ui.settle();
            drag(ui, "libraryHandle", QPointF(0, -40));
            ui.settle();
            plan = ui.item(QStringLiteral("servicePlan"))->width();
            preview = ui.item(QStringLiteral("previewLive"))->width();
            library = ui.item(QStringLiteral("library"))->height();
            QVERIFY2(std::abs(plan - (planBefore + 60)) <= 2, qPrintable(QString::number(plan)));
            QVERIFY2(std::abs(preview - (previewBefore + 50)) <= 2, qPrintable(QString::number(preview)));
            QVERIFY2(std::abs(library - (libraryBefore + 40)) <= 2, qPrintable(QString::number(library)));
        }
        lumen::app::Appearance appearance;
        OperatorHarness ui;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(1440, 900);
        QTRY_COMPARE(ui.window->size(), QSize(1440, 900));
        ui.settle();
        QTRY_VERIFY(std::abs(ui.item(QStringLiteral("servicePlan"))->width() - plan) <= 2);
        QTRY_VERIFY(std::abs(ui.item(QStringLiteral("previewLive"))->width() - preview) <= 2);
        QTRY_VERIFY(std::abs(ui.item(QStringLiteral("library"))->height() - library) <= 2);
    }

    // The biggest shares saved (or a broken settings file's too-big ones) on
    // the smallest windows: every region and its main controls still fit.
    void savedPanelSizesFitSmallWindows_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<double>("share");
        QTest::newRow("1024x697, biggest") << QSize(1024, 697) << 1.0;
        QTest::newRow("1280x650, biggest") << QSize(1280, 650) << 1.0;
        QTest::newRow("1024x640, biggest") << QSize(1024, 640) << 1.0;
        QTest::newRow("1024x697, out of range") << QSize(1024, 697) << 0.9;
    }
    void savedPanelSizesFitSmallWindows()
    {
        QFETCH(QSize, size);
        QFETCH(double, share);
        const QString group = QLatin1String(lumen::app::Appearance::panelsGroup);
        // 1.0: each at the biggest share its border allows.
        QSettings().setValue(group + QStringLiteral("/plan"), share == 1.0 ? 0.32 : share);
        QSettings().setValue(group + QStringLiteral("/preview"), share == 1.0 ? 0.45 : share);
        QSettings().setValue(group + QStringLiteral("/library"), share == 1.0 ? 0.5 : share);
        lumen::app::Appearance appearance;
        OperatorHarness ui;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(size);
        QTRY_COMPARE(ui.window->size(), size);
        QVERIFY(ui.click(QStringLiteral("planItem-2")));
        ui.settle();

        const QRectF window(0, 0, ui.window->width(), ui.window->height());
        QString problem;
        const QRectF plan = rectOf(ui.item(QStringLiteral("servicePlan")));
        QVERIFY2(checkBar(ui, {"planMenuButton", "planItem-0"}, plan, false, &problem), qPrintable(problem));
        const QRectF grid = rectOf(ui.item(QStringLiteral("slideGrid")));
        QVERIFY2(checkBar(ui, {"tileSizeRow", "slide-0"}, grid, false, &problem), qPrintable(problem));
        const QRectF column = rectOf(ui.item(QStringLiteral("previewLive")));
        QVERIFY2(checkBar(ui, {"previewFrame", "liveFrame", "previousSlide", "nextSlide"}, column, false, &problem),
                 qPrintable(problem));
        for (const QRectF &region : {plan, grid, column})
            QVERIFY(window.contains(region));
        QVERIFY2(grid.width() >= 280, qPrintable(QString::number(grid.width())));
        QQuickItem *library = ui.item(QStringLiteral("library"));
        const QRectF libraryArea = rectOf(library);
        QVERIFY(window.contains(libraryArea));
        QVERIFY2(libraryArea.height() >= 120, qPrintable(QString::number(libraryArea.height())));
        library->setProperty("page", 0);
        ui.settle();
        QVERIFY2(checkBar(ui, {"libraryTab-0", "libraryTab-1", "libraryTab-2", "libraryTab-3", "libraryTab-4",
                               "addToPlan", "importSongs", "importFolder", "librarySearch"},
                          libraryArea, true, &problem),
                 qPrintable(problem));
    }
};

QTEST_MAIN(TestWindowSizes)
#include "tst_window_sizes.moc"
