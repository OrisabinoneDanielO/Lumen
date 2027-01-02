#include "medialibrary.h"
#include "operatorharness.h"

#include "lumen/core/data/repository.h"

#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace lumen;
using namespace lumen::core;
using namespace lumen::core::data;
using namespace lumen::core::show;
using lumen::test::OperatorHarness;

// Media (batch 9): importing videos and pictures, showing them as slides,
// motion backgrounds, preloading the next video, and the Media tab.
class TestMedia : public QObject
{
    Q_OBJECT

private:
    static QString media(const char *name) { return QStringLiteral(LUMEN_MEDIA_DIR "/") + QLatin1String(name); }
    // The file Lumen plays for a test file: its own copy (same name).
    static bool isMedia(const QString &path, const char *name)
    {
        return path == media(name) || QFileInfo(path).fileName() == QLatin1String(name);
    }

    static std::unique_ptr<Database> emptyLibrary()
    {
        return std::move(Database::open(Database::inMemory())).value();
    }

    // Finds a media row by title in the controller's media model.
    static int mediaRow(app::OperatorController &controller, const QString &title)
    {
        auto *model = qobject_cast<app::RowModel *>(controller.media());
        for (int row = 0; row < model->count(); ++row) {
            if (model->get(row).value(QStringLiteral("title")).toString() == title)
                return row;
        }
        return -1;
    }

    // The Layers panel's text for one layer.
    static QString layerValue(app::OperatorController &controller, const QString &name)
    {
        for (const QVariant &row : controller.layers()) {
            if (row.toMap().value(QStringLiteral("name")).toString() == name)
                return row.toMap().value(QStringLiteral("value")).toString();
        }
        return {};
    }

    // The Media tab's "⋯", where the bar does not fit on one line.
    static void openMediaMore(OperatorHarness &h)
    {
        QQuickItem *more = h.item(QStringLiteral("mediaMoreButton"));
        if (more && more->isVisible())
            QVERIFY(h.click(QStringLiteral("mediaMoreButton")));
        h.settle();
    }

private slots:
    // Remembered settings (network camera addresses) need a name to be kept
    // under: on Windows QSettings keeps nothing without one. Its own, so a
    // real Lumen's settings are never touched.
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_media"));
        QSettings().remove(QStringLiteral("camera"));
    }

    void importReadsLengthAndMakesThumbnails()
    {
        auto db = emptyLibrary();
        QTemporaryDir thumbnails;
        app::MediaLibrary library(*db, thumbnails.path());
        const auto report = library.importFiles({media("loop-1080p-vp9.webm"), media("clip-360p-h264.mp4"),
                                                 media("bars-720p.png")});
        QVERIFY2(report.imported == 3, qPrintable(report.messages.join(u'\n')));
        QCOMPARE(report.summary(), QStringLiteral("3 imported"));

        const auto rows = library.list();
        QVERIFY(rows.ok());
        QCOMPARE(rows.value().size(), std::size_t(3));
        for (const app::MediaRow &row : rows.value()) {
            QVERIFY2(QFile::exists(row.thumbnail), qPrintable(row.title));
            const QImage thumb(row.thumbnail);
            QVERIFY(thumb.width() <= 320 && thumb.height() <= 180);
            QVERIFY(!thumb.isNull());
            if (row.title == QLatin1String("loop-1080p-vp9")) {
                QCOMPARE(row.kind, QStringLiteral("video"));
                QVERIFY2(std::abs(row.durationMs - 10000) < 200, qPrintable(QString::number(row.durationMs)));
                QVERIFY(row.loop); // short: a motion loop
                QCOMPARE(thumb.width(), 320);
            } else if (row.title == QLatin1String("clip-360p-h264")) {
                QCOMPARE(row.kind, QStringLiteral("video"));
                QVERIFY(std::abs(row.durationMs - 3000) < 200);
            } else {
                QCOMPARE(row.title, QStringLiteral("bars-720p"));
                QCOMPARE(row.kind, QStringLiteral("image"));
                QCOMPARE(row.durationMs, qint64(0));
                QVERIFY(!row.loop);
            }
        }
        // Each is a media presentation with one slide, ready for a plan.
        const auto presentations = Repository<Presentation>(*db).list();
        QCOMPARE(presentations.value().size(), std::size_t(3));
        for (const Presentation &p : presentations.value())
            QCOMPARE(p.kind, PresentationKind::Media);
    }

    // Lumen keeps its own copy of what it imports: a picture deleted from where
    // it came from still shows (a real report: a song's background went black
    // after the screenshot it used was deleted). Older media is copied once,
    // and song and theme backgrounds follow the copies.
    void importedFilesAreKeptByLumen()
    {
        auto db = emptyLibrary();
        QTemporaryDir folder;
        const QString original = folder.filePath(QStringLiteral("Screenshot From 2026-11-28 11-56-06.png"));
        QVERIFY(QFile::copy(media("bars-720p.png"), original));
        app::MediaLibrary library(*db, folder.filePath(QStringLiteral("thumbs")));
        QCOMPARE(library.importFiles({original}).imported, 1);
        auto assets = Repository<MediaAsset>(*db).list().value();
        QCOMPARE(int(assets.size()), 1);
        QVERIFY2(assets.front().filePath.startsWith(library.files() + u'/'), qPrintable(assets.front().filePath));
        QVERIFY(QFile::remove(original));
        QVERIFY(QFileInfo::exists(assets.front().filePath)); // the copy stays

        // Media from before: copied once, backgrounds repointed.
        const QString older = folder.filePath(QStringLiteral("older.png"));
        QVERIFY(QFile::copy(media("bars-720p.png"), older));
        MediaAsset asset = assets.front();
        asset.filePath = older;
        QVERIFY(Repository<MediaAsset>(*db).update(asset).ok());
        const Library lib = Repository<Library>(*db).list().value().front();
        auto song = Repository<Presentation>(*db).create(
            {.libraryId = lib.id, .kind = PresentationKind::Song, .title = "S", .metadata = {{"background", QJsonObject{{"image", older}}}}});
        QVERIFY(song.ok());
        QCOMPARE(library.keepCopiesOfOlderMedia(), 1);
        const QString kept = Repository<MediaAsset>(*db).get(asset.id).value().filePath;
        QVERIFY(kept.startsWith(library.files() + u'/'));
        QCOMPARE(Repository<Presentation>(*db).get(song.value().id).value().metadata.value("background").toObject().value("image").toString(), kept);
        QCOMPARE(library.keepCopiesOfOlderMedia(), 0); // nothing left to copy
    }

    void duplicatesAndBadFilesAreReported()
    {
        auto db = emptyLibrary();
        QTemporaryDir folder;
        app::MediaLibrary library(*db, folder.filePath(QStringLiteral("thumbs")));
        QCOMPARE(library.importFiles({media("bars-720p.png")}).imported, 1);

        // The same picture under another name is still the same file.
        const QString copy = folder.filePath(QStringLiteral("copy.png"));
        QVERIFY(QFile::copy(media("bars-720p.png"), copy));
        QFile junk(folder.filePath(QStringLiteral("broken.mp4")));
        QVERIFY(junk.open(QIODevice::WriteOnly));
        junk.write(QByteArray(4096, 'x'));
        junk.close();
        QFile text(folder.filePath(QStringLiteral("notes.txt")));
        QVERIFY(text.open(QIODevice::WriteOnly));
        text.write("hello");
        text.close();

        const auto report = library.importFiles({copy, junk.fileName(), text.fileName(),
                                                 folder.filePath(QStringLiteral("missing.png"))});
        QCOMPARE(report.imported, 0);
        QCOMPARE(report.skipped, 1);
        QCOMPARE(report.failed, 3);
        QCOMPARE(report.summary(), QStringLiteral("0 imported, 1 skipped, 3 failed"));
        QVERIFY(report.messages.join(u'\n').contains(QStringLiteral("copy.png: already in the library")));
        QVERIFY(report.messages.join(u'\n').contains(QStringLiteral("broken.mp4: the video could not be read")));
        QCOMPARE(library.list().value().size(), std::size_t(1));
    }

    void videoGoesLiveOnTheMediaLayer()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        QVERIFY(h.controller->mediaAvailable());
        QCOMPARE(h.controller->importMedia({QUrl::fromLocalFile(media("clip-360p-h264.mp4")),
                                            QUrl::fromLocalFile(media("bars-720p.png"))}),
                 QStringLiteral("2 imported"));

        QSignalSpy preload(h.controller.get(), &app::OperatorController::previewVideoChanged);
        const int clip = mediaRow(*h.controller, QStringLiteral("clip-360p-h264"));
        QVERIFY(h.controller->showMedia(clip));
        QCOMPARE(h.controller->selectedMedia(), clip);
        // In Preview, so the renderer is asked to open it ahead of time.
        QCOMPARE(preload.count(), 1);
        QVERIFY2(isMedia(preload.at(0).at(0).toString(), "clip-360p-h264.mp4"), qPrintable(preload.at(0).at(0).toString()));
        QVERIFY2(isMedia(h.controller->previewVideo(), "clip-360p-h264.mp4"), qPrintable(h.controller->previewVideo()));
        QVERIFY(h.controller->previewPoster().isLocalFile());

        // A song is live first; the video replaces its text.
        h.controller->goLive(0);
        QCOMPARE(h.show.scene().layer(Layer::Media).content.kind, Content::Kind::Video);
        const Content video = h.show.scene().layer(Layer::Media).content;
        QVERIFY2(isMedia(video.videoPath, "clip-360p-h264.mp4"), qPrintable(video.videoPath));
        QVERIFY(!video.loop);
        QCOMPARE(video.volume, 1.0);
        QVERIFY(h.show.scene().layer(Layer::Slide).content.isEmpty());
        QVERIFY(h.controller->livePoster().isLocalFile());

        // Clear Slide also stops full-screen media.
        h.controller->clearLayer(QStringLiteral("slide"));
        QVERIFY(h.show.scene().layer(Layer::Media).content.isEmpty());

        // A picture goes live the same way.
        QVERIFY(h.controller->showMedia(mediaRow(*h.controller, QStringLiteral("bars-720p"))));
        h.controller->goLive(0);
        QCOMPARE(h.show.scene().layer(Layer::Media).content.kind, Content::Kind::Image);
        QVERIFY2(isMedia(h.show.scene().layer(Layer::Media).content.imagePath, "bars-720p.png"), qPrintable(h.show.scene().layer(Layer::Media).content.imagePath));

        // The next text slide takes the media off.
        QVERIFY(h.controller->addMediaToPlan(clip));
        h.controller->selectItem(0);
        h.controller->goLive(0);
        QVERIFY(h.show.scene().layer(Layer::Media).content.isEmpty());
        QVERIFY(!h.show.scene().layer(Layer::Slide).content.isEmpty());
    }

    void motionBackgroundStaysUnderThemedSlides()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("loop-1080p-vp9.webm"))});
        QVERIFY(h.controller->useAsBackground(0));
        const Content background = h.show.scene().layer(Layer::Background).content;
        QCOMPARE(background.kind, Content::Kind::Video);
        QVERIFY(background.loop);
        QCOMPARE(background.volume, 0.0); // motion loops are silent

        // Songs carry a theme background, but the operator's choice stays.
        h.controller->selectItem(0);
        h.controller->goLive(0);
        h.controller->goLive(1);
        QCOMPARE(h.show.scene().layer(Layer::Background).content, background);
        QVERIFY(!h.show.scene().layer(Layer::Slide).content.isEmpty());

        // After Clear Background the theme's background returns.
        h.controller->clearLayer(QStringLiteral("background"));
        h.controller->goLive(0);
        QVERIFY(h.show.scene().layer(Layer::Background).content.kind != Content::Kind::Video);
    }

    // Each video plays once and stops, or loops until cleared: the operator
    // chooses above the slides; it is kept with the video and a video that
    // is playing takes it at once.
    void videoPlaysOnceOrLoops()
    {
        test::OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("clip-360p-h264.mp4"))});
        const int clip = mediaRow(*h.controller, QStringLiteral("clip-360p-h264"));
        QVERIFY(h.controller->showMedia(clip));
        QVERIFY(h.controller->shownIsVideo());
        QVERIFY(!h.controller->shownVideoLoops()); // Play once by default
        h.settle();
        QVERIFY(h.item(QStringLiteral("videoOnce"))->isVisible());
        QVERIFY(h.controller->playMedia(clip));
        QCOMPARE(h.show.scene().layer(Layer::Media).content.kind, Content::Kind::Video);
        QVERIFY(!h.show.scene().layer(Layer::Media).content.loop);

        // While it plays: Loop applies at once, and is kept with the video.
        QVERIFY(h.click(QStringLiteral("videoLoop")));
        QVERIFY(h.controller->shownVideoLoops());
        QVERIFY(h.show.scene().layer(Layer::Media).content.loop);
        auto *cards = qobject_cast<app::RowModel *>(h.controller->media());
        const auto kept = Repository<Presentation>(h.database()).get(cards->get(clip).value("presentationId").toString());
        QVERIFY(kept.ok() && kept.value().metadata.value("videoLoop").toBool());
        QVERIFY(cards->get(clip).value("loop").toBool()); // the card says Loop
        // Play once again: from now on it stops at its end.
        QVERIFY(h.click(QStringLiteral("videoOnce")));
        QVERIFY(!h.show.scene().layer(Layer::Media).content.loop);
        QVERIFY(h.controller->playMedia(clip));
        QVERIFY(!h.show.scene().layer(Layer::Media).content.loop);

        // Not a video: no choice shown.
        h.controller->selectItem(2); // a song
        h.settle();
        QVERIFY(!h.controller->shownIsVideo());
        QVERIFY(!h.item(QStringLiteral("videoOnce"))->isVisible());
    }

    // Each picture and video: Fit, Fill or Stretch, chosen above the slides
    // and in the Media tab, kept with it, taken at once by what is on air
    // (full screen or as the background). Unset, full screen fits and a
    // background fills, as before.
    void pictureAndVideoSize()
    {
        test::OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("bars-720p.png")),
                                   QUrl::fromLocalFile(media("clip-360p-h264.mp4"))});
        const int bars = mediaRow(*h.controller, QStringLiteral("bars-720p"));
        const int clip = mediaRow(*h.controller, QStringLiteral("clip-360p-h264"));
        QVERIFY(h.controller->showMedia(bars));
        QCOMPARE(h.controller->shownMediaFit(), QStringLiteral("fit"));
        h.settle();
        QVERIFY(h.item(QStringLiteral("mediaSize"))->isVisible());
        QVERIFY(h.controller->playMedia(bars));
        QCOMPARE(h.show.scene().layer(Layer::Media).content.fit, QString()); // the layer's way: fit

        // Stretch while it is up: at once, and kept with the picture.
        QVERIFY(h.click(QStringLiteral("mediaSize-stretch")));
        QCOMPARE(h.controller->shownMediaFit(), QStringLiteral("stretch"));
        QCOMPARE(h.show.scene().layer(Layer::Media).content.fit, QStringLiteral("stretch"));
        auto *cards = qobject_cast<app::RowModel *>(h.controller->media());
        const QString id = cards->get(bars).value("presentationId").toString();
        auto kept = Repository<Presentation>(h.database()).get(id);
        QVERIFY(kept.ok());
        QCOMPARE(kept.value().metadata.value("mediaFit").toString(), QStringLiteral("stretch"));
        QCOMPARE(cards->get(bars).value("fit").toString(), QStringLiteral("stretch"));
        // Shown again later: still stretched.
        h.controller->clearLayer(QStringLiteral("media"));
        QVERIFY(h.controller->playMedia(bars));
        QCOMPARE(h.show.scene().layer(Layer::Media).content.fit, QStringLiteral("stretch"));

        // In the Media tab too; as a background it keeps the choice.
        QVERIFY(h.click(QStringLiteral("libraryTab-2")));
        h.settle();
        QVERIFY(h.item(QStringLiteral("mediaTabSize"))->isVisible());
        QVERIFY(h.click(QStringLiteral("mediaTabSize-fit")));
        QCOMPARE(h.controller->shownMediaFit(), QStringLiteral("fit"));
        h.controller->clearLayer(QStringLiteral("media"));
        QVERIFY(h.controller->useAsBackground(bars));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.fit, QStringLiteral("fit"));
        QVERIFY(h.click(QStringLiteral("mediaTabSize-fill")));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.fit, QStringLiteral("fill"));

        // A video: unset, a motion background fills (the layer's way) and
        // full screen fits; its choice goes with it.
        QVERIFY(h.controller->showMedia(clip));
        QCOMPARE(h.controller->shownMediaFit(), QStringLiteral("fit"));
        QVERIFY(h.controller->useAsBackground(clip));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.fit, QString());
        QVERIFY(h.click(QStringLiteral("mediaTabSize-stretch")));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.fit, QStringLiteral("stretch"));
        QVERIFY(h.controller->playMedia(clip));
        QCOMPARE(h.show.scene().layer(Layer::Media).content.kind, Content::Kind::Video);
        QCOMPARE(h.show.scene().layer(Layer::Media).content.fit, QStringLiteral("stretch"));

        // A song: no such choice.
        QVERIFY(h.click(QStringLiteral("libraryTab-0")));
        h.controller->selectItem(2);
        h.settle();
        QCOMPARE(h.controller->shownMediaFit(), QString());
        QVERIFY(!h.item(QStringLiteral("mediaSize"))->isVisible());
        h.controller->setShownMediaFit(QStringLiteral("fill")); // ignored
        QCOMPARE(h.controller->shownMediaFit(), QString());
    }

    void timesReadAndWritten()
    {
        using app::OperatorController;
        QCOMPARE(OperatorController::parseTime(QStringLiteral("1:05")), qint64(65000));
        QCOMPARE(OperatorController::parseTime(QStringLiteral("65")), qint64(65000));
        QCOMPARE(OperatorController::parseTime(QStringLiteral(" 0:02.5 ")), qint64(2500));
        QCOMPARE(OperatorController::parseTime(QString()), qint64(0));
        QCOMPARE(OperatorController::parseTime(QStringLiteral("1:75")), qint64(-1));
        QCOMPARE(OperatorController::parseTime(QStringLiteral("soon")), qint64(-1));
        QCOMPARE(OperatorController::formatTime(65000), QStringLiteral("1:05"));
        QCOMPARE(OperatorController::formatTime(0), QStringLiteral("0:00"));
    }

    // Start and end points are kept with the video and go live with it;
    // the Live column pauses, plays and jumps along the video on screen.
    void startEndAndTransport()
    {
        test::OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("loop-1080p-vp9.webm"))});
        const int clip = mediaRow(*h.controller, QStringLiteral("loop-1080p-vp9"));
        QVERIFY(h.controller->showMedia(clip));
        h.settle();
        QVERIFY(h.item(QStringLiteral("videoStart"))->isVisible());
        QCOMPARE(h.controller->shownVideoStart(), QStringLiteral("0:00"));
        QCOMPARE(h.controller->shownVideoEnd(), QString());

        // Typed in the boxes above the slides.
        QVERIFY(h.click(QStringLiteral("videoStart")));
        QTest::keyClick(h.window, Qt::Key_A, Qt::ControlModifier);
        for (const char c : QByteArrayLiteral("0:02"))
            QTest::keyClick(h.window, c);
        QTest::keyClick(h.window, Qt::Key_Return);
        QTRY_COMPARE(h.controller->shownVideoStart(), QStringLiteral("0:02"));
        QVERIFY(h.click(QStringLiteral("videoEnd")));
        for (const char c : QByteArrayLiteral("8"))
            QTest::keyClick(h.window, c);
        QTest::keyClick(h.window, Qt::Key_Return);
        QTRY_COMPARE(h.controller->shownVideoEnd(), QStringLiteral("0:08"));
        auto *cards = qobject_cast<app::RowModel *>(h.controller->media());
        const auto kept = Repository<Presentation>(h.database()).get(cards->get(clip).value("presentationId").toString());
        QVERIFY(kept.ok());
        QCOMPARE(kept.value().metadata.value("trimInMs").toInteger(), 2000);
        QCOMPARE(kept.value().metadata.value("trimOutMs").toInteger(), 8000);
        // An end before the start is refused, with a reason.
        QVERIFY(!h.controller->setShownVideoTrim(QStringLiteral("0:05"), QStringLiteral("0:03")));
        QCOMPARE(h.controller->shownVideoEnd(), QStringLiteral("0:08"));

        QVERIFY(h.controller->playMedia(clip));
        const Content live = h.show.scene().layer(Layer::Media).content;
        QCOMPARE(live.trimInMs, 2000);
        QCOMPARE(live.trimOutMs, 8000);

        // The output reports where it is: the Live column shows it.
        QVERIFY(!h.controller->liveVideo());
        h.controller->setOutputStatus({{"videoPosition", QJsonObject{{"path", live.videoPath}, {"positionMs", 3000},
                                                                     {"durationMs", 8000}, {"playing", true}}}});
        QVERIFY(h.controller->liveVideo());
        QCOMPARE(h.controller->liveVideoPositionMs(), 3000.0);
        h.settle();
        QTRY_VERIFY(h.item(QStringLiteral("videoTransport"))->isVisible());
        // LUMEN_SCREENSHOT_DIR: the Live column with the video's controls.
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
            QVERIFY(h.window->grabWindow().save(dir + QStringLiteral("/video-transport.png")));
        QSignalSpy control(h.controller.get(), &app::OperatorController::videoControlRequested);
        QVERIFY(h.click(QStringLiteral("videoPlayPause")));
        QCOMPARE(control.count(), 1);
        QCOMPARE(control.at(0).at(0).toString(), QStringLiteral("pause"));
        QVERIFY(!h.controller->liveVideoPlaying());
        // A click on the bar three quarters along jumps there.
        QQuickItem *bar = h.item(QStringLiteral("videoSeekBar"));
        QTest::mouseClick(h.window, Qt::LeftButton, {}, bar->mapToScene(QPointF(bar->width() * 0.75, bar->height() / 2)).toPoint());
        QCOMPARE(control.count(), 2);
        QCOMPARE(control.at(1).at(0).toString(), QStringLiteral("seek"));
        QVERIFY(qAbs(control.at(1).at(1).toLongLong() - 6000) < 200);

        // Cleared: no transport.
        h.controller->clearLayer(QStringLiteral("slide"));
        QVERIFY(!h.controller->liveVideo());
        h.settle();
        QTRY_VERIFY(!h.item(QStringLiteral("videoTransport"))->isVisible());
    }

    // A picture or a video as the Logo (F6), kept for next time.
    void pictureOrVideoAsLogo()
    {
        test::OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("bars-720p.png")), QUrl::fromLocalFile(media("loop-1080p-vp9.webm"))});
        QSignalSpy kept(h.controller.get(), &app::OperatorController::logoMediaChanged);
        QVERIFY(h.controller->useAsLogo(mediaRow(*h.controller, QStringLiteral("bars-720p"))));
        QCOMPARE(h.show.scene().logoContent.kind, Content::Kind::Image);
        QVERIFY2(isMedia(h.show.scene().logoContent.imagePath, "bars-720p.png"), qPrintable(h.show.scene().logoContent.imagePath));
        QCOMPARE(kept.count(), 1);
        QVERIFY2(isMedia(kept.at(0).at(0).toString(), "bars-720p.png"), qPrintable(kept.at(0).at(0).toString()));
        QVERIFY(h.controller->useAsLogo(mediaRow(*h.controller, QStringLiteral("loop-1080p-vp9"))));
        const Content logo = h.show.scene().logoContent;
        QCOMPARE(logo.kind, Content::Kind::Video);
        QVERIFY(logo.loop);
        QCOMPARE(logo.volume, 0.0); // silent
        h.settle();
        QVERIFY(h.item(QStringLiteral("resetLogo")) != nullptr);
        h.controller->resetLogo();
        QCOMPARE(h.show.scene().logoContent, core::show::Scene{}.logoContent);
        QVERIFY(kept.last().at(0).toString().isEmpty());
        // A kept logo whose file has gone: Lumen's own.
        h.controller->setLogoMedia(QStringLiteral("/no/such/logo.png"));
        QCOMPARE(h.show.scene().logoContent, core::show::Scene{}.logoContent);
    }

    // Media taken out of the library: off the screen and out of its plan;
    // the file stays on disk, the thumbnail goes. Remove asks first.
    void removingMedia()
    {
        test::OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("clip-360p-h264.mp4")), QUrl::fromLocalFile(media("bars-720p.png"))});
        const int clip = mediaRow(*h.controller, QStringLiteral("clip-360p-h264"));
        const int before = h.controller->media()->property("count").toInt();
        const int planBefore = h.controller->plan()->property("count").toInt();
        QVERIFY(h.controller->addMediaToPlan(clip));
        QCOMPARE(h.controller->plan()->property("count").toInt(), planBefore + 1);
        QVERIFY(h.controller->playMedia(clip));
        QCOMPARE(h.show.scene().layer(Layer::Media).content.kind, Content::Kind::Video);
        auto *cards = qobject_cast<app::RowModel *>(h.controller->media());
        const QString thumbnail = cards->get(clip).value("thumbnail").toUrl().toLocalFile();
        QVERIFY(QFileInfo::exists(thumbnail));

        QVERIFY(h.controller->removeMedia(clip));
        QCOMPARE(h.controller->media()->property("count").toInt(), before - 1);
        QCOMPARE(h.controller->plan()->property("count").toInt(), planBefore);
        QVERIFY(h.show.scene().layer(Layer::Media).content.isEmpty());
        QVERIFY(QFileInfo::exists(media("clip-360p-h264.mp4"))); // the file is untouched
        // The thumbnail stays while Undo is offered, then goes.
        QVERIFY(QFileInfo::exists(thumbnail));
        h.controller->dismissRemovals();
        QVERIFY(!QFileInfo::exists(thumbnail));
        QVERIFY(h.controller->mediaSummary().contains(QStringLiteral("plan item")));
        QCOMPARE(mediaRow(*h.controller, QStringLiteral("clip-360p-h264")), -1);

        // In the window: Remove, then Sure?
        const int picture = mediaRow(*h.controller, QStringLiteral("bars-720p"));
        QVERIFY(h.controller->showMedia(picture));
        h.settle();
        QQuickItem *library = h.item(QStringLiteral("library"));
        library->setProperty("page", 2);
        h.settle();
        openMediaMore(h);
        QVERIFY(h.click(QStringLiteral("removeMedia")));
        QCOMPARE(h.controller->media()->property("count").toInt(), before - 1); // asked, not gone
        QVERIFY(h.click(QStringLiteral("removeMedia")));
        QTRY_COMPARE(h.controller->media()->property("count").toInt(), before - 2);
    }

    // Audio items (EasyWorship's audio): music beside the slides. Live, it
    // plays without touching what is on screen; Play once or Loop; Stop in
    // the Layers list, or Clear All.
    void audioItems()
    {
        test::OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("tone-2s.wav"))});
        const int tone = mediaRow(*h.controller, QStringLiteral("tone-2s"));
        QVERIFY2(tone >= 0, qPrintable(h.controller->mediaSummary()));
        auto *cards = qobject_cast<app::RowModel *>(h.controller->media());
        QCOMPARE(cards->get(tone).value("kind").toString(), QStringLiteral("audio"));
        QCOMPARE(cards->get(tone).value("duration").toString(), QStringLiteral("0:02"));

        // A song is up; the music starts beside it.
        h.controller->selectItem(2);
        QVERIFY(h.controller->goLive(0));
        const Content slide = h.show.scene().layer(Layer::Slide).content;
        QVERIFY(h.controller->showMedia(tone));
        QVERIFY(h.controller->shownIsAudio());
        QVERIFY(h.controller->shownIsVideo()); // Play once / Loop
        QVERIFY(h.controller->playMedia(tone));
        QVERIFY2(isMedia(h.show.scene().audio.videoPath, "tone-2s.wav"), qPrintable(h.show.scene().audio.videoPath));
        QCOMPARE(h.show.scene().layer(Layer::Slide).content, slide); // untouched
        QVERIFY(h.show.scene().layer(Layer::Media).content.isEmpty());
        QCOMPARE(h.controller->liveAudio(), QStringLiteral("tone-2s"));
        // Loop chosen while it plays: at once.
        h.controller->setShownVideoLoops(true);
        QVERIFY(h.show.scene().audio.loop);
        // Next still steps through the song.
        h.controller->selectItem(2);
        QVERIFY(h.controller->next());
        QVERIFY2(isMedia(h.show.scene().audio.videoPath, "tone-2s.wav"), qPrintable(h.show.scene().audio.videoPath));
        // Stop, in the Layers list.
        h.settle();
        QTRY_VERIFY(h.item(QStringLiteral("audioStop")) && h.item(QStringLiteral("audioStop"))->isVisible());
        // (Below the fold of the Live column at this window size: pressed
        // directly rather than clicked at a point out of view.)
        QVERIFY(QMetaObject::invokeMethod(h.item(QStringLiteral("audioStop")), "clicked"));
        QVERIFY(h.show.scene().audio.isEmpty());
        // Clear All stops it too.
        QVERIFY(h.controller->playMedia(tone));
        h.controller->clearAll();
        QVERIFY(h.show.scene().audio.isEmpty());
    }

    // Edit mode never changes the screen: Use as background does nothing
    // there; in Show mode it puts the video under everything.
    void useAsBackgroundNotInEditMode()
    {
        test::OperatorHarness h;
        QString error;
        QVERIFY2(h.load(true, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("loop-1080p-vp9.webm"))});
        const int loop = mediaRow(*h.controller, QStringLiteral("loop-1080p-vp9"));
        QVERIFY(loop >= 0);
        h.controller->setProperty("mode", QStringLiteral("edit"));
        QCOMPARE(h.controller->property("mode").toString(), QStringLiteral("edit"));
        QVERIFY(!h.controller->useAsBackground(loop));
        QVERIFY(h.show.scene().layer(Layer::Background).content.isEmpty());
        h.controller->setProperty("mode", QStringLiteral("show"));
        QVERIFY(h.controller->useAsBackground(loop));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.kind, Content::Kind::Video);
    }

    // EasyWorship-style quick changes during a service: a picture or video
    // dragged onto Preview becomes the song's own background (kept with
    // it); dropped on Live, the background now. Text bigger or smaller with
    // A+ / A-, live at once. A slide's words fixed from the slide grid.
    // Library card sizes.
    // One picture or video behind every song, another behind every passage
    // (the default song and scripture themes' backgrounds). A song with its
    // own background keeps it; what is live follows at once.
    void backgroundForAllSongsAndScriptures()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("loop-1080p-vp9.webm")),
                                   QUrl::fromLocalFile(media("bars-720p.png"))});
        const int picture = mediaRow(*h.controller, QStringLiteral("bars-720p"));
        const int video = mediaRow(*h.controller, QStringLiteral("loop-1080p-vp9"));
        QVERIFY(picture >= 0 && video >= 0);
        QVERIFY(h.click(QStringLiteral("libraryTab-2")));
        // In the bar, or (where it does not all fit on one line) its "⋯".
        if (h.item(QStringLiteral("mediaMoreButton"))->isVisible())
            QVERIFY(h.click(QStringLiteral("mediaMoreButton")));
        h.settle();
        QVERIFY(h.item(QStringLiteral("useForAllSongs"))->isVisible());

        // A song live, then the picture for all songs: on screen at once.
        h.controller->selectItem(2); // Amazing Grace
        QVERIFY(h.controller->goLive(0));
        QVERIFY(h.controller->useForAllSongs(picture));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.kind, Content::Kind::Image);
        QCOMPARE(h.controller->backgroundForAll(QStringLiteral("song")), QStringLiteral("bars-720p"));
        // Another song brings it too.
        h.controller->clearLayer(QStringLiteral("background"));
        h.controller->selectItem(3);
        QVERIFY(h.controller->goLive(0));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.kind, Content::Kind::Image);

        // The video for all scriptures; songs keep the picture.
        QVERIFY(h.controller->useForAllScriptures(video));
        QCOMPARE(h.controller->backgroundForAll(QStringLiteral("scripture")), QStringLiteral("loop-1080p-vp9"));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.kind, Content::Kind::Image); // a song is live
        int bible = -1;
        auto *plan = qobject_cast<app::RowModel *>(h.controller->plan());
        for (int r = 0; r < plan->count(); ++r)
            if (plan->get(r).value("kind").toString() == QLatin1String("BIBLE"))
                bible = r;
        QVERIFY(bible >= 0);
        h.controller->selectItem(bible);
        QVERIFY(h.controller->goLive(0));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.kind, Content::Kind::Video);

        // A song with its own background keeps it.
        h.controller->selectItem(2);
        QVERIFY(h.controller->setItemBackground(video));
        QVERIFY(h.controller->goLive(0));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.kind, Content::Kind::Video);

        // Cleared: none for songs (black).
        QVERIFY(h.controller->clearBackgroundForAll(QStringLiteral("song")));
        QVERIFY(h.controller->backgroundForAll(QStringLiteral("song")).isEmpty());
    }

    void quickChangesFromTheGrid()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("loop-1080p-vp9.webm")),
                                   QUrl::fromLocalFile(media("bars-720p.png")),
                                   QUrl::fromLocalFile(media("tone-2s.wav"))});
        const int picture = mediaRow(*h.controller, QStringLiteral("bars-720p"));
        const int video = mediaRow(*h.controller, QStringLiteral("loop-1080p-vp9"));
        QVERIFY(picture >= 0 && video >= 0);

        // Background: dragged from the Media tab onto Preview.
        h.controller->selectItem(2); // Amazing Grace, a themed song
        QVERIFY(h.controller->goLive(0));
        QVERIFY(h.click(QStringLiteral("libraryTab-2")));
        h.settle();
        QVERIFY(!h.controller->itemHasOwnBackground());
        QVERIFY(h.drag(QStringLiteral("mediaCard-%1").arg(picture), QStringLiteral("previewFrame")));
        QVERIFY(h.controller->itemHasOwnBackground());
        // The song is live: its new background is on the screen.
        QCOMPARE(h.show.scene().layer(Layer::Background).content.kind, Content::Kind::Image);
        QVERIFY(h.show.scene().layer(Layer::Background).content.imagePath.endsWith(QLatin1String("bars-720p.png")));
        // Kept with the song: another item and back, it comes again, even
        // over a background the operator chose by hand.
        QVERIFY(h.controller->useAsBackground(video));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.kind, Content::Kind::Video);
        h.controller->selectItem(1);
        h.controller->selectItem(2);
        QVERIFY(h.controller->itemHasOwnBackground());
        h.controller->clearLayer(QStringLiteral("slide"));
        QVERIFY(h.controller->goLive(0));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.kind, Content::Kind::Image);
        QVERIFY(h.item(QStringLiteral("clearItemBackground"))->isVisible());
        QVERIFY(h.click(QStringLiteral("clearItemBackground")));
        QVERIFY(!h.controller->itemHasOwnBackground());
        // A video as the song's background loops, silent.
        QVERIFY(h.controller->setItemBackground(video));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.kind, Content::Kind::Video);
        QCOMPARE(h.show.scene().layer(Layer::Background).content.volume, 0.0);
        QVERIFY(h.controller->clearItemBackground());
        // Audio is no background.
        QVERIFY(!h.controller->setItemBackground(mediaRow(*h.controller, QStringLiteral("tone-2s"))));
        // Dropped on Live: on screen now, the song left as it was.
        QVERIFY(h.drag(QStringLiteral("mediaCard-%1").arg(picture), QStringLiteral("liveFrame")));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.kind, Content::Kind::Image);
        QVERIFY(!h.controller->itemHasOwnBackground());

        // Card sizes.
        const qreal medium = h.item(QStringLiteral("mediaCard-0"))->width();
        openMediaMore(h);
        QVERIFY(h.click(QStringLiteral("mediaSize-XL")));
        h.settle();
        QVERIFY(h.item(QStringLiteral("mediaCard-0"))->width() > medium * 1.5);
        QVERIFY(h.click(QStringLiteral("mediaSize-M")));
        QCOMPARE(h.controller->mediaTileWidth(), 168);
        h.key(Qt::Key_Escape);

        // Text size: smaller, live at once; bigger again; reset.
        auto liveSize = [&] { return h.show.scene().layer(Layer::Slide).content.style.value("size").toInt(); };
        const int fitted = liveSize();
        QVERIFY2(fitted > 0, qPrintable(QString::number(int(h.show.scene().layer(Layer::Slide).content.kind)) + " "
                                        + h.show.scene().layer(Layer::Slide).content.text + " live item "
                                        + QString::number(h.controller->liveItem()) + " current " + QString::number(h.controller->currentItem())));
        QVERIFY(h.click(QStringLiteral("textSmaller")));
        QCOMPARE(h.controller->itemTextScale(), 90);
        QVERIFY2(liveSize() < fitted, qPrintable(QStringLiteral("%1 vs %2").arg(liveSize()).arg(fitted)));
        QVERIFY(h.click(QStringLiteral("textSmaller")));
        QVERIFY(liveSize() < fitted * 0.85);
        // Kept with the song.
        h.controller->selectItem(1);
        h.controller->selectItem(2);
        QCOMPARE(h.controller->itemTextScale(), 80);
        QVERIFY(h.click(QStringLiteral("textSizeReset")));
        QCOMPARE(h.controller->itemTextScale(), 100);
        QCOMPARE(liveSize(), fitted);
        QVERIFY(h.click(QStringLiteral("textBigger")));
        QVERIFY(liveSize() >= fitted);
        QVERIFY(h.controller->changeTextSize(0));

        // A slide's words fixed in place: the live slide shows them at once.
        const int liveIndex = h.controller->liveSlide();
        const QString before = h.controller->slideTextForEdit(liveIndex);
        QVERIFY(!before.isEmpty());
        QVERIFY(h.item(QStringLiteral("slide-%1").arg(liveIndex))->property("editable").toBool());
        QMetaObject::invokeMethod(h.item(QStringLiteral("slide-%1").arg(liveIndex)), "editRequested");
        h.settle();
        QQuickItem *editor = h.item(QStringLiteral("slideEditor"));
        QVERIFY(editor->isVisible());
        QQuickItem *text = h.item(QStringLiteral("slideEditText"));
        QCOMPARE(text->property("text").toString(), before);
        QVERIFY(text->hasActiveFocus());
        // Typing (a space too) types; it never moves the slides on.
        text->setProperty("text", QString());
        for (const QChar c : QStringLiteral("Fixed words here"))
            QTest::keyClick(h.window, c.toLatin1());
        QCOMPARE(h.controller->liveSlide(), liveIndex);
        QCOMPARE(text->property("text").toString(), QStringLiteral("Fixed words here"));
        QVERIFY(h.click(QStringLiteral("slideEditSave")));
        QVERIFY(!editor->isVisible());
        QCOMPARE(h.show.scene().layer(Layer::Slide).content.text, QStringLiteral("Fixed words here"));
        QCOMPARE(h.controller->slideTextForEdit(liveIndex), QStringLiteral("Fixed words here"));
        // With chords: the audience sees only the words.
        QVERIFY(h.controller->editSlideText(liveIndex, QStringLiteral("[G]Fixed [C]words")));
        QCOMPARE(h.show.scene().layer(Layer::Slide).content.text, QStringLiteral("Fixed words"));
        QCOMPARE(h.controller->slideTextForEdit(liveIndex), QStringLiteral("[G]Fixed [C]words"));
        QVERIFY(!h.controller->editSlideText(liveIndex, QStringLiteral("  ")));
    }

    // Undo for the plan; a background dropped on a plan item; collections;
    // the search box finding media; a camera as the background.
    // Undo for the plan; a background dropped on a plan item.
    // The Live frame shows what the output shows: the background picture or
    // video under the slide, a full-screen video playing (silent), and the
    // props over it.
    void liveFrameDrawsLayersAsTheOutput()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("loop-1080p-vp9.webm")),
                                   QUrl::fromLocalFile(media("clip-360p-h264.mp4")),
                                   QUrl::fromLocalFile(media("bars-720p.png"))});
        const int picture = mediaRow(*h.controller, QStringLiteral("bars-720p"));
        const int loop = mediaRow(*h.controller, QStringLiteral("loop-1080p-vp9"));
        const int clip = mediaRow(*h.controller, QStringLiteral("clip-360p-h264"));
        QVERIFY(picture >= 0 && loop >= 0 && clip >= 0);
        h.settle();
        QQuickItem *live = h.item(QStringLiteral("liveFrame"));
        QVERIFY(live);
        // Each layer's SlideContent, inside the item named for it.
        auto inLive = [&](const char *name) -> QQuickItem * {
            auto *holder = live->findChild<QQuickItem *>(QLatin1String(name));
            return holder ? holder->findChild<QQuickItem *>(QStringLiteral("slideContent")) : nullptr;
        };
        QQuickItem *background = inLive("frameBackground");
        QQuickItem *mediaVideo = inLive("frameMediaVideo");
        QQuickItem *props = inLive("frameProps");
        QVERIFY(background && mediaVideo && props);

        // A picture as the background: drawn under the song's words.
        h.controller->selectItem(2);
        QVERIFY(h.controller->goLive(0));
        QVERIFY(h.controller->useAsBackground(picture));
        QTRY_VERIFY(background->isVisible());
        QCOMPARE(background->property("kind").toString(), QStringLiteral("image"));
        QVERIFY(background->property("image").toUrl().toLocalFile().endsWith(QLatin1String("bars-720p.png")));
        QVERIFY(!live->property("text").toString().isEmpty());
        QCOMPARE(h.controller->liveBackgroundContent().value("kind").toString(), QStringLiteral("image"));

        // A video as the background: it plays here too, silent, looping.
        QVERIFY(h.controller->useAsBackground(loop));
        QTRY_COMPARE(background->property("kind").toString(), QStringLiteral("video"));
        QVERIFY(background->property("video").toUrl().toLocalFile().endsWith(QLatin1String("loop-1080p-vp9.webm")));
        QVERIFY(background->property("playVideo").toBool());
        QVERIFY(background->property("loop").toBool());
        QCOMPARE(background->property("volume").toDouble(), 0.0);

        // Its fit (letterboxed, cropped, stretched) as on the output.
        Content letterboxed = Content::image(media("bars-720p.png"));
        letterboxed.fit = QStringLiteral("fit");
        h.show.setContent(Layer::Background, letterboxed);
        QTRY_COMPARE(background->property("fitMode").toString(), QStringLiteral("fit"));

        // Cleared: nothing drawn.
        h.controller->clearLayer(QStringLiteral("background"));
        QTRY_VERIFY(!background->isVisible());

        // A full-screen video plays in the frame (silent), not only its poster.
        QVERIFY(!mediaVideo->isVisible());
        QVERIFY(h.controller->playMedia(clip));
        QTRY_VERIFY(mediaVideo->isVisible());
        QVERIFY(mediaVideo->property("playVideo").toBool());
        QVERIFY(mediaVideo->property("video").toUrl().toLocalFile().endsWith(QLatin1String("clip-360p-h264.mp4")));
        QCOMPARE(mediaVideo->property("volume").toDouble(), 0.0);
        QTRY_VERIFY(mediaVideo->findChild<QQuickItem *>(QStringLiteral("videoOutput")));
        h.controller->clearLayer(QStringLiteral("slide"));
        QTRY_VERIFY(!mediaVideo->isVisible());

        // Props: the lower third over the slide.
        QVERIFY(!props->isVisible());
        QVERIFY(h.props->addLowerThird(QStringLiteral("Pastor Ade Johnson"), QStringLiteral("Lead pastor")));
        QVERIFY(h.props->show(0));
        QTRY_VERIFY(props->isVisible());
        QQuickItem *line1 = props->findChild<QQuickItem *>(QStringLiteral("lowerThirdLine1"));
        QVERIFY(line1 && line1->isVisible());
        QCOMPARE(line1->property("text").toString(), QStringLiteral("Pastor Ade Johnson"));
        QVERIFY(h.props->hide(0));
        QTRY_VERIFY(!props->isVisible());

        // Preview: the next item's own background picture (never a second
        // video decoder: a video shows its poster).
        h.controller->selectItem(2);
        QVERIFY(h.controller->setItemBackground(picture));
        QQuickItem *previewBackground = h.item(QStringLiteral("previewFrame"))->findChild<QQuickItem *>(QStringLiteral("frameBackground"))
                                            ->findChild<QQuickItem *>(QStringLiteral("slideContent"));
        QVERIFY(previewBackground);
        QTRY_VERIFY(previewBackground->isVisible());
        QCOMPARE(previewBackground->property("kind").toString(), QStringLiteral("image"));
        QVERIFY(h.controller->setItemBackground(loop));
        QTRY_COMPARE(previewBackground->property("kind").toString(), QStringLiteral("video"));
        QVERIFY(!previewBackground->property("playVideo").toBool());
    }

    // "Video here: off" beside LIVE: a live video shows its poster in the
    // Live frame instead of playing a second, silent copy on the operator's
    // computer (for slow computers). On by default, remembered.
    void liveVideoPreviewCanBeTurnedOff()
    {
        QSettings().remove(QStringLiteral("view/liveVideoPreview"));
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        QVERIFY(h.controller->liveVideoPreview());
        h.controller->importMedia({QUrl::fromLocalFile(media("loop-1080p-vp9.webm")),
                                   QUrl::fromLocalFile(media("clip-360p-h264.mp4"))});
        const int loop = mediaRow(*h.controller, QStringLiteral("loop-1080p-vp9"));
        const int clip = mediaRow(*h.controller, QStringLiteral("clip-360p-h264"));
        QVERIFY(loop >= 0 && clip >= 0);
        h.settle();
        QQuickItem *live = h.item(QStringLiteral("liveFrame"));
        auto inLive = [&](const char *name) -> QQuickItem * {
            auto *holder = live->findChild<QQuickItem *>(QLatin1String(name));
            return holder ? holder->findChild<QQuickItem *>(QStringLiteral("slideContent")) : nullptr;
        };
        QQuickItem *background = inLive("frameBackground");
        QQuickItem *mediaVideo = inLive("frameMediaVideo");
        QVERIFY(background && mediaVideo);
        QQuickItem *toggle = h.item(QStringLiteral("liveVideoPreviewToggle"));
        QVERIFY(toggle);
        QVERIFY(!toggle->isVisible()); // nothing to play yet

        QVERIFY(h.controller->playMedia(clip));
        QTRY_VERIFY(mediaVideo->isVisible());
        QTRY_VERIFY(toggle->isVisible());
        QVERIFY(mediaVideo->property("playVideo").toBool());

        QVERIFY(h.click(QStringLiteral("liveVideoPreviewToggle")));
        QVERIFY(!h.controller->liveVideoPreview());
        QCOMPARE(QSettings().value(QStringLiteral("view/liveVideoPreview")).toBool(), false);
        QTRY_VERIFY(!mediaVideo->isVisible());
        QVERIFY(!mediaVideo->property("playVideo").toBool());
        QTRY_VERIFY(!mediaVideo->findChild<QQuickItem *>(QStringLiteral("videoOutput")));
        QVERIFY(toggle->isVisible()); // so it can be turned on again

        // A background video stays a picture too.
        h.controller->clearLayer(QStringLiteral("slide"));
        QVERIFY(h.controller->useAsBackground(loop));
        QTRY_COMPARE(background->property("kind").toString(), QStringLiteral("video"));
        QVERIFY(!background->property("playVideo").toBool());

        QVERIFY(h.click(QStringLiteral("liveVideoPreviewToggle")));
        QVERIFY(h.controller->liveVideoPreview());
        QTRY_VERIFY(background->property("playVideo").toBool());
        QCOMPARE(QSettings().value(QStringLiteral("view/liveVideoPreview")).toBool(), true);
    }

    void planUndoAndPlanBackgrounds()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("bars-720p.png"))});
        auto *plan = qobject_cast<app::RowModel *>(h.controller->plan());
        auto titles = [&] {
            QStringList out;
            for (int i = 0; i < plan->count(); ++i)
                out << plan->get(i).value(QStringLiteral("title")).toString();
            return out;
        };
        const QStringList original = titles();
        QVERIFY(!h.controller->canUndoPlan());

        // Remove, move, header: each undone in turn.
        QVERIFY(h.controller->removeItem(1));
        QVERIFY(h.controller->moveItem(0, 2));
        h.controller->selectItem(0);
        QVERIFY(h.controller->addHeader(QStringLiteral("Offering")));
        QCOMPARE(titles().size(), original.size());
        QVERIFY(h.item(QStringLiteral("planUndo"))->isVisible());
        QVERIFY(h.click(QStringLiteral("planUndo")));
        QVERIFY(!titles().contains(QStringLiteral("Offering")));
        QCOMPARE(h.controller->redoPlanText(), QStringLiteral("Redo: add Offering"));
        QVERIFY(h.controller->undoPlanChange());
        QVERIFY(h.controller->undoPlanChange());
        QCOMPARE(titles(), original);
        QVERIFY(!h.controller->canUndoPlan());
        // Redo brings the three changes back in turn: the button, then the keys.
        QVERIFY(h.item(QStringLiteral("planRedo"))->isVisible());
        QVERIFY(h.click(QStringLiteral("planRedo")));
        QCOMPARE(titles().size(), original.size() - 1);
        QTest::keyClick(h.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTest::keyClick(h.window, Qt::Key_Y, Qt::ControlModifier);
        QVERIFY(titles().contains(QStringLiteral("Offering")));
        QVERIFY(!h.controller->canRedoPlan());
        QVERIFY(h.controller->undoPlanText().startsWith(QStringLiteral("Undo: add")));
        for (int i = 0; i < 3; ++i)
            QTest::keyClick(h.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(titles(), original);
        // A new change: nothing left to redo.
        QVERIFY(h.controller->canRedoPlan());
        QVERIFY(h.controller->removeItem(0));
        QVERIFY(!h.controller->canRedoPlan());
        QVERIFY(!h.controller->redoPlanChange());
        QVERIFY(h.controller->undoPlanChange());
        QCOMPARE(titles(), original);
        // Dragged from the library onto the plan, then undone: one step.
        QVERIFY(h.controller->addToPlanAt(QStringLiteral("media"), 0, 1));
        QCOMPARE(titles().size(), original.size() + 1);
        QVERIFY(h.controller->undoPlanChange());
        QCOMPARE(titles(), original);

        // A picture dropped on the middle of a song in the plan: its
        // background, nothing added to the plan.
        QVERIFY(h.click(QStringLiteral("libraryTab-2")));
        h.settle();
        QVERIFY(h.drag(QStringLiteral("mediaCard-0"), QStringLiteral("planItem-2")));
        QCOMPARE(titles(), original);
        QCOMPARE(h.controller->currentItem(), 2);
        QVERIFY(h.controller->itemHasOwnBackground());
        QVERIFY(h.controller->clearItemBackground());
        // Near its edge: added to the plan there, as before.
        QVERIFY(h.drag(QStringLiteral("mediaCard-0"), QStringLiteral("planItem-2"), {0.5, 0.05}));
        QCOMPARE(titles().size(), original.size() + 1);

    }

    // A video or picture removed from the library can be put back, with its
    // thumbnail and its places in the plan; closing the bar makes it final.
    void removedMediaCanBeUndone()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("bars-720p.png"))});
        auto *plan = qobject_cast<app::RowModel *>(h.controller->plan());
        auto *cards = qobject_cast<app::RowModel *>(h.controller->media());
        auto titles = [&] {
            QStringList out;
            for (int i = 0; i < plan->count(); ++i)
                out << plan->get(i).value(QStringLiteral("title")).toString();
            return out;
        };
        const int picture = mediaRow(*h.controller, QStringLiteral("bars-720p"));
        QVERIFY(h.controller->addToPlanAt(QStringLiteral("media"), picture, 1));
        const QStringList before = titles();
        const int count = cards->count();
        const QString thumbnail = cards->get(picture).value("thumbnail").toUrl().toLocalFile();

        QVERIFY(h.controller->removeMedia(picture));
        h.settle();
        QCOMPARE(cards->count(), count - 1);
        QVERIFY(h.item(QStringLiteral("removalBar"))->isVisible());
        QVERIFY(h.controller->removalNotice().contains(QStringLiteral("bars-720p")));
        QVERIFY(h.click(QStringLiteral("removalUndo")));
        QCOMPARE(cards->count(), count);
        QCOMPARE(titles(), before);
        QVERIFY(QFileInfo::exists(thumbnail));
        QVERIFY(!h.item(QStringLiteral("removalBar"))->isVisible());

        // Ctrl+Z, right after removing, puts it back too.
        QVERIFY(h.controller->removeMedia(mediaRow(*h.controller, QStringLiteral("bars-720p"))));
        QTest::keyClick(h.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(titles(), before);

        // The time up: final, and the thumbnail goes.
        h.controller->setRemovalWindow(50);
        QVERIFY(h.controller->removeMedia(mediaRow(*h.controller, QStringLiteral("bars-720p"))));
        QTRY_VERIFY(!h.controller->canUndoRemoval());
        QVERIFY(!h.controller->undoRemoval());
        QVERIFY(!QFileInfo::exists(thumbnail));
        QVERIFY(QFileInfo::exists(media("bars-720p.png")));
    }

    // The search box finding media; collections.
    void searchAndCollections()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("bars-720p.png"))});
        auto *plan = qobject_cast<app::RowModel *>(h.controller->plan());
        auto titles = [&] {
            QStringList out;
            for (int i = 0; i < plan->count(); ++i)
                out << plan->get(i).value(QStringLiteral("title")).toString();
            return out;
        };
        const QStringList original = titles();
        QVERIFY(!h.controller->canUndoPlan());

        // The search box also finds videos and pictures by name.
        h.settle();
        QVERIFY(h.click(QStringLiteral("libraryTab-0")));
        h.controller->searchSongs(QStringLiteral("bars"));
        QCOMPARE(h.controller->otherMatches().size(), 1);
        QCOMPARE(h.controller->otherMatches().front().toMap().value("kind").toString(), QStringLiteral("media"));
        h.controller->searchSongs(QString());
        QVERIFY(h.controller->otherMatches().isEmpty());

        // Collections: a song put in one; the list shows just that one.
        auto *songs = qobject_cast<app::RowModel *>(h.controller->songs());
        const int all = songs->count();
        QVERIFY(all > 1);
        const QString first = songs->get(0).value(QStringLiteral("title")).toString();
        QVERIFY(h.controller->setSongInCollection(0, QStringLiteral("Christmas"), true));
        QCOMPARE(h.controller->songCollections(), QStringList{QStringLiteral("Christmas")});
        QCOMPARE(h.controller->collectionsOfSong(0), QStringList{QStringLiteral("Christmas")});
        h.settle();
        QVERIFY(h.click(QStringLiteral("collection-Christmas")));
        QCOMPARE(songs->count(), 1);
        QCOMPARE(songs->get(0).value(QStringLiteral("title")).toString(), first);
        QVERIFY(h.controller->setSongInCollection(0, QStringLiteral("Christmas"), false));
        QCOMPARE(songs->count(), 0);
        QVERIFY(h.click(QStringLiteral("collection-all")));
        QCOMPARE(songs->count(), all);

    }

    // A camera or network camera as the background; Stop camera.
    void cameraBackgrounds()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("bars-720p.png"))});
        auto *plan = qobject_cast<app::RowModel *>(h.controller->plan());
        auto titles = [&] {
            QStringList out;
            for (int i = 0; i < plan->count(); ++i)
                out << plan->get(i).value(QStringLiteral("title")).toString();
            return out;
        };
        const QStringList original = titles();
        QVERIFY(!h.controller->canUndoPlan());

        // A camera as the background (by name; the output shows it live).
        QVERIFY(h.controller->useCameraAsBackground(QStringLiteral("Front camera")));
        const Content background = h.show.scene().layer(Layer::Background).content;
        QCOMPARE(background.kind, Content::Kind::Video);
        QCOMPARE(background.videoPath, QStringLiteral("camera:Front camera"));
        QCOMPARE(background.volume, 0.0);
        QCOMPARE(layerValue(*h.controller, QStringLiteral("Background")), QStringLiteral("Camera: Front camera"));
        QVERIFY(!h.controller->useCameraAsBackground(QString()));
        // A network camera: only on this network.
        using Op = app::OperatorController;
        QVERIFY(Op::isLocalStream(QStringLiteral("rtsp://192.168.1.50/stream")));
        QVERIFY(Op::isLocalStream(QStringLiteral("rtsp://10.0.0.7:554/live")));
        QVERIFY(Op::isLocalStream(QStringLiteral("http://172.20.1.2/video.mjpg")));
        QVERIFY(Op::isLocalStream(QStringLiteral("srt://camera.local:9000")));
        QVERIFY(Op::isLocalStream(QStringLiteral("rtsp://ptzcam/stream1")));
        QVERIFY(Op::isLocalStream(QStringLiteral("rtsp://[fd12::5]/s")));
        QString why;
        QVERIFY(!Op::isLocalStream(QStringLiteral("rtsp://8.8.8.8/stream"), &why));
        QVERIFY(why.contains(QStringLiteral("internet")));
        QVERIFY(!Op::isLocalStream(QStringLiteral("https://example.com/live.m3u8")));
        QVERIFY(!Op::isLocalStream(QStringLiteral("file:///tmp/x.mp4")));
        QVERIFY(!Op::isLocalStream(QStringLiteral("192.168.1.50")));
        QVERIFY(!h.controller->useStreamAsBackground(QStringLiteral("rtsp://203.0.113.9/cam")));
        QVERIFY(!h.controller->streamProblem().isEmpty());
        QVERIFY(h.controller->useStreamAsBackground(QStringLiteral("rtsp://192.168.1.50/stream")));
        QVERIFY(h.controller->streamProblem().isEmpty());
        QCOMPARE(h.show.scene().layer(Layer::Background).content.videoPath, QStringLiteral("rtsp://192.168.1.50/stream"));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.volume, 0.0);
        QCOMPARE(layerValue(*h.controller, QStringLiteral("Background")), QStringLiteral("Network camera: 192.168.1.50"));
        QVERIFY(h.controller->cameraBackground());
        QVERIFY(!h.controller->recentStreams().isEmpty());
        QCOMPARE(h.controller->recentStreams().front(), QStringLiteral("rtsp://192.168.1.50/stream"));
        h.controller->stopCamera();
        QVERIFY(!h.controller->cameraBackground());

        // Stop camera: next to the background in Layers.
        QVERIFY(h.controller->useCameraAsBackground(QStringLiteral("Front camera")));
        QVERIFY(h.controller->cameraBackground());
        h.settle();
        QVERIFY(h.item(QStringLiteral("cameraStop"))->isVisible());
        h.controller->stopCamera(); // (the Layers list is scrolled out of the test window)
        QVERIFY(!h.controller->cameraBackground());
        QVERIFY(!h.show.scene().layer(Layer::Background).content.videoPath.startsWith(QLatin1String("camera:")));
        }

    // The cameras this computer has (none on CI): listing them must work.
    void listingCameras()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        const QStringList cameras = h.controller->cameras();
        qInfo("%lld cameras", qlonglong(cameras.size()));
    }

    void mediaTabShowsCards()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->importMedia({QUrl::fromLocalFile(media("loop-1080p-vp9.webm")),
                                   QUrl::fromLocalFile(media("bars-720p.png"))});

        QVERIFY(h.item(QStringLiteral("songRow-0"))->isVisible());
        QVERIFY(h.click(QStringLiteral("libraryTab-2")));
        h.settle();
        QVERIFY(!h.item(QStringLiteral("importSongs"))->isVisible());
        QVERIFY(h.item(QStringLiteral("importMedia"))->isVisible());
        QQuickItem *card = h.item(QStringLiteral("mediaCard-0"));
        QVERIFY(card && card->isVisible());
        QVERIFY(h.item(QStringLiteral("mediaCard-1")));

        // Clicking a card puts it in Preview (and the slide grid, with its
        // thumbnail), not on the screen; double-clicking puts it on the
        // screen at once and a video plays. (The user's request: "choosing
        // a video or picture should take it to the preview window first but
        // double clicking on it should make it go live immediately".)
        const int loop = mediaRow(*h.controller, QStringLiteral("loop-1080p-vp9"));
        QVERIFY(h.click(QStringLiteral("mediaCard-%1").arg(loop)));
        QCOMPARE(h.controller->selectedMedia(), loop);
        QVERIFY(h.show.scene().layer(Layer::Media).content.isEmpty());
        h.settle();
        QQuickItem *thumb = h.item(QStringLiteral("slide-0"));
        QVERIFY(thumb);
        QVERIFY(thumb->property("thumbnail").toUrl().isLocalFile());
        QQuickItem *poster = h.item(QStringLiteral("previewFrame"));
        QVERIFY(poster->property("poster").toUrl().isLocalFile());
        QVERIFY(h.doubleClick(QStringLiteral("mediaCard-%1").arg(loop)));
        QCOMPARE(h.show.scene().layer(Layer::Media).content.kind, Content::Kind::Video);
        QVERIFY(h.show.scene().layer(Layer::Media).content.videoPath.endsWith(QLatin1String("loop-1080p-vp9.webm")));
        h.controller->clearLayer(QStringLiteral("media"));

        // When it ends: Play once or Loop, right in the Media tab too (the
        // card says which).
        QVERIFY(h.item(QStringLiteral("mediaVideoEnd"))->isVisible());
        QVERIFY(h.click(QStringLiteral("mediaVideoOnce")));
        QVERIFY(!h.controller->shownVideoLoops());
        QVERIFY(h.item(QStringLiteral("mediaCard-%1").arg(loop))->property("badge").toString().startsWith(QStringLiteral("Once")));
        QVERIFY(h.click(QStringLiteral("mediaVideoLoop")));
        QVERIFY(h.controller->shownVideoLoops());
        QTRY_VERIFY(h.item(QStringLiteral("mediaCard-%1").arg(loop))->property("badge").toString().startsWith(QStringLiteral("Loop")));
        // A picture has no such choice.
        QVERIFY(h.click(QStringLiteral("mediaCard-%1").arg(mediaRow(*h.controller, QStringLiteral("bars-720p")))));
        h.settle();
        QVERIFY(!h.item(QStringLiteral("mediaVideoEnd"))->isVisible());
        QVERIFY(h.click(QStringLiteral("mediaCard-%1").arg(loop)));

        // Use as background puts it on the Background layer, looping.
        QVERIFY(h.click(QStringLiteral("useAsBackground")));
        QCOMPARE(h.show.scene().layer(Layer::Background).content.kind, Content::Kind::Video);
        QCOMPARE(layerValue(*h.controller, QStringLiteral("Background")), QStringLiteral("Motion loop: loop-1080p-vp9"));

        // Back to Songs.
        QVERIFY(h.click(QStringLiteral("libraryTab-0")));
        h.settle();
        QVERIFY(h.item(QStringLiteral("importSongs"))->isVisible());

        // In the service plan too: a click shows an item (Preview), a
        // double-click puts its first slide on the screen.
        QVERIFY(h.controller->addMediaToPlan(loop));
        h.controller->clearLayer(QStringLiteral("media"));
        h.settle();
        const int videoItem = h.controller->plan()->property("count").toInt() - 1;
        QVERIFY(h.click(QStringLiteral("planItem-%1").arg(videoItem)));
        QCOMPARE(h.controller->currentItem(), videoItem);
        QVERIFY(h.show.scene().layer(Layer::Media).content.isEmpty());
        QVERIFY(h.doubleClick(QStringLiteral("planItem-%1").arg(videoItem)));
        QCOMPARE(h.show.scene().layer(Layer::Media).content.kind, Content::Kind::Video);
        h.controller->clearLayer(QStringLiteral("media"));
        QVERIFY(h.click(QStringLiteral("planItem-2"))); // a song
        QCOMPARE(h.controller->currentItem(), 2);
        QVERIFY(h.show.scene().layer(Layer::Slide).content.isEmpty());
        QVERIFY(h.doubleClick(QStringLiteral("planItem-2")));
        QCOMPARE(h.controller->liveItem(), 2);
        QCOMPARE(h.show.scene().layer(Layer::Slide).content.kind, Content::Kind::Text);
    }
};

QTEST_MAIN(TestMedia)
#include "tst_media.moc"
