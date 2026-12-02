#include "windowplacement.h"

#include <QGuiApplication>
#include <QScreen>
#include <QSettings>
#include <QTest>
#include <QWindow>

using namespace lumen::app;

// The operator window opens inside the screen's usable area: on a Windows PC
// with a 1280x1024 monitor the taskbar covered the bottom of the window and
// the right end of the toolbar was off the screen (the window opened at its
// 1440x900 default). Saved places are brought back onto the screen.
class TestWindowPlacement : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_window_placement"));
    }

    // 1280x1024 with a 40-pixel taskbar at the bottom, less a title bar.
    void fitsInsideTheUsableArea()
    {
        const QRect available(0, 0, 1280, 984);
        // Too big: shrunk to the area and moved in.
        QCOMPARE(fitWindowRect(QRect(100, 80, 1440, 900), available), QRect(0, 80, 1280, 900));
        QCOMPARE(fitWindowRect(QRect(0, 200, 1280, 900), available), QRect(0, 84, 1280, 900));
        QCOMPARE(fitWindowRect(QRect(-50, -20, 1440, 1100), available), available);
        // Already inside: left alone.
        QCOMPARE(fitWindowRect(QRect(40, 40, 1100, 800), available), QRect(40, 40, 1100, 800));
        // Never smaller than the minimum, unless the screen is.
        QCOMPARE(fitWindowRect(QRect(10, 10, 600, 400), available, QSize(1024, 640)), QRect(10, 10, 1024, 640));
        QCOMPARE(fitWindowRect(QRect(0, 0, 1024, 640), QRect(0, 0, 800, 560), QSize(1024, 640)), QRect(0, 0, 800, 560));
        // A taskbar on the left or top: the area starts further in.
        QCOMPARE(fitWindowRect(QRect(0, 0, 1000, 700), QRect(60, 30, 1220, 994)), QRect(60, 30, 1000, 700));
        // Nothing wanted: fills the area.
        QCOMPARE(fitWindowRect(QRect(), available), available);
    }

    // Every result lies inside the area, wherever the window wanted to be.
    void alwaysInside_data()
    {
        QTest::addColumn<QRect>("wanted");
        QTest::addColumn<QRect>("available");
        for (const QRect available : {QRect(0, 0, 1280, 984), QRect(1920, 0, 1024, 728), QRect(-1280, 100, 1280, 1000)})
            for (const QRect wanted : {QRect(0, 0, 1440, 900), QRect(3000, 2000, 1024, 640), QRect(-4000, -300, 1920, 1080),
                                       QRect(1900, 500, 1100, 700)})
                QTest::addRow("%d,%d %dx%d in %d,%d %dx%d", wanted.x(), wanted.y(), wanted.width(), wanted.height(),
                              available.x(), available.y(), available.width(), available.height())
                    << wanted << available;
    }
    void alwaysInside()
    {
        QFETCH(QRect, wanted);
        QFETCH(QRect, available);
        const QRect fitted = fitWindowRect(wanted, available, QSize(1024, 640));
        QVERIFY2(available.contains(fitted), qPrintable(QStringLiteral("%1,%2 %3x%4").arg(fitted.x()).arg(fitted.y())
                                                           .arg(fitted.width()).arg(fitted.height())));
    }

    // A saved place goes back on the screen it was on; when that screen is
    // gone, on the nearest one.
    void picksTheScreen()
    {
        const QList<QRect> screens{QRect(0, 0, 1280, 984), QRect(1280, 0, 1920, 1040)};
        QCOMPARE(screenForRect(QRect(100, 100, 1000, 700), screens), 0);
        QCOMPARE(screenForRect(QRect(1500, 100, 1000, 700), screens), 1);
        QCOMPARE(screenForRect(QRect(1000, 100, 1000, 700), screens), 1); // mostly on the second
        QCOMPARE(screenForRect(QRect(-2000, 0, 1000, 700), screens), 0);  // a screen on the left, unplugged
        QCOMPARE(screenForRect(QRect(5000, 0, 1000, 700), screens), 1);   // one on the right, unplugged
        QCOMPARE(screenForRect(QRect(), screens, 1), 1);                  // nothing saved: the primary
        QCOMPARE(screenForRect(QRect(0, 0, 10, 10), {}), -1);
    }

    // The first start: the default size centred if it fits, else maximized.
    void firstStart()
    {
        const QMargins frame(8, 32, 8, 8);
        QVERIFY(firstWindowRect(QSize(1440, 900), QRect(0, 0, 1280, 984), frame).isEmpty());
        QVERIFY(firstWindowRect(QSize(1440, 900), QRect(0, 0, 1440, 900), frame).isEmpty());
        const QRect big = firstWindowRect(QSize(1440, 900), QRect(0, 0, 1920, 1040), frame);
        QCOMPARE(big.size(), QSize(1440, 900));
        QVERIFY(QRect(0, 0, 1920, 1040).marginsRemoved(frame).contains(big));
    }

    // A real window: a saved place off the screen, or bigger than it, ends
    // up inside the screen's usable area.
    void placesARealWindow()
    {
        QScreen *screen = QGuiApplication::primaryScreen();
        QVERIFY(screen);
        const QRect available = screen->availableGeometry();
        QSettings settings;
        settings.setValue(QStringLiteral("ui/windowGeometry"),
                          QRect(available.right() + 500, available.bottom() + 300, available.width() + 400,
                                available.height() + 200));
        settings.setValue(QStringLiteral("ui/windowMaximized"), false);
        QWindow window;
        window.setMinimumSize(QSize(1024, 640));
        window.resize(1440, 900);
        placeWindow(&window, settings);
        QVERIFY2(available.contains(window.geometry()),
                 qPrintable(QStringLiteral("%1,%2 %3x%4 not in %5x%6").arg(window.x()).arg(window.y())
                                .arg(window.width()).arg(window.height()).arg(available.width()).arg(available.height())));
        settings.remove(QStringLiteral("ui"));
    }
};

QTEST_MAIN(TestWindowPlacement)
#include "tst_window_placement.moc"
