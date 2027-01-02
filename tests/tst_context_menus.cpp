// Right-click menus on every list and grid: each opens at the pointer with
// its entries, one entry of each works, and they all behave the same (Escape,
// a click outside, the arrows, the Menu key and Shift+F10).
#include "operatorharness.h"

#include "audioplayer.h"
#include "lumen/core/data/audioplaylists.h"
#include "lumen/core/scripture/biblestore.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QSettings>
#include <QTest>
#include <QUrl>

using namespace lumen;
using namespace lumen::core::show;
using lumen::test::OperatorHarness;

class TestContextMenus : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<core::scripture::BibleStore> m_bibles;
    std::unique_ptr<app::AudioPlayer> m_audio;
    std::unique_ptr<OperatorHarness> m_ui;

    void open(bool classic = false, bool edit = false)
    {
        m_ui = std::make_unique<OperatorHarness>();
        m_ui->classicLayout = classic;
        m_ui->bibles = m_bibles.get();
        m_audio = std::make_unique<app::AudioPlayer>(false);
        m_audio->setEnabled(true);
        m_ui->audioPlayer = m_audio.get();
        QString error;
        QVERIFY2(m_ui->load(edit, &error), qPrintable(error));
        m_audio->attach(m_ui->database());
    }

    bool shown(const char *name) const
    {
        QQuickItem *item = m_ui->item(QString::fromLatin1(name));
        return item && item->isVisible();
    }

    static QPoint centre(QQuickItem *item)
    {
        return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
    }

    // Right-clicks an item; the named menu opens with these entries, inside
    // its window.
    void expectMenu(const QString &target, const char *menu, const QStringList &entries)
    {
        m_ui->settle();
        QTRY_VERIFY2(m_ui->item(target), qPrintable(target));
        QQuickItem *item = m_ui->item(target);
        OperatorHarness::scrollIntoView(item);
        m_ui->settle();
        QTest::mouseClick(item->window(), Qt::RightButton, {}, centre(item));
        checkMenu(menu, entries);
    }

    void checkMenu(const char *menu, const QStringList &entries)
    {
        QTRY_VERIFY2(shown(menu), menu);
        m_ui->settle();
        for (const QString &entry : entries)
            QTRY_VERIFY2(shown(entry.toLatin1().constData()), qPrintable(entry));
        QQuickItem *box = m_ui->item(QString::fromLatin1(menu));
        QTRY_COMPARE(box->scale(), 1.0);
        const QRectF r = box->mapRectToScene(QRectF(0, 0, box->width(), box->height()));
        QVERIFY2(QRectF(0, 0, box->window()->width(), box->window()->height()).contains(r), menu);
    }

    // Chooses an entry with the mouse; the menu closes.
    void choose(const char *entry, const char *menu)
    {
        QQuickItem *item = m_ui->item(QString::fromLatin1(entry));
        QVERIFY2(item, entry);
        m_ui->settle();
        QTest::mouseClick(item->window(), Qt::LeftButton, {}, centre(item));
        QTRY_VERIFY2(!shown(menu), menu);
    }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_context_menus"));
        QSettings().clear();
        auto store = core::scripture::BibleStore::open(QStringLiteral(LUMEN_BIBLES_DB), true);
        QVERIFY2(store.ok(), store.ok() ? "" : qPrintable(store.error().message));
        m_bibles = std::move(store).value();
    }

    void cleanup()
    {
        m_ui.reset();
        m_audio.reset();
    }

    void planItem()
    {
        open();
        expectMenu("planItem-2", "itemMenu",
                   {"itemShow", "itemPreview", "itemMoveUp", "itemMoveDown", "itemEditWords", "itemNotes", "itemLength",
                    "itemRemove"});
        choose("itemShow", "itemMenu");
        QCOMPARE(m_ui->controller->currentItem(), 2);
        QCOMPARE(m_ui->controller->liveSlide(), 0);
    }

    void slide()
    {
        open();
        QVERIFY(m_ui->click("planItem-2"));
        expectMenu("slide-1", "slideMenu", {"slideShow", "slidePreview", "slideEdit", "slideCopy"});
        choose("slidePreview", "slideMenu");
        QCOMPARE(m_ui->controller->previewSlide(), 1);
        QCOMPARE(m_ui->controller->liveSlide(), -1);
        const QString words = m_ui->item("slide-1")->property("slideText").toString();
        expectMenu("slide-1", "slideMenu", {"slideCopy"});
        choose("slideCopy", "slideMenu");
        QCOMPARE(QGuiApplication::clipboard()->text(), words);
    }

    void songRow()
    {
        open(true);
        expectMenu("songRow-1", "librarySongMenu",
                   {"songShow", "addToPlan", "editWordsButton", "secondLanguageButton", "songCollectionsButton",
                    "findReplaceButton"});
        const int before = m_ui->controller->plan()->property("count").toInt();
        choose("addToPlan", "librarySongMenu");
        QCOMPARE(m_ui->controller->plan()->property("count").toInt(), before + 1);
    }

    void mediaCard()
    {
        open();
        m_ui->controller->importMedia({QUrl::fromLocalFile(QStringLiteral(LUMEN_MEDIA_DIR "/bars-720p.png"))});
        m_ui->item("library")->setProperty("page", 2);
        const QStringList entries{"cardShow", "cardAddToPlan", "cardAsBackground", "cardForAllSongs",
                                  "cardForAllScriptures", "cardAsLogo", "cardRemove"};
        expectMenu("mediaCard-0", "libraryCardMenu", entries);
        const int before = m_ui->controller->plan()->property("count").toInt();
        choose("cardAddToPlan", "libraryCardMenu");
        QCOMPARE(m_ui->controller->plan()->property("count").toInt(), before + 1);

        // Removing takes two clicks.
        expectMenu("mediaCard-0", "libraryCardMenu", entries);
        QVERIFY(m_ui->click("cardRemove"));
        QVERIFY(shown("libraryCardMenu"));
        QCOMPARE(m_ui->controller->media()->property("count").toInt(), 1);
        choose("cardRemove", "libraryCardMenu");
        QCOMPARE(m_ui->controller->media()->property("count").toInt(), 0);
    }

    void presentationCard()
    {
        open();
        QVERIFY(m_ui->controller->importPresentations(
            {QUrl::fromLocalFile(QStringLiteral(LUMEN_DECKS_DIR "/order-16x9.pptx"))}));
        QTRY_COMPARE_WITH_TIMEOUT(m_ui->controller->decks()->property("count").toInt(), 1, 30000);
        m_ui->item("library")->setProperty("page", 3);
        expectMenu("deckCard-0", "libraryCardMenu", {"deckShow", "deckMenuToPlan"});
        choose("deckShow", "libraryCardMenu");
        QCOMPARE(m_ui->controller->liveSlide(), 0);
    }

    void scripture()
    {
        open();
        QVERIFY(QMetaObject::invokeMethod(m_ui->controller.get(), "scriptureRequested"));
        QTRY_VERIFY(m_ui->item("scriptureDialog"));
        m_ui->scripture->lookup(QStringLiteral("john 3:16-17"));
        QVERIFY(m_ui->scripture->preview()); // now in Recent
        expectMenu("verse-0", "scriptureMenu",
                   {"verseMenuShow", "verseMenuPreview", "verseMenuAddToPlan", "verseMenuBookmark", "verseMenuCopy"});
        choose("verseMenuBookmark", "scriptureMenu");
        QCOMPARE(m_ui->scripture->bookmarks().size(), 1);

        expectMenu("bookmark-0", "scriptureMenu",
                   {"passageMenuShow", "passageMenuPreview", "passageMenuAddToPlan", "passageMenuRemove"});
        QVERIFY(m_ui->click("passageMenuRemove"));
        QCOMPARE(m_ui->scripture->bookmarks().size(), 1); // "Sure?" first
        choose("passageMenuRemove", "scriptureMenu");
        QCOMPARE(m_ui->scripture->bookmarks().size(), 0);

        QTRY_VERIFY(m_ui->item("recent-0"));
        const int before = m_ui->controller->plan()->property("count").toInt();
        expectMenu("recent-0", "scriptureMenu",
                   {"passageMenuShow", "passageMenuPreview", "passageMenuAddToPlan", "passageMenuBookmark"});
        choose("passageMenuAddToPlan", "scriptureMenu");
        QCOMPARE(m_ui->controller->plan()->property("count").toInt(), before + 1);

        m_ui->scripture->findWords(QStringLiteral("so loved the world"));
        expectMenu("wordResult-0", "scriptureMenu",
                   {"passageMenuShow", "passageMenuPreview", "passageMenuAddToPlan", "passageMenuCopy"});
        choose("passageMenuCopy", "scriptureMenu");
        QVERIFY(!QGuiApplication::clipboard()->text().isEmpty());
    }

    void theme()
    {
        open();
        QVERIFY(QMetaObject::invokeMethod(m_ui->item("library"), "themesRequested"));
        const qsizetype before = m_ui->themes->themes().size();
        expectMenu("theme-0", "themeMenu", {"themeMenuDuplicate", "themeMenuDefault", "themeMenuDelete"});
        choose("themeMenuDuplicate", "themeMenu");
        QTRY_COMPARE(m_ui->themes->themes().size(), before + 1);
    }

    void prop()
    {
        open();
        QVERIFY(m_ui->props->addLowerThird(QStringLiteral("Pastor Ade"), QStringLiteral("Lead pastor")));
        QVERIFY(m_ui->click("propsButton"));
        expectMenu("propRow-0", "propMenu", {"propMenuShow", "propMenuEdit", "propMenuRemove"});
        choose("propMenuShow", "propMenu");
        QTRY_VERIFY(m_ui->item("propRow-0")->property("shown").toBool());
        QVERIFY(shown("propRow-0")); // the popover stays
    }

    void timer()
    {
        open();
        QVERIFY(m_ui->timers->add(QStringLiteral("Sermon"), QStringLiteral("countdown"), QStringLiteral("5")));
        QVERIFY(m_ui->click("timersButton"));
        expectMenu("timerRow-0", "timerMenu",
                   {"timerMenuStart", "timerMenuReset", "timerMenuStage", "timerMenuCorner", "timerMenuRemove"});
        choose("timerMenuStart", "timerMenu");
        QTRY_VERIFY(m_ui->item("timerRow-0")->property("running").toBool());
    }

    void projector()
    {
        open();
        // A documentation address: nothing answers.
        QVERIFY(m_ui->projectors->addProjector(QStringLiteral("Hall"), QStringLiteral("192.0.2.1")));
        QQuickItem *plan = m_ui->item("servicePlan");
        QVERIFY(QMetaObject::invokeMethod(plan, "projectorsRequested"));
        expectMenu("projectorStatus-0", "projectorMenu",
                   {"projectorMenuPower", "projectorMenuBlank", "projectorMenuRemove"});
        QVERIFY(m_ui->click("projectorMenuRemove"));
        choose("projectorMenuRemove", "projectorMenu");
        QTRY_VERIFY(!m_ui->item("projectorStatus-0"));
    }

    void audio()
    {
        open();
        core::data::AudioPlaylists store(m_ui->database());
        const auto list = store.create(QStringLiteral("Walk-in")).value();
        (void)store.addTrack(list.id, QStringLiteral("/music/a.mp3"));
        (void)store.addTrack(list.id, QStringLiteral("/music/b.mp3"));
        m_audio->attach(m_ui->database());
        QVERIFY(m_ui->click("audioPlaylistButton"));
        expectMenu("audioTrack-0", "audioMenu", {"trackMenuPlay", "trackMenuDown", "trackMenuRemove"});
        choose("trackMenuDown", "audioMenu");
        QTRY_COMPARE(store.get(list.id).value().tracks.at(1).title, QStringLiteral("a"));
        expectMenu("audioPlaylist-0", "audioMenu", {"playlistMenuRename", "playlistMenuRemove"});
        choose("playlistMenuRename", "audioMenu");
        QVERIFY(shown("audioPlaylistName"));
    }

    void message()
    {
        open();
        QVERIFY(m_ui->controller->showMessage(QStringLiteral("Move the blue car")));
        m_ui->controller->hideMessage();
        QVERIFY(m_ui->click("messageButton"));
        expectMenu("recentMessage-0", "messageMenu", {"recentMenuShow"});
        choose("recentMenuShow", "messageMenu");
        QCOMPARE(m_ui->controller->messageShown(), QStringLiteral("Move the blue car"));
    }

    void screenSet()
    {
        open();
        QVERIFY(m_ui->screens->saveSet(QStringLiteral("Sunday")));
        QVERIFY(QMetaObject::invokeMethod(m_ui->screens.get(), "openSetup"));
        expectMenu("screenSet-Sunday", "screenSetMenu", {"screenSetMenuUse", "screenSetMenuRemove"});
        QVERIFY(m_ui->click("screenSetMenuRemove"));
        choose("screenSetMenuRemove", "screenSetMenu");
        QVERIFY(m_ui->screens->setNames().isEmpty());
    }

    void editorSlide()
    {
        open(false, true);
        QVERIFY(m_ui->editor->newPresentation(QStringLiteral("Notices")));
        m_ui->controller->setMode(QStringLiteral("edit"));
        const auto slides = [&] { return m_ui->editor->slides()->property("count").toInt(); };
        const int before = slides();
        expectMenu("editorSlide-0", "editorSlideMenu",
                   {"editorMenuAdd", "editorMenuDuplicate", "editorMenuDelete"});
        choose("editorMenuDuplicate", "editorSlideMenu");
        QTRY_COMPARE(slides(), before + 1);
    }

    // Escape and a click outside close it, and that click does nothing else;
    // another right-click moves it; the toolbar still works.
    void closing()
    {
        open();
        expectMenu("planItem-2", "itemMenu", {"itemShow"});
        m_ui->key(Qt::Key_Escape);
        QTRY_VERIFY(!shown("itemMenu"));

        QVERIFY(m_ui->click("planItem-2"));
        expectMenu("planItem-2", "itemMenu", {"itemShow"});
        const quint64 sequence = m_ui->show.scene().sequence;
        QVERIFY(m_ui->click("slide-3"));
        QTRY_VERIFY(!shown("itemMenu"));
        QCOMPARE(m_ui->show.scene().sequence, sequence);

        expectMenu("planItem-2", "itemMenu", {"itemShow"});
        expectMenu("slide-3", "slideMenu", {"slideShow"});
        QVERIFY(!shown("itemMenu"));
        QVERIFY(m_ui->click("black"));
        QTRY_VERIFY(!shown("slideMenu"));
        QVERIFY(m_ui->show.scene().sequence > sequence);
    }

    // Shift+F10 and the Menu key open the chosen item's menu; the arrows and
    // Enter work it, and the keys go back to the show after.
    void keyboard()
    {
        open();
        QVERIFY(m_ui->click("planItem-2"));
        QTest::keyClick(m_ui->window, Qt::Key_F10, Qt::ShiftModifier);
        checkMenu("itemMenu", {"itemShow"});
        QTRY_VERIFY(m_ui->item("itemShow")->hasActiveFocus());
        m_ui->key(Qt::Key_Down);
        QTRY_VERIFY(m_ui->item("itemPreview")->hasActiveFocus());
        m_ui->key(Qt::Key_Up);
        m_ui->key(Qt::Key_Return);
        QTRY_VERIFY(!shown("itemMenu"));
        QCOMPARE(m_ui->controller->liveSlide(), 0);
        m_ui->key(Qt::Key_Space); // the show has the keys again
        QCOMPARE(m_ui->controller->liveSlide(), 1);

        QVERIFY(m_ui->click("slide-1"));
        m_ui->key(Qt::Key_Menu);
        checkMenu("slideMenu", {"slideShow"});
        m_ui->key(Qt::Key_Escape);
        QTRY_VERIFY(!shown("slideMenu"));

        QVERIFY(m_ui->clickSongRow(QStringLiteral("Amazing Grace")));
        QTest::keyClick(m_ui->window, Qt::Key_F10, Qt::ShiftModifier);
        checkMenu("librarySongMenu", {"songShow"});
        m_ui->key(Qt::Key_Escape);
        QTRY_VERIFY(!shown("librarySongMenu"));

        // A focused button in a popover's row: that row's menu.
        QVERIFY(m_ui->props->addLowerThird(QStringLiteral("Pastor Ade"), QStringLiteral("Lead pastor")));
        QVERIFY(m_ui->click("propsButton"));
        m_ui->settle();
        m_ui->item("propShow-0")->forceActiveFocus(Qt::TabFocusReason);
        m_ui->key(Qt::Key_Menu);
        checkMenu("propMenu", {"propMenuShow"});
        m_ui->key(Qt::Key_Escape);
        QTRY_VERIFY(!shown("propMenu"));
        QVERIFY(shown("propRow-0"));
    }

    // Near the bottom and right edges it opens upwards or shifted, never cut.
    void staysInTheWindow()
    {
        open();
        QVERIFY(m_ui->click("planItem-2"));
        m_ui->settle();
        QQuickItem *row = m_ui->item("planItem-2");
        QQuickItem *menu = m_ui->item("itemMenu");
        const QPointF corner(m_ui->window->width() - 2, m_ui->window->height() - 2);
        const QPointF local = row->mapFromScene(corner);
        QVERIFY(QMetaObject::invokeMethod(menu, "popup", Q_ARG(QVariant, QVariant::fromValue(row)),
                                          Q_ARG(QVariant, local.x()), Q_ARG(QVariant, local.y()),
                                          Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant())));
        checkMenu("itemMenu", {});
    }
};

QTEST_MAIN(TestContextMenus)
#include "tst_context_menus.moc"
