// The quick finder (Ctrl+K / Ctrl+F): songs by their words, references,
// media by name, plan items; keys typed there never reach the show.

#include "operatorharness.h"

#include "lumen/core/scripture/bible.h"
#include "lumen/core/scripture/biblestore.h"

#include <QQuickItem>
#include <QStandardPaths>
#include <QTest>

using namespace lumen;
using core::scripture::BibleStore;
using lumen::test::OperatorHarness;

class TestQuickFinder : public QObject
{
    Q_OBJECT

    static QString media(const char *name) { return QStringLiteral(LUMEN_MEDIA_DIR "/") + QLatin1String(name); }

    std::unique_ptr<BibleStore> m_bibles;

    static void type(OperatorHarness &ui, const QString &text)
    {
        for (const QChar c : text)
            QTest::keyClick(ui.window, c.toLatin1());
    }
    static void open(OperatorHarness &ui, int key = Qt::Key_K)
    {
        QTest::keyClick(ui.window, Qt::Key(key), Qt::ControlModifier);
        QTRY_VERIFY(ui.item(QStringLiteral("quickFinderInput")));
        QTRY_VERIFY(ui.item(QStringLiteral("quickFinderInput"))->hasActiveFocus());
    }
    // The first result (after the debounce).
    static QString firstKind(OperatorHarness &ui)
    {
        ui.settle();
        QQuickItem *first = ui.item(QStringLiteral("quickResult-0"));
        return first ? first->property("kind").toString() : QString();
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_quick_finder"));
        auto store = BibleStore::open(QStringLiteral(":memory:"), false);
        QVERIFY(store.ok());
        const auto john = core::scripture::parseUsfmBook(QStringLiteral(
            "\\id JHN\n\\h John\n\\c 3\n\\p\n\\v 16 For God so loved the world.\n\\v 17 For God sent not his Son to condemn.\n"));
        QVERIFY(john.ok());
        QVERIFY(store.value()
                    ->add({"test", "TST", "Test Bible", "English", "Public domain", "Test Bible. Public domain.", "", ""},
                          {john.value()})
                    .ok());
        m_bibles = std::move(store).value();
    }

    void aSongIsFoundByItsWordsAndShownInPreview()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->selectItem(0);
        const QString before = ui.controller->itemTitle();
        open(ui);
        type(ui, QStringLiteral("sweet sound"));
        QTRY_COMPARE(firstKind(ui), QStringLiteral("song"));
        QCOMPARE(ui.item(QStringLiteral("quickResult-0"))->property("title").toString(), QStringLiteral("Amazing Grace"));
        QCOMPARE(ui.controller->itemTitle(), before); // searching changes nothing
        ui.key(Qt::Key_Return);
        QTRY_VERIFY(!ui.item(QStringLiteral("quickFinderInput")));
        QCOMPARE(ui.controller->itemTitle(), QStringLiteral("Amazing Grace"));
        QVERIFY(ui.controller->previewText().contains(QStringLiteral("Amazing grace")));
        QVERIFY(!ui.controller->onAir());
    }

    void shiftEnterShowsItNowAndAltEnterAddsToThePlan()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        open(ui);
        type(ui, QStringLiteral("sweet sound"));
        const int items = ui.controller->plan()->property("count").toInt();
        QTest::keyClick(ui.window, Qt::Key_Return, Qt::AltModifier);
        QTRY_COMPARE(ui.controller->plan()->property("count").toInt(), items + 1);
        QVERIFY(ui.item(QStringLiteral("quickFinderInput"))); // stays open for more
        QVERIFY(!ui.controller->onAir());
        QTest::keyClick(ui.window, Qt::Key_Return, Qt::ShiftModifier);
        QTRY_VERIFY(ui.controller->onAir());
        QTRY_VERIFY(!ui.item(QStringLiteral("quickFinderInput")));
    }

    void aReferenceGoesToScripturePreview()
    {
        OperatorHarness ui;
        ui.bibles = m_bibles.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        open(ui, Qt::Key_F);
        type(ui, QStringLiteral("john 3 16"));
        QTRY_COMPARE(firstKind(ui), QStringLiteral("passage"));
        ui.key(Qt::Key_Return);
        QTRY_VERIFY(!ui.item(QStringLiteral("quickFinderInput")));
        QVERIFY(ui.controller->previewText().contains(QStringLiteral("so loved the world")));
        QVERIFY(!ui.controller->onAir());
    }

    void versesByTheirWordsOnlyWhenAsked()
    {
        OperatorHarness ui;
        ui.bibles = m_bibles.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        open(ui);
        type(ui, QStringLiteral("condemn"));
        QTRY_COMPARE(firstKind(ui), QStringLiteral("words"));
        ui.key(Qt::Key_Return);
        QTRY_COMPARE(firstKind(ui), QStringLiteral("verse"));
        ui.key(Qt::Key_Return);
        QTRY_VERIFY(!ui.item(QStringLiteral("quickFinderInput")));
        QVERIFY(ui.controller->previewText().contains(QStringLiteral("condemn")));
    }

    void mediaIsFoundByName()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->importMedia({QUrl::fromLocalFile(media("bars-720p.png"))});
        open(ui);
        type(ui, QStringLiteral("bars"));
        QTRY_COMPARE(firstKind(ui), QStringLiteral("media"));
        ui.key(Qt::Key_Return);
        QTRY_VERIFY(!ui.item(QStringLiteral("quickFinderInput")));
        QVERIFY(ui.controller->itemTitle().contains(QStringLiteral("bars")));
        QVERIFY(!ui.controller->onAir());
    }

    void upAndDownMoveAndEscapeClosesWithoutTouchingTheShow()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        open(ui);
        // Space, C, B and the arrows are show shortcuts: not in here.
        type(ui, QStringLiteral("c b 1"));
        ui.key(Qt::Key_Space);
        ui.key(Qt::Key_Left);
        ui.key(Qt::Key_PageDown);
        QVERIFY(!ui.controller->onAir());
        QCOMPARE(ui.item(QStringLiteral("quickFinderInput"))->property("text").toString(), QStringLiteral("c b 1 "));
        ui.item(QStringLiteral("quickFinderInput"))->setProperty("text", QStringLiteral("a"));
        QQuickItem *finder = ui.item(QStringLiteral("quickFinder"));
        QVERIFY(finder);
        QTRY_VERIFY(finder->property("results").toList().size() > 1);
        ui.key(Qt::Key_Down);
        QCOMPARE(finder->property("current").toInt(), 1);
        ui.key(Qt::Key_Up);
        QCOMPARE(finder->property("current").toInt(), 0);
        ui.key(Qt::Key_Escape);
        QTRY_VERIFY(!ui.item(QStringLiteral("quickFinderInput")));
        QTRY_VERIFY(ui.item(QStringLiteral("keyRoot"))->hasActiveFocus());
        ui.key(Qt::Key_Space); // the show's keys again
        QTRY_VERIFY(ui.controller->onAir());
    }

    void theToolbarButtonOpensIt()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.click(QStringLiteral("searchButton")));
        QTRY_VERIFY(ui.item(QStringLiteral("quickFinderInput")));
    }

    void editModeNeverGoesLive()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        ui.controller->setMode(QStringLiteral("edit"));
        open(ui);
        type(ui, QStringLiteral("sweet sound"));
        QTest::keyClick(ui.window, Qt::Key_Return, Qt::ShiftModifier);
        QTRY_VERIFY(!ui.item(QStringLiteral("quickFinderInput")));
        QCOMPARE(ui.controller->itemTitle(), QStringLiteral("Amazing Grace"));
        QVERIFY(!ui.controller->onAir());
    }
};

QTEST_MAIN(TestQuickFinder)
#include "tst_quick_finder.moc"
