#include "appearance.h"
#include "audioplayer.h"
#include "operatorharness.h"
#include "streamcontroller.h"

#include <QDir>
#include <QSettings>
#include <QTest>

#include "lumen/core/show/scene.h"

#include <functional>

using namespace lumen;
using lumen::test::OperatorHarness;

// One look across the operator window (docs/decisions.md, "UI consistency
// pass"): every popover and menu opens, fits inside the window at the two
// smallest common sizes, has the standard header (a title and a close
// button), and the toolbar fits at 1024 wide with the single Clear menu.
// LUMEN_SCREENSHOT_DIR: ui-<size>-<mode>-<popover>.png and the main window.
class TestUiConsistency : public QObject
{
    Q_OBJECT

    static QRectF sceneRect(QQuickItem *item)
    {
        return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    }
    static QQuickItem *popupOf(OperatorHarness &ui, const QString &name)
    {
        QQuickItem *found = ui.item(name);
        if (found && found->inherits("QQuickLoader"))
            return found->property("item").value<QQuickItem *>();
        return found;
    }

    struct Case
    {
        const char *name;
        bool standardHeader;
        std::function<void()> open;
    };

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_ui_consistency"));
    }

    void popoversAreAlike_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<QString>("mode");
        QTest::newRow("1024x697 dark") << QSize(1024, 697) << QStringLiteral("dark");
        QTest::newRow("1024x697 light") << QSize(1024, 697) << QStringLiteral("light");
        QTest::newRow("1366x768 dark") << QSize(1366, 768) << QStringLiteral("dark");
        QTest::newRow("1366x768 light") << QSize(1366, 768) << QStringLiteral("light");
    }
    void popoversAreAlike()
    {
        QFETCH(QSize, size);
        QFETCH(QString, mode);
        app::Appearance appearance;
        appearance.setMode(mode);
        app::StreamController stream(false);
        OperatorHarness ui;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.window->setProperty("streamController", QVariant::fromValue<QObject *>(&stream));
        ui.window->resize(size);
        QTRY_COMPARE(ui.window->size(), size);
        ui.controller->selectItem(2);
        ui.controller->goLive(2);
        ui.settle();
        QTest::qWait(450);

        const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR");
        const QString tag = QStringLiteral("%1x%2-%3").arg(size.width()).arg(size.height()).arg(mode);
        const auto shoot = [&](const QString &what) {
            if (dir.isEmpty())
                return;
            QTest::qWait(150);
            QVERIFY(ui.window->grabWindow().save(QDir(dir).filePath(QStringLiteral("ui-%1-%2.png").arg(tag, what))));
        };
        shoot(QStringLiteral("main"));

        const auto planEntry = [&](const char *entry) {
            QVERIFY(ui.click(QStringLiteral("planMenuButton")));
            QTRY_VERIFY(ui.item(QString::fromLatin1(entry)));
            QVERIFY(QMetaObject::invokeMethod(ui.item(QString::fromLatin1(entry)), "triggered"));
        };
        const QList<Case> cases{
            {"timersPopover", true, [&] { QVERIFY(ui.click(QStringLiteral("timersButton"))); }},
            {"propsPopover", true, [&] { QVERIFY(ui.click(QStringLiteral("propsButton"))); }},
            {"messagePopover", true, [&] { QVERIFY(ui.click(QStringLiteral("messageButton"))); }},
            {"stagePopover", true, [&] { QVERIFY(ui.click(QStringLiteral("output-1"))); }},
            {"streamPopover", true, [&] { QVERIFY(ui.click(QStringLiteral("output-2"))); }},
            {"sharePopover", true, [&] { planEntry("planShare"); }},
            {"remotePopover", true, [&] { planEntry("planRemote"); }},
            {"projectorsPopover", true, [&] { planEntry("planProjectors"); }},
            {"updatePopover", true, [&] { planEntry("planUpdates"); }},
            {"layoutPopover", false, [&] { QVERIFY(ui.click(QStringLiteral("layoutButton"))); }},
            {"screensPopover", false, [&] { QVERIFY(QMetaObject::invokeMethod(ui.screens.get(), "openSetup")); }},
            {"planMenu", false, [&] { QVERIFY(ui.click(QStringLiteral("planMenuButton"))); }},
            {"clearMenu", false, [&] { QVERIFY(ui.click(QStringLiteral("clearMenuButton"))); }},
            {"transitionMenu", false, [&] { QVERIFY(ui.click(QStringLiteral("transitionBox"))); }},
        };
        const QRectF windowRect(0, 0, ui.window->width(), ui.window->height());
        for (const Case &c : cases) {
            const QString name = QString::fromLatin1(c.name);
            c.open();
            QQuickItem *popup = nullptr;
            QTRY_VERIFY2((popup = popupOf(ui, name)) && popup->isVisible(), c.name);
            QTRY_COMPARE(popup->scale(), 1.0);
            QTRY_COMPARE(popup->opacity(), 1.0);
            ui.settle();
            shoot(name);
            const QRectF r = sceneRect(popup);
            QVERIFY2(windowRect.contains(r), qPrintable(QStringLiteral("%1 at %2,%3 %4x%5 in %6x%7")
                                                            .arg(name).arg(r.x()).arg(r.y()).arg(r.width())
                                                            .arg(r.height()).arg(windowRect.width())
                                                            .arg(windowRect.height())));
            if (c.standardHeader) {
                QQuickItem *header = popup->findChild<QQuickItem *>(QStringLiteral("popoverHeader"));
                QQuickItem *close = popup->findChild<QQuickItem *>(QStringLiteral("popoverClose"));
                QVERIFY2(header && header->isVisible(), c.name);
                QVERIFY2(close && close->isVisible(), c.name);
                QVERIFY2(sceneRect(close).right() <= r.right() && sceneRect(close).top() >= r.top(), c.name);
                // One of the two standard widths.
                const int w = qRound(r.width());
                QVERIFY2(w == 420 || w == 520, qPrintable(name + QStringLiteral(" is %1 wide").arg(w)));
                // Its top edge: close button inside the padding, header at the top.
                QVERIFY2(sceneRect(header).top() - r.top() <= 16, c.name);
            }
            if (QByteArray(c.name) == "screensPopover") {
                QVERIFY(QMetaObject::invokeMethod(ui.screens.get(), "close"));
            } else if (QByteArray(c.name) == "clearMenu") {
                QVERIFY(ui.click(QStringLiteral("clearMenuButton")));
            } else {
                QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));
            }
            QTRY_VERIFY2(!popupOf(ui, name) || !popupOf(ui, name)->isVisible(), c.name);
        }
    }
    // The audio playlist popover has the standard header, a standard width,
    // and stays inside the window (both smallest sizes).
    void audioPlaylistPopoverIsStandard_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("1024x697") << QSize(1024, 697);
        QTest::newRow("1366x768") << QSize(1366, 768);
    }
    void audioPlaylistPopoverIsStandard()
    {
        QFETCH(QSize, size);
        app::AudioPlayer player{false};
        OperatorHarness ui;
        player.setEnabled(true);
        ui.audioPlayer = &player;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        player.attach(ui.database());
        ui.window->resize(size);
        QTRY_COMPARE(ui.window->size(), size);
        ui.settle();
        QVERIFY(ui.click(QStringLiteral("audioPlaylistButton")));
        QQuickItem *popup = nullptr;
        QTRY_VERIFY((popup = popupOf(ui, QStringLiteral("audioPlaylistHost"))) && popup->isVisible());
        QTRY_COMPARE(popup->scale(), 1.0);
        ui.settle();
        const QRectF r = sceneRect(popup);
        QVERIFY(QRectF(0, 0, size.width(), size.height()).contains(r));
        QVERIFY(qRound(r.width()) == 420 || qRound(r.width()) == 520);
        QVERIFY(popup->findChild<QQuickItem *>(QStringLiteral("popoverHeader")));
        QQuickItem *close = popup->findChild<QQuickItem *>(QStringLiteral("popoverClose"));
        QVERIFY(close && close->isVisible());
        const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR");
        if (!dir.isEmpty())
            QVERIFY(ui.window->grabWindow().save(QDir(dir).filePath(QStringLiteral("ui-audio-%1.png").arg(size.width()))));
        QVERIFY(ui.click(QStringLiteral("popoverClose")));
        QTRY_VERIFY(!popupOf(ui, QStringLiteral("audioPlaylistHost")) || !popupOf(ui, QStringLiteral("audioPlaylistHost"))->isVisible());
    }

    // Classic (the default layout) at the two usual sizes, to look at.
    void classicScreenshots()
    {
        const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR");
        if (dir.isEmpty())
            QSKIP("LUMEN_SCREENSHOT_DIR is not set");
        for (const QString &mode : {QStringLiteral("dark"), QStringLiteral("light")}) {
            for (const QSize size : {QSize(1280, 720), QSize(1366, 768)}) {
                app::Appearance appearance;
                appearance.setMode(mode);
                OperatorHarness ui;
                ui.appearance = &appearance;
                ui.classicLayout = true;
                QString error;
                QVERIFY2(ui.load(false, &error), qPrintable(error));
                ui.window->resize(size);
                QTRY_COMPARE(ui.window->size(), size);
                ui.controller->selectItem(2);
                ui.controller->goLive(2);
                ui.settle();
                QTest::qWait(450);
                QVERIFY(ui.window->grabWindow().save(QDir(dir).filePath(
                    QStringLiteral("ui-classic-%1x%2-%3.png").arg(size.width()).arg(size.height()).arg(mode))));
            }
        }
    }

    // The toolbar fits 1024 wide, in groups, with the single Clear menu.
    void toolbarFitsAt1024()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        const QSize size(1024, 697);
        ui.window->resize(size);
        QTRY_COMPARE(ui.window->size(), size);
        ui.controller->selectItem(2);
        ui.controller->goLive(2);
        ui.settle();
        const QRectF window(0, 0, size.width(), size.height());
        QList<QRectF> placed;
        for (const char *name : {"brandCapsule", "showMode", "timersButton", "propsButton", "messageButton",
                                 "clearMenuButton", "logo", "black", "output-0", "output-1", "output-2"}) {
            QQuickItem *item = ui.item(QLatin1String(name));
            QVERIFY2(item && item->isVisible(), name);
            const QRectF r = sceneRect(item);
            QVERIFY2(window.contains(r), name);
            for (const QRectF &other : placed)
                QVERIFY2(!r.intersects(other), name);
            placed << r;
        }
        // No abbreviations in the labels, and the old Clear buttons are gone from the bar.
        for (const char *name : {"timersButton", "propsButton", "messageButton", "logo", "black"})
            QVERIFY2(!ui.item(QLatin1String(name))->property("text").toString().contains(QLatin1String("Msg")), name);
        QVERIFY(!ui.item(QStringLiteral("clearMenu"))->isVisible());
        QVERIFY(ui.item(QStringLiteral("clearSlide")) && !ui.item(QStringLiteral("clearSlide"))->isVisible());
        QQuickItem *toolbar = ui.item(QStringLiteral("clearCapsule"))->parentItem();
        QVERIFY(toolbar);
        // Logo and Black stay one click away on the bar, Clear All in the menu.
        QVERIFY(ui.click(QStringLiteral("clearMenuButton")));
        QTRY_VERIFY(ui.item(QStringLiteral("clearMenu"))->isVisible());
        QTRY_COMPARE(ui.item(QStringLiteral("clearMenu"))->opacity(), 1.0);
        QVERIFY(window.contains(sceneRect(ui.item(QStringLiteral("clearMenu")))));
        const QStringList layers{QStringLiteral("background"), QStringLiteral("slide"), QStringLiteral("props"),
                                 QStringLiteral("messages"), QStringLiteral("all")};
        for (const QString &layer : layers) {
            QQuickItem *entry = ui.item(QStringLiteral("clearMenu-") + layer);
            QVERIFY2(entry && entry->isVisible(), qPrintable(layer));
            QVERIFY2(entry->height() == 32, qPrintable(layer));
        }
    }

    // Each menu item clears its layer (and keeps the old button's name).
    void clearMenuClears()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        const auto slide = [&] {
            return ui.show.scene().layer(core::show::Layer::Slide).content.kind
                   != core::show::Content::Kind::Empty;
        };
        for (const char *name : {"clearSlide", "clearAll", "clearMenu-slide", "clearMenu-all"}) {
            ui.controller->selectItem(2);
            ui.controller->goLive(2);
            QTRY_VERIFY(slide());
            QVERIFY2(ui.click(QLatin1String(name)), name);
            QTRY_VERIFY2(!slide(), name);
            QTRY_VERIFY2(!ui.item(QStringLiteral("clearMenu"))->isVisible(), name);
        }
        // Background, Props and Message exist as items too, and close the menu.
        for (const char *name : {"clearBackground", "clearProps", "clearMessages"}) {
            QVERIFY2(ui.click(QLatin1String(name)), name);
            QTRY_VERIFY2(!ui.item(QStringLiteral("clearMenu"))->isVisible(), name);
        }
    }
};

QTEST_MAIN(TestUiConsistency)
#include "tst_ui_consistency.moc"
