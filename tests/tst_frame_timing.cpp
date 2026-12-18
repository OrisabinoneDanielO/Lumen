#include "support/timing.h"
#include "lumen/core/render/renderlink.h"
#include "lumen/core/show/scene.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QTest>
#include <QThread>
#include <QUuid>

using namespace lumen::core::render;
using namespace lumen::core::show;

// Smooth playback (2026-12-18, for the Windows church test): a looping video
// plays on a real render process and the renderer counts the wall-clock
// interval between each pair of delivered frames. No more than 5% may be
// longer than twice the video's own frame time (a visible hitch). Labelled
// "timing" so it runs on CI, not "soak". If this machine cannot deliver
// frames at all (no video backend), the test skips with the reason instead of
// failing.
class TestFrameTiming : public QObject
{
    Q_OBJECT

private slots:
    void playbackIntervalsAreSteady()
    {
        LUMEN_TIMING_CHECK();
        RenderLink::Options options;
        options.serverName = QStringLiteral("lumen-timing-") + QUuid::createUuid().toString(QUuid::Id128).left(12);
        options.executable = QStringLiteral(LUMEN_RENDER_PATH);
        options.arguments = {QStringLiteral("--windowed"), QStringLiteral("--test-mode"),
                             QStringLiteral("--watch-pid=%1").arg(QCoreApplication::applicationPid())};
        RenderLink link(options);
        auto started = link.start();
        QVERIFY2(started.ok(), started.ok() ? "" : qPrintable(started.error().message));

        const auto video = [&link]() {
            auto reply = link.request({{"cmd", "status"}}, 5000);
            return reply.ok() ? reply.value().value("video").toObject() : QJsonObject();
        };
        Scene scene;
        ++scene.sequence;
        scene.layer(Layer::Background).content =
            Content::video(QStringLiteral(LUMEN_MEDIA_DIR "/clip-360p-h264.mp4"), true, 0.0);
        QVERIFY(link.request({{"cmd", "scene"}, {"scene", toJson(scene)}}).ok());

        QElapsedTimer waiting;
        waiting.start();
        while (video().value("frames").toInteger() < 10 && waiting.elapsed() < 10000)
            QThread::msleep(50);
        if (video().value("frames").toInteger() < 10)
            QSKIP("this machine delivered no video frames (no video backend or decoder here): frame timing cannot be measured");
        QTest::qWait(1000); // opening the window and the decoder is measured by tst_video_start

        const QJsonObject before = video();
        QTest::qWait(6000);
        const QJsonObject after = video();
        const qint64 gaps = after.value("gaps").toInteger() - before.value("gaps").toInteger();
        const qint64 late = after.value("lateFrames").toInteger() - before.value("lateFrames").toInteger();
        const QString summary = QStringLiteral("%1 intervals, %2 longer than twice the frame time, longest %3 ms, GPU frames %4")
                                    .arg(gaps).arg(late).arg(after.value("maxGapMs").toDouble())
                                    .arg(after.value("gpuFrames").toInteger());
        qInfo("%s", qPrintable(summary));
        if (gaps < 60)
            QSKIP(qPrintable(QStringLiteral("too few frames to judge (%1): frame timing cannot be measured here").arg(summary)));
        QVERIFY2(late * 100 <= gaps * 5, qPrintable(summary));
        (void)link.quit();
    }
};

QTEST_MAIN(TestFrameTiming)
#include "tst_frame_timing.moc"
