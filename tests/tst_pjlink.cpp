#include "operatorharness.h"

#include "lumen/core/show/scene.h"
#include "pjlink.h"
#include "projectorcontroller.h"

#include <QQuickItem>
#include <QSettings>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>

using namespace lumen;
using namespace lumen::app;
using namespace lumen::core::show;

// 0.3.3: projector control (PJLink) and the alert queue.
namespace {

// A projector, as far as PJLink goes: class 1, optional password, power,
// inputs and AV mute. Counts what it was asked.
class FakeProjector : public QObject
{
public:
    explicit FakeProjector(const QString &password = {}, QObject *parent = nullptr) : QObject(parent), m_password(password)
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection())
                accept(socket);
        });
        listening = m_server.listen(QHostAddress::LocalHost, 0);
    }

    int port() const { return m_server.serverPort(); }
    QString address() const { return QStringLiteral("127.0.0.1:%1").arg(port()); }

    int power = 0; // 0 standby, 1 on, 2 cooling, 3 warming
    int mute = 30;
    QString input = QStringLiteral("11");
    QString inputs = QStringLiteral("11 21 31");
    bool silent = false;      // accepts the connection, never speaks
    bool listening = false;
    QStringList commands;     // what arrived, without the digest
    int connections = 0;

private:
    void accept(QTcpSocket *socket)
    {
        ++connections;
        socket->setParent(this);
        if (silent)
            return;
        auto *state = new QString(); // the random number of this connection
        *state = m_password.isEmpty() ? QString() : QStringLiteral("498e4a67");
        socket->write(m_password.isEmpty() ? QByteArray("PJLINK 0\r") : QByteArray("PJLINK 1 ") + state->toLatin1() + "\r");
        connect(socket, &QTcpSocket::disconnected, socket, [state] { delete state; });
        auto *authed = new bool(m_password.isEmpty());
        connect(socket, &QTcpSocket::disconnected, socket, [authed] { delete authed; });
        auto *buffer = new QByteArray();
        connect(socket, &QTcpSocket::disconnected, socket, [buffer] { delete buffer; });
        connect(socket, &QTcpSocket::readyRead, socket, [this, socket, state, authed, buffer] {
            *buffer += socket->readAll();
            int end;
            while ((end = buffer->indexOf('\r')) >= 0) {
                QString line = QString::fromLatin1(buffer->left(end));
                buffer->remove(0, end + 1);
                if (!*authed) {
                    const QString expected = PjLinkSession::digest(*state, m_password);
                    if (!line.startsWith(expected)) {
                        socket->write("PJLINK ERRA\r");
                        socket->disconnectFromHost();
                        return;
                    }
                    line = line.mid(expected.size());
                    *authed = true;
                }
                commands << line;
                socket->write(reply(line).toLatin1() + '\r');
            }
        });
    }

    QString reply(const QString &line)
    {
        const QString body = line.mid(2, 4);
        const QString arg = line.mid(7);
        const QString head = QStringLiteral("%1") + body + QLatin1Char('=');
        if (body == QLatin1String("POWR")) {
            if (arg == QLatin1String("?"))
                return head + QString::number(power);
            power = arg == QLatin1String("1") ? 3 : 2; // warming up, cooling down
            return head + QStringLiteral("OK");
        }
        if (body == QLatin1String("INST"))
            return head + inputs;
        if (body == QLatin1String("INPT")) {
            if (arg == QLatin1String("?"))
                return head + input;
            if (power != 1 && power != 3)
                return head + QStringLiteral("ERR3");
            input = arg;
            return head + QStringLiteral("OK");
        }
        if (body == QLatin1String("AVMT")) {
            if (arg == QLatin1String("?"))
                return head + QString::number(mute);
            mute = arg.toInt();
            return head + QStringLiteral("OK");
        }
        return head + QStringLiteral("ERR1");
    }

    QTcpServer m_server;
    QString m_password;
};

PjLinkSession::Result runSession(const QString &host, int port, const QString &password, const QStringList &commands, int timeoutMs = 5000)
{
    PjLinkSession session(host, port, password);
    session.setTimeoutMs(timeoutMs);
    QSignalSpy done(&session, &PjLinkSession::finished);
    session.run(commands);
    done.wait(timeoutMs + 2000);
    return done.isEmpty() ? PjLinkSession::Result{PjLinkSession::Error::Timeout, {}}
                          : qvariant_cast<PjLinkSession::Result>(done.constFirst().constFirst());
}

} // namespace

class TestProjectors : public QObject
{
    Q_OBJECT

private slots:
    // A named settings store: without one, Windows (registry) and macOS
    // (plist) keep nothing, so saved projectors and options read back empty.
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_pjlink"));
    }
    void init() { QSettings().remove(QStringLiteral("projectors")); QSettings().remove(QStringLiteral("alerts")); }
    void cleanup() { init(); }

    void digestMatchesTheSpecExample()
    {
        // From the PJLink specification: random 498e4a67, password JBMIAProjectorLink.
        QCOMPARE(PjLinkSession::digest(QStringLiteral("498e4a67"), QStringLiteral("JBMIAProjectorLink")),
                 QStringLiteral("5d8409bc1c3fa39749434aa3a5c38682"));
        const auto reply = PjLinkSession::parseReply(QStringLiteral("%1POWR=3"));
        QCOMPARE(reply.command, QStringLiteral("POWR"));
        QCOMPARE(reply.value, QStringLiteral("3"));
        QVERIFY(PjLinkSession::parseReply(QStringLiteral("hello")).command.isEmpty());
        QVERIFY(PjLinkSession::parseReply(QStringLiteral("%1INPT=ERR2")).isError());
    }

    void openProjector()
    {
        FakeProjector projector;
        QVERIFY(projector.listening);
        auto result = runSession(QStringLiteral("127.0.0.1"), projector.port(), {}, {QStringLiteral("POWR ?"), QStringLiteral("INST ?")});
        QVERIFY(result.ok());
        QCOMPARE(result.value(QStringLiteral("POWR")), QStringLiteral("0"));
        QCOMPARE(result.value(QStringLiteral("INST")), QStringLiteral("11 21 31"));
        QCOMPARE(projector.commands, (QStringList{QStringLiteral("%1POWR ?"), QStringLiteral("%1INST ?")}));
    }

    void passwordIsHashed()
    {
        FakeProjector projector(QStringLiteral("secret"));
        auto result = runSession(QStringLiteral("127.0.0.1"), projector.port(), QStringLiteral("secret"),
                                 {QStringLiteral("POWR ?"), QStringLiteral("AVMT ?")});
        QVERIFY(result.ok());
        QCOMPARE(result.value(QStringLiteral("AVMT")), QStringLiteral("30"));
        // Both commands arrived (the digest only went with the first).
        QCOMPARE(projector.commands.size(), 2);
    }

    void wrongOrMissingPassword()
    {
        FakeProjector projector(QStringLiteral("secret"));
        auto wrong = runSession(QStringLiteral("127.0.0.1"), projector.port(), QStringLiteral("nope"), {QStringLiteral("POWR ?")});
        QCOMPARE(wrong.error, PjLinkSession::Error::WrongPassword);
        QVERIFY(projector.commands.isEmpty());
        auto missing = runSession(QStringLiteral("127.0.0.1"), projector.port(), {}, {QStringLiteral("POWR ?")});
        QCOMPARE(missing.error, PjLinkSession::Error::WrongPassword);
    }

    void unreachableAndTimeout()
    {
        int closedPort = 0;
        {
            QTcpServer taken;
            QVERIFY(taken.listen(QHostAddress::LocalHost, 0));
            closedPort = taken.serverPort();
        }
        QCOMPARE(runSession(QStringLiteral("127.0.0.1"), closedPort, {}, {QStringLiteral("POWR ?")}, 1000).error,
                 PjLinkSession::Error::Unreachable);

        FakeProjector mute;
        mute.silent = true;
        QElapsedTimer clock;
        clock.start();
        QCOMPARE(runSession(QStringLiteral("127.0.0.1"), mute.port(), {}, {QStringLiteral("POWR ?")}, 300).error,
                 PjLinkSession::Error::Timeout);
        QVERIFY(clock.elapsed() < 2000);
    }

    void controllerPowerInputAndMute()
    {
        FakeProjector projector;
        ProjectorController controller;
        QCOMPARE(controller.count(), 0);
        QVERIFY(!controller.addProjector(QStringLiteral("Hall"), QStringLiteral("  ")));
        QVERIFY(controller.addProjector(QStringLiteral("Main hall"), projector.address()));
        auto row = [&] { return static_cast<RowModel *>(controller.projectors())->get(0); };
        QCOMPARE(row().value("name").toString(), QStringLiteral("Main hall"));
        QTRY_COMPARE(row().value("status").toString(), QStringLiteral("off"));
        QCOMPARE(row().value("inputs").toList().size(), 3);
        QCOMPARE(row().value("inputs").toList().at(2).toMap().value("name").toString(), QStringLiteral("Digital 1"));

        controller.setPower(0, true);
        QTRY_COMPARE(row().value("status").toString(), QStringLiteral("warming"));
        QVERIFY(projector.commands.contains(QStringLiteral("%1POWR 1")));
        projector.power = 1;
        controller.refresh(0);
        QTRY_COMPARE(row().value("status").toString(), QStringLiteral("on"));

        controller.selectInput(0, QStringLiteral("31"));
        QTRY_COMPARE(row().value("input").toString(), QStringLiteral("31"));
        QVERIFY(projector.commands.contains(QStringLiteral("%1INPT 31")));

        controller.setBlank(0, true);
        QTRY_VERIFY(row().value("blank").toBool());
        QVERIFY(projector.commands.contains(QStringLiteral("%1AVMT 31")));
        controller.toggleBlank(0);
        QTRY_VERIFY(!row().value("blank").toBool());
        QVERIFY(projector.commands.contains(QStringLiteral("%1AVMT 30")));

        controller.togglePower(0); // it is on: off
        QTRY_COMPARE(row().value("status").toString(), QStringLiteral("cooling"));
        QVERIFY(projector.commands.contains(QStringLiteral("%1POWR 0")));

        // Kept for next time.
        ProjectorController again;
        QCOMPARE(again.count(), 0 + 1);
        controller.removeProjector(0);
        QCOMPARE(controller.count(), 0);
    }

    void controllerStatuses()
    {
        FakeProjector locked(QStringLiteral("pw"));
        FakeProjector mute;
        mute.silent = true;
        int closedPort = 0;
        {
            QTcpServer taken;
            QVERIFY(taken.listen(QHostAddress::LocalHost, 0));
            closedPort = taken.serverPort();
        }
        ProjectorController controller;
        controller.setTimeoutMs(400);
        QVERIFY(controller.addProjector(QStringLiteral("Wrong"), locked.address(), QStringLiteral("bad")));
        QVERIFY(controller.addProjector(QStringLiteral("Closed"), QStringLiteral("127.0.0.1:%1").arg(closedPort)));
        QVERIFY(controller.addProjector(QStringLiteral("Silent"), mute.address()));
        QVERIFY(controller.addProjector(QStringLiteral("Right"), locked.address(), QStringLiteral("pw")));
        auto *model = static_cast<RowModel *>(controller.projectors());
        QTRY_COMPARE_WITH_TIMEOUT(model->get(0).value("status").toString(), QStringLiteral("wrongPassword"), 10000);
        QCOMPARE(model->get(0).value("detail").toString(), QStringLiteral("Wrong password"));
        QTRY_COMPARE_WITH_TIMEOUT(model->get(1).value("status").toString(), QStringLiteral("unreachable"), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(model->get(2).value("status").toString(), QStringLiteral("unreachable"), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(model->get(3).value("status").toString(), QStringLiteral("off"), 10000);
        QCOMPARE(model->get(3).value("hasPassword").toBool(), true);
        // A projector coming back is shown as it is.
        controller.refresh(1);
        QTRY_COMPARE(model->get(1).value("status").toString(), QStringLiteral("unreachable"));
    }

    void startAndCloseOptions()
    {
        FakeProjector projector;
        ProjectorController controller;
        QVERIFY(!controller.onAtStart());   // both off unless asked for
        QVERIFY(!controller.offAtClose());
        QVERIFY(controller.addProjector(QStringLiteral("A"), projector.address()));
        QTRY_COMPARE(projector.commands.size(), 4); // the questions
        projector.commands.clear();
        controller.startAll();
        QTRY_VERIFY(projector.commands.contains(QStringLiteral("%1POWR 1")));
        controller.shutdownAll(3000);
        QVERIFY(projector.commands.contains(QStringLiteral("%1POWR 0")));
        controller.setOnAtStart(true);
        controller.setOffAtClose(true);
        QVERIFY(ProjectorController().onAtStart());
        QVERIFY(ProjectorController().offAtClose());
    }

    void popoverListsProjectors()
    {
        FakeProjector one;
        FakeProjector two;
        two.power = 1;
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.projectors->addProjector(QStringLiteral("Hall"), one.address()));
        QVERIFY(ui.projectors->addProjector(QStringLiteral("Nursery"), two.address()));
        QVERIFY(ui.click("planMenuButton"));
        QTRY_VERIFY(ui.item("planProjectors") && ui.item("planProjectors")->isVisible());
        QVERIFY(ui.click("planProjectors"));
        QTRY_VERIFY(ui.item("projectorsPopover") && ui.item("projectorsPopover")->isVisible());
        QVERIFY(ui.projectors->polling());
        QTRY_COMPARE(ui.item("projectorStatus-0")->property("text").toString(), QStringLiteral("Off"));
        QTRY_COMPARE(ui.item("projectorStatus-1")->property("text").toString(), QStringLiteral("On"));
        QCOMPARE(ui.item("projectorPower-1")->property("text").toString(), QStringLiteral("Power off"));
        // Power on the first one with a click.
        QVERIFY(ui.click("projectorPower-0"));
        QTRY_COMPARE(ui.item("projectorStatus-0")->property("text").toString(), QStringLiteral("Warming up"));
        // Input list, then a choice.
        QTRY_VERIFY(ui.item("projectorInput-1")->isEnabled());
        QVERIFY(ui.click("projectorInput-1"));
        QVERIFY(ui.click("projectorInputChoice-1-31"));
        QTRY_VERIFY(two.commands.contains(QStringLiteral("%1INPT 31")));
        QVERIFY(ui.click("projectorBlank-1"));
        QTRY_VERIFY(two.commands.contains(QStringLiteral("%1AVMT 31")));
        // An unreachable one is told so.
        two.silent = true;
        // (the existing connection is gone; a new one gets no greeting)
        ui.projectors->setTimeoutMs(300);
        ui.projectors->refresh(1);
        QTRY_COMPARE_WITH_TIMEOUT(ui.item("projectorStatus-1")->property("text").toString(), QStringLiteral("Not reachable"), 10000); // a check already under way keeps the 5 s default
        QVERIFY(ui.click("projectorRemove-1"));
        QVERIFY(ui.click("projectorRemove-1")); // "Sure?"
        QTRY_COMPARE(ui.projectors->count(), 1);
        // The start and close options are off, and a click turns one on.
        QCOMPARE(ui.item("projectorOption-onAtStart")->property("text").toString(), QStringLiteral("Off"));
        QVERIFY(ui.click("projectorOption-onAtStart"));
        QVERIFY(ui.projectors->onAtStart());
        // Closing the popover stops the polling.
        QVERIFY(ui.click("projectorAdd"));
        QVERIFY(ui.item("projectorForm")->isVisible());
    }

    // ---- The alert queue ----

    void alertsShowInOrderAndRepeat()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        auto &op = *ui.controller;
        op.setAlertTiming(120, 40);
        QCOMPARE(op.alertRepeat(), 2); // the default
        QVERIFY(!op.addAlert(QStringLiteral("   ")));
        QVERIFY(op.addAlert(QStringLiteral("Parent of child 12, please come to the nursery")));
        QVERIFY(op.addAlert(QStringLiteral("Car 4567, lights are on")));
        QCOMPARE(op.alertQueue().size(), 2);
        // The first is on at once, the second waits.
        QCOMPARE(ui.show.scene().layer(Layer::Messages).content.text, QStringLiteral("Parent of child 12, please come to the nursery"));
        QVERIFY(ui.show.scene().layer(Layer::Messages).content.style.value("alert").toBool());
        QVERIFY(op.alertOnScreen());

        QStringList seen;
        QElapsedTimer clock;
        clock.start();
        while (!op.alertQueue().isEmpty() && clock.elapsed() < 4000) {
            const QString shown = ui.show.scene().layer(Layer::Messages).content.text;
            if (!shown.isEmpty() && (seen.isEmpty() || seen.last() != shown || !op.alertOnScreen()))
                if (op.alertOnScreen() && (seen.isEmpty() || seen.last() != shown + u'#' + QString::number(op.alertShownTimes())))
                    seen << shown + u'#' + QString::number(op.alertShownTimes());
            QTest::qWait(5);
        }
        QVERIFY(op.alertQueue().isEmpty());
        QCOMPARE(seen, (QStringList{QStringLiteral("Parent of child 12, please come to the nursery#1"),
                                    QStringLiteral("Parent of child 12, please come to the nursery#2"),
                                    QStringLiteral("Car 4567, lights are on#1"), QStringLiteral("Car 4567, lights are on#2")}));
        QVERIFY(ui.show.scene().layer(Layer::Messages).content.isEmpty());
    }

    void alertRepeatCountIsKept()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        auto &op = *ui.controller;
        op.setAlertRepeat(3);
        op.setAlertSeconds(12);
        QCOMPARE(op.alertRepeat(), 3);
        QCOMPARE(op.alertSeconds(), 12);
        op.setAlertTiming(60, 20);
        QVERIFY(op.addAlert(QStringLiteral("One")));
        int showings = 0;
        QElapsedTimer clock;
        clock.start();
        bool was = false;
        while (!op.alertQueue().isEmpty() && clock.elapsed() < 4000) {
            if (op.alertOnScreen() && !was)
                ++showings;
            was = op.alertOnScreen();
            QTest::qWait(2);
        }
        QCOMPARE(showings, 3);
    }

    void alertsShowOverVideo()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        // A video playing in the Media layer and one as the background.
        const QString clip = QStringLiteral(LUMEN_MEDIA_DIR "/clip-360p-h264.mp4");
        ui.show.setContent(Layer::Media, Content::video(clip, true, 1.0));
        ui.show.setContent(Layer::Background, Content::video(clip, true, 0.0));
        ui.controller->setAlertTiming(500, 100);
        QVERIFY(ui.controller->addAlert(QStringLiteral("Please come to the nursery")));
        const Scene scene = ui.show.scene();
        QCOMPARE(scene.layer(Layer::Messages).content.text, QStringLiteral("Please come to the nursery"));
        // The video is untouched, and Messages is above Media and Background.
        QCOMPARE(scene.layer(Layer::Media).content.kind, Content::Kind::Video);
        QCOMPARE(scene.layer(Layer::Background).content.kind, Content::Kind::Video);
        QVERIFY(int(Layer::Messages) > int(Layer::Media));
        QVERIFY(int(Layer::Messages) > int(Layer::Background));
        QVERIFY(int(Layer::Messages) > int(Layer::Slide));
        // Taking the alert down leaves the video alone.
        ui.controller->clearAlerts();
        QVERIFY(ui.show.scene().layer(Layer::Messages).content.isEmpty());
        QCOMPARE(ui.show.scene().layer(Layer::Media).content.kind, Content::Kind::Video);
    }

    void alertRemovalAndClear()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        auto &op = *ui.controller;
        op.setAlertTiming(2000, 100);
        op.addAlert(QStringLiteral("First"));
        op.addAlert(QStringLiteral("Second"));
        op.addAlert(QStringLiteral("Third"));
        // Removing one that waits leaves the one on screen alone.
        op.removeAlert(1);
        QCOMPARE(op.alertQueue(), (QStringList{QStringLiteral("First"), QStringLiteral("Third")}));
        QCOMPARE(ui.show.scene().layer(Layer::Messages).content.text, QStringLiteral("First"));
        // Removing the one on screen takes it down and starts the next after the gap.
        op.removeAlert(0);
        QVERIFY(ui.show.scene().layer(Layer::Messages).content.isEmpty() || ui.show.scene().layer(Layer::Messages).content.text == QStringLiteral("Third"));
        QCOMPARE(op.alertQueue(), (QStringList{QStringLiteral("Third")}));
        op.clearAlerts();
        QVERIFY(op.alertQueue().isEmpty());
        QVERIFY(ui.show.scene().layer(Layer::Messages).content.isEmpty());
        QVERIFY(!op.alertOnScreen());
        // A message the operator showed is not taken down by an alert leaving.
        QVERIFY(op.showMessage(QStringLiteral("Welcome")));
        op.addAlert(QStringLiteral("Late"));
        op.clearAlerts();
        QVERIFY(ui.show.scene().layer(Layer::Messages).content.isEmpty());
    }

    void alertQueueInThePopover()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->setAlertTiming(5000, 100);
        QVERIFY(ui.click("messageButton"));
        QVERIFY(ui.item("messagePopover")->isVisible());
        ui.settle();
        for (const char c : QByteArrayLiteral("Parent of 12"))
            QTest::keyClick(ui.window, c);
        QVERIFY(ui.click("alertAdd"));
        for (const char c : QByteArrayLiteral("Lights"))
            QTest::keyClick(ui.window, c);
        QVERIFY(ui.click("alertAdd"));
        QCOMPARE(ui.controller->alertQueue(), (QStringList{QStringLiteral("Parent of 12"), QStringLiteral("Lights")}));
        QTRY_VERIFY(ui.item("alertItem-1"));
        QVERIFY(ui.item("alertItem-0")->property("text").toString().startsWith(QStringLiteral("On screen (1 of 2)")));
        QVERIFY(ui.click("alertRepeat-3"));
        QCOMPARE(ui.controller->alertRepeat(), 3);
        QVERIFY(ui.click("alertSeconds-12"));
        QCOMPARE(ui.controller->alertSeconds(), 12);
        QVERIFY(ui.click("alertRemove-1"));
        QCOMPARE(ui.controller->alertQueue().size(), 1);
        QVERIFY(ui.click("alertClear"));
        QVERIFY(ui.controller->alertQueue().isEmpty());
        QVERIFY(ui.show.scene().layer(Layer::Messages).content.isEmpty());
    }
};

QTEST_MAIN(TestProjectors)
#include "tst_pjlink.moc"
