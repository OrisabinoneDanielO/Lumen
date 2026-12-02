#include "appearance.h"
#include "gpuprobe.h"
#include "operatorharness.h"
#include "songwords.h"

#include "lumen/core/scripture/biblestore.h"

#include <QDir>
#include <QElapsedTimer>
#include <QQmlEngine>
#include <QSettings>
#include <QStandardPaths>
#include <QTest>

#include <atomic>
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
        QCOMPARE(behind, (QStringList{QStringLiteral("library"), QStringLiteral("previewLive"),
                                      QStringLiteral("servicePlan"), QStringLiteral("slideGrid"),
                                      QStringLiteral("toolbar")}));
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
        QTRY_COMPARE(all(ui.window, QStringLiteral("glassPanel")).size(), 5);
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
        QTRY_COMPARE(all(ui.window, QStringLiteral("glassPanel")).size(), 5);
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
};

QTEST_MAIN(TestGlass)
#include "tst_glass.moc"
