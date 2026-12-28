#include "operatorharness.h"

#include "rendercheck.h"
#include "rowmodel.h"

#include "lumen/core/render/renderlink.h"
#include "lumen/core/show/outputbridge.h"

#include "lumen/core/data/database.h"
#include "lumen/core/scripture/biblestore.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QImage>
#include <QUuid>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <functional>

using namespace lumen;
using lumen::test::OperatorHarness;
using lumen::core::render::RenderLink;
using lumen::core::show::OutputBridge;

// An operator's whole set-up survives closing Lumen and opening it again
// (2026-12-03 feature audit): the plan, a song's key, a video's fit and
// play-once choice, props with their sizes and sides, timers, a new theme and
// the message look. Each part is made in the real operator window's
// controllers over a library on disk, then a second window opens the same
// library, as the next start would.
class TestFeatureAudit : public QObject
{
    Q_OBJECT

    static int mediaRow(app::OperatorController &controller, const QString &title)
    {
        auto *model = qobject_cast<app::RowModel *>(controller.media());
        for (int row = 0; row < model->count(); ++row)
            if (model->get(row).value(QStringLiteral("title")).toString() == title)
                return row;
        return -1;
    }

    static int rowNamed(QObject *model, const QString &key, const QString &value)
    {
        auto *rows = qobject_cast<app::RowModel *>(model);
        for (int row = 0; rows && row < rows->count(); ++row)
            if (rows->get(row).value(key).toString() == value)
                return row;
        return -1;
    }

    static QString media(const char *name) { return QStringLiteral(LUMEN_MEDIA_DIR "/") + QLatin1String(name); }

    static QRectF sceneRectOf(QQuickItem *item)
    {
        return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    }

    // What shows past the right side of `area`: visible items, and words
    // wider than their box that are neither elided nor wrapped. Inside a
    // clipped item (a list that scrolls) only that item is looked at.
    static QStringList spills(QQuickItem *item, const QRectF &area, bool top = true)
    {
        QStringList over;
        if (!item->isVisible() || item->opacity() == 0 || item->width() <= 0)
            return over;
        if (!top) {
            qreal right = sceneRectOf(item).right();
            if (item->inherits("QQuickText") && item->property("elide").toInt() == 0
                && item->property("wrapMode").toInt() == 0
                && item->property("horizontalAlignment").toInt() == Qt::AlignLeft) {
                const qreal spill = item->property("contentWidth").toReal() - item->width();
                if (spill > 1)
                    right += spill;
            }
            if (right > area.right() + 1)
                over << QStringLiteral("%1 '%2' \"%3\" to %4")
                            .arg(QString::fromLatin1(item->metaObject()->className()), item->objectName(),
                                 item->property("text").toString().left(40))
                            .arg(right);
            if (item->clip())
                return over;
        }
        for (QQuickItem *child : item->childItems())
            over << spills(child, area, false);
        return over;
    }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_feature_audit"));
        QSettings().clear();
    }

    void init()
    {
        // A QML warning (bad binding, binding loop, TypeError) fails the test.
        QTest::failOnWarning(QRegularExpression(QStringLiteral("\\.qml:")));
    }

    void setUpSurvivesARestart()
    {
        QTemporaryDir folder;
        const QString library = folder.filePath(QStringLiteral("library.db"));
        QString files;
        {
            auto db = core::data::Database::open(library);
            QVERIFY(db.ok());
            QVERIFY(app::seedSampleService(*db.value()).ok());
        }
        QString planName;
        int planCount = 0;
        {
            auto db = core::data::Database::open(library);
            QVERIFY(db.ok());
            OperatorHarness ui;
            QString error;
            QVERIFY2(ui.load(false, &error, std::move(db).value()), qPrintable(error));
            // The media copies live beside the thumbnails: kept for the second start.
            ui.thumbnails.setAutoRemove(false);
            files = ui.thumbnails.path();

            planName = ui.controller->planName();
            // The plan: a header added after the selected item, then moved to the top.
            QVERIFY(ui.click(QStringLiteral("planItem-1")));
            QVERIFY(ui.controller->addHeader(QStringLiteral("Doors open")));
            auto *plan = qobject_cast<app::RowModel *>(ui.controller->plan());
            planCount = plan->rowCount();
            const int header = rowNamed(plan, QStringLiteral("title"), QStringLiteral("Doors open"));
            QVERIFY(header > 0);
            QVERIFY(ui.controller->moveItem(header, 0));
            QCOMPARE(plan->get(0).value("title").toString(), QStringLiteral("Doors open"));
            // Moved and undone, then moved again: undo puts it back once.
            QVERIFY(ui.controller->moveItem(0, 2));
            QVERIFY(ui.controller->undoPlanChange());
            QCOMPARE(plan->get(0).value("title").toString(), QStringLiteral("Doors open"));

            // A song's key, two semitones up.
            const int grace = rowNamed(plan, QStringLiteral("title"), QStringLiteral("Amazing Grace"));
            QVERIFY(grace >= 0);
            ui.controller->selectItem(grace);
            QVERIFY(ui.controller->shownIsSong());
            ui.controller->transposeShown(2);
            QCOMPARE(ui.controller->shownTranspose(), 2);

            // A video: Fill and Play once.
            ui.controller->importMedia({QUrl::fromLocalFile(media("clip-360p-h264.mp4")),
                                        QUrl::fromLocalFile(media("bars-720p.png"))});
            const int clip = mediaRow(*ui.controller, QStringLiteral("clip-360p-h264"));
            QVERIFY(clip >= 0);
            QVERIFY(ui.controller->showMedia(clip));
            ui.controller->setShownMediaFit(QStringLiteral("fill"));
            ui.controller->setShownVideoLoops(false);
            QCOMPARE(ui.controller->shownMediaFit(), QStringLiteral("fill"));
            QVERIFY(!ui.controller->shownVideoLoops());

            // Props and a timer.
            QVERIFY(ui.props->addLowerThird(QStringLiteral("Pastor Ade"), QStringLiteral("Lead pastor"),
                                            QStringLiteral("l"), QStringLiteral("right")));
            QVERIFY(ui.props->addCentre(QStringLiteral("Sermon"), QStringLiteral("Walking in faith"),
                                        QStringLiteral("top"), QStringLiteral("s")));
            QVERIFY(ui.timers->add(QStringLiteral("Offering"), QStringLiteral("countdown"), QStringLiteral("5")));
            const int centre = rowNamed(ui.props->props(), QStringLiteral("name"), QStringLiteral("Sermon"));
            QVERIFY(ui.props->setBoxOpacity(centre, 50));
            // A corner countdown to the New Year, with a picture.
            QVERIFY(ui.timers->addDateTime(QStringLiteral("New Year"), QStringLiteral("newYear"), QString(),
                                           QStringLiteral("Happy New Year!")));
            QString newYear;
            for (const QVariant &choice : ui.props->timerChoices())
                if (choice.toMap().value("name") == QLatin1String("New Year"))
                    newYear = choice.toMap().value("id").toString();
            QVERIFY(ui.props->addCountdown(QStringLiteral("Countdown to the New Year"), media("bars-720p.png"), newYear,
                                           QStringLiteral("bottomLeft"), QStringLiteral("l")));

            // A new theme and the message look.
            QVERIFY(ui.themes->newTheme(QStringLiteral("scripture")));
            QVERIFY(ui.controller->setMessageOption(QStringLiteral("place"), QStringLiteral("bottom")));
            QVERIFY(ui.controller->setMessageOption(QStringLiteral("boxOpacity"), QStringLiteral("25")));
        }

        // The next start, over the same library.
        auto db = core::data::Database::open(library);
        QVERIFY(db.ok());
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error, std::move(db).value()), qPrintable(error));
        QCOMPARE(ui.controller->planName(), planName);
        auto *plan = qobject_cast<app::RowModel *>(ui.controller->plan());
        QCOMPARE(plan->rowCount(), planCount);
        QCOMPARE(plan->get(0).value("title").toString(), QStringLiteral("Doors open"));
        QVERIFY(plan->get(0).value("header").toBool());

        const int grace = rowNamed(plan, QStringLiteral("title"), QStringLiteral("Amazing Grace"));
        ui.controller->selectItem(grace);
        QCOMPARE(ui.controller->shownTranspose(), 2);

        const int clip = mediaRow(*ui.controller, QStringLiteral("clip-360p-h264"));
        QVERIFY(clip >= 0);
        QVERIFY(!qobject_cast<app::RowModel *>(ui.controller->media())->get(clip).value("missing").toBool());
        QVERIFY(ui.controller->showMedia(clip));
        QCOMPARE(ui.controller->shownMediaFit(), QStringLiteral("fill"));
        QVERIFY(!ui.controller->shownVideoLoops());

        auto *props = qobject_cast<app::RowModel *>(ui.props->props());
        const int lower = rowNamed(props, QStringLiteral("name"), QStringLiteral("Pastor Ade"));
        QVERIFY(lower >= 0);
        QCOMPARE(props->get(lower).value("size").toString(), QStringLiteral("l"));
        QCOMPARE(props->get(lower).value("side").toString(), QStringLiteral("right"));
        QCOMPARE(props->get(lower).value("line2").toString(), QStringLiteral("Lead pastor"));
        const int centre = rowNamed(props, QStringLiteral("name"), QStringLiteral("Sermon"));
        QVERIFY(centre >= 0);
        QCOMPARE(props->get(centre).value("place").toString(), QStringLiteral("top"));
        QCOMPARE(props->get(centre).value("size").toString(), QStringLiteral("s"));
        QCOMPARE(props->get(centre).value("boxOpacity").toInt(), 50);
        QVERIFY(rowNamed(ui.timers->timers(), QStringLiteral("name"), QStringLiteral("Offering")) >= 0);
        const int countdown = rowNamed(props, QStringLiteral("name"), QStringLiteral("Countdown to the New Year"));
        QVERIFY(countdown >= 0);
        QCOMPARE(props->get(countdown).value("summary").toString(), QStringLiteral("Corner countdown · New Year"));
        QCOMPARE(props->get(countdown).value("corner").toString(), QStringLiteral("bottomLeft"));
        QCOMPARE(props->get(countdown).value("size").toString(), QStringLiteral("l"));
        QVERIFY(!props->get(countdown).value("picture").toString().isEmpty());
        // Shown after the restart: the output gets the timer to count.
        QVERIFY(ui.props->show(countdown));
        const auto &layer = ui.show.scene().layer(core::show::Layer::Props).content;
        const QJsonObject part = layer.prop.value("countdown").toObject();
        QVERIFY2(!part.value("timer").toObject().isEmpty(), "the countdown lost its timer");
        QVERIFY(QFileInfo::exists(QUrl(part.value("image").toString()).toLocalFile()));

        bool theme = false;
        for (const QVariant &t : ui.themes->themes())
            theme = theme || t.toMap().value("name").toString() == QLatin1String("New scripture theme");
        QVERIFY(theme);
        QCOMPARE(ui.controller->messageOptions().value("place").toString(), QStringLiteral("bottom"));
        QCOMPARE(ui.controller->messageOptions().value("boxOpacity").toInt(), 25);

        QDir(files).removeRecursively();
    }

    // A service on a real lumen-render, driven from the operator window: a
    // song's slides with the keyboard, a lower third, a message, then the
    // F-keys (Clear Props, Clear Msg, Black, Logo, Clear All), each looked at
    // on the output's own picture.
    void serviceOnTheRealOutput()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        RenderLink::Options options;
        options.serverName = QStringLiteral("lumen-test-") + QUuid::createUuid().toString(QUuid::Id128).left(12);
        options.executable = QStringLiteral(LUMEN_RENDER_PATH);
        options.arguments = {QStringLiteral("--windowed"), QStringLiteral("--test-mode")};
        RenderLink link(options);
        auto started = link.start();
        QVERIFY2(started.ok(), started.ok() ? "" : qPrintable(started.error().message));
        OutputBridge bridge(ui.show, link);
        QVERIFY(bridge.attach().ok());
        QTemporaryDir dir;
        const auto frame = [&]() -> QImage {
            const quint64 sequence = ui.show.scene().sequence;
            QDeadlineTimer deadline(5000);
            while (!deadline.hasExpired()) {
                auto status = link.request({{"cmd", "status"}}, 1000);
                if (status.ok() && quint64(status.value().value(QStringLiteral("presentedSequence")).toInteger()) >= sequence)
                    break;
                QTest::qWait(30);
            }
            // The slide's fade, fades of props and messages, pictures loading.
            QTest::qWait(ui.controller->transitionMs() + 150);
            const QString path = dir.filePath(QStringLiteral("frame.png"));
            auto grabbed = link.request({{"cmd", "grab"}, {"path", path}}, 3000);
            return grabbed.ok() ? QImage(path) : QImage();
        };
        const auto band = [](const QImage &image, double top, double bottom) {
            return test::pixelsBrighterThan(image.copy(0, int(top * image.height()), image.width(),
                                                       int((bottom - top) * image.height())), 120);
        };

        QImage empty = frame();
        QVERIFY(!empty.isNull());
        QCOMPARE(test::pixelsBrighterThan(empty, 40), 0);

        auto *plan = qobject_cast<app::RowModel *>(ui.controller->plan());
        QVERIFY(ui.click(QStringLiteral("planItem-%1").arg(rowNamed(plan, QStringLiteral("title"), QStringLiteral("Amazing Grace")))));
        QVERIFY(ui.click(QStringLiteral("slide-0")));
        QImage first = frame();
        QVERIFY2(test::textPixels(first) > 500, "the first slide's words are not on the output");
        ui.key(Qt::Key_Space);
        QCOMPARE(ui.controller->liveSlide(), 1);
        QImage second = frame();
        QVERIFY2(test::textPixels(second) > 500 && second != first, "Space did not change the output");

        // A lower third: something new in the bottom fifth.
        QVERIFY(ui.props->addLowerThird(QStringLiteral("Pastor Ade"), QStringLiteral("Lead pastor"), "m", "left"));
        const int bottomBefore = band(second, 0.8, 1.0);
        QVERIFY(ui.props->show(0));
        QImage withProp = frame();
        QVERIFY2(band(withProp, 0.8, 1.0) > bottomBefore + 200,
                 qPrintable(QStringLiteral("bottom %1, was %2").arg(band(withProp, 0.8, 1.0)).arg(bottomBefore)));
        // A message at the top.
        QVERIFY(ui.controller->setMessageOption(QStringLiteral("place"), QStringLiteral("top")));
        const int topBefore = band(withProp, 0.0, 0.12);
        QVERIFY(ui.controller->showMessage(QStringLiteral("Car 42 please move")));
        QImage withMessage = frame();
        QVERIFY2(band(withMessage, 0.0, 0.12) > topBefore + 200,
                 qPrintable(QStringLiteral("top %1, was %2").arg(band(withMessage, 0.0, 0.12)).arg(topBefore)));

        // F3: the lower third goes, the message and words stay.
        ui.key(Qt::Key_F3);
        QImage noProps = frame();
        QVERIFY(band(noProps, 0.8, 1.0) < band(withProp, 0.8, 1.0) - 200);
        QVERIFY(band(noProps, 0.0, 0.12) > topBefore + 200);
        // F4: the message goes.
        ui.key(Qt::Key_F4);
        QImage noMessage = frame();
        QVERIFY(band(noMessage, 0.0, 0.12) <= topBefore + 50);
        QVERIFY(test::textPixels(noMessage) > 500);
        // F7: black, everything hidden; again: back (Black and Logo fade).
        ui.key(Qt::Key_F7);
        QTRY_COMPARE_WITH_TIMEOUT(test::pixelsBrighterThan(frame(), 20), 0, 3000);
        ui.key(Qt::Key_F7);
        QTRY_VERIFY_WITH_TIMEOUT(test::textPixels(frame()) > 500, 3000);
        // F6: the logo over the slide; again: the slide.
        ui.key(Qt::Key_F6);
        // (The logo alone: its name in the middle, no song credit at the bottom.)
        QTRY_VERIFY_WITH_TIMEOUT(band(frame(), 0.85, 1.0) == 0 && test::textPixels(frame()) > 200, 3000);
        ui.key(Qt::Key_F6);
        QTRY_VERIFY_WITH_TIMEOUT(test::textPixels(frame()) > 500, 3000);
        // F5: everything clear.
        ui.key(Qt::Key_F5);
        QTRY_COMPARE_WITH_TIMEOUT(test::pixelsBrighterThan(frame(), 40), 0, 3000);
        (void)link.quit();
    }

    // Space is Next again after the operator has typed somewhere: a message
    // (shown with Enter), a prop's words in Props (Enter), then the popover
    // closed by a click outside or Escape; the theme editor closed; the song
    // words window closed with Esc.
    void spaceIsNextAfterTyping()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.props->addLowerThird(QStringLiteral("Pastor Ade"), QStringLiteral("Lead pastor")));
        auto *plan = qobject_cast<app::RowModel *>(ui.controller->plan());
        QVERIFY(ui.click(QStringLiteral("planItem-%1").arg(rowNamed(plan, QStringLiteral("title"), QStringLiteral("Amazing Grace")))));
        QVERIFY(ui.click(QStringLiteral("slide-0")));
        int expected = 0;
        const auto spaceAdvances = [&](const char *after) {
            ui.settle();
            const int before = ui.controller->liveSlide();
            QCOMPARE(before, expected);
            QTest::keyClick(ui.window, Qt::Key_Space);
            QVERIFY2(ui.controller->liveSlide() == before + 1,
                     qPrintable(QStringLiteral("after %1: live slide %2, was %3").arg(QLatin1String(after))
                                    .arg(ui.controller->liveSlide()).arg(before)));
            ++expected;
        };
        spaceAdvances("going live");

        // A message, typed and shown with Enter; Escape closes the popover.
        QVERIFY(ui.click(QStringLiteral("messageButton")));
        QTRY_VERIFY(ui.item(QStringLiteral("messageText")) && ui.item(QStringLiteral("messageText"))->hasActiveFocus());
        for (const char c : QByteArray("Car 42"))
            QTest::keyClick(ui.window, c);
        QTest::keyClick(ui.window, Qt::Key_Return);
        QCOMPARE(ui.controller->messageShown(), QStringLiteral("Car 42"));
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!ui.item(QStringLiteral("messagePopover"))->isVisible());
        spaceAdvances("a message");

        // A prop's name changed in Props (Enter), the popover closed by a click
        // outside it.
        QVERIFY(ui.click(QStringLiteral("propsButton")));
        QVERIFY(ui.click(QStringLiteral("propColours-0")));
        QVERIFY(ui.click(QStringLiteral("propText-0-line1Text")));
        QTRY_VERIFY(ui.item(QStringLiteral("propText-0-line1Text"))->hasActiveFocus());
        QTest::keyClick(ui.window, Qt::Key_End);
        for (const char c : QByteArray(" A."))
            QTest::keyClick(ui.window, c);
        QTest::keyClick(ui.window, Qt::Key_Return);
        QTRY_COMPARE(qobject_cast<app::RowModel *>(ui.props->props())->get(0).value("line1").toString(),
                     QStringLiteral("Pastor Ade A."));
        // (Where the popover is not: the library's bottom right corner.)
        QTest::mouseClick(ui.window, Qt::LeftButton, {}, QPoint(ui.window->width() - 8, ui.window->height() - 8));
        QTRY_VERIFY(!ui.item(QStringLiteral("propsPopover"))->property("active").toBool());
        spaceAdvances("a prop's words");

        // The theme editor, opened and closed.
        QVERIFY(ui.click(QStringLiteral("libraryTab-4")));
        QQuickItem *themeDialog = ui.item(QStringLiteral("themeDialog"));
        QTRY_VERIFY(themeDialog->isVisible());
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!themeDialog->isVisible());
        spaceAdvances("the theme editor");

        // The song words window, closed with Esc.
        ui.item(QStringLiteral("library"))->setProperty("page", 0);
        QVERIFY(ui.click(QStringLiteral("newSongButton")));
        QTRY_VERIFY(ui.item(QStringLiteral("songWordsDialog")) && ui.item(QStringLiteral("songWordsDialog"))->isVisible());
        QQuickWindow *words = ui.item(QStringLiteral("songWordsDialog"))->window();
        if (words != ui.window) {
            QTest::keyClick(words, Qt::Key_Escape);
            QTRY_VERIFY(!words->isVisible());
            ui.window->requestActivate();
            QVERIFY(QTest::qWaitForWindowActive(ui.window));
        } else {
            QTest::keyClick(ui.window, Qt::Key_Escape);
        }
        QTRY_VERIFY(!ui.item(QStringLiteral("songWordsDialog")) || !ui.item(QStringLiteral("songWordsDialog"))->isVisible());
        spaceAdvances("the song words window");
    }

    // The main window's regions, the Props popover's Edit panels and + New
    // prop forms, the Timers form for a date, the theme editor and the song
    // words window, in each language, on the smallest supported window.
    // The safety keys (F1-F7, Black) and Ctrl+B work while the theme editor is
    // open; typing a theme's name there (letters, Space) does not move the show.
    void safetyKeysInTheThemeEditor()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        auto *plan = qobject_cast<app::RowModel *>(ui.controller->plan());
        QVERIFY(ui.click(QStringLiteral("planItem-%1").arg(rowNamed(plan, QStringLiteral("title"), QStringLiteral("Amazing Grace")))));
        QVERIFY(ui.click(QStringLiteral("slide-0")));
        QCOMPARE(ui.controller->liveSlide(), 0);

        QVERIFY(ui.click(QStringLiteral("libraryTab-4")));
        QQuickItem *themeDialog = ui.item(QStringLiteral("themeDialog"));
        QTRY_VERIFY(themeDialog->isVisible());
        QQuickItem *name = ui.item(QStringLiteral("themeName"));
        QVERIFY(name);
        const QString before = name->property("text").toString();
        QVERIFY(ui.click(QStringLiteral("themeName")));
        QTRY_VERIFY(name->hasActiveFocus());
        QTest::keyClick(ui.window, Qt::Key_End);
        for (const char c : QByteArray(" bvc"))
            QTest::keyClick(ui.window, c);
        QCOMPARE(name->property("text").toString(), before + QStringLiteral(" bvc"));
        QCOMPARE(ui.controller->liveSlide(), 0);
        QVERIFY(!ui.controller->blackOn());

        // F7: Black, and back; F6: Logo, and back.
        ui.key(Qt::Key_F7);
        QTRY_VERIFY(ui.controller->blackOn());
        ui.key(Qt::Key_F7);
        QTRY_VERIFY(!ui.controller->blackOn());
        ui.key(Qt::Key_F6);
        QTRY_VERIFY(ui.controller->logoOn());
        ui.key(Qt::Key_F6);
        QTRY_VERIFY(!ui.controller->logoOn());
        QVERIFY(themeDialog->isVisible());

        // Ctrl+B asks for scripture search.
        QSignalSpy scripture(ui.controller.get(), &app::OperatorController::scriptureRequested);
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_COMPARE(scripture.count(), 1);
    }

    void windowFitsInEveryLanguage_data() { popoversFitInEveryLanguage_data(); }
    void windowFitsInEveryLanguage()
    {
        QFETCH(QString, language);
        auto bibles = core::scripture::BibleStore::open(QStringLiteral(LUMEN_BIBLES_DB), true);
        QVERIFY(bibles.ok());
        OperatorHarness ui;
        ui.bibles = bibles.value().get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.language->choose(language));
        ui.window->resize(1024, 697);
        QTRY_COMPARE(ui.window->size(), QSize(1024, 697));
        ui.controller->importMedia({QUrl::fromLocalFile(media("clip-360p-h264.mp4")),
                                    QUrl::fromLocalFile(media("bars-720p.png"))});
        ui.controller->setLogoMedia(media("bars-720p.png"));
        QVERIFY(ui.props->addLowerThird(QStringLiteral("Pastor Ade"), QStringLiteral("Lead pastor")));
        QVERIFY(ui.props->addCentre(QStringLiteral("Sermon"), QStringLiteral("Walking in faith"), "bottom", "m"));
        QVERIFY(ui.props->addBug(QUrl::fromLocalFile(media("bars-720p.png")), QStringLiteral("topRight")));
        QVERIFY(ui.timers->addDateTime(QStringLiteral("New Year"), QStringLiteral("newYear"), QString()));
        QString timer;
        for (const QVariant &choice : ui.props->timerChoices())
            if (choice.toMap().value("name") == QLatin1String("New Year"))
                timer = choice.toMap().value("id").toString();
        QVERIFY(ui.props->addCountdown(QStringLiteral("New Year"), QString(), timer, "bottomRight", "m"));
        QVERIFY(ui.click(QStringLiteral("planItem-2")));
        ui.settle();

        const auto check = [&](const QString &what, QQuickItem *container) {
            QVERIFY2(container && container->isVisible(), qPrintable(what));
            const QRectF area = sceneRectOf(container);
            QVERIFY2(QRectF(0, 0, ui.window->width(), ui.window->height()).adjusted(-0.5, -0.5, 0.5, 0.5).contains(area)
                         || container->window() != ui.window,
                     qPrintable(what + QStringLiteral(" outside the window")));
            const QStringList over = spills(container, area);
            QVERIFY2(over.isEmpty(), qPrintable(QStringLiteral("%1 (right %2): ").arg(what).arg(area.right())
                                                + over.mid(0, 6).join(QStringLiteral("; "))));
        };

        check(QStringLiteral("toolbar"), ui.item(QStringLiteral("toolbar")));
        check(QStringLiteral("service plan"), ui.item(QStringLiteral("servicePlan")));
        // With Undo showing (after a change to the plan) too.
        QVERIFY(ui.controller->moveItem(3, 4));
        ui.settle();
        QVERIFY(ui.item(QStringLiteral("planUndo"))->isVisible());
        check(QStringLiteral("service plan with Undo"), ui.item(QStringLiteral("servicePlan")));
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
            ui.window->grabWindow().save(QStringLiteral("%1/audit-window-%2.png").arg(dir, language));
        check(QStringLiteral("preview and live"), ui.item(QStringLiteral("previewLive")));
        QQuickItem *library = ui.item(QStringLiteral("library"));
        for (int page : {0, 1, 2, 3}) {
            library->setProperty("page", page);
            if (page == 2)
                QVERIFY(ui.controller->showMedia(mediaRow(*ui.controller, QStringLiteral("clip-360p-h264"))));
            ui.settle();
            check(QStringLiteral("library page %1").arg(page), library);
        }

        // Props: every Edit panel open, then each + New prop form.
        QVERIFY(ui.click(QStringLiteral("propsButton")));
        ui.settle();
        for (int row = 0; row < 4; ++row)
            QVERIFY(ui.click(QStringLiteral("propColours-%1").arg(row)));
        for (const char *tab : {"newPropTab-lowerThird", "newPropTab-centre", "newPropTab-bug", "newPropTab-countdown"}) {
            QVERIFY(ui.click(QLatin1String(tab)));
            ui.settle();
            check(QStringLiteral("props: ") + QLatin1String(tab), ui.item(QStringLiteral("propsPopover")));
        }
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));

        // Timers: the form for a date.
        QVERIFY(ui.click(QStringLiteral("timersButton")));
        QVERIFY(ui.click(QStringLiteral("timerMode-countdownToDateTime")));
        ui.settle();
        check(QStringLiteral("timers, until a date"), ui.item(QStringLiteral("timersPopover")));
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));

        // The theme editor.
        QVERIFY(ui.click(QStringLiteral("libraryTab-4")));
        QQuickItem *themeDialog = ui.item(QStringLiteral("themeDialog"));
        QTRY_VERIFY(themeDialog->isVisible());
        ui.settle();
        check(QStringLiteral("theme editor"), themeDialog);
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!themeDialog->isVisible());

        // The song words window (New song…).
        library->setProperty("page", 0);
        ui.settle();
        QVERIFY(ui.click(QStringLiteral("newSongButton")));
        QTRY_VERIFY(ui.item(QStringLiteral("songWordsDialog")));
        QQuickItem *words = ui.item(QStringLiteral("songWordsDialog"));
        QTRY_VERIFY(words->isVisible());
        ui.settle();
        check(QStringLiteral("song words"), words);
        QTest::keyClick(words->window(), Qt::Key_Escape);
        QTRY_VERIFY(!words->isVisible());

        // The scripture window (Ctrl+B) at its smallest, with a passage and a
        // second translation side by side.
        ui.window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(ui.window));
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(ui.item(QStringLiteral("scriptureDialog")));
        QQuickItem *scripture = ui.item(QStringLiteral("scriptureDialog"));
        QQuickWindow *scriptureWindow = scripture->window();
        scriptureWindow->resize(scriptureWindow->minimumSize().isValid() && !scriptureWindow->minimumSize().isEmpty()
                                    ? scriptureWindow->minimumSize() : QSize(640, 420));
        ui.scripture->lookup(QStringLiteral("John 3:16-18"));
        ui.scripture->setSecondTranslation(1);
        ui.settle();
        QTest::qWait(100);
        check(QStringLiteral("scripture window"), scripture);
    }

    // Every popover and menu, in each language the window speaks, on the
    // smallest supported window: inside the window, and no words running past
    // its right side (French and Portuguese labels are the longest).
    void popoversFitInEveryLanguage_data()
    {
        QTest::addColumn<QString>("language");
        for (const char *code : {"en", "fr", "es", "pt"})
            QTest::newRow(code) << QString::fromLatin1(code);
    }
    void popoversFitInEveryLanguage()
    {
        QFETCH(QString, language);
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.language->choose(language));
        ui.window->resize(1024, 697);
        QTRY_COMPARE(ui.window->size(), QSize(1024, 697));
        // Something in each list, so rows and their buttons are drawn.
        QVERIFY(ui.props->addLowerThird(QStringLiteral("Pastor Ade"), QStringLiteral("Lead pastor")));
        QVERIFY(ui.props->addCentre(QStringLiteral("Sermon"), QStringLiteral("Walking in faith"), "bottom", "m"));
        QVERIFY(ui.click(QStringLiteral("planItem-2")));
        ui.settle();

        const auto sceneRect = [](QQuickItem *item) {
            return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
        };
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
            {"sharePopover", [&] { planEntry("planShare"); }},
            {"remotePopover", [&] { planEntry("planRemote"); }},
            {"screensPopover", [&] { QVERIFY(QMetaObject::invokeMethod(ui.screens.get(), "openSetup")); }},
            {"planMenu", [&] { QVERIFY(ui.click(QStringLiteral("planMenuButton"))); }},
            {"outputConfirm", [&] { ui.item(QStringLiteral("outputConfirm"))->setVisible(true); }},
        };
        const QRectF windowRect(0, 0, ui.window->width(), ui.window->height());
        for (const Case &c : cases) {
            c.open();
            QQuickItem *popup = nullptr;
            QTRY_VERIFY2((popup = popupOf(QString::fromLatin1(c.name))) && popup->isVisible(), c.name);
            QTRY_COMPARE(popup->scale(), 1.0);
            ui.settle();
            const QRectF r = sceneRect(popup);
            QVERIFY2(windowRect.adjusted(-0.5, -0.5, 0.5, 0.5).contains(r),
                     qPrintable(QStringLiteral("%1 at %2,%3 %4x%5").arg(QLatin1String(c.name)).arg(r.x()).arg(r.y())
                                    .arg(r.width()).arg(r.height())));
            QStringList over;
            std::function<void(QQuickItem *)> walk = [&](QQuickItem *item) {
                if (!item->isVisible() || item->opacity() == 0)
                    return;
                if (item != popup && item->width() > 0) {
                    qreal right = sceneRect(item).right();
                    // Words wider than their box, neither elided nor wrapped,
                    // spill past it.
                    if (item->inherits("QQuickText") && item->property("elide").toInt() == 0
                        && item->property("wrapMode").toInt() == 0) {
                        const qreal spill = item->property("contentWidth").toReal() - item->width();
                        if (spill > 1 && item->property("horizontalAlignment").toInt() == Qt::AlignLeft)
                            right += spill;
                    }
                    if (right > r.right() + 1)
                        over << QStringLiteral("%1 '%2' \"%3\" to %4")
                                    .arg(QString::fromLatin1(item->metaObject()->className()), item->objectName(),
                                         item->property("text").toString().left(40))
                                    .arg(right);
                }
                for (QQuickItem *child : item->childItems())
                    walk(child);
            };
            walk(popup);
            if (!over.isEmpty()) {
                std::function<void(QQuickItem *, int)> dump = [&](QQuickItem *item, int depth) {
                    if (depth > 6 || !item->isVisible()) return;
                    qInfo().noquote() << QString(depth * 2, u' ') << item->metaObject()->className() << item->objectName()
                             << sceneRect(item) << item->implicitWidth() << item->property("text").toString().left(20);
                    for (QQuickItem *child : item->childItems()) dump(child, depth + 1);
                };
                dump(popup, 0);
            }
            QVERIFY2(over.isEmpty(), qPrintable(QLatin1String(c.name) + QStringLiteral(" (right %1): ").arg(r.right())
                                                + over.mid(0, 6).join(QStringLiteral("; "))));
            if (QByteArray(c.name) == "screensPopover")
                QVERIFY(QMetaObject::invokeMethod(ui.screens.get(), "close"));
            else if (QByteArray(c.name) == "outputConfirm")
                popup->setVisible(false);
            else
                QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));
            QTRY_VERIFY2(!popupOf(QString::fromLatin1(c.name)) || !popupOf(QString::fromLatin1(c.name))->isVisible(),
                         c.name);
        }
    }
};

QTEST_MAIN(TestFeatureAudit)
#include "tst_feature_audit.moc"
