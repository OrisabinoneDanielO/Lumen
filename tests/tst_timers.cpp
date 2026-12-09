#include "operatorharness.h"
#include "outputwindow.h"
#include "rendercheck.h"

#include "lumen/core/data/repository.h"
#include "lumen/core/show/scene.h"

#include <QDateTime>
#include <QQuickItem>
#include <QSettings>
#include <QSignalSpy>
#include <QTimeZone>

#include <algorithm>

using namespace lumen;
using namespace lumen::app;
using namespace lumen::core::show;

// Batch 12: timers and basic messages.
namespace {

// Texts of every visible item with this name under `item`.
QStringList texts(QQuickItem *item, const QString &name)
{
    QStringList found;
    if (!item || !item->isVisible())
        return found;
    if (item->objectName() == name && !item->property("text").toString().isEmpty())
        found << item->property("text").toString();
    for (QQuickItem *child : item->childItems())
        found << texts(child, name);
    return found;
}

int rowOf(QObject *model, const QString &name)
{
    auto *rows = qobject_cast<RowModel *>(model);
    for (int i = 0; i < rows->rowCount(); ++i) {
        if (rows->get(i).value("name").toString() == name)
            return i;
    }
    return -1;
}

} // namespace

class TestTimers : public QObject
{
    Q_OBJECT

private slots:
    void timerText_data()
    {
        QTest::addColumn<QJsonObject>("timer");
        QTest::addColumn<qint64>("now");
        QTest::addColumn<QString>("shown");
        const QJsonObject five{{"mode", "countdown"}, {"endsAtMs", 300000}};
        QTest::newRow("countdown start") << five << qint64(0) << "5:00";
        QTest::newRow("half a second in") << five << qint64(500) << "5:00";
        QTest::newRow("one second in") << five << qint64(1000) << "4:59";
        QTest::newRow("last moment") << five << qint64(299999) << "0:01";
        QTest::newRow("at zero") << five << qint64(300000) << "0:00";
        QTest::newRow("past zero") << five << qint64(400000) << "0:00";
        QTest::newRow("paused") << QJsonObject{{"mode", "countdown"}, {"pausedMs", 90000}} << qint64(123456) << "1:30";
        QTest::newRow("elapsed") << QJsonObject{{"mode", "elapsed"}, {"startedAtMs", 1000}} << qint64(62900) << "1:01";
        QTest::newRow("hours") << QJsonObject{{"mode", "elapsed"}, {"startedAtMs", 0}} << qint64(3725000) << "1:02:05";
        QTest::newRow("to a time") << QJsonObject{{"mode", "countdownToTime"}, {"endsAtMs", 7200000}} << qint64(0)
                                   << "2:00:00";
        // To a date: days in front from a day away, then as other countdowns.
        const qint64 day = 24LL * 3600 * 1000;
        const QJsonObject newYear{{"mode", "countdownToDateTime"}, {"endsAtMs", 100 * day}};
        const qint64 left = 12 * day + (4 * 3600 + 31 * 60 + 9) * 1000LL;
        QTest::newRow("date: days") << newYear << qint64(100 * day - left) << "12d 04:31:09";
        QTest::newRow("date: one day") << newYear << qint64(99 * day) << "1d 00:00:00";
        QTest::newRow("date: under a day") << newYear << qint64(99 * day + 1000) << "23:59:59";
        QTest::newRow("date: under an hour") << newYear << qint64(100 * day - 59 * 60 * 1000) << "59:00";
        QTest::newRow("date: at zero") << newYear << qint64(100 * day) << "0:00";
        QTest::newRow("date: past") << newYear << qint64(101 * day) << "0:00";
        QJsonObject finish = newYear;
        finish.insert("finishText", "Happy New Year!");
        QTest::newRow("date: finish text") << finish << qint64(100 * day + 5) << "Happy New Year!";
        QTest::newRow("date: finish text waits") << finish << qint64(100 * day - 1) << "0:01";
    }

    void timerText()
    {
        QFETCH(QJsonObject, timer);
        QFETCH(qint64, now);
        QFETCH(QString, shown);
        QCOMPARE(core::show::timerText(timer, now), shown);
    }

    void timerContentTravels()
    {
        Scene scene;
        scene.sequence = 3;
        scene.layer(Layer::Messages).content =
            Content::timerContent(QJsonObject{{"id", "t1"}, {"mode", "countdown"}, {"endsAtMs", 1000}}, "Sermon");
        const auto back = sceneFromJson(toJson(scene));
        QVERIFY(back.has_value());
        QCOMPARE(*back, scene);
        // An unknown mode is refused, like any malformed content.
        QJsonObject json = toJson(scene);
        QJsonArray layers = json.value("layers").toArray();
        QJsonObject messages = layers[int(Layer::Messages)].toObject();
        QJsonObject content = messages.value("content").toObject();
        content.insert("timer", QJsonObject{{"mode", "sideways"}});
        messages.insert("content", content);
        layers[int(Layer::Messages)] = messages;
        json.insert("layers", layers);
        QVERIFY(!sceneFromJson(json).has_value());
    }

    // The render process counts by itself: no new scene, yet the time moves.
    void rendererCountsOnItsOwn()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(480, 270));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        const qint64 wall = 1'800'000'000'000;
        output.setWallClock(wall);

        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Slide).content = Content::timerContent(
            QJsonObject{{"id", "t"}, {"mode", "countdown"}, {"endsAtMs", wall + 5 * 60 * 1000}}, "Service starts soon");
        scene.layer(Layer::Messages).content =
            Content::timerContent(QJsonObject{{"id", "e"}, {"mode", "elapsed"}, {"startedAtMs", wall}}, "Sermon");
        output.setScene(scene);
        QImage frame = output.grab();
        QVERIFY(texts(output.window()->contentItem(), "timerText").contains("5:00"));
        QVERIFY(texts(output.window()->contentItem(), "timerBanner").contains("Sermon   0:00"));
        QVERIFY(test::textPixelsBetween(frame, 0.0, 0.12) > 20); // the banner
        QVERIFY(test::textPixelsBetween(frame, 0.4, 0.8) > 50);  // the large time

        // LUMEN_SCREENSHOT_DIR: how timers look on the output.
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty()) {
            output.place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
            QTest::qWait(200);
            QVERIFY(output.grab().save(dir + QStringLiteral("/timers-output.png")));
            output.place(QGuiApplication::primaryScreen(), false, QSize(480, 270));
        }
        output.advanceClock(61 * 1000);
        frame = output.grab();
        QVERIFY(texts(output.window()->contentItem(), "timerText").contains("3:59"));
        QVERIFY(texts(output.window()->contentItem(), "timerBanner").contains("Sermon   1:01"));
    }

    void startPauseReset()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        qint64 now = 1'800'000'000'000;
        ui.timers->setClock([&now] { return now; });
        const int sermon = rowOf(ui.timers->timers(), "Sermon");
        const int elapsed = rowOf(ui.timers->timers(), "Elapsed");
        QVERIFY(sermon >= 0 && elapsed >= 0 && rowOf(ui.timers->timers(), "Service start") >= 0);

        // Shown: on the stage display only; the audience never sees it.
        QVERIFY(ui.timers->show(sermon));
        QVERIFY(ui.show.scene().layer(Layer::Messages).content.isEmpty());
        struct Shown
        {
            QJsonObject timer;
        };
        const auto banner = [&] { return Shown{ui.timers->stageTimer()->value("spec").toObject()}; };
        QCOMPARE(ui.timers->stageTimer()->value("label").toString(), QStringLiteral("Sermon"));
        QCOMPARE(core::show::timerText(banner().timer, now), QStringLiteral("30:00")); // not started

        QVERIFY(ui.timers->start(sermon));
        QVERIFY(!ui.timers->start(sermon)); // already running
        // The output was told when the countdown ends.
        QCOMPARE(banner().timer.value("endsAtMs").toInteger(), now + 30 * 60 * 1000);
        now += 90 * 1000;
        QCOMPARE(core::show::timerText(banner().timer, now), QStringLiteral("28:30"));
        QVERIFY(ui.timers->pause(sermon));
        now += 60 * 1000; // paused: no change
        QCOMPARE(core::show::timerText(banner().timer, now), QStringLiteral("28:30"));
        QVERIFY(ui.timers->start(sermon));
        now += 30 * 1000;
        QCOMPARE(core::show::timerText(banner().timer, now), QStringLiteral("28:00"));
        QVERIFY(ui.timers->reset(sermon));
        QCOMPARE(core::show::timerText(banner().timer, now), QStringLiteral("30:00"));

        // Counting up.
        QVERIFY(ui.timers->start(elapsed));
        now += 75 * 1000;
        QTRY_VERIFY(ui.timers->summary().startsWith(QStringLiteral("Elapsed 1:15")));
        ui.timers->hide();
        QVERIFY(ui.show.scene().layer(Layer::Messages).content.isEmpty());
        // Off the stage: it shows the running timer instead.
        QCOMPARE(ui.timers->stageTimer()->value("label").toString(), QStringLiteral("Elapsed"));

        // Adding and removing.
        QVERIFY(!ui.timers->add(QStringLiteral("Bad"), QStringLiteral("countdown"), QStringLiteral("soon")));
        QVERIFY(!ui.timers->add(QStringLiteral("Bad"), QStringLiteral("countdownToTime"), QStringLiteral("25:99")));
        QVERIFY(ui.timers->add(QStringLiteral("Announcements"), QStringLiteral("countdown"), QStringLiteral("5")));
        QVERIFY(ui.timers->add(QStringLiteral("Second service"), QStringLiteral("countdownToTime"), QStringLiteral("11:30")));
        const int added = rowOf(ui.timers->timers(), "Announcements");
        QVERIFY(added >= 0);
        QCOMPARE(qobject_cast<RowModel *>(ui.timers->timers())->get(added).value("display").toString(), QStringLiteral("5:00"));
        QVERIFY(ui.timers->remove(added));
        QCOMPARE(rowOf(ui.timers->timers(), "Announcements"), -1);
    }

    // "Pre-service countdown" has a timer element: live, it counts down to
    // the service start time, and the operator's Live frame shows it too.
    void countdownSlide()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->selectItem(0);
        QCOMPARE(ui.controller->itemTitle(), QStringLiteral("Pre-service countdown"));
        QVERIFY(ui.controller->goLive(0));
        const Content live = ui.show.scene().layer(Layer::Slide).content;
        QCOMPARE(live.kind, Content::Kind::Timer);
        QCOMPARE(live.text, QStringLiteral("Service starts soon"));
        QCOMPARE(live.timer.value("mode").toString(), QStringLiteral("countdownToTime"));
        // The next 10:00 (it counts down to the coming one, never stuck at
        // 0:00 after the time has passed): today's before 10:00; 10 pm when
        // that is within 3 hours; else tomorrow's.
        const QDateTime target = QDateTime::fromMSecsSinceEpoch(live.timer.value("endsAtMs").toInteger());
        const QDateTime now = QDateTime::currentDateTime();
        const QDateTime today10(QDate::currentDate(), QTime(10, 0));
        const QDateTime expected = today10 > now ? today10
                                   : today10.addSecs(12 * 3600) > now && today10.addSecs(12 * 3600) <= now.addSecs(3 * 3600)
                                       ? today10.addSecs(12 * 3600)
                                       : today10.addDays(1);
        QVERIFY(std::abs(target.msecsTo(expected)) < 5000);
        QVERIFY(target > now);
        QVERIFY(!ui.controller->liveTimerText().isEmpty());
        QCOMPARE(ui.controller->liveText(), QStringLiteral("Service starts soon"));
        // Visible timers in the Preview and Live frames.
        const auto frames = [&](QQuickItem *item, auto &&self) -> int {
            int shown = item->objectName() == QLatin1String("frameTimer") && item->isVisible() ? 1 : 0;
            for (QQuickItem *child : item->childItems())
                shown += self(child, self);
            return shown;
        };
        QTRY_VERIFY(frames(ui.window->contentItem(), frames) >= 1); // Live shows it

        // A song next: no timer left in the frames.
        ui.controller->selectItem(2);
        QVERIFY(ui.controller->goLive(0));
        QVERIFY(ui.controller->liveTimerText().isEmpty());
        QTRY_COMPARE(frames(ui.window->contentItem(), frames), 0);
    }

    void messages()
    {
        // The message look (still or scrolling among it) is remembered:
        // start from the defaults, whatever an earlier run left.
        QSettings().remove(QStringLiteral("messages"));
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->selectItem(2);
        QVERIFY(ui.controller->goLive(0));
        const Content slide = ui.show.scene().layer(Layer::Slide).content;

        QVERIFY(ui.click("messageButton"));
        QVERIFY(ui.item("messagePopover")->isVisible());
        ui.settle();
        for (const char c : QByteArrayLiteral("Parent of 42, please come to the nursery"))
            QTest::keyClick(ui.window, c);
        QTest::keyClick(ui.window, Qt::Key_Return);
        const Content message = ui.show.scene().layer(Layer::Messages).content;
        QCOMPARE(message.kind, Content::Kind::Text);
        QCOMPARE(message.text, QStringLiteral("Parent of 42, please come to the nursery"));
        QCOMPARE(ui.show.scene().layer(Layer::Slide).content, slide); // the slide is untouched
        QCOMPARE(ui.controller->recentMessages().front(), message.text);

        QVERIFY(ui.click("messageHide"));
        QVERIFY(ui.show.scene().layer(Layer::Messages).content.isEmpty());
        QVERIFY(ui.click("recentMessage-0")); // shown again with a click
        QCOMPARE(ui.show.scene().layer(Layer::Messages).content.text, message.text);
        QVERIFY(!ui.show.scene().layer(Layer::Messages).content.style.value("ticker").toBool());
        // With Ticker on, a recent message scrolls too (it was always a banner).
        QVERIFY(ui.click("messageTicker"));
        QVERIFY(ui.click("messageHide"));
        QVERIFY(ui.click("recentMessage-0"));
        QVERIFY(ui.show.scene().layer(Layer::Messages).content.style.value("ticker").toBool());
        // Clear Msg (F4) clears it too.
        QVERIFY(ui.click("clearMessages"));
        QVERIFY(ui.show.scene().layer(Layer::Messages).content.isEmpty());
        QSettings().remove(QStringLiteral("messages")); // as found
    }

    void timersPopover()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.click("timersButton"));
        ui.settle();
        const int sermon = rowOf(ui.timers->timers(), "Sermon");
        QVERIFY(ui.click(QStringLiteral("timerStart-%1").arg(sermon)));
        QVERIFY(qobject_cast<RowModel *>(ui.timers->timers())->get(sermon).value("running").toBool());
        QTRY_VERIFY(ui.timers->summary().startsWith(QStringLiteral("Sermon 30:00"))
                    || ui.timers->summary().startsWith(QStringLiteral("Sermon 29:5")));
        QTRY_COMPARE(ui.item("timersButton")->property("text").toString(), ui.timers->summary());
        // On stage: for the stage display; nothing on the audience screen.
        QVERIFY(ui.click(QStringLiteral("timerShow-%1").arg(sermon)));
        QVERIFY(ui.show.scene().layer(Layer::Messages).content.isEmpty());
        QCOMPARE(ui.timers->stageTimer()->value("label").toString(), QStringLiteral("Sermon"));
        QVERIFY(qobject_cast<RowModel *>(ui.timers->timers())->get(sermon).value("shown").toBool());
        QVERIFY(ui.click(QStringLiteral("timerStart-%1").arg(sermon))); // now Pause
        QVERIFY(ui.timers->stageTimer()->value("spec").toObject().contains("pausedMs"));

        // Keyboard only: a count up needs just a name, so Enter adds it; a
        // countdown's name goes on to the minutes.
        QVERIFY(ui.click("timerMode-elapsed"));
        QVERIFY(ui.click("timerName"));
        for (const char c : QByteArrayLiteral("Worship"))
            QTest::keyClick(ui.window, c);
        QTest::keyClick(ui.window, Qt::Key_Return);
        QTRY_VERIFY(rowOf(ui.timers->timers(), "Worship") >= 0);
        QVERIFY(ui.click("timerMode-countdown"));
        QVERIFY(ui.click("timerName"));
        for (const char c : QByteArrayLiteral("Offering"))
            QTest::keyClick(ui.window, c);
        QTest::keyClick(ui.window, Qt::Key_Return);
        for (const char c : QByteArrayLiteral("5"))
            QTest::keyClick(ui.window, c);
        QTest::keyClick(ui.window, Qt::Key_Return);
        QTRY_VERIFY(rowOf(ui.timers->timers(), "Offering") >= 0);
    }

    // Before the service, in one step: a countdown to the start time over a
    // looping video, with music, first in the plan; Show now puts it on.
    void preServiceCountdown()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->importMedia({QUrl::fromLocalFile(QStringLiteral(LUMEN_MEDIA_DIR "/loop-1080p-vp9.webm")),
                                    QUrl::fromLocalFile(QStringLiteral(LUMEN_MEDIA_DIR "/tone-2s.wav"))});
        const int itemsBefore = ui.controller->planCount();
        QVERIFY(ui.click("timersButton"));
        ui.settle();
        // No time: refused, with a reason.
        QVERIFY(ui.click("countdownAdd"));
        QVERIFY(ui.item("countdownError")->isVisible());
        QCOMPARE(ui.controller->planCount(), itemsBefore);
        ui.item("countdownStart")->setProperty("text", QStringLiteral("10:30"));
        QVERIFY(ui.click("countdownVideo-1"));
        QVERIFY(ui.click("countdownMusic-1"));
        QVERIFY(ui.click("countdownShow"));
        QCOMPARE(ui.controller->planCount(), itemsBefore + 1);
        // First in the plan, a countdown, on the screen.
        auto *plan = qobject_cast<RowModel *>(ui.controller->plan());
        QCOMPARE(plan->get(0).value("kind").toString(), QStringLiteral("TIMER"));
        QCOMPARE(ui.controller->liveItem(), 0);
        const Content slide = ui.show.scene().layer(Layer::Slide).content;
        QCOMPARE(slide.kind, Content::Kind::Timer);
        QCOMPARE(slide.text, QStringLiteral("The service starts in"));
        QCOMPARE(slide.timer.value("mode").toString(), QStringLiteral("countdownToTime"));
        // Over the looping video, silent; the music playing, looping.
        const Content background = ui.show.scene().layer(Layer::Background).content;
        QCOMPARE(background.kind, Content::Kind::Video);
        QVERIFY(background.videoPath.endsWith(QLatin1String("loop-1080p-vp9.webm")));
        QCOMPARE(background.volume, 0.0);
        QVERIFY(ui.show.scene().audio.videoPath.endsWith(QLatin1String("tone-2s.wav")));
        QVERIFY(ui.show.scene().audio.loop);
        // Its timer, kept with the others.
        QVERIFY(rowOf(ui.timers->timers(), "Service starts 10:30") >= 0);
        // The stage display counts it too, under the slide's words.
        const QJsonObject stage = ui.controller->stageState();
        QCOMPARE(stage.value("now").toString(), QStringLiteral("The service starts in"));
        QVERIFY(stage.value("nowTimer").toObject().value("endsAtMs").toInteger() > 0);
        // A second one for the same time reuses the timer.
        const int timers = qobject_cast<RowModel *>(ui.timers->timers())->rowCount();
        QVERIFY(ui.timers->addPreServiceCountdown(QStringLiteral("10:30"), {}, {}, {}, false));
        QCOMPARE(qobject_cast<RowModel *>(ui.timers->timers())->rowCount(), timers);
        QVERIFY(!ui.timers->addPreServiceCountdown(QStringLiteral("soon"), {}, {}, {}, false));

        // Times as people type them.
        using TC = app::TimerController;
        QCOMPARE(TC::parseTimeOfDay(QStringLiteral("10:30")), QTime(10, 30));
        QCOMPARE(TC::parseTimeOfDay(QStringLiteral("15:30")), QTime(15, 30));
        QCOMPARE(TC::parseTimeOfDay(QStringLiteral("3:30 pm")), QTime(15, 30));
        QCOMPARE(TC::parseTimeOfDay(QStringLiteral("3:30PM")), QTime(15, 30));
        QCOMPARE(TC::parseTimeOfDay(QStringLiteral("9am")), QTime(9, 0));
        QVERIFY(!TC::parseTimeOfDay(QStringLiteral("soon")).isValid());

        // A time just past (up to 3 hours) is the service that has started:
        // it shows 0:00, not a jump to tomorrow (changed in 0.3.2, see
        // docs/decisions.md). Longer ago counts to the next one.
        const QTime earlier = QTime::currentTime().addSecs(-3600);
        QVERIFY(ui.timers->add(QStringLiteral("Past"), QStringLiteral("countdownToTime"), earlier.toString(QStringLiteral("H:mm"))));
        const auto spec = ui.timers->spec(QStringLiteral("Past"));
        QVERIFY(spec);
        QVERIFY(spec->value("endsAtMs").toInteger() <= QDateTime::currentMSecsSinceEpoch());
        QCOMPARE(core::show::timerText(*spec, QDateTime::currentMSecsSinceEpoch()), QStringLiteral("0:00"));
        const QTime longAgo = QTime::currentTime().addSecs(-4 * 3600);
        QVERIFY(ui.timers->add(QStringLiteral("Long ago"), QStringLiteral("countdownToTime"), longAgo.toString(QStringLiteral("H:mm"))));
        QVERIFY(ui.timers->spec(QStringLiteral("Long ago"))->value("endsAtMs").toInteger() > QDateTime::currentMSecsSinceEpoch());
    }

    // The moment a countdown to a time of day counts to.
    void timeOfDayTargets()
    {
        const QDate day(2026, 12, 13);
        const auto at = [&](int h, int m, QDate d = {}) { return QDateTime(d.isValid() ? d : day, QTime(h, m)); };
        const auto next = [&](int th, int tm, int nh, int nm) {
            return TimerController::nextTimeOfDay(QTime(th, tm), at(nh, nm));
        };
        QCOMPARE(next(10, 30, 9, 30), at(10, 30));                    // before the service
        QCOMPARE(next(10, 30, 10, 35), at(10, 30));                   // starting late: 0:00, not 24 hours
        QCOMPARE(next(10, 30, 13, 29), at(10, 30));                   // within 3 hours: still 0:00
        QCOMPARE(next(10, 30, 13, 31), at(10, 30, day.addDays(1)));   // later: next Sunday's morning
        QCOMPARE(next(3, 30, 15, 9), at(15, 30));                     // "3:30" typed at 3:09 pm
        QCOMPARE(next(23, 59, 0, 10), at(23, 59, day.addDays(-1)));   // just after midnight: 0:00
        QCOMPARE(next(0, 30, 23, 50), at(0, 30, day.addDays(1)));     // across midnight: 40 minutes
        QCOMPARE(next(18, 0, 9, 0), at(18, 0));                       // an evening service
    }

    // A slide sent again after the time, and the next day's target: the
    // output, Preview and the stage all count to the same moment.
    void timeOfDayRollsOver()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        qint64 now = QDateTime(QDate(2026, 12, 13), QTime(10, 0)).toMSecsSinceEpoch();
        ui.timers->setClock([&] { return now; });
        QVERIFY(ui.timers->add(QStringLiteral("Morning"), QStringLiteral("countdownToTime"), QStringLiteral("10:30")));
        const qint64 target = QDateTime(QDate(2026, 12, 13), QTime(10, 30)).toMSecsSinceEpoch();
        QCOMPARE(ui.timers->spec(QStringLiteral("Morning"))->value("endsAtMs").toInteger(), target);
        ui.timers->rollOver();
        QSignalSpy changed(ui.timers.get(), &TimerController::statesChanged);
        now = target + 10 * 60 * 1000; // 10:40, the slide sent again
        ui.timers->rollOver();
        QCOMPARE(ui.timers->spec(QStringLiteral("Morning"))->value("endsAtMs").toInteger(), target);
        QCOMPARE(changed.count(), 0);
        now = target + (3 * 60 + 1) * 60 * 1000; // past 1:30 pm: tomorrow's
        ui.timers->rollOver();
        QCOMPARE(changed.count(), 1);
        QCOMPARE(ui.timers->spec(QStringLiteral("Morning"))->value("endsAtMs").toInteger(), target + 24 * 3600 * 1000LL);
    }

    // After sleep or a time correction the output's clock follows the
    // system time, so its countdowns match the operator's.
    void outputClockFollowsSystemTime()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(480, 270));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        qint64 system = 1'800'000'000'000;
        output.setSystemClock([&] { return system; });
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Slide).content =
            Content::timerContent(QJsonObject{{"id", "t"}, {"mode", "countdown"}, {"endsAtMs", system + 5 * 60 * 1000}});
        output.setScene(scene);
        output.advanceClock(100);
        output.grab();
        QVERIFY(texts(output.window()->contentItem(), "timerText").contains("5:00"));
        system += 2 * 60 * 1000; // the PC slept 2 minutes: the render clock did not move
        output.advanceClock(100);
        output.grab();
        QVERIFY(texts(output.window()->contentItem(), "timerText").contains("3:00"));
    }

    // A date and time as people type them, and the presets: New Year is the
    // next 1 January, Christmas the next 25 December.
    void dateTimeParsing()
    {
        const QDateTime now(QDate(2026, 12, 2), QTime(10, 0));
        const auto at = [&](const char *date, const char *time = "") {
            return TimerController::parseDateTime(QString::fromUtf8(date), QString::fromUtf8(time), now);
        };
        QCOMPARE(at("newYear"), QDateTime(QDate(2027, 1, 1), QTime(0, 0)));
        QCOMPARE(at("New Year"), QDateTime(QDate(2027, 1, 1), QTime(0, 0)));
        QCOMPARE(at("christmas"), QDateTime(QDate(2026, 12, 25), QTime(0, 0)));
        QCOMPARE(at("31/12/2026", "11:59 pm"), QDateTime(QDate(2026, 12, 31), QTime(23, 59)));
        QCOMPARE(at("31.12.26", "23:59"), QDateTime(QDate(2026, 12, 31), QTime(23, 59)));
        QCOMPARE(at("2026-12-31", "6pm"), QDateTime(QDate(2026, 12, 31), QTime(18, 0)));
        QCOMPARE(at("25/12", "10:30"), QDateTime(QDate(2026, 12, 25), QTime(10, 30)));
        QCOMPARE(at("1/6"), QDateTime(QDate(2027, 6, 1), QTime(0, 0))); // June has passed this year
        QVERIFY(!at("32/12/2026").isValid());
        QVERIFY(!at("31/13/2026").isValid());
        QVERIFY(!at("soon").isValid());
        QVERIFY(!at("").isValid());
        QVERIFY(!at("31/12/2026", "25:99").isValid());
        // On Christmas afternoon, Christmas is next year's; just after
        // midnight on 1 January, so is New Year.
        QCOMPARE(TimerController::parseDateTime("christmas", "", QDateTime(QDate(2026, 12, 25), QTime(12, 0))),
                 QDateTime(QDate(2027, 12, 25), QTime(0, 0)));
        QCOMPARE(TimerController::parseDateTime("newYear", "", QDateTime(QDate(2027, 1, 1), QTime(0, 0, 30))),
                 QDateTime(QDate(2028, 1, 1), QTime(0, 0)));
        // New Year's Eve, a minute to go.
        QCOMPARE(TimerController::parseDateTime("newYear", "", QDateTime(QDate(2026, 12, 31), QTime(23, 59))),
                 QDateTime(QDate(2027, 1, 1), QTime(0, 0)));
    }

    // Counting to a moment in milliseconds since 1970 UTC: a change from
    // summer time on the way is an hour more of real time, not a jump.
    void dateTimeCountdownIsSummerTimeSafe()
    {
        const QTimeZone london("Europe/London");
        if (!london.isValid())
            QSKIP("No time zone data for Europe/London");
        const QDateTime target(QDate(2027, 1, 1), QTime(0, 0), london);
        const QDateTime before(QDate(2026, 10, 24), QTime(0, 0), london); // summer time (UTC+1)
        const QJsonObject spec{{"mode", "countdownToDateTime"}, {"endsAtMs", target.toMSecsSinceEpoch()}};
        QCOMPARE(core::show::timerText(spec, before.toMSecsSinceEpoch()), QStringLiteral("69d 01:00:00"));
        // The day after the clocks went back (25 October): whole days again.
        QCOMPARE(core::show::timerText(spec, QDateTime(QDate(2026, 10, 26), QTime(0, 0), london).toMSecsSinceEpoch()),
                 QStringLiteral("67d 00:00:00"));
    }

    // Until a date: added, stored, sent to the output as a fixed moment,
    // always counting (no Start), and refused for a moment already past.
    void dateTimeTimers()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        const qint64 now = QDateTime(QDate(2026, 12, 2), QTime(10, 0)).toMSecsSinceEpoch();
        ui.timers->setClock([now] { return now; });
        QVERIFY(ui.timers->addDateTime(QStringLiteral("New Year"), QStringLiteral("newYear"), QString(),
                                       QStringLiteral("Happy New Year!")));
        QVERIFY(!ui.timers->addDateTime(QStringLiteral("Past"), QStringLiteral("1/1/2020"), QString()));
        QVERIFY(!ui.timers->addDateTime(QString(), QStringLiteral("newYear"), QString()));
        QVERIFY(!ui.timers->addDateTime(QStringLiteral("Bad"), QStringLiteral("someday"), QString()));
        const int row = rowOf(ui.timers->timers(), "New Year");
        QVERIFY(row >= 0);
        const auto spec = ui.timers->spec(QStringLiteral("New Year"));
        QVERIFY(spec.has_value());
        QCOMPARE(spec->value("mode").toString(), QStringLiteral("countdownToDateTime"));
        const qint64 ends = QDateTime(QDate(2027, 1, 1), QTime(0, 0)).toMSecsSinceEpoch();
        QCOMPARE(spec->value("endsAtMs").toInteger(), ends);
        QCOMPARE(spec->value("finishText").toString(), QStringLiteral("Happy New Year!"));
        QVERIFY(!ui.timers->start(row)); // always counting
        QCOMPARE(core::show::timerText(*spec, now), QStringLiteral("29d 14:00:00"));
        QCOMPARE(qobject_cast<RowModel *>(ui.timers->timers())->get(row).value("display").toString(),
                 QStringLiteral("29d 14:00:00"));
        // Kept in the library exactly.
        const auto stored = core::data::Repository<core::data::Timer>(ui.database()).list().value();
        const auto it = std::find_if(stored.begin(), stored.end(), [](const auto &t) { return t.name == "New Year"; });
        QVERIFY(it != stored.end());
        QCOMPARE(it->targetDateTime->toMSecsSinceEpoch(), ends);
        QCOMPARE(it->finishText, QStringLiteral("Happy New Year!"));

        // In the popover: Until a date, a name, the Christmas preset, Add.
        QVERIFY(ui.click("timersButton"));
        ui.settle();
        QVERIFY(ui.click("timerMode-countdownToDateTime"));
        QVERIFY(ui.click("timerName"));
        for (const char c : QByteArrayLiteral("Christmas"))
            QTest::keyClick(ui.window, c);
        QVERIFY(ui.click("timerDate-christmas"));
        QVERIFY(ui.click("timerAdd"));
        QTRY_VERIFY(rowOf(ui.timers->timers(), "Christmas") >= 0);
        QCOMPARE(ui.timers->spec(QStringLiteral("Christmas"))->value("endsAtMs").toInteger(),
                 QDateTime(QDate(2026, 12, 25), QTime(0, 0)).toMSecsSinceEpoch());
        // A typed date and time.
        QVERIFY(ui.click("timerName"));
        for (const char c : QByteArrayLiteral("Watch night"))
            QTest::keyClick(ui.window, c);
        QVERIFY(ui.click("timerDate"));
        for (const char c : QByteArrayLiteral("31/12/2026"))
            QTest::keyClick(ui.window, c);
        QVERIFY(ui.click("timerDateTime"));
        for (const char c : QByteArrayLiteral("10pm"))
            QTest::keyClick(ui.window, c);
        QVERIFY(ui.click("timerAdd"));
        QTRY_VERIFY(rowOf(ui.timers->timers(), "Watch night") >= 0);
        QCOMPARE(ui.timers->spec(QStringLiteral("Watch night"))->value("endsAtMs").toInteger(),
                 QDateTime(QDate(2026, 12, 31), QTime(22, 0)).toMSecsSinceEpoch());
        QVERIFY(!ui.item(QStringLiteral("timerStart-%1").arg(rowOf(ui.timers->timers(), "Watch night")))->isVisible());
    }

    // The Timers popover says what each button is for (2026-12-03): Start,
    // Pause and Reset only where a timer can be started; "On stage display"
    // (the screen facing the pastor and band); "Show in a corner…" opens
    // Props on the Corner countdown form with that timer chosen; the value
    // box asks for what the mode needs.
    void timersPopoverExplainsItself()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.click("timersButton"));
        ui.settle();
        const int start = rowOf(ui.timers->timers(), "Service start"); // until a time: always counts
        const int sermon = rowOf(ui.timers->timers(), "Sermon");
        QVERIFY(start >= 0 && sermon >= 0);
        QVERIFY(!ui.item(QStringLiteral("timerStart-%1").arg(start))->isVisible());
        QVERIFY(!ui.item(QStringLiteral("timerReset-%1").arg(start))->isVisible());
        QVERIFY(ui.item(QStringLiteral("timerStart-%1").arg(sermon))->isVisible());
        QVERIFY(ui.item(QStringLiteral("timerReset-%1").arg(sermon))->isVisible());
        QCOMPARE(ui.item(QStringLiteral("timerShow-%1").arg(sermon))->property("text").toString(), QStringLiteral("On stage display"));
        QCOMPARE(ui.item("timerHide")->property("text").toString(), QStringLiteral("Off the stage display"));
        QVERIFY(ui.item("timersExplained")->isVisible());
        QVERIFY(ui.item("countdownSlideExplained")->isVisible());
        // LUMEN_SCREENSHOT_DIR keeps the popover, to look at by eye.
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty()) {
            QQuickItem *pop = ui.item("timersPopover");
            ui.window->grabWindow().copy(pop->mapRectToScene(QRectF(0, 0, pop->width(), pop->height())).toAlignedRect())
                .save(dir + QStringLiteral("/timers-popover.png"));
        }

        // The value box asks for minutes, then a time of day; Until a date has its own boxes.
        QVERIFY(ui.click("timerMode-countdown"));
        QVERIFY(ui.item("timerValue")->property("placeholder").toString().contains(QStringLiteral("Minutes")));
        QVERIFY(ui.click("timerMode-countdownToTime"));
        QVERIFY(ui.item("timerValue")->property("placeholder").toString().contains(QStringLiteral("Time of day")));
        QVERIFY(ui.click("timerMode-countdownToDateTime"));
        QVERIFY(!ui.item("timerValue")->isVisible());
        QVERIFY(ui.item("timerDate")->isVisible());

        // Show in a corner…: Timers closes, Props opens on the Corner
        // countdown form with the Sermon timer chosen; Add makes it.
        QVERIFY(ui.click(QStringLiteral("timerCorner-%1").arg(sermon)));
        ui.settle();
        QTRY_VERIFY(ui.item("propsPopover")->property("active").toBool());
        QVERIFY(!ui.item("timersPopover")->property("active").toBool());
        QTRY_VERIFY(ui.item("propAddCountdown") && ui.item("propAddCountdown")->isVisible());
        QVERIFY(ui.item("countdownHeadingField")->isVisible());
        const QString sermonId = ui.timers->timerId(sermon);
        QVERIFY(!sermonId.isEmpty());
        QObject *form = ui.item("propsPopover")->property("item").value<QObject *>();
        QCOMPARE(form->property("chosenTimer").toString(), sermonId);
        QVERIFY(ui.click("propAddCountdown"));
        QTRY_COMPARE(ui.props->props()->property("count").toInt(), 1);
        QCOMPARE(qobject_cast<RowModel *>(ui.props->props())->get(0).value("timerId").toString(), sermonId);
    }

    void outputLightTogglesOutput()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QSignalSpy toggled(ui.controller.get(), &OperatorController::outputToggleRequested);
        ui.controller->toggleOutput();
        QCOMPARE(toggled.takeFirst().first().toBool(), true); // off, so: turn on
        ui.controller->setOutputConnected(true);
        ui.controller->toggleOutput();
        QCOMPARE(toggled.takeFirst().first().toBool(), false);
    }
};

QTEST_MAIN(TestTimers)
#include "tst_timers.moc"
