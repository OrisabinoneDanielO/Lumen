#include "appearance.h"
#include "framemonitor.h"
#include "gpuprobe.h"
#include "operatorharness.h"
#include "songwords.h"
#include "streamcontroller.h"

#include "lumen/core/scripture/biblestore.h"

#include <QDir>
#include <QElapsedTimer>
#include <QQmlEngine>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <QThread>

#include <atomic>
#include <functional>
#include <cmath>
#include <cstdio>
#include <ctime>

using namespace lumen;
using lumen::test::OperatorHarness;

// Liquid glass Phase 3 (docs/plans/appearance-liquid-glass.md), drawn with a
// GPU renderer (run without QT_QUICK_BACKEND=software; skipped where Qt Quick
// has none). The software-renderer fallback, the saved switch and contrast
// are in tst_appearance.
//
// - glass items (backdrop, panels) exist only while glass is on, in the main
//   window and the scripture window;
// - glass is never over Preview, Live or a slide card: those draw over it;
// - the backdrop is blurred once, and once more only after a resize settles;
// - frame time and CPU with glass on and off are printed (and must stay
//   close);
// - LUMEN_SCREENSHOT_DIR: main-dark-glass.png, main-light-glass.png,
//   scripture-dark-glass.png, scripture-light-glass.png (and the same
//   without glass, -dark.png and -light.png, to compare).
//
// Phase 3 finished and Phase 4 (glass-finish):
// - the toolbar's groups, Show/Edit, the tile sizes and Previous/Next are
//   clear-glass capsules only while glass is on (the bar itself is clear);
// - popovers and menus are glass (more opaque) and fit inside the window at
//   1024 x 768 and 1920 x 1080;
// - the editor and the theme editor are glass;
// - slow frames turn glass off once for the session, never back on;
// - the keyboard focus ring shows on glass (Tab through the toolbar and a
//   popover), and Space still means Next slide there;
// - LUMEN_SCREENSHOT_DIR: glass-main-dark.png, glass-main-light.png,
//   glass-popover-dark.png, glass-menu-light.png, glass-editor-dark.png,
//   glass-editor-light.png, glass-themes-dark.png.
class TestGlass : public QObject
{
    Q_OBJECT

    std::unique_ptr<core::scripture::BibleStore> m_bibles;
    QString m_noGpu;

    static QObject *themeOf(QQmlEngine &engine)
    {
        return engine.singletonInstance<QObject *>(QStringLiteral("Lumen.Ui"), QStringLiteral("Theme"));
    }

    static void collect(QQuickItem *item, const QString &name, QList<QQuickItem *> *out)
    {
        if (!item)
            return;
        if (item->objectName() == name)
            out->append(item);
        for (QQuickItem *child : item->childItems())
            collect(child, name, out);
    }
    static QList<QQuickItem *> all(QQuickWindow *window, const QString &name)
    {
        QList<QQuickItem *> out;
        collect(window->contentItem(), name, &out);
        return out;
    }
    static QRectF sceneRect(QQuickItem *item)
    {
        return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    }
    // The part of an item that shows (inside every clipping parent).
    static QRectF shownRect(QQuickItem *item)
    {
        QRectF r = sceneRect(item);
        for (QQuickItem *up = item->parentItem(); up; up = up->parentItem())
            if (up->clip())
                r = r.intersected(sceneRect(up));
        return r;
    }

    // Starts the operator window with the mockup's moment (Amazing Grace,
    // verse 2 live) and the scripture window open on Romans 8.
    QQuickWindow *start(OperatorHarness &ui, app::Appearance &appearance)
    {
        ui.bibles = m_bibles.get();
        ui.appearance = &appearance;
        QString error;
        if (!ui.load(false, &error)) {
            qWarning("%s", qPrintable(error));
            return nullptr;
        }
        test::reportSceneGraphErrors(ui.window);
        ui.controller->selectItem(2);
        ui.controller->goLive(2);
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        if (!QTest::qWaitFor([&] { return ui.item(QStringLiteral("scriptureDialog")) != nullptr; }))
            return nullptr;
        QQuickWindow *scripture = ui.item(QStringLiteral("scriptureDialog"))->window();
        for (const char c : QByteArray("rom 8 28-30"))
            QTest::keyClick(scripture, c);
        ui.settle();
        return scripture;
    }

    struct FrameCost
    {
        double interval = 0; // ms between frames (paced by the display's rate)
        double render = 0;   // ms the scene graph spends on a frame (sync + render)
        double cpu = 0;      // ms of the process's CPU time per frame (all threads)
    };
    // Frames drawn one after another for two seconds.
    static FrameCost measure(QQuickWindow *window)
    {
        std::atomic<qint64> renderNs = 0;
        std::atomic<int> rendered = 0;
        QElapsedTimer frameClock;
        // On the render thread (direct): from the start of the frame to its
        // end (after it is presented, so the drawing itself is counted).
        const auto begin = QObject::connect(window, &QQuickWindow::beforeFrameBegin, window,
                                            [&] { frameClock.start(); }, Qt::DirectConnection);
        const auto end = QObject::connect(window, &QQuickWindow::afterFrameEnd, window, [&] {
            if (frameClock.isValid()) {
                renderNs += frameClock.nsecsElapsed();
                ++rendered;
            }
        }, Qt::DirectConnection);
        int frames = 0;
        const auto again = QObject::connect(window, &QQuickWindow::frameSwapped, window, [&] {
            ++frames;
            window->update();
        });
        window->update();
        QTest::qWait(300); // warm up
        frames = 0;
        renderNs = 0;
        rendered = 0;
        QElapsedTimer wall;
        const std::clock_t cpuStart = std::clock();
        wall.start();
        QTest::qWait(2000);
        const double cpu = double(std::clock() - cpuStart) * 1000.0 / CLOCKS_PER_SEC;
        const double elapsed = double(wall.nsecsElapsed()) / 1e6;
        QObject::disconnect(again);
        QObject::disconnect(begin);
        QObject::disconnect(end);
        window->update();
        QTest::qWait(50); // the render thread is done with the counters
        FrameCost cost;
        cost.interval = frames > 0 ? elapsed / frames : elapsed;
        cost.cpu = frames > 0 ? cpu / frames : cpu;
        cost.render = rendered > 0 ? double(renderNs) / 1e6 / rendered : 0;
        return cost;
    }

private slots:
    void initTestCase()
    {
        // Unbuffered: if a graphics driver ends the program, what was
        // printed up to then still reaches the log.
        std::setvbuf(stdout, nullptr, _IONBF, 0);
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_glass"));
        QSettings().remove(QLatin1String(app::Appearance::settingsKey));
        QSettings().remove(QLatin1String(app::Appearance::glassKey));
        qputenv("LUMEN_REDUCE_TRANSPARENCY", "0"); // whatever this computer is set to
        if (!test::gpuRendererAvailable(&m_noGpu))
            return;
        auto store = core::scripture::BibleStore::open(QStringLiteral(LUMEN_BIBLES_DB), true);
        QVERIFY2(store.ok(), store.ok() ? "" : qPrintable(store.error().message));
        m_bibles = std::move(store).value();
    }

    void init()
    {
        if (!m_noGpu.isEmpty())
            QSKIP(qPrintable(QStringLiteral("no GPU renderer: ") + m_noGpu));
    }

    void cleanup()
    {
        QSettings().remove(QLatin1String(app::Appearance::settingsKey));
        QSettings().remove(QLatin1String(app::Appearance::glassKey));
    }

    // Off by default and nothing of it made; on, a backdrop in each window
    // and glass behind the toolbar, plan, slides, Preview/Live, library and
    // the scripture dialog; off again, all gone.
    // The song words window (New song…) is a glass panel too while open, and
    // its part names are a darker shade in Light (the pale tint is for Dark).
    void songWordsWindowFollowsTheLook()
    {
        app::Appearance appearance;
        appearance.setMode(QStringLiteral("light"));
        appearance.setGlass(true);
        OperatorHarness ui;
        QVERIFY(start(ui, appearance));
        auto *words = qobject_cast<app::SongWordsController *>(ui.controller->songWords());
        QVERIFY(words);
        QQuickItem *box = ui.item(QStringLiteral("songWordsBox"));
        QVERIFY(box);
        QCOMPARE(box->findChildren<QQuickItem *>(QStringLiteral("glassPanel")).size(), 0); // closed: none
        QVERIFY(words->openNew());
        ui.settle();
        QTRY_COMPARE(box->findChildren<QQuickItem *>(QStringLiteral("glassPanel")).size(), 1);
        QObject *dialog = box->parentItem();
        QVariant shade;
        QVERIFY(QMetaObject::invokeMethod(dialog, "partText", Q_RETURN_ARG(QVariant, shade),
                                          Q_ARG(QVariant, QColor(0xF0, 0x8A, 0x24)), Q_ARG(QVariant, QColor(0xF9, 0xD0, 0xA7))));
        QVERIFY(shade.value<QColor>().lightnessF() < 0.45); // dark enough on a light panel
        words->cancel();
    }

    void glassItemsOnlyWhenOn()
    {
        app::Appearance appearance;
        QCOMPARE(appearance.glass(), false);
        appearance.setMode(QStringLiteral("dark"));
        OperatorHarness ui;
        QQuickWindow *scripture = start(ui, appearance);
        QVERIFY(scripture);
        QObject *theme = themeOf(*ui.engine);
        QCOMPARE(theme->property("glass").toBool(), false);
        for (QQuickWindow *w : {ui.window, scripture}) {
            QVERIFY(all(w, QStringLiteral("glassPanel")).isEmpty());
            QVERIFY(all(w, QStringLiteral("glassBackdrop")).isEmpty());
        }

        appearance.setGlass(true);
        QCOMPARE(theme->property("glass").toBool(), true);
        QTRY_COMPARE(all(ui.window, QStringLiteral("glassBackdrop")).size(), 1);
        QTRY_COMPARE(all(scripture, QStringLiteral("glassBackdrop")).size(), 1);
        ui.settle();
        const QList<QQuickItem *> panels = all(ui.window, QStringLiteral("glassPanel"));
        QStringList behind;
        for (QQuickItem *panel : panels)
            behind << panel->parentItem()->parentItem()->objectName(); // panel <- Loader <- its panel
        behind.sort();
        // The toolbar is no longer one glass bar: its groups are capsules
        // (glassCapsule), checked in toolbarCapsulesOnlyWithGlass.
        QCOMPARE(behind, (QStringList{QStringLiteral("library"), QStringLiteral("previewLive"),
                                      QStringLiteral("servicePlan"), QStringLiteral("slideGrid")}));
        QCOMPARE(all(scripture, QStringLiteral("glassPanel")).size(), 1);
        // The panels' own fill is clear: the glass shows through it.
        QCOMPARE(ui.item(QStringLiteral("servicePlan"))->property("color").value<QColor>().alpha(), 0);

        appearance.setGlass(false);
        QTRY_VERIFY(all(ui.window, QStringLiteral("glassPanel")).isEmpty());
        QVERIFY(all(ui.window, QStringLiteral("glassBackdrop")).isEmpty());
        QVERIFY(all(scripture, QStringLiteral("glassPanel")).isEmpty());
        QCOMPARE(ui.item(QStringLiteral("servicePlan"))->property("color").value<QColor>(),
                 theme->property("panel").value<QColor>());
    }

    // Preview, Live and the slide cards are drawn over the glass, never under
    // it: every glass panel they overlap is behind the content of a panel
    // they are in (z -1), and none is inside or after them. And what a frame
    // shows is the same with glass on and off.
    void noGlassOverPreviewLiveOrSlides()
    {
        app::Appearance appearance;
        appearance.setMode(QStringLiteral("dark"));
        OperatorHarness ui;
        QQuickWindow *scripture = start(ui, appearance);
        QVERIFY(scripture);
        ui.settle();
        QTest::qWait(150);
        const auto sample = [&](const char *frame) {
            QQuickItem *item = ui.item(QString::fromLatin1(frame));
            const QRectF r = sceneRect(item);
            const QImage shot = ui.window->grabWindow();
            const qreal dpr = shot.devicePixelRatio();
            return shot.pixelColor(QPoint(int((r.left() + 12) * dpr), int((r.top() + 12) * dpr)));
        };
        const QColor liveOff = sample("liveFrame");
        const QColor previewOff = sample("previewFrame");

        appearance.setGlass(true);
        QTRY_COMPARE(all(ui.window, QStringLiteral("glassPanel")).size(), 4);
        ui.settle();
        QTest::qWait(400);

        QList<QQuickItem *> pictures{ui.item(QStringLiteral("previewFrame")), ui.item(QStringLiteral("liveFrame"))};
        for (int i = 0; i < 9; ++i)
            if (QQuickItem *card = ui.item(QStringLiteral("slide-%1").arg(i)); card && !shownRect(card).isEmpty())
                pictures << card;
        QVERIFY(pictures.size() >= 5);
        int overlaps = 0;
        for (QQuickItem *glass : all(ui.window, QStringLiteral("glassPanel"))) {
            QQuickItem *loader = glass->parentItem();
            QQuickItem *panel = loader->parentItem();
            QVERIFY(loader->z() < 0);
            for (QQuickItem *picture : pictures) {
                QVERIFY2(!picture->isAncestorOf(glass), qPrintable(picture->objectName()));
                if (!picture->isVisible() || !sceneRect(glass).intersects(shownRect(picture)))
                    continue;
                ++overlaps;
                QVERIFY2(panel->isAncestorOf(picture),
                         qPrintable(QStringLiteral("glass of %1 over %2").arg(panel->objectName(), picture->objectName())));
            }
        }
        QVERIFY(overlaps >= pictures.size()); // each one sits on a glass panel

        // The slide in Preview and Live looks the same with glass.
        const auto near = [](const QColor &a, const QColor &b) {
            return std::abs(a.red() - b.red()) <= 8 && std::abs(a.green() - b.green()) <= 8
                   && std::abs(a.blue() - b.blue()) <= 8;
        };
        const QColor liveOn = sample("liveFrame");
        const QColor previewOn = sample("previewFrame");
        QVERIFY2(near(liveOn, liveOff), qPrintable(liveOn.name() + " vs " + liveOff.name()));
        QVERIFY2(near(previewOn, previewOff), qPrintable(previewOn.name() + " vs " + previewOff.name()));
    }

    // The backdrop is blurred when glass comes on, then only once more after
    // the window has been resized (not on every step of the drag), and once
    // when the mode changes.
    void resizingBlursOnceWhenSettled()
    {
        app::Appearance appearance;
        appearance.setMode(QStringLiteral("dark"));
        appearance.setGlass(true);
        OperatorHarness ui;
        QVERIFY(start(ui, appearance));
        QTRY_COMPARE(all(ui.window, QStringLiteral("glassBackdrop")).size(), 1);
        QQuickItem *backdrop = all(ui.window, QStringLiteral("glassBackdrop")).constFirst();
        QTest::qWait(400);
        const int before = backdrop->property("blurPasses").toInt();
        QCOMPARE(before, 1);
        for (int step = 0; step < 12; ++step) {
            ui.window->resize(1440 - step * 20, 900 - step * 10);
            QTest::qWait(40);
            QCOMPARE(backdrop->property("blurPasses").toInt(), before); // not while resizing
        }
        QTRY_COMPARE(backdrop->property("blurPasses").toInt(), before + 1);
        QTest::qWait(500);
        QCOMPARE(backdrop->property("blurPasses").toInt(), before + 1);
        appearance.setMode(QStringLiteral("light"));
        QCOMPARE(backdrop->property("blurPasses").toInt(), before + 2);
    }

    // Glass must not make the window slow: frames with glass on cost about
    // what they cost without (printed), and nothing is redrawn while idle.
    void frameTimeWithAndWithoutGlass()
    {
        app::Appearance appearance;
        appearance.setMode(QStringLiteral("dark"));
        OperatorHarness ui;
        QVERIFY(start(ui, appearance));
        const FrameCost off = measure(ui.window);
        appearance.setGlass(true);
        QTRY_COMPARE(all(ui.window, QStringLiteral("glassPanel")).size(), 4);
        QTest::qWait(400);
        const FrameCost on = measure(ui.window);

        // Idle: no frames are asked for by the glass (its blur is cached).
        int idleFrames = 0;
        const auto counter = QObject::connect(ui.window, &QQuickWindow::frameSwapped, ui.window, [&] { ++idleFrames; });
        QTest::qWait(300);
        idleFrames = 0;
        QTest::qWait(1000);
        QObject::disconnect(counter);
        qInfo("Operator window, %s renderer, %d x %d. Glass off: a frame every %.2f ms, %.2f ms to sync and render, "
              "CPU %.2f ms. Glass on: every %.2f ms, %.2f ms to sync and render, CPU %.2f ms. Idle with glass: %d "
              "frames in 1 s",
              ui.window->rendererInterface()->graphicsApi() == QSGRendererInterface::OpenGL ? "OpenGL" : "GPU",
              ui.window->width(), ui.window->height(), off.interval, off.render, off.cpu, on.interval, on.render,
              on.cpu, idleFrames);
        // Generous: debug builds on shared machines vary; a real slowdown
        // (blurring every frame) costs several times as much.
        QVERIFY2(on.render < off.render * 2 + 4,
                 qPrintable(QStringLiteral("%1 ms vs %2 ms").arg(on.render).arg(off.render)));
        QVERIFY2(on.cpu < off.cpu * 2 + 4, qPrintable(QStringLiteral("CPU %1 ms vs %2 ms").arg(on.cpu).arg(off.cpu)));
        QVERIFY2(idleFrames <= 2, qPrintable(QString::number(idleFrames)));
    }


    // Toolbar capsules (design/mockups/Appearance.html): with glass, the bar
    // is clear and its groups are separate capsules (brand, Show/Edit,
    // Timers/Props/Message, the Clear/Logo/Black group, the output lights),
    // the tile sizes and Previous/Next too; the plain buttons in them lose
    // their own fill. Without glass, none of it, and the bar is solid.
    void toolbarCapsulesOnlyWithGlass()
    {
        app::Appearance appearance;
        appearance.setMode(QStringLiteral("dark"));
        OperatorHarness ui;
        QVERIFY(start(ui, appearance));
        QObject *theme = themeOf(*ui.engine);
        QQuickItem *toolbar = ui.item(QStringLiteral("toolbar"));
        QVERIFY(all(ui.window, QStringLiteral("glassCapsule")).isEmpty());
        QCOMPARE(toolbar->property("color").value<QColor>(), theme->property("panel").value<QColor>());
        QCOMPARE(ui.item(QStringLiteral("timersButton"))->property("color").value<QColor>(),
                 theme->property("raised").value<QColor>());
        const QRectF timersOff = sceneRect(ui.item(QStringLiteral("timersButton")));

        appearance.setGlass(true);
        QTRY_VERIFY(!all(ui.window, QStringLiteral("glassCapsule")).isEmpty());
        ui.settle();
        QStringList capsules;
        for (QQuickItem *capsule : all(ui.window, QStringLiteral("glassCapsule"))) {
            QQuickItem *owner = capsule->parentItem()->parentItem(); // capsule <- Loader <- its group
            capsules << owner->objectName();
            QVERIFY(capsule->parentItem()->z() < 0); // behind the buttons
        }
        capsules.sort();
        QCOMPARE(capsules, (QStringList{QStringLiteral("brandCapsule"), QStringLiteral("clearCapsule"),
                                        QStringLiteral("modeSwitch"), QStringLiteral("outputsCapsule"),
                                        QStringLiteral("talkCapsule"), QStringLiteral("tileSizeRow"),
                                        QStringLiteral("transportCapsule")}));
        // The bar is clear; a plain button in a capsule has no fill of its
        // own and is a pill; Clear All, Black and Next keep theirs.
        QCOMPARE(toolbar->property("color").value<QColor>().alpha(), 0);
        QQuickItem *timers = ui.item(QStringLiteral("timersButton"));
        QCOMPARE(timers->property("color").value<QColor>().alpha(), 0);
        QCOMPARE(timers->property("radius").toReal(), timers->height() / 2);
        QCOMPARE(ui.item(QStringLiteral("clearAll"))->property("color").value<QColor>(),
                 theme->property("warnBackground").value<QColor>());
        QCOMPARE(ui.item(QStringLiteral("black"))->property("color").value<QColor>(),
                 theme->property("blackButton").value<QColor>());
        QCOMPARE(ui.item(QStringLiteral("nextSlide"))->property("color").value<QColor>(),
                 theme->property("live").value<QColor>());
        // Every capsule sits inside the window and the toolbar's buttons
        // inside their capsules.
        const QRectF windowRect(0, 0, ui.window->width(), ui.window->height());
        for (QQuickItem *capsule : all(ui.window, QStringLiteral("glassCapsule")))
            QVERIFY(windowRect.contains(sceneRect(capsule)));
        QVERIFY(sceneRect(ui.item(QStringLiteral("talkCapsule"))).contains(sceneRect(timers)));
        QVERIFY(sceneRect(ui.item(QStringLiteral("clearCapsule")))
                    .contains(sceneRect(ui.item(QStringLiteral("black")))));

        appearance.setGlass(false);
        QTRY_VERIFY(all(ui.window, QStringLiteral("glassCapsule")).isEmpty());
        ui.settle();
        // Back exactly as it was.
        QCOMPARE(sceneRect(ui.item(QStringLiteral("timersButton"))), timersOff);
        QCOMPARE(ui.item(QStringLiteral("timersButton"))->property("color").value<QColor>(),
                 theme->property("raised").value<QColor>());
    }

    // Popovers and menus are glass (the more opaque kind) and fit inside
    // the window, at the smallest window and on a 1080p screen.
    void popoversAreGlassAndFit_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("1024x768") << QSize(1024, 768);
        QTest::newRow("1920x1080") << QSize(1920, 1080);
    }
    void popoversAreGlassAndFit()
    {
        QFETCH(QSize, size);
        app::Appearance appearance;
        appearance.setMode(QStringLiteral("light"));
        appearance.setGlass(true);
        app::StreamController stream(false);
        OperatorHarness ui;
        QVERIFY(start(ui, appearance));
        ui.window->setProperty("streamController", QVariant::fromValue<QObject *>(&stream));
        ui.window->resize(size);
        QTRY_COMPARE(ui.window->size(), size);
        ui.settle();
        QTest::qWait(450); // the window has settled (no motion while it opens)

        const auto popupOf = [&](const QString &name) -> QQuickItem * {
            QQuickItem *found = ui.item(name);
            if (found && found->inherits("QQuickLoader"))
                return found->property("item").value<QQuickItem *>();
            return found;
        };
        const auto planEntry = [&](const char *entry) {
            QVERIFY(ui.click(QStringLiteral("planMenuButton")));
            QTRY_VERIFY(ui.item(QString::fromLatin1(entry)));
            QVERIFY(QMetaObject::invokeMethod(ui.item(QString::fromLatin1(entry)), "triggered"));
        };
        struct Case
        {
            const char *name;
            std::function<void()> open;
        };
        const QList<Case> cases{
            {"timersPopover", [&] { QVERIFY(ui.click(QStringLiteral("timersButton"))); }},
            {"propsPopover", [&] { QVERIFY(ui.click(QStringLiteral("propsButton"))); }},
            {"messagePopover", [&] { QVERIFY(ui.click(QStringLiteral("messageButton"))); }},
            {"stagePopover", [&] { QVERIFY(ui.click(QStringLiteral("output-1"))); }},
            {"streamPopover", [&] { QVERIFY(ui.click(QStringLiteral("output-2"))); }},
            {"sharePopover", [&] { planEntry("planShare"); }},
            {"remotePopover", [&] { planEntry("planRemote"); }},
            {"screensPopover", [&] { QVERIFY(QMetaObject::invokeMethod(ui.screens.get(), "openSetup")); }},
            {"planMenu", [&] { QVERIFY(ui.click(QStringLiteral("planMenuButton"))); }},
            {"clearMenu", [&] { ui.item(QStringLiteral("clearMenu"))->setVisible(true); }},
            {"transitionMenu", [&] { QVERIFY(ui.click(QStringLiteral("transitionBox"))); }},
            {"outputConfirm", [&] { ui.item(QStringLiteral("outputConfirm"))->setVisible(true); }},
        };
        const QRectF windowRect(0, 0, ui.window->width(), ui.window->height());
        for (const Case &c : cases) {
            c.open();
            QQuickItem *popup = nullptr;
            QTRY_VERIFY2((popup = popupOf(QString::fromLatin1(c.name))) && popup->isVisible(), c.name);
            QTRY_COMPARE(popup->scale(), 1.0); // grown
            QTRY_COMPARE(popup->opacity(), 1.0);
            ui.settle();
            const QRectF r = sceneRect(popup);
            QVERIFY2(windowRect.contains(r), qPrintable(QStringLiteral("%1 at %2,%3 %4x%5 in %6x%7")
                                                            .arg(QLatin1String(c.name)).arg(r.x()).arg(r.y())
                                                            .arg(r.width()).arg(r.height())
                                                            .arg(windowRect.width()).arg(windowRect.height())));
            // Its content fits across it too (nothing runs off its right
            // edge; the Props popover's rows once did).
            {
                QStringList over;
                std::function<void(QQuickItem *)> walk = [&](QQuickItem *item) {
                    if (!item->isVisible() || item->objectName() == QLatin1String("glassPopup"))
                        return;
                    if (item != popup && item->width() > 0 && sceneRect(item).right() > r.right() + 1)
                        over << QStringLiteral("%1 '%2' to %3").arg(QString::fromLatin1(item->metaObject()->className()),
                                                                    item->objectName()).arg(sceneRect(item).right());
                    for (QQuickItem *child : item->childItems())
                        walk(child);
                };
                walk(popup);
                QVERIFY2(over.isEmpty(), qPrintable(QLatin1String(c.name) + QStringLiteral(" (right %1): ").arg(r.right())
                                                    + over.mid(0, 6).join(QStringLiteral("; "))));
            }
            // Glass, the popup kind, behind its content; its own fill clear.
            const QList<QQuickItem *> glass = popup->findChildren<QQuickItem *>(QStringLiteral("glassPopup"));
            QVERIFY2(glass.size() == 1, c.name);
            QVERIFY(glass.constFirst()->parentItem()->z() < 0);
            QCOMPARE(popup->property("color").value<QColor>().alpha(), 0);
            // Closed again (Escape, as the operator does; or by hand for
            // the two shown by hand, and the Screens setup).
            if (QByteArray(c.name) == "screensPopover") {
                QVERIFY(QMetaObject::invokeMethod(ui.screens.get(), "close"));
            } else if (QByteArray(c.name) == "clearMenu" || QByteArray(c.name) == "outputConfirm") {
                popup->setVisible(false);
            } else {
                QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));
            }
            QTRY_VERIFY2(!popupOf(QString::fromLatin1(c.name)) || !popupOf(QString::fromLatin1(c.name))->isVisible(),
                         c.name);
        }
    }

    // The editor (Edit mode) and the theme editor with glass: the editor is
    // one glass panel in the slides' place, its canvas drawn over it; the
    // theme editor is a glass dialog. Neither makes glass while hidden.
    void editorAndThemeEditorAreGlass()
    {
        app::Appearance appearance;
        appearance.setMode(QStringLiteral("dark"));
        appearance.setGlass(true);
        OperatorHarness ui;
        ui.bibles = m_bibles.get();
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        ui.controller->selectItem(2);
        ui.settle();
        QQuickItem *editor = ui.item(QStringLiteral("editor"));
        QVERIFY(editor);
        QVERIFY(editor->findChildren<QQuickItem *>(QStringLiteral("glassPanel")).isEmpty()); // hidden: none
        ui.controller->setProperty("mode", QStringLiteral("edit"));
        QTRY_VERIFY(editor->isVisible());
        QTRY_COMPARE(editor->findChildren<QQuickItem *>(QStringLiteral("glassPanel")).size(), 1);
        QQuickItem *glass = editor->findChildren<QQuickItem *>(QStringLiteral("glassPanel")).constFirst();
        QVERIFY(glass->parentItem()->z() < 0);
        QCOMPARE(editor->property("color").value<QColor>().alpha(), 0);
        QQuickItem *canvas = ui.item(QStringLiteral("editorCanvas"));
        QVERIFY(canvas && editor->isAncestorOf(canvas) && !canvas->isAncestorOf(glass));
        // The slides' panel and Preview/Live are hidden, so their glass is
        // out of the way.
        QVERIFY(!ui.item(QStringLiteral("slideGrid"))->isVisible());

        ui.controller->setProperty("mode", QStringLiteral("show"));
        QTRY_VERIFY(editor->findChildren<QQuickItem *>(QStringLiteral("glassPanel")).isEmpty());

        // The theme editor.
        QQuickItem *dialog = ui.item(QStringLiteral("themeDialog"));
        QVERIFY(dialog);
        QVERIFY(dialog->findChildren<QQuickItem *>(QStringLiteral("glassPopup")).isEmpty());
        QQuickItem *panel = dialog->parentItem();
        QVERIFY(QMetaObject::invokeMethod(panel, "show"));
        QTRY_COMPARE(dialog->findChildren<QQuickItem *>(QStringLiteral("glassPopup")).size(), 1);
        QCOMPARE(dialog->property("color").value<QColor>().alpha(), 0);
        QVERIFY(dialog->isAncestorOf(ui.item(QStringLiteral("themePreview"))));
        QVERIFY(QMetaObject::invokeMethod(panel, "close"));
        QTRY_VERIFY(dialog->findChildren<QQuickItem *>(QStringLiteral("glassPopup")).isEmpty());
    }

    // "Frames get slow": with glass on and every frame taking 35 ms (a slow
    // frame source in the render pass), glass goes off for the session, the
    // menu says why, and it never comes back on (not when frames are fast
    // again, nor when the switch is turned off and on).
    void slowFramesTurnGlassOffOnce()
    {
        app::Appearance appearance;
        appearance.setMode(QStringLiteral("dark"));
        appearance.setGlass(true);
        OperatorHarness ui;
        QVERIFY(start(ui, appearance));
        QObject *theme = themeOf(*ui.engine);
        QTRY_VERIFY(theme->property("glass").toBool());
        QVERIFY(appearance.glassDrawn());
        QVERIFY(!appearance.slowFrames());

        // Smooth frames first: nothing happens.
        const auto drive = [&](int ms) {
            const auto again = QObject::connect(ui.window, &QQuickWindow::frameSwapped, ui.window,
                                                [&] { ui.window->update(); });
            ui.window->update();
            QTest::qWait(ms);
            QObject::disconnect(again);
        };
        drive(1500);
        QVERIFY(theme->property("glass").toBool());

        std::atomic<bool> slow = true;
        const auto slowSource = QObject::connect(ui.window, &QQuickWindow::beforeRendering, ui.window, [&] {
            if (slow)
                QThread::msleep(35);
        }, Qt::DirectConnection);
        QSignalSpy turnedOff(&appearance, &app::Appearance::slowFramesChanged);
        const auto again = QObject::connect(ui.window, &QQuickWindow::frameSwapped, ui.window,
                                            [&] { ui.window->update(); });
        ui.window->update();
        QTRY_VERIFY_WITH_TIMEOUT(!theme->property("glass").toBool(), 10000);
        QObject::disconnect(again);
        slow = false;
        QObject::disconnect(slowSource);
        QCOMPARE(turnedOff.count(), 1);
        QVERIFY(appearance.slowFrames());
        qInfo("Frames with the slow source: median %.1f ms (limit %.1f ms)",
              appearance.frameMonitor()->lastMedian(), appearance.frameMonitor()->limitMs());
        QCOMPARE(theme->property("glassOffReason").toString(), QStringLiteral("slow"));
        QVERIFY(appearance.glass()); // the operator's choice is kept
        QTRY_VERIFY(all(ui.window, QStringLiteral("glassPanel")).isEmpty());

        // The Appearance menu says why.
        QVERIFY(ui.click(QStringLiteral("planMenuButton")));
        QTRY_VERIFY(ui.item(QStringLiteral("planAppearance")));
        QVERIFY(QMetaObject::invokeMethod(ui.item(QStringLiteral("planAppearance")), "triggered"));
        QTRY_VERIFY(ui.item(QStringLiteral("appearance-glass")));
        QCOMPARE(ui.item(QStringLiteral("appearance-glass"))->property("detail").toString(),
                 QStringLiteral("Off: this computer is slow to draw it"));
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));

        // Never back on in this session.
        drive(2500);
        QVERIFY(!theme->property("glass").toBool());
        appearance.setGlass(false);
        appearance.setGlass(true);
        drive(500);
        QVERIFY(!theme->property("glass").toBool());
        QCOMPARE(turnedOff.count(), 1);
    }

    // The keyboard on glass: Tab reaches the toolbar's buttons and a
    // popover's, each showing its focus ring (which stands out from the
    // glass under it), and Space still sends the next slide from there.
    void focusRingOnGlass_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("dark glass") << QStringLiteral("dark");
        QTest::newRow("light glass") << QStringLiteral("light");
    }
    void focusRingOnGlass()
    {
        QFETCH(QString, mode);
        app::Appearance appearance;
        appearance.setMode(mode);
        appearance.setGlass(true);
        OperatorHarness ui;
        QVERIFY(start(ui, appearance));
        ui.window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(ui.window));
        ui.item(QStringLiteral("keyRoot"))->forceActiveFocus();
        ui.settle();
        QTest::qWait(450);

        const auto tabTo = [&](const std::function<bool(QQuickItem *)> &wanted) -> QQuickItem * {
            for (int i = 0; i < 300; ++i) {
                QTest::keyClick(ui.window, Qt::Key_Tab);
                QQuickItem *focus = ui.window->activeFocusItem();
                if (focus && wanted(focus))
                    return focus;
            }
            return nullptr;
        };
        const auto ringShows = [&](QQuickItem *focus) {
            QQuickItem *ring = nullptr;
            for (QQuickItem *child : focus->childItems())
                if (child->objectName() == QLatin1String("focusRing"))
                    ring = child;
            QVERIFY2(ring && ring->isVisible(), qPrintable(focus->objectName()));
            // On the screen: the ring's pixels are the ring's colour.
            ui.settle();
            QTest::qWait(100);
            const QImage shot = ui.window->grabWindow();
            const qreal dpr = shot.devicePixelRatio();
            const QRectF r = sceneRect(ring);
            const QColor want = ring->property("border").value<QObject *>()->property("color").value<QColor>();
            const QColor got = shot.pixelColor(QPoint(int((r.center().x()) * dpr), int((r.top() + 1) * dpr)));
            QVERIFY2(std::abs(got.red() - want.red()) <= 40 && std::abs(got.green() - want.green()) <= 40
                         && std::abs(got.blue() - want.blue()) <= 40,
                     qPrintable(got.name() + " vs " + want.name()));
        };

        QQuickItem *timers = tabTo([](QQuickItem *f) { return f->objectName() == QLatin1String("timersButton"); });
        QVERIFY(timers);
        ringShows(timers);
        // Space from a focused button is still Next slide.
        const int before = ui.controller->property("liveSlide").toInt();
        QTest::keyClick(ui.window, Qt::Key_Space);
        QTRY_VERIFY(ui.controller->property("liveSlide").toInt() != before);
        // Enter presses it: the Timers popover opens, and Tab goes into it.
        QTest::keyClick(ui.window, Qt::Key_Return);
        QQuickItem *popover = nullptr;
        QTRY_VERIFY((popover = ui.item(QStringLiteral("timersPopover"))->property("item").value<QQuickItem *>()));
        QTest::qWait(300);
        QQuickItem *inside = tabTo([&](QQuickItem *f) {
            return popover->isAncestorOf(f) && !f->findChildren<QQuickItem *>(QStringLiteral("focusRing")).isEmpty();
        });
        QVERIFY(inside);
        ringShows(inside);
        // Escape closes it and the keyboard is back on the show.
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!ui.item(QStringLiteral("timersPopover"))->property("item").value<QQuickItem *>());
        QTRY_COMPARE(ui.window->activeFocusItem(), ui.item(QStringLiteral("keyRoot")));
    }

    // Dark glass (the reference) and Light glass, main and scripture windows.
    void screenshots()
    {
        const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR");
        if (dir.isEmpty())
            QSKIP("set LUMEN_SCREENSHOT_DIR to save them");
        app::Appearance appearance;
        appearance.setMode(QStringLiteral("dark"));
        OperatorHarness ui;
        QQuickWindow *scripture = start(ui, appearance);
        QVERIFY(scripture);
        const auto shoot = [&](const QString &name) {
            ui.settle();
            QTest::qWait(500);
            QVERIFY(ui.window->grabWindow().save(QDir(dir).filePath(QStringLiteral("main-%1.png").arg(name))));
            QVERIFY(scripture->grabWindow().save(QDir(dir).filePath(QStringLiteral("scripture-%1.png").arg(name))));
        };
        shoot(QStringLiteral("dark"));
        appearance.setGlass(true);
        shoot(QStringLiteral("dark-glass"));
        appearance.setMode(QStringLiteral("light"));
        shoot(QStringLiteral("light-glass"));
        appearance.setGlass(false);
        shoot(QStringLiteral("light"));
    }

    // The finished look (Phase 3 and 4): the main window with capsules in
    // Dark and Light glass, a popover and the plan menu open, the editor and
    // the theme editor.
    void glassScreenshots()
    {
        const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR");
        if (dir.isEmpty())
            QSKIP("set LUMEN_SCREENSHOT_DIR to save them");
        app::Appearance appearance;
        appearance.setMode(QStringLiteral("dark"));
        appearance.setGlass(true);
        OperatorHarness ui;
        ui.bibles = m_bibles.get();
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        ui.controller->selectItem(2);
        ui.controller->goLive(2);
        const auto shoot = [&](const QString &name) {
            ui.settle();
            QTest::qWait(600);
            QVERIFY(ui.window->grabWindow().save(QDir(dir).filePath(QStringLiteral("glass-%1.png").arg(name))));
        };
        shoot(QStringLiteral("main-dark"));
        QVERIFY(ui.click(QStringLiteral("timersButton")));
        shoot(QStringLiteral("popover-dark"));
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));
        appearance.setMode(QStringLiteral("light"));
        shoot(QStringLiteral("main-light"));
        QVERIFY(ui.click(QStringLiteral("propsButton")));
        shoot(QStringLiteral("popover-light"));
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));
        QVERIFY(ui.click(QStringLiteral("planMenuButton")));
        shoot(QStringLiteral("menu-light"));
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));
        ui.controller->setProperty("mode", QStringLiteral("edit"));
        shoot(QStringLiteral("editor-light"));
        appearance.setMode(QStringLiteral("dark"));
        shoot(QStringLiteral("editor-dark"));
        ui.controller->setProperty("mode", QStringLiteral("show"));
        QVERIFY(QMetaObject::invokeMethod(ui.item(QStringLiteral("themeDialog"))->parentItem(), "show"));
        shoot(QStringLiteral("themes-dark"));
    }
};

QTEST_MAIN(TestGlass)
#include "tst_glass.moc"
