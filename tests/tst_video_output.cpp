#include "operatorharness.h"
#include "gpuprobe.h"

#include "lumen/core/render/renderlink.h"
#include "lumen/core/show/outputbridge.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

#include <functional>

using namespace lumen;
using namespace lumen::core::render;
using namespace lumen::core::show;
using lumen::test::OperatorHarness;

#define MEDIA(name) QStringLiteral(LUMEN_MEDIA_DIR "/" name)

namespace {

// A picture boiled down to compare: a part of it (fractions of the width
// and height), scaled to a small size.
QImage reduced(const QImage &frame, QRectF part = {0, 0, 1, 1})
{
    const QRect area(int(part.x() * frame.width()), int(part.y() * frame.height()),
                     qMax(1, int(part.width() * frame.width())), qMax(1, int(part.height() * frame.height())));
    return frame.copy(area).convertToFormat(QImage::Format_RGB32).scaled(64, 36, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

// Mean difference per colour channel (0 to 255) between two pictures.
double difference(const QImage &a, const QImage &b)
{
    if (a.isNull() || b.isNull() || a.size() != b.size())
        return 255;
    qint64 sum = 0;
    for (int y = 0; y < a.height(); ++y) {
        const auto *pa = reinterpret_cast<const QRgb *>(a.constScanLine(y));
        const auto *pb = reinterpret_cast<const QRgb *>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x)
            sum += qAbs(qRed(pa[x]) - qRed(pb[x])) + qAbs(qGreen(pa[x]) - qGreen(pb[x])) + qAbs(qBlue(pa[x]) - qBlue(pb[x]));
    }
    return double(sum) / (3.0 * a.width() * a.height());
}

bool near(const QColor &a, const QColor &b, int tolerance = 45)
{
    return qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue()) < tolerance;
}

const QColor kGreen(0x1E, 0x8C, 0x3C);
const QColor kOrange(0xE0, 0x70, 0x1E);
const QColor kBarsLeft(0xBE, 0xBE, 0xBE); // bars-720p.png, left side

// The operator window's Live frame, as a picture.
QImage liveFramePicture(const OperatorHarness &ui)
{
    QQuickItem *frame = ui.item(QStringLiteral("liveFrame"));
    if (!frame)
        return {};
    const QRectF where = frame->mapRectToScene(QRectF(0, 0, frame->width(), frame->height()));
    const QImage window = ui.window->grabWindow();
    const qreal ratio = window.devicePixelRatio();
    return window.copy(QRect(int(where.x() * ratio), int(where.y() * ratio), int(where.width() * ratio), int(where.height() * ratio)));
}

} // namespace

// The output really shows moving pictures (2026-12-08): a real lumen-render
// process, its output grabbed again and again, and the frames compared. The
// operator's own Live frame is checked the same way.
class TestVideoOutput : public QObject
{
    Q_OBJECT

    struct Output
    {
        std::unique_ptr<RenderLink> link;
        QTemporaryDir dir;
        int grabs = 0;
        quint64 sequence = 0;
        QString serverName;

        bool start(QString *error)
        {
            RenderLink::Options options;
            serverName = QStringLiteral("lumen-vout-") + QUuid::createUuid().toString(QUuid::Id128).left(12);
            options.serverName = serverName;
            options.executable = QStringLiteral(LUMEN_RENDER_PATH);
            options.arguments = {QStringLiteral("--windowed"), QStringLiteral("--test-mode"),
                                 QStringLiteral("--watch-pid=%1").arg(QCoreApplication::applicationPid())};
            link = std::make_unique<RenderLink>(options);
            auto started = link->start();
            if (!started.ok())
                *error = started.error().message;
            return started.ok();
        }
        QJsonObject status()
        {
            auto reply = link->request({{"cmd", "status"}}, 3000);
            return reply.ok() ? reply.value() : QJsonObject();
        }
        bool send(const Scene &scene)
        {
            auto reply = link->request({{"cmd", "scene"}, {"scene", toJson(scene)}});
            if (!reply.ok())
                qWarning("scene %llu was not accepted: %s", scene.sequence, qPrintable(reply.error().message));
            return reply.ok();
        }
        bool presented(quint64 sequence)
        {
            QDeadlineTimer deadline(8000);
            while (!deadline.hasExpired()) {
                if (quint64(status().value(QStringLiteral("presentedSequence")).toInteger()) >= sequence)
                    return true;
                QTest::qWait(50);
            }
            return false;
        }
        QImage grab()
        {
            const QString path = dir.filePath(QStringLiteral("frame-%1.png").arg(++grabs));
            auto reply = link->request({{"cmd", "grab"}, {"path", path}}, 5000);
            if (!reply.ok())
                return {};
            QImage frame(path);
            QFile::remove(path);
            return frame;
        }
        // How many of `count` frames, `intervalMs` apart, differ from the one
        // before (in a part of the screen).
        int changes(int count, int intervalMs, QRectF part = {0, 0, 1, 1}, double threshold = 0.4)
        {
            int moved = 0;
            QImage before = reduced(grab(), part);
            for (int i = 0; i < count; ++i) {
                QTest::qWait(intervalMs);
                const QImage now = reduced(grab(), part);
                if (difference(before, now) > threshold)
                    ++moved;
                before = now;
            }
            return moved;
        }
        bool waitForFrames()
        {
            QDeadlineTimer deadline(10000);
            while (!deadline.hasExpired()) {
                if (status().value(QStringLiteral("video")).toObject().value(QStringLiteral("frames")).toInteger() > 0)
                    return true;
                QTest::qWait(100);
            }
            return false;
        }
    };

    static int mediaRow(app::OperatorController &controller, const QString &title)
    {
        auto *model = qobject_cast<app::RowModel *>(controller.media());
        for (int row = 0; row < model->count(); ++row)
            if (model->get(row).value(QStringLiteral("title")).toString() == title)
                return row;
        return -1;
    }

    static int bibleRow(app::OperatorController &controller)
    {
        auto *plan = qobject_cast<app::RowModel *>(controller.plan());
        for (int r = 0; r < plan->count(); ++r)
            if (plan->get(r).value("kind").toString() == QLatin1String("BIBLE"))
                return r;
        return -1;
    }

    // What the output shows at the top left (never covered by the moving
    // box or the words): green or orange motion, the picture, or black.
    enum class Shows { Black, Green, Orange, Bars };
    static Shows seen(const QImage &frame)
    {
        const QColor corner = frame.pixelColor(int(frame.width() * 0.03), int(frame.height() * 0.05));
        if (near(corner, kGreen))
            return Shows::Green;
        if (near(corner, kOrange))
            return Shows::Orange;
        const QColor left = frame.pixelColor(int(frame.width() * 0.05), int(frame.height() * 0.3));
        if (near(left, kBarsLeft))
            return Shows::Bars;
        return Shows::Black;
    }
    static const char *name(Shows s)
    {
        switch (s) {
        case Shows::Black: return "nothing";
        case Shows::Green: return "green video";
        case Shows::Orange: return "orange video";
        case Shows::Bars: return "picture";
        }
        return "";
    }

    // The output, after what the operator did, shows `want`; videos move,
    // the picture and black stand still.
    bool outputShows(Output &out, Shows want, QString *why)
    {
        QDeadlineTimer deadline(8000);
        Shows got = Shows::Black;
        while (!deadline.hasExpired()) {
            got = seen(out.grab());
            if (got == want)
                break;
            QTest::qWait(100);
        }
        if (got != want) {
            *why = QStringLiteral("wanted %1, the output shows %2").arg(name(want), name(got));
            return false;
        }
        const bool video = want == Shows::Green || want == Shows::Orange;
        // The slide's words may still be fading in (Fade is the default).
        QTest::qWait(700);
        // Only the top right and bottom right corners are checked for
        // movement: the box crosses the middle of the picture.
        const int moved = out.changes(8, 90, {0, 0.3, 1, 0.4});
        if (video && moved < 2) {
            *why = QStringLiteral("%1 on the output does not move (%2 of 8 frames changed)").arg(name(want)).arg(moved);
            return false;
        }
        if (!video && moved > 0) {
            *why = QStringLiteral("%1 on the output moves (%2 of 8 frames changed)").arg(name(want)).arg(moved);
            return false;
        }
        return true;
    }

private slots:
    void initTestCase()
    {
        // Video is drawn by Qt RHI only (not by the software renderer).
        QString why;
        if (!lumen::test::gpuRendererAvailable(&why))
            QSKIP(qPrintable(why));
    }

    // Each kind of video file decodes and moves as the motion background;
    // a portrait video is fitted (black bars at the sides) on the Media layer.
    void eachFileKindMoves_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<bool>("portrait");
        QTest::newRow("H.264 1080p mp4") << MEDIA("h264-1080p.mp4") << false;
        QTest::newRow("H.264 1440p mp4") << MEDIA("h264-1440p.mp4") << false;
        QTest::newRow("H.264 360p mp4") << MEDIA("clip-360p-h264.mp4") << false;
        QTest::newRow("HEVC 720p mp4") << MEDIA("hevc-720p.mp4") << false;
        QTest::newRow("H.264 720p mov") << MEDIA("clip-720p.mov") << false;
        QTest::newRow("VP9 1080p webm") << MEDIA("loop-1080p-vp9.webm") << false;
        QTest::newRow("with audio") << MEDIA("with-audio.mp4") << false;
        QTest::newRow("portrait 1080x1920") << MEDIA("portrait-1080x1920.mp4") << true;
    }
    void eachFileKindMoves()
    {
        QFETCH(QString, file);
        QFETCH(bool, portrait);
        Output out;
        QString error;
        QVERIFY2(out.start(&error), qPrintable(error));
        Scene scene;
        scene.sequence = 1;
        scene.layer(portrait ? Layer::Media : Layer::Background).content = Content::video(file, true, 0.0);
        if (portrait)
            scene.layer(Layer::Background).content = Content::fill(Qt::black);
        QVERIFY(out.send(scene));
        if (!out.waitForFrames()) {
            // A codec this machine cannot decode is not a failure of Lumen.
            const QJsonArray errors = out.status().value(QStringLiteral("videoErrors")).toArray();
            if (!errors.isEmpty() && file.contains(QLatin1String("hevc")))
                QSKIP(qPrintable(QStringLiteral("no HEVC decoder here: ") + errors.first().toObject().value("message").toString()));
            QFAIL(qPrintable(QStringLiteral("no frames were shown for %1: %2").arg(file, QString::fromUtf8(QJsonDocument(errors).toJson(QJsonDocument::Compact)))));
        }
        // A busy machine (software decode of 1080p in parallel with other
        // tests) may need a second or third round.
        int moved = 0, rounds = 0;
        while (moved < 4 && rounds < 3) {
            moved += out.changes(10, 100);
            ++rounds;
        }
        QVERIFY2(moved >= 4, qPrintable(QStringLiteral("%1: only %2 of %3 grabs differed from the one before").arg(file).arg(moved).arg(rounds * 10)));
        if (portrait) {
            const QImage frame = out.grab();
            QVERIFY(frame.width() > frame.height());
            const QColor edge = frame.pixelColor(int(frame.width() * 0.02), frame.height() / 2);
            QVERIFY2(edge.red() < 12 && edge.green() < 12 && edge.blue() < 12, "the portrait video is not fitted: no black bar at the side");
            // And the picture in the middle is the video's (its dark blue).
            QVERIFY(near(frame.pixelColor(frame.width() / 2, int(frame.height() * 0.05)), QColor(0x20, 0x30, 0x60), 60));
        }
    }

    // Loop: no black frame when it goes round. colours-2s.mp4 is four
    // colours of half a second each; every grab, for several rounds, has one
    // of them.
    void loopHasNoBlackFrameAtTheJoin()
    {
        Output out;
        QString error;
        QVERIFY2(out.start(&error), qPrintable(error));
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Background).content = Content::video(MEDIA("colours-2s.mp4"), true, 0.0);
        QVERIFY(out.send(scene));
        QVERIFY(out.waitForFrames());
        const QColor colours[] = {QColor(Qt::red), QColor(0, 0x80, 0), QColor(Qt::blue), QColor(Qt::yellow), QColor(0, 0xFF, 0), QColor(0xFF, 0xFF, 0)};
        QElapsedTimer timer;
        timer.start();
        int frames = 0, black = 0;
        QSet<int> seenColours;
        while (timer.elapsed() < 7000) {
            const QImage frame = out.grab();
            const QColor c = frame.pixelColor(frame.width() / 2, frame.height() / 2);
            ++frames;
            bool known = false;
            for (int i = 0; i < 6; ++i) {
                if (near(c, colours[i], 120)) {
                    known = true;
                    seenColours.insert(i % 4);
                    break;
                }
            }
            if (!known || (c.red() < 40 && c.green() < 40 && c.blue() < 40)) {
                ++black;
                qWarning("not a video colour at %lld ms: %s", timer.elapsed(), qPrintable(c.name()));
            }
        }
        QVERIFY2(frames >= 15, qPrintable(QString::number(frames)));
        QCOMPARE(black, 0);
        QVERIFY2(seenColours.size() >= 3, "the loop did not run through its colours");
        QVERIFY(out.status().value(QStringLiteral("video")).toObject().value(QStringLiteral("loops")).toInteger() >= 2);
    }

    // Play once stops on the last frame and stays; Start and End trim.
    void playOnceStopsOnTheLastFrameAndTrimIsKept()
    {
        Output out;
        QString error;
        QVERIFY2(out.start(&error), qPrintable(error));
        auto colourNow = [&] {
            const QImage frame = out.grab();
            return frame.pixelColor(frame.width() / 2, frame.height() / 2);
        };
        Scene scene;
        scene.layer(Layer::Background).content = Content::fill(Qt::black);
        // Play once: red, green, blue, yellow, then it stays yellow.
        scene.sequence = 1;
        scene.layer(Layer::Media).content = Content::video(MEDIA("colours-2s.mp4"), false, 0.0);
        QVERIFY(out.send(scene));
        QVERIFY(out.waitForFrames());
        QTRY_VERIFY_WITH_TIMEOUT(near(colourNow(), QColor(Qt::yellow), 90), 6000);
        QTest::qWait(1500);
        const QColor after = colourNow();
        QVERIFY2(near(after, QColor(Qt::yellow), 90), qPrintable(QStringLiteral("Play once did not stay on the last frame: ") + after.name()));

        // Start 0.6 s, End 1.4 s: only green and blue are ever seen; it
        // stops on the last frame of the part (blue).
        Content trimmed = Content::video(MEDIA("colours-2s.mp4"), false, 0.0);
        trimmed.trimInMs = 600;
        trimmed.trimOutMs = 1400;
        scene.sequence = 2;
        scene.layer(Layer::Media).content = trimmed;
        QVERIFY(out.send(scene));
        QVERIFY(out.presented(2));
        QElapsedTimer timer;
        timer.start();
        bool sawGreen = false;
        while (timer.elapsed() < 3500) {
            const QColor c = colourNow();
            const bool yellow = near(c, QColor(Qt::yellow), 150);
            // The old video's last picture stays until the new one's first.
            if (!sawGreen && yellow)
                continue;
            QVERIFY2(!near(c, QColor(Qt::red), 150) && !yellow,
                     qPrintable(QStringLiteral("outside the trimmed part: %1 at %2 ms").arg(c.name()).arg(timer.elapsed())));
            sawGreen = sawGreen || near(c, QColor(0, 0x80, 0), 100);
        }
        QVERIFY2(sawGreen, "the trimmed part did not start at its Start point");
        QVERIFY(near(colourNow(), QColor(Qt::blue), 120));
    }

    // Background switching on the output, driven by the operator window.
    void backgroundSwitching()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        Output out;
        QVERIFY2(out.start(&error), qPrintable(error));
        OutputBridge bridge(ui.show, *out.link);
        QVERIFY(bridge.attach().ok());

        ui.controller->importMedia({QUrl::fromLocalFile(MEDIA("bg-green.mp4")), QUrl::fromLocalFile(MEDIA("bg-orange.mp4")),
                                    QUrl::fromLocalFile(MEDIA("bars-720p.png"))});
        const int green = mediaRow(*ui.controller, QStringLiteral("bg-green"));
        const int orange = mediaRow(*ui.controller, QStringLiteral("bg-orange"));
        const int bars = mediaRow(*ui.controller, QStringLiteral("bars-720p"));
        QVERIFY(green >= 0 && orange >= 0 && bars >= 0);
        const int bible = bibleRow(*ui.controller);
        QVERIFY(bible >= 0);
        QString why;

        // picked from Media: video, video, picture, video, none.
        ui.controller->selectItem(2); // Amazing Grace
        QVERIFY(ui.controller->goLive(0));
        QVERIFY(ui.controller->useAsBackground(green));
        QVERIFY2(outputShows(out, Shows::Green, &why), qPrintable(why));
        QVERIFY(ui.controller->useAsBackground(orange)); // video to video
        QVERIFY2(outputShows(out, Shows::Orange, &why), qPrintable(why));
        QVERIFY(ui.controller->useAsBackground(bars)); // video to picture
        QVERIFY2(outputShows(out, Shows::Bars, &why), qPrintable(why));
        QVERIFY(ui.controller->useAsBackground(green)); // picture to video
        QVERIFY2(outputShows(out, Shows::Green, &why), qPrintable(why));
        ui.controller->clearLayer(QStringLiteral("background")); // video to none
        QVERIFY2(outputShows(out, Shows::Black, &why), qPrintable(why));

        // For all songs / all scriptures: song, scripture, song.
        QVERIFY(ui.controller->useForAllSongs(green));
        QVERIFY(ui.controller->useForAllScriptures(orange));
        ui.controller->selectItem(2);
        QVERIFY(ui.controller->goLive(0));
        QVERIFY2(outputShows(out, Shows::Green, &why), qPrintable(QStringLiteral("song: ") + why));
        ui.controller->selectItem(bible);
        QVERIFY(ui.controller->goLive(0));
        QVERIFY2(outputShows(out, Shows::Orange, &why), qPrintable(QStringLiteral("scripture: ") + why));
        ui.controller->selectItem(3);
        QVERIFY(ui.controller->goLive(0));
        QVERIFY2(outputShows(out, Shows::Green, &why), qPrintable(QStringLiteral("song again: ") + why));

        // A song's own background beats the theme's; the next song brings the theme's.
        ui.controller->selectItem(2);
        QVERIFY(ui.controller->setItemBackground(bars));
        QVERIFY(ui.controller->goLive(0));
        QVERIFY2(outputShows(out, Shows::Bars, &why), qPrintable(QStringLiteral("own picture: ") + why));
        ui.controller->selectItem(3);
        QVERIFY(ui.controller->goLive(0));
        QVERIFY2(outputShows(out, Shows::Green, &why), qPrintable(QStringLiteral("next song: ") + why));
        ui.controller->selectItem(2);
        QVERIFY(ui.controller->setItemBackground(orange)); // video, own
        QVERIFY(ui.controller->goLive(0));
        QVERIFY2(outputShows(out, Shows::Orange, &why), qPrintable(QStringLiteral("own video: ") + why));
        QVERIFY(ui.controller->clearItemBackground());

        // A background picked from Media lasts while the item is up; the
        // next item brings its theme's (and a scripture, its own).
        ui.controller->selectItem(3);
        QVERIFY(ui.controller->goLive(0));
        QVERIFY(ui.controller->useAsBackground(bars));
        QVERIFY2(outputShows(out, Shows::Bars, &why), qPrintable(QStringLiteral("picked: ") + why));
        ui.controller->selectItem(2);
        QVERIFY(ui.controller->goLive(0));
        QVERIFY2(outputShows(out, Shows::Green, &why), qPrintable(QStringLiteral("after the picked one: ") + why));
        QVERIFY(ui.controller->useAsBackground(bars));
        ui.controller->selectItem(bible);
        QVERIFY(ui.controller->goLive(0));
        QVERIFY2(outputShows(out, Shows::Orange, &why), qPrintable(QStringLiteral("scripture after picked: ") + why));

        // video to none: a theme without a background after a video.
        QVERIFY(ui.controller->clearBackgroundForAll(QStringLiteral("song")));
        ui.controller->selectItem(3);
        QVERIFY(ui.controller->goLive(0));
        QVERIFY2(outputShows(out, Shows::Black, &why), qPrintable(QStringLiteral("video to none: ") + why));
        QVERIFY(ui.controller->useAsBackground(green));
        QVERIFY2(outputShows(out, Shows::Green, &why), qPrintable(why));
        ui.controller->selectItem(2);
        QVERIFY(ui.controller->goLive(0));
        // A picked background stays behind an item with none of its own.
        QVERIFY2(outputShows(out, Shows::Green, &why), qPrintable(QStringLiteral("none after a picked video: ") + why));
    }

    // An animated GIF moves as a corner picture and as the background, on
    // the output.
    void gifMovesOnTheOutput()
    {
        Output out;
        QString error;
        QVERIFY2(out.start(&error), qPrintable(error));
        const QString gif = QUrl::fromLocalFile(MEDIA("moving.gif")).toString();
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Background).content = Content::fill(QColor(0x80, 0x20, 0x20));
        scene.layer(Layer::Props).content = Content::propContent(QJsonObject{
            {"bug", QJsonObject{{"id", "b"}, {"image", gif}, {"corner", "topLeft"}, {"size", "l"}}}});
        QVERIFY(out.send(scene));
        QVERIFY(out.presented(1));
        QTest::qWait(500);
        QVERIFY2(out.changes(12, 90, {0, 0, 0.3, 0.3}, 0.3) >= 3, "the corner GIF does not move");

        // As the background (full screen).
        scene.sequence = 2;
        scene.layer(Layer::Props).content = Content::empty();
        scene.layer(Layer::Background).content = Content::image(MEDIA("moving.gif"));
        QVERIFY(out.send(scene));
        QVERIFY(out.presented(2));
        QTest::qWait(500);
        QVERIFY2(out.changes(12, 90, {0, 0, 1, 1}, 0.3) >= 3, "the GIF as the background does not move");
    }

    // The operator's Live frame: a GIF as a corner picture or background
    // moves; the video plays with "Video here" on and is a still with it off.
    void liveFrameMoves()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->importMedia({QUrl::fromLocalFile(MEDIA("moving.gif")), QUrl::fromLocalFile(MEDIA("bg-green.mp4"))});
        const int gif = mediaRow(*ui.controller, QStringLiteral("moving"));
        const int video = mediaRow(*ui.controller, QStringLiteral("bg-green"));
        QVERIFY(gif >= 0 && video >= 0);
        ui.controller->selectItem(2);
        QVERIFY(ui.controller->goLive(0));
        auto moves = [&](int count, int interval) {
            int moved = 0;
            QImage before = reduced(liveFramePicture(ui));
            for (int i = 0; i < count; ++i) {
                QTest::qWait(interval);
                const QImage now = reduced(liveFramePicture(ui));
                if (difference(before, now) > 0.3)
                    ++moved;
                before = now;
            }
            return moved;
        };
        QVERIFY(!liveFramePicture(ui).isNull());

        // GIF as the background.
        QVERIFY(ui.controller->useAsBackground(gif));
        ui.settle();
        QTest::qWait(500);
        QVERIFY2(moves(14, 90) >= 3, "the GIF background does not move in the Live frame");

        // Video, with and without "Video here".
        QVERIFY(ui.controller->useAsBackground(video));
        ui.controller->setLiveVideoPreview(true);
        ui.settle();
        QTest::qWait(800);
        QVERIFY2(moves(14, 90) >= 3, "the video does not play in the Live frame with Video here on");
        ui.controller->setLiveVideoPreview(false);
        ui.settle();
        QTest::qWait(800);
        QCOMPARE(moves(10, 90), 0); // a still
        ui.controller->setLiveVideoPreview(true);
        ui.settle();
        QTest::qWait(800);
        QVERIFY2(moves(14, 90) >= 3, "the video does not play again with Video here back on");

        // A GIF as a corner picture (a prop).
        QVERIFY(ui.controller->useAsBackground(video));
        ui.controller->setLiveVideoPreview(false); // only the GIF can move
        ui.show.setContent(Layer::Props, Content::propContent(QJsonObject{
            {"bug", QJsonObject{{"id", "b"}, {"image", QUrl::fromLocalFile(MEDIA("moving.gif")).toString()},
                                {"corner", "topLeft"}, {"size", "l"}}}}));
        ui.settle();
        QTest::qWait(800);
        QVERIFY2(moves(14, 90) >= 3, "the corner GIF does not move in the Live frame");
    }

    // A missing or broken video: a clear message, and the output keeps
    // updating (words, other layers).
    void brokenVideoDoesNotFreezeTheOutput()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        Output out;
        QVERIFY2(out.start(&error), qPrintable(error));
        QTemporaryDir dir;
        const QString corrupt = dir.filePath(QStringLiteral("corrupt.mp4"));
        QFile file(corrupt);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(4096, '\x17'));
        file.close();
        const QString missing = dir.filePath(QStringLiteral("gone.mp4"));

        for (const QString &path : {corrupt, missing}) {
            Scene scene;
            scene.sequence = out.sequence += 100;
            scene.layer(Layer::Background).content = Content::video(path, true, 0.0);
            scene.layer(Layer::Slide).content = Content::textContent(QStringLiteral("First"));
            QVERIFY(out.send(scene));
            QVERIFY(out.presented(scene.sequence));
            QJsonArray errors;
            QDeadlineTimer deadline(8000);
            while (errors.isEmpty() && !deadline.hasExpired()) {
                errors = out.status().value(QStringLiteral("videoErrors")).toArray();
                QTest::qWait(100);
            }
            QVERIFY2(!errors.isEmpty(), qPrintable(path + ": no error reported"));
            QCOMPARE(errors.first().toObject().value("path").toString(), path);
            QVERIFY(!errors.first().toObject().value("message").toString().isEmpty());
            // The operator sees it too.
            ui.show.setContent(Layer::Background, Content::video(path, true, 0.0));
            ui.controller->setOutputStatus(out.status());
            const QString problem = ui.controller->liveProblem();
            QVERIFY2(problem.contains(QFileInfo(path).fileName()) && problem.contains(QLatin1String("cannot be played")), qPrintable(problem));

            // The output still changes: a full-screen colour over the broken
            // video, then another.
            for (const QColor &colour : {QColor(0x30, 0x90, 0x30), QColor(0x90, 0x30, 0x30)}) {
                scene.sequence += 1;
                scene.layer(Layer::Media).content = Content::fill(colour);
                QVERIFY(out.send(scene));
                QVERIFY2(out.presented(scene.sequence), "the output stopped updating after a broken video");
                QTRY_VERIFY_WITH_TIMEOUT(near(out.grab().pixelColor(30, 30), colour, 30), 5000);
            }
        }
    }

    // A shortened soak: the background video loops for a minute, frames keep
    // advancing and the renderer's memory does not grow without end. Label:
    // soak (exclude from quick runs with `ctest -LE soak`).
    void backgroundLoopSoak()
    {
#ifndef Q_OS_LINUX
        QSKIP("reads the renderer's memory from /proc");
#else
        if (qEnvironmentVariableIntValue("LUMEN_VIDEO_SOAK") != 1)
            QSKIP("a minute long: run as tst_video_output_soak (ctest -L soak)");
        const int seconds = qEnvironmentVariableIntValue("LUMEN_VIDEO_SOAK_SECONDS") > 0
                                ? qEnvironmentVariableIntValue("LUMEN_VIDEO_SOAK_SECONDS") : 60;
        Output out;
        QString error;
        QVERIFY2(out.start(&error), qPrintable(error));
        // The renderer's process: the one whose command line has our server name.
        qint64 pid = 0;
        for (const QFileInfo &entry : QDir(QStringLiteral("/proc")).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            bool ok = false;
            const qint64 candidate = entry.fileName().toLongLong(&ok);
            QFile cmd(entry.filePath() + QStringLiteral("/cmdline"));
            if (ok && cmd.open(QIODevice::ReadOnly) && cmd.readAll().contains(out.serverName.toUtf8()) && candidate != QCoreApplication::applicationPid())
                pid = candidate;
        }
        QVERIFY2(pid > 0, "could not find the renderer process");
        auto residentKb = [pid] {
            QFile status(QStringLiteral("/proc/%1/status").arg(pid));
            if (!status.open(QIODevice::ReadOnly))
                return qint64(-1);
            for (const QByteArray &line : status.readAll().split('\n'))
                if (line.startsWith("VmRSS:"))
                    return line.mid(6).trimmed().split(' ').first().toLongLong();
            return qint64(-1);
        };

        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Background).content = Content::video(MEDIA("loop-1080p-vp9.webm"), true, 0.0);
        QVERIFY(out.send(scene));
        QVERIFY(out.waitForFrames());
        QTest::qWait(8000); // warm up: buffers settle
        const qint64 start = residentKb();
        QVERIFY(start > 0);
        qint64 frames = out.status().value(QStringLiteral("video")).toObject().value(QStringLiteral("frames")).toInteger();
        qint64 peak = start;
        QElapsedTimer timer;
        timer.start();
        int stuck = 0;
        while (timer.elapsed() < seconds * 1000) {
            QTest::qWait(5000);
            const QJsonObject video = out.status().value(QStringLiteral("video")).toObject();
            const qint64 now = video.value(QStringLiteral("frames")).toInteger();
            QVERIFY2(now > frames, qPrintable(QStringLiteral("frames stopped advancing at %1 s (%2)").arg(timer.elapsed() / 1000).arg(now)));
            frames = now;
            peak = qMax(peak, residentKb());
            if (out.changes(3, 150) == 0)
                ++stuck;
        }
        QVERIFY2(stuck <= 1, qPrintable(QStringLiteral("the output stood still %1 times").arg(stuck)));
        QVERIFY2(out.status().value(QStringLiteral("video")).toObject().value(QStringLiteral("loops")).toInteger() >= seconds / 10 - 1, "it did not loop");
        qInfo("renderer memory: %lld kB at the start, peak %lld kB", start, peak);
        QVERIFY2(peak - start < 200 * 1024, qPrintable(QStringLiteral("memory grew by %1 MB").arg((peak - start) / 1024)));
#endif
    }
};

QTEST_MAIN(TestVideoOutput)
#include "tst_video_output.moc"
