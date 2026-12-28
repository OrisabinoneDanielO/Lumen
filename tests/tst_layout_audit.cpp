#include "operatorharness.h"
#include "preservicecheck.h"
#include "editorcontroller.h"
#include "propscontroller.h"

#include "lumen/core/scripture/biblestore.h"
#include "rowmodel.h"

#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>
#include <QTest>

#include "appearance.h"

using lumen::test::OperatorHarness;

// The layout audit of 2026-12-25: what was cut off, hidden or slow to close
// on small windows and in the longer languages.
class TestLayoutAudit : public QObject
{
    Q_OBJECT

    static QRectF rectOf(QQuickItem *item)
    {
        return item ? item->mapRectToScene(QRectF(0, 0, item->width(), item->height())) : QRectF();
    }
    static bool inside(OperatorHarness &ui, const char *what, const char *area)
    {
        QQuickItem *item = ui.item(QLatin1String(what));
        QQuickItem *box = ui.item(QLatin1String(area));
        return item && item->isVisible() && box
               && rectOf(box).adjusted(-0.5, -0.5, 0.5, 0.5).contains(rectOf(item));
    }
    static bool visible(OperatorHarness &ui, const char *name)
    {
        QQuickItem *item = ui.item(QLatin1String(name));
        return item && item->isVisible();
    }
    // A popover's loader is open.
    static bool opened(OperatorHarness &ui, const char *name)
    {
        QQuickItem *item = ui.item(QLatin1String(name));
        return item && item->property("active").toBool();
    }
    // Every text in the item is shown whole.
    static bool wordsWhole(QQuickItem *item, QString *cut)
    {
        if (item->isVisible() && item->property("truncated").toBool()) {
            *cut = item->property("text").toString();
            return false;
        }
        for (QQuickItem *child : item->childItems())
            if (!wordsWhole(child, cut))
                return false;
        return true;
    }
    static QQuickItem *textIn(QQuickItem *item, const QString &text)
    {
        if (item->property("text").toString() == text)
            return item;
        for (QQuickItem *child : item->childItems())
            if (QQuickItem *found = textIn(child, text))
                return found;
        return nullptr;
    }
    // The buttons under `item` with only a sign (or `terse` in their names)
    // that say nothing on hover.
    static void untipped(QQuickItem *item, const QStringList &terse, QStringList *missing, int *seen)
    {
        if (!item->isVisible())
            return;
        if (item->property("tip").metaType().isValid() && item->property("labelColor").isValid()) {
            const QString text = item->property("text").toString();
            const QString name = item->objectName();
            bool named = text.size() <= 2;
            for (const QString &prefix : terse)
                named = named || (!name.isEmpty() && name.startsWith(prefix));
            if (named && item->isEnabled()) {
                ++*seen;
                if (item->property("tip").toString().isEmpty())
                    missing->append(name.isEmpty() ? text : name);
            }
        }
        for (QQuickItem *child : item->childItems())
            untipped(child, terse, missing, seen);
    }
    static void open(OperatorHarness &ui, QSize size, const QString &language = QStringLiteral("en"))
    {
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.language->choose(language));
        ui.window->resize(size);
        QTRY_COMPARE(ui.window->size(), size);
        QVERIFY(ui.click(QStringLiteral("planItem-2")));
        ui.settle();
    }
    static void putVideoLive(OperatorHarness &ui)
    {
        ui.controller->importMedia(
            {QUrl::fromLocalFile(QStringLiteral(LUMEN_MEDIA_DIR "/loop-1080p-vp9.webm"))});
        QVERIFY(ui.controller->playMedia(0));
        const QString path = ui.show.scene().layer(lumen::core::show::Layer::Media).content.videoPath;
        ui.controller->setOutputStatus({{"videoPosition", QJsonObject{{"path", path}, {"positionMs", 1000},
                                                                       {"durationMs", 8000}, {"playing", true}}}});
        ui.settle();
        QTRY_VERIFY(ui.controller->liveVideo());
    }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_layout_audit"));
        cleanup();
    }
    void cleanup()
    {
        QSettings().remove(QLatin1String(lumen::app::Appearance::panelsGroup));
        QSettings().remove(QLatin1String(lumen::app::Appearance::layoutGroup));
        QSettings().remove(QLatin1String(lumen::app::Appearance::layoutsGroup));
    }
    void init() { QTest::failOnWarning(QRegularExpression(QStringLiteral("\\.qml:"))); }

    void threeSongsAtTheSmallestScreen()
    {
        OperatorHarness ui;
        open(ui, {1024, 697});
        for (const char *row : {"songRow-0", "songRow-1", "songRow-2"})
            QVERIFY2(inside(ui, row, "songTable"), row);
    }

    void planTitlesKeepTheWidth_data()
    {
        QTest::addColumn<QString>("language");
        for (const char *language : {"en", "es", "fr", "pt"})
            QTest::newRow(language) << QString::fromLatin1(language);
    }
    void planTitlesKeepTheWidth()
    {
        QFETCH(QString, language);
        OperatorHarness ui;
        open(ui, {1024, 697}, language);
        for (int i = 0; i < ui.controller->planCount(); ++i)
            QVERIFY(ui.controller->setItemLength(i, QStringLiteral("1:05:00")));
        ui.settle();
        // "Welcome" is whole beside a length, which sits under it.
        QQuickItem *title = textIn(ui.item(QStringLiteral("planItem-1")), QStringLiteral("Welcome"));
        QVERIFY(title);
        QVERIFY(!title->property("truncated").toBool());
        QVERIFY(rectOf(ui.item(QStringLiteral("planLength-1"))).top() >= rectOf(title).bottom() - 0.5);
        // No kind ("CANCIÓN", "MINUTEUR") is cut.
        for (int i = 0; i < 6; ++i) {
            QQuickItem *row = ui.item(QStringLiteral("planItem-%1").arg(i));
            const QList<QQuickItem *> parts = row->childItems();
            for (QQuickItem *part : parts)
                for (QQuickItem *child : part->childItems())
                    if (child->property("font").value<QFont>().pixelSize() == 10)
                        QVERIFY2(!child->property("truncated").toBool(),
                                 qPrintable(child->property("text").toString()));
        }
    }

    void transportWordsAreWhole_data() { planTitlesKeepTheWidth_data(); }
    void transportWordsAreWhole()
    {
        QFETCH(QString, language);
        OperatorHarness ui;
        open(ui, {1024, 697}, language);
        for (const char *name : {"previousSlide", "nextSlide", "showMessageButton"}) {
            QString cut;
            QVERIFY2(wordsWhole(ui.item(QLatin1String(name)), &cut), qPrintable(cut));
        }
        QVERIFY(inside(ui, "transitionBox", "previewLive"));
    }

    // The Media tab's bar is one line on narrow windows; the rest is in "⋯".
    void mediaBarLeavesRoomForThePictures_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("1024x697") << QSize(1024, 697);
        QTest::newRow("1280x650") << QSize(1280, 650);
    }
    void mediaBarLeavesRoomForThePictures()
    {
        QFETCH(QSize, size);
        OperatorHarness ui;
        open(ui, size);
        ui.controller->importMedia({QUrl::fromLocalFile(QStringLiteral(LUMEN_MEDIA_DIR "/bars-720p.png"))});
        ui.item(QStringLiteral("library"))->setProperty("page", 2);
        ui.settle();
        const QRectF library = rectOf(ui.item(QStringLiteral("library")));
        const QRectF card = rectOf(ui.item(QStringLiteral("mediaCard-0")));
        QVERIFY2(library.bottom() - card.top() >= 90, qPrintable(QString::number(library.bottom() - card.top())));
        QVERIFY(ui.click(QStringLiteral("mediaCard-0")));
        QVERIFY(ui.click(QStringLiteral("mediaMoreButton")));
        ui.settle();
        for (const char *name : {"useForAllSongs", "useForAllScriptures", "useAsLogo", "mediaSize-L", "removeMedia"})
            QVERIFY2(visible(ui, name), name);
        QVERIFY(ui.click(QStringLiteral("mediaSize-L")));
        QCOMPARE(ui.controller->mediaTileWidth(), 230);
        ui.key(Qt::Key_Escape);
        QTRY_VERIFY(!visible(ui, "libraryMediaMenu"));
    }

    void classicShowsAWholeSlideOverAWrappedToolRow()
    {
        OperatorHarness ui;
        ui.classicLayout = true;
        open(ui, {1280, 720});
        putVideoLive(ui);
        QTRY_VERIFY(inside(ui, "slide-0", "slideGrid"));
    }

    void videoLiveKeepsTransitionInSight()
    {
        OperatorHarness ui;
        open(ui, {1440, 900});
        putVideoLive(ui);
        QTRY_VERIFY(inside(ui, "transitionBox", "previewLive"));
        QVERIFY(inside(ui, "showMessageButton", "previewLive"));
        QVERIFY(ui.item(QStringLiteral("liveFrame"))->width()
                <= ui.item(QStringLiteral("previewFrame"))->width());
    }

    // One popover or menu at a time, and Escape or a click outside closes it.
    void popoversCloseEachOther()
    {
        lumen::app::PreServiceCheck check{lumen::app::PreServiceCheck::Inputs{}};
        OperatorHarness ui;
        ui.preServiceCheck = &check;
        open(ui, {1440, 900});
        const auto openPlanEntry = [&](const char *entry) {
            QVERIFY(ui.click(QStringLiteral("planMenuButton")));
            QVERIFY(ui.click(QLatin1String(entry)));
            ui.settle();
        };
        openPlanEntry("planShare");
        QVERIFY(opened(ui, "sharePopover"));
        QVERIFY(ui.click(QStringLiteral("timersButton")));
        QTRY_VERIFY(!opened(ui, "sharePopover"));
        QVERIFY(opened(ui, "timersPopover"));

        ui.key(Qt::Key_Escape);
        openPlanEntry("planPreServiceCheck");
        QVERIFY(visible(ui, "preServicePopover"));
        // A toolbar popover takes its place.
        QVERIFY(ui.click(QStringLiteral("timersButton")));
        QTRY_VERIFY(!visible(ui, "preServicePopover"));
        QVERIFY(opened(ui, "timersPopover"));
        ui.key(Qt::Key_Escape);
        // A click outside it closes it.
        openPlanEntry("planPreServiceCheck");
        QTest::mouseClick(ui.window, Qt::LeftButton, {}, QPoint(300, 500));
        QTRY_VERIFY(!visible(ui, "preServicePopover"));

        QVERIFY(ui.click(QStringLiteral("clearMenuButton")));
        QTRY_VERIFY(visible(ui, "clearMenu"));
        ui.key(Qt::Key_Escape);
        QTRY_VERIFY(!visible(ui, "clearMenu"));
    }

    void planMenuScrollsAndSaysSo()
    {
        OperatorHarness ui;
        open(ui, {1024, 697});
        QVERIFY(ui.click(QStringLiteral("planMenuButton")));
        ui.settle();
        QTRY_VERIFY(visible(ui, "planMenuScroll"));
        QVERIFY(ui.item(QStringLiteral("planMenuScroll"))->property("size").toReal() < 1.0);
        QVERIFY(rectOf(ui.item(QStringLiteral("planMenu"))).bottom() <= ui.window->height());
    }

    // The slide editor, the song words editor, the theme editor and Props:
    // every sign or short word says what it does.
    void terseButtonsHaveTips()
    {
        const auto check = [](OperatorHarness &ui, const char *area, const QStringList &terse, int least) {
            ui.settle();
            QQuickItem *item = ui.item(QLatin1String(area));
            QVERIFY2(item, area);
            QStringList missing;
            int seen = 0;
            untipped(item, terse, &missing, &seen);
            QVERIFY2(missing.isEmpty(), qPrintable(QLatin1String(area) + QStringLiteral(": ") + missing.join(u' ')));
            QVERIFY2(seen >= least, qPrintable(QLatin1String(area) + QStringLiteral(": %1").arg(seen)));
        };
        {
            OperatorHarness ui;
            QString error;
            QVERIFY2(ui.load(true, &error), qPrintable(error));
            QVERIFY(ui.editor->newPresentation(QStringLiteral("Free")));
            QVERIFY(ui.click(QStringLiteral("editMode")));
            QVERIFY(ui.click(QStringLiteral("editorInsert-text")));
            check(ui, "editor",
                  {"editorNew", "editorCancel", "editorSave", "editorInsert-", "editorAddSlide", "editorDuplicate",
                   "editorRemove", "editorSize", "editorAlign", "editorBold", "editorShadow", "editorOutline",
                   "editorFit", "editorUndo", "editorRedo", "editorRaise", "editorLower", "editorTo",
                   "editorDelete"},
                  12);
        }
        {
            OperatorHarness ui;
            open(ui, {1440, 900});
            QVERIFY(ui.click(QStringLiteral("newSongButton")));
            check(ui, "songWordsDialog", {"songWords"}, 10);
        }
        {
            OperatorHarness ui;
            open(ui, {1440, 900});
            QVERIFY(ui.click(QStringLiteral("libraryTab-4")));
            check(ui, "themeDialog",
                  {"newTheme", "duplicateTheme", "themeBold", "themeItalic", "themeUppercase", "themeLook-",
                   "themeReadable", "themeShadowOn", "saveTheme", "revertTheme"},
                  12);
        }
        {
            OperatorHarness ui;
            open(ui, {1440, 900});
            QVERIFY(ui.props->addLowerThird(QStringLiteral("Pastor Ade"), QStringLiteral("Lead pastor")));
            QVERIFY(ui.click(QStringLiteral("propsButton")));
            ui.settle();
            QVERIFY(ui.click(QStringLiteral("propColours-0")));
            check(ui, "propsPopover",
                  {"propArrange", "propShow-", "propColours-", "propRemove-", "propStayPut-", "lowerSize-",
                   "lowerSide-"},
                  8);
        }
    }

    void signButtonsSayWhatTheyAre()
    {
        OperatorHarness ui;
        open(ui, {1440, 900});
        QQuickItem *layout = ui.item(QStringLiteral("layoutButton"));
        QCOMPARE(layout->property("tip").toString(), QStringLiteral("Layout"));
        QTest::mouseMove(ui.window, rectOf(layout).center().toPoint());
        const auto tip = [&]() -> QObject * {
            const auto all = ui.window->findChildren<QObject *>(QStringLiteral("toolTip"));
            for (QObject *candidate : all)
                if (candidate->property("visible").toBool())
                    return candidate;
            return layout->findChild<QObject *>(QStringLiteral("toolTip"));
        };
        QTRY_VERIFY(tip() && tip()->property("visible").toBool());
        QCOMPARE(tip()->property("text").toString(), QStringLiteral("Layout"));
    }

    // At 900x660 the "+ Add" buttons stay on one row and the options under the
    // preview show that they scroll.
    void scriptureWindowAtItsSmallerSize()
    {
        auto store = lumen::core::scripture::BibleStore::open(QStringLiteral(LUMEN_BIBLES_DB), true);
        QVERIFY(store.ok());
        OperatorHarness ui;
        ui.bibles = store.value().get();
        open(ui, {1024, 697});
        QVERIFY(ui.click(QStringLiteral("libraryTab-1")));
        QTRY_VERIFY(visible(ui, "addBibleFile"));
        QQuickWindow *scripture = ui.item(QStringLiteral("addBibleFile"))->window();
        scripture->resize(900, 660);
        QTRY_COMPARE(scripture->size(), QSize(900, 660));
        QTRY_COMPARE(rectOf(ui.item(QStringLiteral("addBibleFile"))).top(),
                     rectOf(ui.item(QStringLiteral("addBible"))).top());
        QTRY_VERIFY(visible(ui, "scriptureScroll"));
    }
};

QTEST_MAIN(TestLayoutAudit)
#include "tst_layout_audit.moc"
