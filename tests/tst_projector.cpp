#include "keepawake.h"
#include "outputwindow.h"
#include "screenchoice.h"

#include <QFile>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QScreen>
#include <QTest>

#include <qpa/qplatformscreen.h>
#include <qpa/qwindowsysteminterface.h>

#include <memory>

using lumen::render::OutputWindow;

// Projector recovery and keeping the screens on: a laptop (the operator's
// screen) and a projector that is plugged in and out while the output shows.
namespace {

const char *const screensFile = "lumen-projector-screens.json";

void writeScreens()
{
    QFile config(QString::fromLatin1(screensFile));
    if (!config.open(QIODevice::WriteOnly | QIODevice::Truncate))
        qFatal("cannot write %s", screensFile);
    config.write(R"({"screens": [
        {"name": "Laptop", "x": 0, "y": 0, "width": 1440, "height": 900, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1}
    ]})");
}

// A screen that can be plugged in and out while the test runs.
class FakeScreen : public QPlatformScreen
{
public:
    FakeScreen(QString name, QRect rect, QString serial = {}, QString model = {})
        : m_name(std::move(name)), m_rect(rect), m_serial(std::move(serial)), m_model(std::move(model))
    {
    }
    QRect geometry() const override { return m_rect; }
    int depth() const override { return 32; }
    QImage::Format format() const override { return QImage::Format_ARGB32_Premultiplied; }
    QString name() const override { return m_name; }
    QString serialNumber() const override { return m_serial; }
    QString model() const override { return m_model; }
    void setGeometry(QRect rect) { m_rect = rect; }

private:
    QString m_name;
    QRect m_rect;
    QString m_serial;
    QString m_model;
};

QScreen *screenNamed(const QString &name)
{
    for (QScreen *screen : QGuiApplication::screens()) {
        if (screen->name() == name)
            return screen;
    }
    return nullptr;
}

} // namespace

class TestProjector : public QObject
{
    Q_OBJECT

    // The projector, plugged in (owned by Qt until it is removed).
    FakeScreen *plugIn(const QString &name, QRect rect, const QString &serial = {}, const QString &model = {})
    {
        auto *screen = new FakeScreen(name, rect, serial, model);
        QWindowSystemInterface::handleScreenAdded(screen);
        QWindowSystemInterface::flushWindowSystemEvents();
        return screen;
    }
    void unplug(FakeScreen *screen)
    {
        QWindowSystemInterface::handleScreenRemoved(screen); // deletes it
        QWindowSystemInterface::flushWindowSystemEvents();
    }

    static bool fullscreenOn(OutputWindow &output, QScreen *screen)
    {
        QQuickWindow *window = output.window();
        return window->isVisible() && window->screen() == screen && window->visibility() == QWindow::FullScreen
               && window->geometry() == screen->geometry();
    }

    std::unique_ptr<OutputWindow> open()
    {
        auto output = std::make_unique<OutputWindow>();
        if (!output->create())
            return nullptr;
        output->setRecoveryDelay(100);
        return output;
    }

private slots:
    void initTestCase() { QCOMPARE(QGuiApplication::screens().size(), 1); }

    // Screens match by serial and model, then by name, then by place.
    void remembersScreensByKey()
    {
        using namespace lumen::render;
        auto *a = plugIn(QStringLiteral("HDMI-1"), QRect(1440, 0, 1920, 1080), QStringLiteral("S1"), QStringLiteral("Epson"));
        auto *b = plugIn(QStringLiteral("DP-2"), QRect(3360, 0, 1280, 720));
        const QList<QScreen *> screens = QGuiApplication::screens();
        QScreen *projector = screenNamed(QStringLiteral("HDMI-1"));
        QScreen *tv = screenNamed(QStringLiteral("DP-2"));
        QVERIFY(projector && tv);

        ScreenKey key = keyOf(projector);
        QCOMPARE(key.serial, QStringLiteral("S1"));
        QCOMPARE(matchScreen(key, screens), projector);
        // The same monitor on another port.
        key.name = QStringLiteral("HDMI-2");
        QCOMPARE(matchScreen(key, screens), projector);
        // Another monitor on the same port is not it.
        key.serial = QStringLiteral("S2");
        key.name = QStringLiteral("HDMI-1");
        QVERIFY(!matchScreen(key, screens));
        // No serial: by name, then by place.
        ScreenKey plain = keyOf(tv);
        QCOMPARE(matchScreen(plain, screens), tv);
        plain.name = QStringLiteral("DP-9");
        QCOMPARE(matchScreen(plain, screens), tv);
        plain.geometry = QRect(5000, 0, 100, 100);
        QVERIFY(!matchScreen(plain, screens));
        QVERIFY(!matchScreen({}, screens));

        unplug(a);
        unplug(b);
    }

    // The projector is unplugged: the output hides (it does not land on the
    // laptop, covering the operator), and it is back when plugged in again.
    void comesBackWhenPluggedIn()
    {
        QScreen *laptop = QGuiApplication::primaryScreen();
        auto output = open();
        QVERIFY(output);
        auto *projector = plugIn(QStringLiteral("Projector"), QRect(1440, 0, 1920, 1080));
        QScreen *screen = screenNamed(QStringLiteral("Projector"));
        QVERIFY(screen);
        output->place(screen, true);
        QVERIFY(QTest::qWaitForWindowExposed(output->window()));
        QVERIFY(fullscreenOn(*output, screen));
#ifdef Q_OS_WIN
        QVERIFY(output->window()->flags().testFlag(Qt::Tool)); // no taskbar button
#endif
        QVERIFY(output->keepingAwake());
        QVERIFY(lumen::render::KeepAwake::isInhibiting());
        QCOMPARE(output->screenName(), QStringLiteral("Projector"));

        unplug(projector);
        QTRY_VERIFY(!output->window()->isVisible());
        QVERIFY(output->screenLost());
        QVERIFY(output->screenName().isEmpty());
        // Never fullscreen on the operator's screen.
        QVERIFY(!(output->window()->screen() == laptop && output->window()->visibility() == QWindow::FullScreen));
        QVERIFY(!output->keepingAwake());
        QVERIFY(!lumen::render::KeepAwake::isInhibiting());
        // Still gone a moment later.
        QTest::qWait(300);
        QVERIFY(!output->window()->isVisible());

        // Plugged in again (the same name, a different size).
        projector = plugIn(QStringLiteral("Projector"), QRect(1440, 0, 1280, 720));
        screen = screenNamed(QStringLiteral("Projector"));
        QVERIFY(screen);
        QTRY_VERIFY_WITH_TIMEOUT(fullscreenOn(*output, screen), 1500);
        QVERIFY(!output->screenLost());
        QVERIFY(output->keepingAwake());
        QVERIFY(lumen::render::KeepAwake::isInhibiting());
        QCOMPARE(output->screenName(), QStringLiteral("Projector"));

        // A new resolution on the same screen: the output fits it.
        projector->setGeometry(QRect(1440, 0, 1920, 1080));
        QWindowSystemInterface::handleScreenGeometryChange(screen, projector->geometry(), projector->geometry());
        QWindowSystemInterface::flushWindowSystemEvents();
        QTRY_VERIFY_WITH_TIMEOUT(fullscreenOn(*output, screen), 1500);
        QCOMPARE(output->window()->geometry(), QRect(1440, 0, 1920, 1080));

        output->window()->hide();
        unplug(projector);
    }

    // The output goes on the same monitor when it comes back on another port.
    void comesBackByTheMonitorsSerial()
    {
        auto output = open();
        QVERIFY(output);
        auto *projector = plugIn(QStringLiteral("HDMI-1"), QRect(1440, 0, 1920, 1080), QStringLiteral("X9"), QStringLiteral("Epson"));
        output->place(screenNamed(QStringLiteral("HDMI-1")), true);
        QVERIFY(QTest::qWaitForWindowExposed(output->window()));
        unplug(projector);
        QTRY_VERIFY(!output->window()->isVisible());

        // Another monitor on the port: it does not take the output.
        auto *other = plugIn(QStringLiteral("HDMI-1"), QRect(1440, 0, 1920, 1080), QStringLiteral("Y1"), QStringLiteral("Dell"));
        QTest::qWait(500);
        QVERIFY(!output->window()->isVisible());
        unplug(other);

        projector = plugIn(QStringLiteral("DP-3"), QRect(1440, 0, 1920, 1080), QStringLiteral("X9"), QStringLiteral("Epson"));
        QScreen *screen = screenNamed(QStringLiteral("DP-3"));
        QTRY_VERIFY_WITH_TIMEOUT(fullscreenOn(*output, screen), 1500);
        output->window()->hide();
        unplug(projector);
    }

    // A window (setting up on one screen) is the operator's: it stays where it is.
    void aWindowIsLeftAlone()
    {
        auto output = open();
        QVERIFY(output);
        auto *projector = plugIn(QStringLiteral("Projector"), QRect(1440, 0, 1920, 1080));
        output->place(screenNamed(QStringLiteral("Projector")), false, QSize(640, 360));
        QVERIFY(QTest::qWaitForWindowExposed(output->window()));
#ifdef Q_OS_WIN
        QVERIFY(!output->window()->flags().testFlag(Qt::Tool)); // a taskbar button
#endif
        QVERIFY(!output->keepingAwake());
        QVERIFY(!lumen::render::KeepAwake::isInhibiting());
        unplug(projector);
        QTest::qWait(400);
        QVERIFY(!output->screenLost()); // not ours to hide or bring back
        QVERIFY(output->window()->visibility() != QWindow::FullScreen);
    }
};

int main(int argc, char *argv[])
{
    writeScreens();
    // A relative path: Qt splits platform options at ':' (Windows drive letters).
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen:configfile=") + screensFile);
    QGuiApplication app(argc, argv);
    TestProjector test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_projector.moc"
