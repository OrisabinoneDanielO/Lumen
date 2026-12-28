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
        QSettings().remove(QLatin1String(lumen::app::Appearance::layoutGroup));
        QSettings().remove(QLatin1String(lumen::app::Appearance::layoutsGroup));
    }
    void cleanup()
    {
        QSettings().remove(QLatin1String(lumen::app::Appearance::panelsGroup));
        QSettings().remove(QLatin1String(lumen::app::Appearance::layoutGroup));
        QSettings().remove(QLatin1String(lumen::app::Appearance::layoutsGroup));
    }

    void init()
    {
        // A QML warning (bad binding, binding loop) fails the test; video
        // decoding notes (no GPU offscreen) do not.
        QTest::failOnWarning(QRegularExpression(QStringLiteral("\\.qml:")));
    }

    // The Media tab's buttons are one row at every width, in every language,
    // with a video chosen and a logo of the church's own; at 1440 (the
    // window's own size) beside the tabs.
    void mediaBarOnOneLine_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<QString>("language");
        for (const QSize size : {QSize(1024, 697), QSize(1280, 650), QSize(1366, 697), QSize(1440, 900)})
            for (const char *language : {"en", "es", "fr", "pt"})
                QTest::newRow(qPrintable(QStringLiteral("%1 %2").arg(size.width()).arg(QLatin1String(language))))
                    << size << QString::fromLatin1(language);
    }
    void mediaBarOnOneLine()
    {
        QFETCH(QSize, size);
        QFETCH(QString, language);
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.language->choose(language));
        ui.window->resize(size);
        QTRY_COMPARE(ui.window->size(), size);
        ui.controller->importMedia({QUrl::fromLocalFile(media("clip-360p-h264.mp4"))});
        ui.controller->setLogoMedia(media("bars-720p.png"));
        ui.item(QStringLiteral("library"))->setProperty("page", 2);
        QVERIFY(ui.controller->showMedia(0));
        ui.settle();
        QQuickItem *bar = ui.item(QStringLiteral("importMedia"))->parentItem();
        QList<qreal> tops;
        for (QQuickItem *child : bar->childItems())
            if (child->isVisible() && child->width() > 0) {
                tops << child->y();
                QVERIFY2(child->x() + child->width() <= bar->width() + 0.5, qPrintable(child->objectName()));
            }
        QVERIFY(tops.size() > 3);
        for (qreal top : std::as_const(tops))
            QCOMPARE(top, tops.first());
        if (size.width() == 1440)
            QVERIFY(ui.item(QStringLiteral("libraryHeader"))->height() <= 40);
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
        const QStringList toolbar{"showMode", "timersButton", "propsButton", "messageButton", "clearMenuButton",
                                  "logo", "black", "output-0", "output-1", "output-2"};
        QVERIFY2(checkBar(ui, toolbar, window, true, &problem), qPrintable(problem));
        const QRectF plan = rectOf(ui.item(QStringLiteral("servicePlan")));
        QVERIFY2(checkBar(ui, {"planMenuButton", "planItem-0"}, plan, false, &problem), qPrintable(problem));
        QVERIFY2(checkBar(ui, {"planTotal", "planLength-0"}, plan, false, &problem), qPrintable(problem));
        const QRectF grid = rectOf(ui.item(QStringLiteral("slideGrid")));
        QVERIFY2(checkBar(ui, {"tileSizeRow", "slide-0", "layoutButton"}, grid, false, &problem), qPrintable(problem));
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
        const QStringList mediaBar{"mediaToPlan", "useAsBackground", "mediaTabSize", "mediaVideoEnd",
                                   "cameraButton", "importMedia"};
        const QStringList secondary{"useForAllSongs", "useForAllScriptures", "useAsLogo", "resetLogo", "removeMedia",
                                    "mediaSizeRow"};
        // Where it does not all fit beside the tabs, the rest is in the bar's
        // "⋯" menu (one line, so the pictures keep their room).
        const bool folded = library->property("mediaFold").toBool();
        if (size.width() < 1440)
            QVERIFY(folded);
        QVERIFY2(checkBar(ui, tabs + mediaBar + (folded ? QStringList{"mediaMoreButton"} : secondary), libraryArea,
                          true, &problem),
                 qPrintable(QStringLiteral("Media: ") + problem));
        if (folded) {
            QVERIFY(ui.click(QStringLiteral("mediaMoreButton")));
            ui.settle();
            QVERIFY2(checkBar(ui, secondary, window, true, &problem),
                     qPrintable(QStringLiteral("Media menu: ") + problem));
            QTest::keyClick(ui.window, Qt::Key_Escape);
            ui.settle();
        }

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
        QVERIFY2(checkBar(ui, {"tileSizeRow", "slide-0", "layoutButton"}, grid, false, &problem), qPrintable(problem));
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

    // ---- Flexible layout (0.3.2) ----

    static void call(OperatorHarness &ui, const char *method, const QVariant &a = {}, const QVariant &b = {})
    {
        if (b.isValid())
            QVERIFY(QMetaObject::invokeMethod(ui.window, method, Q_ARG(QVariant, a), Q_ARG(QVariant, b)));
        else if (a.isValid())
            QVERIFY(QMetaObject::invokeMethod(ui.window, method, Q_ARG(QVariant, a)));
        else
            QVERIFY(QMetaObject::invokeMethod(ui.window, method));
    }
    static bool shown(OperatorHarness &ui, const char *name)
    {
        QQuickItem *item = ui.item(QLatin1String(name));
        return item && item->isVisible();
    }

    // Every visible region inside the window, apart from the others, with its
    // main controls inside it.
    static bool checkRegions(OperatorHarness &ui, QString *problem)
    {
        const QRectF window(0, 0, ui.window->width(), ui.window->height());
        QList<QPair<QString, QRectF>> regions;
        for (const char *name : {"servicePlan", "slideGrid", "previewLive", "library", "miniLive"}) {
            if (!shown(ui, name))
                continue;
            const QRectF r = rectOf(ui.item(QLatin1String(name)));
            if (!window.adjusted(-0.5, -0.5, 0.5, 0.5).contains(r)) {
                *problem = QLatin1String(name) + QStringLiteral(" is outside the window");
                return false;
            }
            for (const auto &other : regions) {
                if (r.adjusted(0.5, 0.5, -0.5, -0.5).intersects(other.second)) {
                    *problem = QLatin1String(name) + QStringLiteral(" overlaps ") + other.first;
                    return false;
                }
            }
            regions.append({QLatin1String(name), r});
        }
        const QStringList toolbar{"showMode", "timersButton", "propsButton", "messageButton", "clearMenuButton",
                                  "logo", "black", "output-0", "output-1", "output-2"};
        if (!checkBar(ui, toolbar, window, true, problem))
            return false;
        if (shown(ui, "servicePlan")
            && !checkBar(ui, {"planMenuButton", "planItem-0"}, rectOf(ui.item(QStringLiteral("servicePlan"))), false, problem))
            return false;
        const QRectF grid = rectOf(ui.item(QStringLiteral("slideGrid")));
        if (!checkBar(ui, {"tileSizeRow", "slide-0", "layoutButton"}, grid, false, problem))
            return false;
        if (grid.width() < 280) {
            *problem = QStringLiteral("slides only %1 wide").arg(grid.width());
            return false;
        }
        if (shown(ui, "previewLive")
            && !checkBar(ui, {"previewFrame", "liveFrame", "previousSlide", "nextSlide"},
                         rectOf(ui.item(QStringLiteral("previewLive"))), false, problem))
            return false;
        if (shown(ui, "library")) {
            const QRectF library = rectOf(ui.item(QStringLiteral("library")));
            if (library.height() < 120) {
                *problem = QStringLiteral("library only %1 high").arg(library.height());
                return false;
            }
            ui.item(QStringLiteral("library"))->setProperty("page", 0);
            ui.settle();
            if (!checkBar(ui, {"libraryTab-0", "libraryTab-1", "libraryTab-2", "libraryTab-3", "libraryTab-4", "addToPlan",
                               "importSongs", "importFolder", "librarySearch"},
                          library, true, problem))
                return false;
        }
        if (shown(ui, "miniLive")) {
            const QRectF mini = rectOf(ui.item(QStringLiteral("miniLive")));
            if (!checkBar(ui, {"miniLiveFrame"}, mini, false, problem))
                return false;
            if (rectOf(ui.item(QStringLiteral("miniLiveFrame"))).width() < 120) {
                *problem = QStringLiteral("small live tile too small");
                return false;
            }
        }
        // Live or Preview is always on screen.
        if (!shown(ui, "previewLive") && !shown(ui, "miniLive")) {
            *problem = QStringLiteral("neither Live panel is shown");
            return false;
        }
        return true;
    }

    void layoutsFit_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<QString>("language");
        const QList<QPair<const char *, QSize>> sizes{{"1024x697", {1024, 697}}, {"1280x650", {1280, 650}},
                                                      {"1366x697", {1366, 697}}, {"1536x793 (125%)", {1536, 793}},
                                                      {"1280x720", {1280, 720}}, {"1920x1009", {1920, 1009}}};
        for (const auto &size : sizes)
            for (const char *language : {"en", "fr", "es", "pt"})
                QTest::newRow(qPrintable(QStringLiteral("%1 %2").arg(QLatin1String(size.first), QLatin1String(language))))
                    << size.second << QString::fromLatin1(language);
    }
    // Each built-in layout, and each panel hidden, at each size (a 1920x1080
    // screen at 125% and 150% shows the QML 1536x864 and 1280x720: Qt gives
    // windows in device-independent pixels, so those sizes cover the scale
    // factors) and language.
    void layoutsFit()
    {
        QFETCH(QSize, size);
        QFETCH(QString, language);
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.language->choose(language));
        ui.window->resize(size);
        QTRY_COMPARE(ui.window->size(), size);
        QVERIFY(ui.click(QStringLiteral("planItem-2")));
        ui.settle();
        QString problem;
        const auto check = [&](const QString &what) {
            ui.settle();
            problem.clear();
            QVERIFY2(checkRegions(ui, &problem), qPrintable(what + QStringLiteral(": ") + problem));
        };
        for (const char *preset : {"standard", "liveFocus", "compact"}) {
            call(ui, "applyPreset", QString::fromLatin1(preset));
            check(QLatin1String(preset));
        }
        call(ui, "applyPreset", QStringLiteral("standard"));
        call(ui, "setPanel", QStringLiteral("plan"), false);
        QVERIFY(!shown(ui, "servicePlan"));
        check(QStringLiteral("plan hidden"));
        call(ui, "setPanel", QStringLiteral("preview"), false);
        QVERIFY(shown(ui, "miniLive") && !shown(ui, "previewLive"));
        check(QStringLiteral("plan and Preview hidden"));
        call(ui, "applyPreset", QStringLiteral("compact"));
        call(ui, "setPanel", QStringLiteral("library"), false);
        QVERIFY(!shown(ui, "library") && !shown(ui, "miniLive") && shown(ui, "previewLive"));
        check(QStringLiteral("library hidden"));
        call(ui, "applyPreset", QStringLiteral("standard"));
        call(ui, "setPanel", QStringLiteral("mini"), true);
        check(QStringLiteral("small tile on"));
        // The Layout popover itself fits (it scrolls).
        QVERIFY(ui.click(QStringLiteral("layoutButton")));
        ui.settle();
        QQuickItem *popover = ui.item(QStringLiteral("layoutPopover"));
        QVERIFY(popover && popover->isVisible());
        const QRectF window(0, 0, size.width(), size.height());
        QVERIFY(window.adjusted(-0.5, -0.5, 0.5, 0.5).contains(rectOf(popover)));
        const QRectF sides(rectOf(popover).left(), -1e6, rectOf(popover).width(), 2e6);
        QVERIFY2(checkBar(ui, {"layoutPanel-plan", "layoutPanel-preview", "layoutPanel-library", "layoutPanel-mini",
                               "layout-standard", "layout-liveFocus", "layout-compact", "layoutName", "layoutSave",
                               "layoutReset"},
                          sides, true, &problem),
                 qPrintable(problem));
        QTest::keyClick(ui.window, Qt::Key_Escape);
        ui.settle();
    }

    // Each panel hides and shows from the Layout popover; the rules hold.
    void hideAndShowEachPanel()
    {
        lumen::app::Appearance appearance;
        OperatorHarness ui;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(1440, 900);
        QTRY_COMPARE(ui.window->size(), QSize(1440, 900));
        QVERIFY(ui.click(QStringLiteral("layoutButton")));
        ui.settle();
        QVERIFY(shown(ui, "servicePlan") && shown(ui, "previewLive") && shown(ui, "library") && !shown(ui, "miniLive"));
        const qreal gridBefore = ui.item(QStringLiteral("slideGrid"))->width();

        // Plan: its space goes to the slides.
        QVERIFY(ui.click(QStringLiteral("layoutPanel-plan")));
        ui.settle();
        QVERIFY(!shown(ui, "servicePlan") && !shown(ui, "planHandle"));
        QVERIFY(ui.item(QStringLiteral("slideGrid"))->width() > gridBefore + 100);
        // Its menu (language, screens…) stays reachable: Plan menu brings the
        // plan back with the menu open.
        QVERIFY(shown(ui, "layoutPlanMenu"));
        QVERIFY(ui.click(QStringLiteral("layoutPlanMenu")));
        QTRY_VERIFY(shown(ui, "servicePlan") && shown(ui, "planMenu"));
        ui.key(Qt::Key_Escape); // close the plan menu
        QTRY_VERIFY(!shown(ui, "planMenu"));
        QVERIFY(ui.click(QStringLiteral("layoutButton")));
        QTRY_VERIFY(shown(ui, "layoutPanel-plan"));
        QVERIFY(ui.click(QStringLiteral("layoutPanel-plan")));
        ui.settle();
        QVERIFY(!shown(ui, "servicePlan"));
        QVERIFY(ui.click(QStringLiteral("layoutPanel-plan")));
        QVERIFY(shown(ui, "servicePlan") && shown(ui, "planHandle"));

        // Preview and Live: the small tile appears (beside the library).
        QVERIFY(ui.click(QStringLiteral("layoutPanel-preview")));
        ui.settle();
        QVERIFY(!shown(ui, "previewLive") && !shown(ui, "previewHandle") && shown(ui, "miniLive"));
        QVERIFY(ui.item(QStringLiteral("slideGrid"))->width() > gridBefore + 100);
        // Hiding the library then brings Preview and Live back (one of them stays).
        QVERIFY(ui.click(QStringLiteral("layoutPanel-library")));
        ui.settle();
        QVERIFY(!shown(ui, "library") && shown(ui, "previewLive") && !shown(ui, "miniLive"));
        QVERIFY(ui.click(QStringLiteral("layoutPanel-library")));
        QVERIFY(shown(ui, "library") && shown(ui, "previewLive") && !shown(ui, "miniLive"));
        QVERIFY(ui.click(QStringLiteral("layoutPanel-mini")));
        QVERIFY(shown(ui, "miniLive") && shown(ui, "previewLive"));
        QVERIFY(ui.click(QStringLiteral("layoutPanel-mini")));
        QVERIFY(!shown(ui, "miniLive"));

        // The library hidden: the slides take its height.
        const qreal gridHeight = ui.item(QStringLiteral("slideGrid"))->height();
        QVERIFY(ui.click(QStringLiteral("layoutPanel-library")));
        ui.settle();
        QVERIFY(!shown(ui, "library") && !shown(ui, "libraryHandle"));
        QVERIFY(ui.item(QStringLiteral("slideGrid"))->height() > gridHeight + 100);
        // Hiding Preview and Live then brings the library back.
        QVERIFY(ui.click(QStringLiteral("layoutPanel-preview")));
        ui.settle();
        QVERIFY(shown(ui, "library") && shown(ui, "miniLive") && !shown(ui, "previewLive"));
        QVERIFY(ui.click(QStringLiteral("layoutPanel-preview")));
        QVERIFY(shown(ui, "previewLive"));
    }

    // A saved layout and the current panels survive a restart; Reset puts back Standard.
    void savedLayoutRestoresAfterRestart()
    {
        qreal planWidth = 0;
        {
            lumen::app::Appearance appearance;
            OperatorHarness ui;
            ui.appearance = &appearance;
            QString error;
            QVERIFY2(ui.load(false, &error), qPrintable(error));
            ui.window->resize(1440, 900);
            QTRY_COMPARE(ui.window->size(), QSize(1440, 900));
            call(ui, "applyPreset", QStringLiteral("liveFocus"));
            QVERIFY(ui.click(QStringLiteral("layoutButton")));
            QVERIFY(ui.click(QStringLiteral("layoutPanel-mini")));
            ui.settle();
            planWidth = ui.item(QStringLiteral("servicePlan"))->width();
            // Name it and save: an empty name saves nothing.
            QVERIFY(ui.item(QStringLiteral("layoutName")));
            QVERIFY(!ui.item(QStringLiteral("layoutSave"))->isEnabled());
            ui.item(QStringLiteral("layoutName"))->setProperty("text", QStringLiteral("Sunday live"));
            QVERIFY(ui.click(QStringLiteral("layoutSave")));
            ui.settle();
            QCOMPARE(appearance.savedLayouts(), QStringList{QStringLiteral("Sunday live")});
            QVERIFY(shown(ui, "layoutSaved-0"));
            // Away to Standard, then back by picking the saved one.
            QVERIFY(ui.click(QStringLiteral("layout-standard")));
            ui.settle();
            QVERIFY(!shown(ui, "miniLive"));
            QVERIFY(ui.item(QStringLiteral("servicePlan"))->width() > planWidth + 20);
            QVERIFY(ui.click(QStringLiteral("layoutSaved-0")));
            ui.settle();
            QVERIFY(shown(ui, "miniLive"));
            QVERIFY(std::abs(ui.item(QStringLiteral("servicePlan"))->width() - planWidth) <= 2);
            // Leave it with the plan hidden: that is what is kept as current.
            QVERIFY(ui.click(QStringLiteral("layoutPanel-plan")));
            QVERIFY(!shown(ui, "servicePlan"));
        }
        {
            lumen::app::Appearance appearance; // a new start, the same settings
            OperatorHarness ui;
            ui.appearance = &appearance;
            QString error;
            QVERIFY2(ui.load(false, &error), qPrintable(error));
            ui.window->resize(1440, 900);
            QTRY_COMPARE(ui.window->size(), QSize(1440, 900));
            ui.settle();
            QVERIFY(!shown(ui, "servicePlan") && shown(ui, "miniLive") && shown(ui, "previewLive"));
            QCOMPARE(appearance.savedLayouts(), QStringList{QStringLiteral("Sunday live")});
            // The saved layout (plan shown) restores on the new start too.
            QVERIFY(ui.click(QStringLiteral("layoutButton")));
            QVERIFY(ui.click(QStringLiteral("layoutSaved-0")));
            ui.settle();
            QVERIFY(shown(ui, "servicePlan") && shown(ui, "miniLive"));
            QVERIFY(std::abs(ui.item(QStringLiteral("servicePlan"))->width() - planWidth) <= 2);
            // Reset: Classic (the default since 0.3.2; it was Standard), and
            // nothing of the old layout kept.
            QVERIFY(ui.click(QStringLiteral("layoutReset")));
            ui.settle();
            QVERIFY(shown(ui, "servicePlan") && shown(ui, "liveOutput") && shown(ui, "library") && !shown(ui, "miniLive"));
            QVERIFY(std::abs(ui.window->property("planShare").toDouble() - 0.17) < 0.001);
            QCOMPARE(appearance.panelShare(QStringLiteral("plan"), 0.19), 0.19);
            // The saved layout stays after Reset; remove it (two clicks).
            QCOMPARE(appearance.savedLayouts().size(), 1);
            QVERIFY(ui.click(QStringLiteral("layoutRemove-0")));
            QVERIFY(ui.click(QStringLiteral("layoutRemove-0")));
            QTRY_VERIFY(appearance.savedLayouts().isEmpty());
        }
        lumen::app::Appearance appearance; // after Reset, a start is Classic
        OperatorHarness ui;
        ui.classicLayout = true;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(1440, 900);
        QTRY_COMPARE(ui.window->size(), QSize(1440, 900));
        ui.settle();
        QVERIFY(shown(ui, "servicePlan") && shown(ui, "liveOutput") && !shown(ui, "previewLive") && shown(ui, "library")
                && shown(ui, "libraryPreview") && !shown(ui, "miniLive"));
    }

    // Settings with Preview and the library both hidden (a broken file) still
    // open with Live on screen.
    void brokenLayoutKeepsLive()
    {
        QSettings().setValue(QLatin1String(lumen::app::Appearance::layoutGroup) + QStringLiteral("/preview"), false);
        QSettings().setValue(QLatin1String(lumen::app::Appearance::layoutGroup) + QStringLiteral("/library"), false);
        lumen::app::Appearance appearance;
        OperatorHarness ui;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->resize(1024, 697);
        QTRY_COMPARE(ui.window->size(), QSize(1024, 697));
        ui.settle();
        QVERIFY(shown(ui, "previewLive"));
    }
};

QTEST_MAIN(TestWindowSizes)
#include "tst_window_sizes.moc"
