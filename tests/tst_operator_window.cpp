#include <cmath>
#include "operatorharness.h"
#include "planprint.h"
#include <QUrl>
#include <QFile>
#include "usagelog.h"
#include "language.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include "backups.h"
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QSettings>
#include <QTest>

using namespace lumen;
using namespace lumen::core::show;
using lumen::test::OperatorHarness;

// The operator window driven like an operator would: mouse clicks and keys.
class TestOperatorWindow : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<OperatorHarness> m_ui;

    QString onAir() const
    {
        const Content &content = m_ui->show.scene().layer(Layer::Slide).content;
        return content.kind == Content::Kind::Text ? content.text : QString();
    }

    void open(bool editAvailable = false)
    {
        m_ui = std::make_unique<OperatorHarness>();
        QString error;
        QVERIFY2(m_ui->load(editAvailable, &error), qPrintable(error));
        // What starting sent (the default Fade): what follows must add nothing.
        m_started = m_ui->show.scene().sequence;
    }
    quint64 m_started = 0;

private slots:
    // Remembered settings (tile size) need a name to be kept under: on
    // Windows QSettings keeps nothing without one. Its own, so a real
    // Lumen's settings are never touched.
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_operator_window"));
        QSettings().remove(QStringLiteral("view"));
        QSettings().remove(QStringLiteral("show")); // the defaults, as on a new installation
    }

    void init()
    {
        // Any warning fails, except Qt's note that a missing font family
        // made font lookup slow (macOS, where "Sans Serif" does not exist).
        QTest::failOnWarning(QRegularExpression(QStringLiteral("^(?!Populating font family aliases took ).*")));
    }

    void cleanup() { m_ui.reset(); }

    void clickingAPlanItemShowsItsSlides()
    {
        open();
        QVERIFY(m_ui->click("planItem-2"));
        QCOMPARE(m_ui->controller->currentItem(), 2);
        QCOMPARE(m_ui->controller->itemTitle(), QStringLiteral("Amazing Grace"));
        QTRY_VERIFY(m_ui->item("slide-8"));
        QCOMPARE(m_ui->show.scene().sequence, m_started); // nothing went live
    }

    void clickingASlideSendsItLive()
    {
        open();
        m_ui->click("planItem-2");
        QTRY_VERIFY(m_ui->item("slide-2"));
        QVERIFY(m_ui->click("slide-2"));
        QVERIFY(onAir().startsWith(QLatin1String("'Twas grace")));
        QTRY_COMPARE(m_ui->item("slide-2")->property("status").toString(), QStringLiteral("live"));
        QCOMPARE(m_ui->item("slide-3")->property("status").toString(), QStringLiteral("next"));
        QTRY_COMPARE(m_ui->item("liveFrame")->property("text").toString(), onAir());
    }

    void keysDriveTheShow()
    {
        open();
        m_ui->click("planItem-2");
        m_ui->key(Qt::Key_Space);
        QVERIFY(onAir().startsWith(QLatin1String("Amazing grace!")));
        m_ui->key(Qt::Key_Right);
        QVERIFY(onAir().startsWith(QLatin1String("I once was lost")));
        m_ui->key(Qt::Key_Left);
        QVERIFY(onAir().startsWith(QLatin1String("Amazing grace!")));
        m_ui->key(Qt::Key_V);
        m_ui->key(Qt::Key_3);
        QVERIFY(onAir().startsWith(QLatin1String("Through many dangers")));
        m_ui->key(Qt::Key_T); // the Tag
        QCOMPARE(onAir(), QStringLiteral("Was blind, but now I see."));
        m_ui->key(Qt::Key_F7);
        QVERIFY(m_ui->controller->blackOn());
        m_ui->key(Qt::Key_F7);
        m_ui->key(Qt::Key_PageDown);
        QCOMPARE(m_ui->controller->currentItem(), 3);
    }

    void toolbarButtonsWork()
    {
        open();
        m_ui->click("planItem-2");
        m_ui->key(Qt::Key_Space);
        QVERIFY(m_ui->click("black"));
        QVERIFY(m_ui->show.scene().black);
        QVERIFY(m_ui->click("black"));
        QVERIFY(m_ui->click("logo"));
        QVERIFY(m_ui->show.scene().logo);
        QVERIFY(m_ui->click("clearSlide"));
        QVERIFY(onAir().isEmpty());
        QVERIFY(m_ui->click("nextSlide"));
        QVERIFY(onAir().startsWith(QLatin1String("I once was lost")));
        QVERIFY(m_ui->click("previousSlide"));
        QVERIFY(onAir().startsWith(QLatin1String("Amazing grace!")));
        QVERIFY(m_ui->click("clearAll"));
        QVERIFY(onAir().isEmpty());
    }

    // One Clear menu holds every layer (Background, Slide, Props, Message,
    // All); each item clears its layer, keeps its old name, and the toolbar
    // (Clear, Logo, Black and the output lights) stays inside the window
    // even at 800 px.
    void clearMenuHoldsEveryLayer()
    {
        open();
        QVERIFY(m_ui->item("clearMenuButton")->isVisible());
        QVERIFY(!m_ui->item("clearMenu")->isVisible());
        // (As on a screen smaller than the window's minimum size.)
        QTest::ignoreMessage(QtWarningMsg, "This plugin does not support propagateSizeHints()");
        m_ui->window->setMinimumWidth(800);
        m_ui->window->resize(800, m_ui->window->height());
        QTRY_COMPARE(m_ui->window->width(), 800);
        m_ui->settle();
        // The bar has laid itself out for the new width.
        QTRY_VERIFY(m_ui->item("outputsCapsule")->mapToScene(QPointF(m_ui->item("outputsCapsule")->width(), 0)).x()
                    <= 800);
        const QRectF window(0, 0, m_ui->window->width(), m_ui->window->height());
        for (const char *name : {"timersButton", "propsButton", "messageButton", "clearMenuButton", "logo",
                                 "black", "output-0", "output-1", "output-2"}) {
            QQuickItem *item = m_ui->item(QLatin1String(name));
            QVERIFY2(item && item->isVisible(), name);
            const QRectF r = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
            QVERIFY2(window.contains(r), qPrintable(QStringLiteral("%1 at %2..%3 of %4").arg(QLatin1String(name))
                                                        .arg(r.left()).arg(r.right()).arg(window.right())));
        }

        m_ui->click("planItem-2");
        m_ui->key(Qt::Key_Space);
        QVERIFY(!onAir().isEmpty());
        QVERIFY(m_ui->click("clearMenuButton"));
        QTRY_VERIFY(m_ui->item("clearMenu")->isVisible());
        for (const char *name : {"clearBackground", "clearSlide", "clearProps", "clearMessages", "clearAll"})
            QVERIFY2(m_ui->item(QLatin1String(name)) && m_ui->item(QLatin1String(name))->isVisible(), name);
        QTRY_COMPARE(m_ui->item("clearMenu")->opacity(), 1.0);
        QVERIFY(m_ui->click("clearMenu-slide"));
        QVERIFY(onAir().isEmpty());
        QVERIFY(!m_ui->item("clearMenu")->isVisible());

        // A click anywhere else closes the menu.
        QVERIFY(m_ui->click("clearMenuButton"));
        QTRY_VERIFY(m_ui->item("clearMenu")->isVisible());
        QTest::mouseClick(m_ui->window, Qt::LeftButton, {}, QPoint(400, 400));
        QTRY_VERIFY(!m_ui->item("clearMenu")->isVisible());
    }

    // Typing in the library search must never change the screen: letters,
    // numbers and Space are typing there. The F-keys (Clear, Logo, Black)
    // are not typing and always work, so the operator can black the screen
    // from anywhere. (Until the QA pass of 2026-11-26 F7 was blocked here
    // too; changed because a safety key that sometimes does nothing is
    // unsafe. See docs/decisions.md.)
    void shortcutsPauseWhileSearching()
    {
        open();
        m_ui->click("planItem-2");
        QVERIFY(m_ui->click("librarySearch"));
        QTRY_VERIFY(m_ui->item("searchInput")->hasActiveFocus());
        for (const char c : QByteArray("grace c 3"))
            QTest::keyClick(m_ui->window, c);
        QCOMPARE(m_ui->show.scene().sequence, m_started);
        QCOMPARE(m_ui->item("searchInput")->property("text").toString(), QStringLiteral("grace c 3"));
        // Clicking into it again highlights the search, to type a new one over.
        m_ui->item("searchInput")->setFocus(false);
        QVERIFY(m_ui->click("librarySearch"));
        QTRY_COMPARE(m_ui->item("searchInput")->property("selectedText").toString(), QStringLiteral("grace c 3"));
        m_ui->key(Qt::Key_F7);
        QVERIFY(m_ui->show.scene().black);
        QCOMPARE(m_ui->item("searchInput")->property("text").toString(), QStringLiteral("grace c 3"));
        m_ui->key(Qt::Key_F7);
        QVERIFY(!m_ui->show.scene().black);

        m_ui->key(Qt::Key_Escape); // back to the show
        QTRY_VERIFY(!m_ui->item("searchInput")->hasActiveFocus());
        m_ui->key(Qt::Key_Space);
        QVERIFY(onAir().startsWith(QLatin1String("Amazing grace!")));
    }

    // Closing a popover, or clicking a library card or row, gives the
    // keyboard back to the show; Escape closes the open popover.
    void keyboardComesBack()
    {
        open();
        m_ui->click("planItem-2");
        QVERIFY(m_ui->click("timersButton"));
        QTRY_VERIFY(m_ui->item("timersPopover")->property("active").toBool());
        m_ui->key(Qt::Key_Escape);
        QTRY_VERIFY(!m_ui->item("timersPopover")->property("active").toBool());
        m_ui->key(Qt::Key_Space);
        QVERIFY(onAir().startsWith(QLatin1String("Amazing grace!")));

        // A song row clicked after searching: Space is the show's again.
        QVERIFY(m_ui->click("librarySearch"));
        QTRY_VERIFY(m_ui->item("searchInput")->hasActiveFocus());
        QVERIFY(m_ui->clickSongRow(QStringLiteral("Holy, Holy, Holy")));
        QTRY_VERIFY(!m_ui->item("searchInput")->hasActiveFocus());
        m_ui->key(Qt::Key_Space);
        QVERIFY2(onAir().startsWith(QLatin1String("Holy, holy, holy")), qPrintable(onAir()));
    }

    // A new (empty) plan leaves no old slides in the grid. (Edit mode and
    // Use as background: tst_media, which handles real videos.)
    void emptyPlanClearsTheGrid()
    {
        open(true);
        m_ui->click("planItem-2");
        QVERIFY(m_ui->controller->slides()->property("count").toInt() > 0);
        QVERIFY(m_ui->controller->newPlan(QStringLiteral("Empty")));
        QCOMPARE(m_ui->controller->slides()->property("count").toInt(), 0);
    }

    // Restoring a backup asks first and says what the backup holds; only
    // "Restore and restart" restarts.
    void restoreIsConfirmed()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("library.db"));
        auto db = core::data::Database::open(path);
        QVERIFY(db.ok());
        QVERIFY(app::seedSampleService(*db.value()).ok());
        m_ui = std::make_unique<OperatorHarness>();
        QString error;
        QVERIFY2(m_ui->load(false, &error, std::move(db).value()), qPrintable(error));
        app::Backups backups(m_ui->database(), dir.filePath(QStringLiteral("backups")));
        QVERIFY(backups.backUpNow().ok());
        m_ui->controller->attachBackups(backups, path, dir.filePath(QStringLiteral("imported")));
        auto *rows = qobject_cast<app::RowModel *>(m_ui->controller->backups());
        QCOMPARE(rows->count(), 1);
        QVERIFY2(rows->get(0).value("contents").toString().contains(QStringLiteral("plan")),
                 qPrintable(rows->get(0).value("contents").toString()));

        QSignalSpy restart(m_ui->controller.get(), &app::OperatorController::restartRequested);
        QVERIFY(m_ui->click("planMenuButton"));
        QTRY_VERIFY(m_ui->item("planRestore"));
        QVERIFY(m_ui->click("planRestore"));
        QTRY_VERIFY(m_ui->item("backup-0") && m_ui->item("backup-0")->isVisible());
        QVERIFY(m_ui->click("backup-0"));
        QTRY_VERIFY(m_ui->item("confirmRestore") && m_ui->item("confirmRestore")->isVisible());
        QCOMPARE(restart.count(), 0); // nothing yet
        QVERIFY(m_ui->click("cancelRestore"));
        QCOMPARE(restart.count(), 0);

        QVERIFY(m_ui->click("planMenuButton"));
        QVERIFY(m_ui->click("planRestore"));
        QVERIFY(m_ui->click("backup-0"));
        QVERIFY(m_ui->click("confirmRestore"));
        QCOMPARE(restart.count(), 1);
        m_ui.reset(); // before the backups and the folder go
    }

    // Live shows what the audience sees: Black and the Logo cover it, and it
    // says when the output is off.
    void liveShowsOverrides()
    {
        open();
        m_ui->controller->setOutputConnected(true);
        m_ui->click("planItem-2");
        m_ui->key(Qt::Key_Space);
        QQuickItem *cover = m_ui->item("liveOverride");
        QVERIFY(cover && !cover->isVisible());
        m_ui->key(Qt::Key_F7);
        QTRY_VERIFY(cover->isVisible());
        m_ui->key(Qt::Key_F7);
        QTRY_VERIFY(!cover->isVisible());
        QVERIFY(!m_ui->item("liveOutputOff")->isVisible());
        m_ui->controller->setOutputConnected(false);
        QTRY_VERIFY(m_ui->item("liveOutputOff")->isVisible());
    }

    // Page Down skips headers, and from a library song goes back to the plan
    // after the item that was live.
    void pageDownSkipsHeadersAndReturnsToThePlan()
    {
        open();
        m_ui->controller->selectItem(1);
        QVERIFY(m_ui->controller->addHeader(QStringLiteral("Worship"))); // item 2 now
        m_ui->controller->selectItem(1);
        m_ui->key(Qt::Key_PageDown);
        QCOMPARE(m_ui->controller->currentItem(), 3); // not the header
        m_ui->key(Qt::Key_PageUp);
        QCOMPARE(m_ui->controller->currentItem(), 1);

        m_ui->controller->selectItem(3);
        QVERIFY(m_ui->controller->goLive(0));
        QVERIFY(m_ui->controller->showSong(0)); // a library song, not in the plan
        QVERIFY(m_ui->controller->currentItem() < 0);
        m_ui->key(Qt::Key_PageDown);
        QCOMPARE(m_ui->controller->currentItem(), 4);
    }

    // Deleting the open plan asks first; the songs stay in the library.
    void deletePlanIsConfirmed()
    {
        open();
        const int songs = m_ui->controller->songs()->property("count").toInt();
        QVERIFY(!m_ui->controller->planId().isEmpty());
        QVERIFY(m_ui->click("planMenuButton"));
        QTRY_VERIFY(m_ui->item("planDelete") && m_ui->item("planDelete")->isVisible());
        QVERIFY(m_ui->click("planDelete"));
        QTRY_VERIFY(m_ui->item("confirmDeletePlan")->isVisible());
        QVERIFY(m_ui->click("cancelDeletePlan"));
        QVERIFY(!m_ui->controller->planId().isEmpty());
        QVERIFY(m_ui->click("planMenuButton"));
        QVERIFY(m_ui->click("planDelete"));
        QVERIFY(m_ui->click("confirmDeletePlan"));
        QTRY_VERIFY(m_ui->controller->planId().isEmpty());
        QCOMPARE(m_ui->controller->songs()->property("count").toInt(), songs);

        // Return in the library search: the first song found, in Preview.
        QVERIFY(m_ui->click("librarySearch"));
        for (const char c : QByteArray("holy"))
            QTest::keyClick(m_ui->window, c);
        QTest::keyClick(m_ui->window, Qt::Key_Return);
        QTRY_COMPARE(m_ui->controller->itemTitle(), QStringLiteral("Holy, Holy, Holy"));
        QTRY_VERIFY(!m_ui->item("searchInput")->hasActiveFocus());
    }

    // A video the output could not play: Live says so (from the output's
    // status), and stops saying so once the output no longer reports it.
    void liveSaysWhenAVideoFails()
    {
        open();
        // A video on the screen (no renderer in this test: only what Live says).
        m_ui->show.setContent(Layer::Media, Content::video(QStringLiteral("/media/offering.mp4"), false, 1.0));
        const Content media = m_ui->show.scene().layer(Layer::Media).content;
        QCOMPARE(media.kind, Content::Kind::Video);
        QVERIFY(m_ui->controller->liveProblem().isEmpty());
        QVERIFY(!m_ui->item("liveProblem")->isVisible());

        m_ui->controller->setOutputStatus(
            {{"videoErrors", QJsonArray{QJsonObject{{"path", media.videoPath}, {"message", "Could not open file"}}}}});
        QVERIFY(m_ui->controller->liveProblem().contains(QStringLiteral("Could not open file")));
        QVERIFY(m_ui->controller->liveProblem().contains(QFileInfo(media.videoPath).fileName()));
        QTRY_VERIFY(m_ui->item("liveProblem")->isVisible());
        m_ui->controller->setOutputStatus({});
        QTRY_VERIFY(!m_ui->item("liveProblem")->isVisible());
    }

    // Escape closes the Plan menu and the Transition list; with no plan
    // open, the plan actions are disabled rather than doing nothing.
    void escapeClosesMenus()
    {
        open();
        QVERIFY(m_ui->click("planMenuButton"));
        QTRY_VERIFY(m_ui->item("planMenu")->isVisible());
        m_ui->key(Qt::Key_Escape);
        QTRY_VERIFY(!m_ui->item("planMenu")->isVisible());
        QVERIFY(m_ui->click("transitionBox"));
        QTRY_VERIFY(m_ui->item("transitionMenu")->isVisible());
        m_ui->key(Qt::Key_Escape);
        QTRY_VERIFY(!m_ui->item("transitionMenu")->isVisible());

        QVERIFY(m_ui->click("planMenuButton"));
        QVERIFY(m_ui->click("planDelete"));
        QVERIFY(m_ui->click("confirmDeletePlan"));
        QTRY_VERIFY(m_ui->controller->planId().isEmpty());
        QVERIFY(m_ui->click("planMenuButton"));
        QTRY_VERIFY(m_ui->item("planRename"));
        QVERIFY(!m_ui->item("planRename")->isEnabled());
        QVERIFY(!m_ui->item("planExport")->isEnabled());
        QVERIFY(m_ui->item("planNew")->isEnabled());
    }

    QString planTitle(int index) const
    {
        QQuickItem *row = m_ui->item(QStringLiteral("planItem-%1").arg(index));
        return row ? row->property("title").toString() : QString();
    }

    // Songs dragged from the library land where they are dropped; plan
    // items dragged up or down move; + Add shows where to find things.
    void dragAndDropOntoThePlan()
    {
        open();
        const int count = m_ui->controller->plan()->property("count").toInt();
        QVERIFY(count > 4);
        const QString second = planTitle(1);
        const QString song = m_ui->item(QStringLiteral("songRow-0"))->property("cells").toList().front().toString();

        // Dropped on the top half of item 1: it becomes item 1.
        QVERIFY(m_ui->drag("songRow-0", "planItem-1", {0.5, 0.2}));
        QTRY_COMPARE(m_ui->controller->plan()->property("count").toInt(), count + 1);
        QTRY_COMPARE(planTitle(1), song);
        QCOMPARE(planTitle(2), second);
        QVERIFY(!m_ui->item("dragGhost")->isVisible());
        QVERIFY(!m_ui->item("planDropLine")->isVisible());
        QCOMPARE(m_ui->show.scene().sequence, m_started); // nothing went live

        // Item 3 dragged above item 0.
        const QString third = planTitle(3);
        const QString first = planTitle(0);
        QVERIFY(m_ui->drag("planItem-3", "planItem-0", {0.5, 0.1}));
        QTRY_COMPARE(planTitle(0), third);
        QCOMPARE(planTitle(1), first);
        QCOMPARE(m_ui->controller->plan()->property("count").toInt(), count + 1);

        // A drag that ends outside the plan changes nothing.
        QVERIFY(m_ui->drag("songRow-0", "slideGrid"));
        QCOMPARE(m_ui->controller->plan()->property("count").toInt(), count + 1);

        // + Add → Song: the library's song search, ready to type.
        QVERIFY(m_ui->click("planAddButton"));
        QTRY_VERIFY(m_ui->item("addSong")->isVisible());
        QVERIFY(m_ui->click("addSong"));
        QTRY_VERIFY(!m_ui->item("planMenu")->isVisible());
        QCOMPARE(m_ui->item("library")->property("page").toInt(), 0);
        QTRY_VERIFY(m_ui->item("library")->property("searchHasFocus").toBool());

        // The same through the controller: at the top, past the end, unknown.
        const int now = m_ui->controller->plan()->property("count").toInt();
        QVERIFY(m_ui->controller->addToPlanAt(QStringLiteral("song"), 0, 0));
        QTRY_COMPARE(planTitle(0), song);
        QVERIFY(m_ui->controller->addToPlanAt(QStringLiteral("song"), 0, 999));
        QTRY_COMPARE(planTitle(now + 1), song);
        QVERIFY(!m_ui->controller->addToPlanAt(QStringLiteral("hymnal"), 0, 0));
        QCOMPARE(m_ui->controller->plan()->property("count").toInt(), now + 2);
    }

    // CCLI reporting: songs shown live are counted once a day and exported
    // as CSV from Plan > Song usage.
    void songUsageReport()
    {
        open();
        const QString amazing = m_ui->controller->plan()->property("count").toInt() > 2 ? planTitle(2) : QString();
        QCOMPARE(amazing, QStringLiteral("Amazing Grace"));
        m_ui->click("planItem-2");
        m_ui->key(Qt::Key_Space);
        m_ui->key(Qt::Key_Space); // the same song again: still once today
        QVERIFY(m_ui->click("planItem-3")); // Holy, Holy, Holy
        m_ui->key(Qt::Key_Space);
        QVERIFY(m_ui->click("planItem-1")); // not a song: not counted
        m_ui->key(Qt::Key_Space);

        // Earlier Sundays, recorded directly.
        app::UsageLog log(m_ui->database());
        m_ui->controller->selectItem(2);
        const QString id = m_ui->controller->selectedPresentationId();
        QVERIFY(log.record(id, QDate::currentDate().addDays(-7)).ok());
        QVERIFY(log.record(id, QDate::currentDate().addDays(-7)).ok()); // once a day
        QVERIFY(log.record(id, QDate::currentDate().addMonths(-8)).ok());

        auto rows = log.report(QDate::currentDate().addMonths(-3), QDate::currentDate());
        QVERIFY(rows.ok());
        QCOMPARE(int(rows.value().size()), 2);
        QCOMPARE(rows.value()[0].title, QStringLiteral("Amazing Grace"));
        QCOMPARE(rows.value()[0].uses, 2); // today and last week; not 8 months ago
        QCOMPARE(rows.value()[0].first, QDate::currentDate().addDays(-7));
        QCOMPARE(rows.value()[0].author, QStringLiteral("John Newton"));
        QCOMPARE(rows.value()[1].title, QStringLiteral("Holy, Holy, Holy"));

        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("usage.csv"));
        QVERIFY(m_ui->controller->exportSongUsage(QUrl::fromLocalFile(file), 0));
        QVERIFY(m_ui->controller->planMessage().contains(QStringLiteral("2 songs")));
        QFile csv(file);
        QVERIFY(csv.open(QIODevice::ReadOnly));
        const QStringList lines = QString::fromUtf8(csv.readAll()).remove(QChar(0xFEFF)).split(QStringLiteral("\r\n"), Qt::SkipEmptyParts);
        QCOMPARE(lines.size(), 3);
        QCOMPARE(lines[0], QStringLiteral("Title,Author,CCLI song number,Copyright,Times used,First used,Last used"));
        QVERIFY2(lines[1].startsWith(QStringLiteral("Amazing Grace,John Newton,")), qPrintable(lines[1]));
        QVERIFY(lines[1].contains(QStringLiteral(",3,") ));
        QVERIFY2(lines[2].startsWith(QStringLiteral("\"Holy, Holy, Holy\",")), qPrintable(lines[2]));

        // In the Plan menu.
        QVERIFY(m_ui->click("planMenuButton"));
        QVERIFY(m_ui->click("planUsage"));
        QTRY_VERIFY(m_ui->item("usage-3")->isVisible());
        m_ui->key(Qt::Key_Escape);
    }

    // Plan > Language: the window changes language at once, and back.
    void languageSwitchesInPlace()
    {
        open();
        app::Language &language = *m_ui->language;
        QCOMPARE(language.current(), QStringLiteral("en"));
        QVERIFY(!language.choose(QStringLiteral("xx")));
        QStringList offered;
        for (const QVariant &l : language.languages())
            offered << l.toMap().value("code").toString();
        QCOMPARE(offered, (QStringList{"en", "fr", "es", "pt"})); // drafts are not offered
        QCOMPARE(m_ui->item("black")->property("text").toString(), QStringLiteral("Black"));

        QVERIFY(m_ui->click("planMenuButton"));
        QVERIFY(m_ui->click("planLanguage"));
        QTRY_VERIFY(m_ui->item("language-fr")->isVisible());
        QVERIFY(m_ui->click("language-fr"));
        QCOMPARE(language.current(), QStringLiteral("fr"));
        QTRY_COMPARE(m_ui->item("black")->property("text").toString(), QStringLiteral("Noir"));
        QVERIFY(m_ui->item("planMenuButton")->property("text").toString() != QStringLiteral("Plan ▾")
                || QCoreApplication::translate("ServicePlanPanel", "Plan ▾") == QStringLiteral("Plan ▾"));
        // C++ words follow too (the transition names).
        const QVariantList transitions = m_ui->controller->transitions();
        QCOMPARE(transitions.front().toMap().value("name").toString(), QCoreApplication::translate("lumen::app::OperatorController", "Cut"));

        QVERIFY(language.choose(QStringLiteral("en")));
        QTRY_COMPARE(m_ui->item("black")->property("text").toString(), QStringLiteral("Black"));
    }

    // Clicking outside an open menu or popover closes it, and that click
    // does nothing else.
    void clickingOutsideCloses()
    {
        open();
        // The Plan menu: a click on a plan item closes it and selects nothing.
        QVERIFY(m_ui->click("planMenuButton"));
        QTRY_VERIFY(m_ui->item("planMenu")->isVisible());
        QVERIFY(m_ui->click("planUsage")); // inside: it works (a page of the menu)
        QTRY_VERIFY(m_ui->item("usage-3")->isVisible());
        const int before = m_ui->controller->currentItem();
        QVERIFY(m_ui->click("previewLive"));
        QTRY_VERIFY(!m_ui->item("planMenu")->isVisible());
        QCOMPARE(m_ui->controller->currentItem(), before);

        // A toolbar popover: typing inside keeps it open; a click on a slide
        // closes it without sending the slide live.
        m_ui->click("planItem-2");
        QTRY_VERIFY(m_ui->item("slide-1"));
        QVERIFY(m_ui->click("propsButton"));
        QTRY_VERIFY(m_ui->item("propLine1"));
        QVERIFY(m_ui->click("propLine1"));
        QVERIFY(m_ui->item("propsPopover")->property("active").toBool());
        // A slide whose middle the popover does not cover (it opens under its button).
        QString outside;
        {
            QQuickItem *pop = m_ui->item("propsPopover");
            const QRectF pr = pop->mapRectToScene(QRectF(0, 0, pop->width(), pop->height()));
            for (int i = 0; i < 9 && outside.isEmpty(); ++i)
                if (QQuickItem *slide = m_ui->item(QStringLiteral("slide-%1").arg(i)))
                    if (!pr.contains(slide->mapToScene(QPointF(slide->width() / 2, slide->height() / 2)))) // where the click lands
                        outside = QStringLiteral("slide-%1").arg(i);
        }
        QVERIFY2(!outside.isEmpty(), "every slide is under the popover");
        QVERIFY(m_ui->click(outside));
        QTRY_VERIFY(!m_ui->item("propsPopover")->property("active").toBool());
        QCOMPARE(m_ui->show.scene().sequence, m_started); // nothing went live

        // The toolbar still acts at once: Black with a popover open.
        QVERIFY(m_ui->click("propsButton"));
        QTRY_VERIFY(m_ui->item("propsPopover")->property("active").toBool());
        QVERIFY(m_ui->click("black"));
        QVERIFY(m_ui->controller->blackOn());
        QVERIFY(m_ui->click("black"));
        QVERIFY(m_ui->click("propsButton")); // and closes its own panel
        QTRY_VERIFY(!m_ui->item("propsPopover")->property("active").toBool());

        // The Transition list.
        QVERIFY(m_ui->click("transitionBox"));
        QTRY_VERIFY(m_ui->item("transitionMenu")->isVisible());
        QVERIFY(m_ui->click("servicePlan"));
        QTRY_VERIFY(!m_ui->item("transitionMenu")->isVisible());
        // Nothing open: clicks act as usual again.
        QVERIFY(m_ui->click("slide-1"));
        QVERIFY(m_ui->show.scene().sequence > 0);
    }

    // Auto-advance (announcement loops): each slide for its time, round and
    // round, on the item that is live even while another is selected;
    // Clear stops it.
    void autoAdvanceLoops()
    {
        open();
        QVERIFY(m_ui->click("planItem-7")); // [Sermon title]: three slides
        QVERIFY(m_ui->controller->canAutoAdvance());
        m_ui->settle();
        QVERIFY(m_ui->item("autoAdvanceRow")->isVisible());
        QVERIFY(m_ui->click("autoAdvance-5"));
        QCOMPARE(m_ui->controller->shownAutoAdvance(), 5);
        m_ui->controller->setShownAutoAdvance(1); // a second, to keep the test short
        QVERIFY(m_ui->controller->goLive(0));
        QCOMPARE(onAir(), QStringLiteral("[Sermon title]"));
        QTRY_COMPARE_WITH_TIMEOUT(onAir(), QStringLiteral("[Point 1]"), 2500);
        // Another item chosen meanwhile: the live one keeps going; the
        // choice stays.
        QVERIFY(m_ui->click("planItem-2"));
        QTRY_COMPARE_WITH_TIMEOUT(onAir(), QStringLiteral("[Point 2]"), 2500);
        QTRY_COMPARE_WITH_TIMEOUT(onAir(), QStringLiteral("[Sermon title]"), 2500); // round again
        QCOMPARE(m_ui->controller->currentItem(), 2);
        // Clear Slide stops it.
        m_ui->controller->clearLayer(QStringLiteral("slide"));
        QTest::qWait(1500);
        QVERIFY(onAir().isEmpty());
        // Off: by hand again.
        m_ui->controller->selectItem(7);
        QVERIFY(m_ui->click("autoAdvance-0"));
        QVERIFY(m_ui->controller->goLive(0));
        QTest::qWait(1500);
        QCOMPARE(onAir(), QStringLiteral("[Sermon title]"));
        // Songs and scripture have no auto-advance.
        m_ui->controller->selectItem(2);
        m_ui->settle();
        QVERIFY(!m_ui->item("autoAdvanceRow")->isVisible());
    }

    // Tile sizes (S, M, L, XL) for the slide grid, so long lyrics can be
    // read; remembered.
    void slideTileSizes()
    {
        open();
        QVERIFY(m_ui->click("planItem-2"));
        m_ui->settle();
        auto width = [this] { return m_ui->item("slide-0")->width(); };
        // As many tiles of at least the chosen width as fit across the grid
        // (one when the window is narrow).
        auto expected = [this](int tile) {
            const qreal grid = m_ui->item("slide-0")->parentItem()->width();
            const int columns = std::max(1, int(std::floor((grid + 14) / (tile + 14))));
            return (grid - (columns - 1) * 14) / columns;
        };
        QVERIFY(m_ui->click("tileSize-S"));
        m_ui->settle();
        QVERIFY(std::abs(width() - expected(150)) < 1.0);
        const qreal small = width();
        QVERIFY(m_ui->click("tileSize-XL"));
        m_ui->settle();
        QCOMPARE(m_ui->controller->slideTileWidth(), 420);
        QVERIFY2(std::abs(width() - expected(420)) < 1.0, qPrintable(QStringLiteral("%1 vs %2").arg(width()).arg(expected(420))));
        QVERIFY(width() >= small);
        QCOMPARE(QSettings().value(QStringLiteral("view/slideTileWidth")).toInt(), 420);
        QVERIFY(m_ui->click("tileSize-M"));
        QCOMPARE(m_ui->controller->slideTileWidth(), 200);
    }

    // Printing (Plan > Print): order of service, lyrics, chord charts, as
    // PDFs that then open to print.
    void printingThePlan()
    {
        open();
        QTemporaryDir temporary;
        // LUMEN_SCREENSHOT_DIR: the PDFs are kept there to look at.
        const QString kept = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR");
        struct Dir { QString path; QString filePath(const QString &name) const { return path + u'/' + name; } };
        const Dir dir{kept.isEmpty() ? temporary.path() : kept};
        QSignalSpy opened(m_ui->controller.get(), &app::OperatorController::openFileRequested);
        for (const char *what : {"order", "lyrics", "chords"}) {
            const QString file = dir.filePath(QStringLiteral("%1.pdf").arg(QLatin1String(what)));
            QVERIFY2(m_ui->controller->printPlan(QUrl::fromLocalFile(file), QString::fromLatin1(what)), what);
            QFile pdf(file);
            QVERIFY(pdf.open(QIODevice::ReadOnly));
            QVERIFY(pdf.read(5) == "%PDF-");
            QVERIFY(pdf.size() > 1000);
        }
        QCOMPARE(opened.count(), 3);
        QVERIFY(m_ui->controller->planMessage().contains(QStringLiteral("chords.pdf")));

        // What they say.
        app::PlanView plan;
        plan.name = QStringLiteral("Sunday Service");
        plan.date = QDate(2026, 11, 29);
        app::ItemView header;
        header.title = QStringLiteral("Worship");
        app::ItemView song;
        song.presentationId = QStringLiteral("s");
        song.kind = QStringLiteral("SONG");
        song.title = QStringLiteral("Amazing Grace");
        song.key = QStringLiteral("G");
        song.notes = QStringLiteral("Start soft");
        song.slides = {{{}, QStringLiteral("Verse 1"), {}, QStringLiteral("Amazing grace\nthat saved"), {}, 0, {}, {}, {}, false, {}, {}},
                       {{}, QStringLiteral("Chorus"), {}, QStringLiteral("My chains are gone"), {}, 0, {}, {}, {}, false, {}, {}},
                       {{}, QStringLiteral("Verse 2"), {}, QStringLiteral("Twas grace"), {}, 0, {}, {}, {}, false, {}, {}},
                       {{}, QStringLiteral("Chorus"), {}, QStringLiteral("My chains are gone"), {}, 0, {}, {}, {}, false, {}, {}}};
        song.slides[0].chords = QStringLiteral("[G]Amazing [C]grace\nthat saved");
        song.chips = {{QStringLiteral("V1"), {}, {}}, {QStringLiteral("C"), {}, {}}, {QStringLiteral("V2"), {}, {}}, {QStringLiteral("C"), {}, {}}};
        plan.items = {header, song};
        const QString order = app::planHtml(plan, app::PrintKind::ServiceOrder);
        QVERIFY(order.contains(QStringLiteral("WORSHIP")));
        QVERIFY(order.contains(QStringLiteral("Amazing Grace")));
        QVERIFY(order.contains(QStringLiteral("Key G")));
        QVERIFY(order.contains(QStringLiteral("Start soft")));
        const QString lyrics = app::planHtml(plan, app::PrintKind::Lyrics);
        QCOMPARE(lyrics.count(QStringLiteral("My chains are gone")), 1); // the chorus once
        QVERIFY(lyrics.contains(QStringLiteral("V1 C V2 C"))); // and the order
        const QString chords = app::planHtml(plan, app::PrintKind::ChordCharts);
        QVERIFY2(chords.contains(QStringLiteral("G       C </span>\nAmazing grace")), qPrintable(chords));
    }

    // The Main light asks before turning the output off.
    void outputOffIsConfirmed()
    {
        open();
        m_ui->controller->setOutputConnected(true);
        QSignalSpy toggled(m_ui->controller.get(), &app::OperatorController::outputToggleRequested);
        QVERIFY(m_ui->click("output-0"));
        QTRY_VERIFY(m_ui->item("outputConfirm")->isVisible());
        QCOMPARE(toggled.count(), 0);
        QVERIFY(m_ui->click("outputOffCancel"));
        QTRY_VERIFY(!m_ui->item("outputConfirm")->isVisible());
        QCOMPARE(toggled.count(), 0);
        QVERIFY(m_ui->click("output-0"));
        QVERIFY(m_ui->click("outputOffConfirm"));
        QCOMPARE(toggled.count(), 1);
        QCOMPARE(toggled.first().first().toBool(), false);
    }

    // The Transition box: pick how slides change and how long it takes;
    // the next slide sent live changes that way (and the choice is kept).
    void transitionPicker()
    {
        open();
        QVERIFY(m_ui->click("transitionBox"));
        QTRY_VERIFY(m_ui->item("transitionMenu")->isVisible());
        QVERIFY(m_ui->click("transition-push"));
        QCOMPARE(m_ui->controller->transition(), QStringLiteral("push"));
        QVERIFY(m_ui->click("transitionSpeed-1000"));
        QTRY_VERIFY(!m_ui->item("transitionMenu")->isVisible());
        QCOMPARE(m_ui->controller->transitionMs(), 1000);
        m_ui->controller->selectItem(2);
        QVERIFY(m_ui->controller->goLive(1));
        QCOMPARE(m_ui->show.scene().layer(Layer::Slide).transition, Transition::of(TransitionKind::Push, 1000));
        QCOMPARE(m_ui->show.scene().layer(Layer::Media).transition, Transition::of(TransitionKind::Push, 1000));
        // Back to a cut (kept for the next start, so leave it as found).
        QVERIFY(m_ui->click("transitionBox"));
        QVERIFY(m_ui->click("transition-cut"));
        QCOMPARE(m_ui->show.scene().layer(Layer::Slide).transition, Transition::cut());
        QTRY_VERIFY(!m_ui->item("transitionMenu")->isVisible());

        // Show message… beside it opens the message panel.
        QVERIFY(m_ui->click("showMessageButton"));
        QTRY_VERIFY(m_ui->item("messagePopover")->isVisible());
    }

    // Every transition kind is in the menu under a readable name, inside the
    // window, and choosing it is stored, remembered and used for the next
    // slide sent live (on the Slide and Media layers).
    void everyTransitionInTheMenu()
    {
        open();
        const QStringList keys{"cut", "fade", "dipBlack", "dipWhite", "push", "pushLeft", "pushUp", "pushDown",
                               "wipe", "wipeLeft", "wipeUp", "wipeDown", "zoom", "zoomOut", "slideOver"};
        const QStringList names{"Cut", "Fade", "Dip to black", "Dip to white", "Push from right", "Push from left",
                                "Push up", "Push down", "Wipe left to right", "Wipe right to left", "Wipe up",
                                "Wipe down", "Zoom", "Zoom out", "Slide over"};
        const QVariantList listed = m_ui->controller->transitions();
        QCOMPARE(listed.size(), keys.size());
        for (int i = 0; i < int(keys.size()); ++i) {
            QCOMPARE(listed[i].toMap().value("key").toString(), keys[i]);
            QCOMPARE(listed[i].toMap().value("name").toString(), names[i]);
            QVERIFY(transitionKindFromName(keys[i]));
        }
        m_ui->controller->selectItem(2);
        int slide = 0;
        for (const QString &key : keys) {
            if (key == QLatin1String("cut"))
                continue;
            if (!m_ui->item("transitionMenu")->isVisible())
                QVERIFY(m_ui->click("transitionBox"));
            QTRY_VERIFY(m_ui->item("transitionMenu")->isVisible());
            QQuickItem *option = m_ui->item("transition-" + key);
            QVERIFY2(option && option->isVisible(), qPrintable(key));
            // Inside the window, so it can be clicked.
            const QPointF corner = option->mapToScene(QPointF(option->width(), option->height()));
            QVERIFY2(corner.x() <= m_ui->window->width() && corner.y() <= m_ui->window->height(), qPrintable(key));
            QVERIFY(m_ui->click("transition-" + key));
            QCOMPARE(m_ui->controller->transition(), key);
            QCOMPARE(QSettings().value("show/transition").toString(), key);
            QVERIFY(m_ui->controller->goLive(slide++ % 2));
            const Transition expected = Transition::of(*transitionKindFromName(key), m_ui->controller->transitionMs());
            QCOMPARE(m_ui->show.scene().layer(Layer::Slide).transition, expected);
            QCOMPARE(m_ui->show.scene().layer(Layer::Media).transition, expected);
        }
        // Back to a cut (kept for the next start, so leave it as found).
        if (!m_ui->item("transitionMenu")->isVisible())
            QVERIFY(m_ui->click("transitionBox"));
        QVERIFY(m_ui->click("transition-cut"));
        QCOMPARE(m_ui->show.scene().layer(Layer::Slide).transition, Transition::cut());
        QTRY_VERIFY(!m_ui->item("transitionMenu")->isVisible());
    }

    void editModeSwitchAndLockout()
    {
        open(true);
        m_ui->click("planItem-2");
        m_ui->key(Qt::Key_Space);
        const quint64 sequence = m_ui->show.scene().sequence;

        QVERIFY(m_ui->item("editMode")->isVisible());
        QVERIFY(m_ui->click("editMode"));
        QCOMPARE(m_ui->controller->mode(), QStringLiteral("edit"));
        QTRY_VERIFY(m_ui->item("editor")->isVisible());
        QVERIFY(!m_ui->item("slideGrid")->isVisible());

        QTRY_VERIFY(m_ui->item("editorSlide-2"));
        QVERIFY(m_ui->click("editorSlide-2")); // in view in the strip
        QCOMPARE(m_ui->controller->selectedSlide(), 2);
        m_ui->key(Qt::Key_Space);
        QCOMPARE(m_ui->show.scene().sequence, sequence); // nothing reached the screen

        QVERIFY(m_ui->click("showMode"));
        QTRY_VERIFY(m_ui->item("slideGrid")->isVisible());
        m_ui->key(Qt::Key_Space);
        QVERIFY(onAir().startsWith(QLatin1String("I once was lost")));
    }
};

QTEST_MAIN(TestOperatorWindow)
#include "tst_operator_window.moc"
