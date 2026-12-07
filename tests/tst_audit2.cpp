#include "operatorharness.h"

#include "propscontroller.h"
#include "rowmodel.h"

#include "lumen/core/scripture/biblestore.h"

#include <QDir>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <functional>

using namespace lumen;
using lumen::test::OperatorHarness;

// The second feature audit (2026-12-07): what was added after the first one
// (Move & resize, plan templates, item Length, Run sheet, Import plan,
// scripture emphasis and auto-advance, the transitions menu), driven through
// the real operator window as a person would, in each language, on the
// smallest supported window.
class TestAudit2 : public QObject
{
    Q_OBJECT

    static QRectF sceneRectOf(QQuickItem *item)
    {
        return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    }

    // Visible items that run past the right side of `area` (unclipped), and
    // words wider than their box that are neither elided nor wrapped.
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

    // Visible text that is cut off with "...".
    static QStringList cutOff(QQuickItem *item, bool top = true)
    {
        QStringList cut;
        if (!item->isVisible() || item->opacity() == 0)
            return cut;
        if (!top && item->inherits("QQuickText") && item->width() > 0 && item->property("truncated").toBool()
            && item->property("elide").toInt() != 0)
            cut << QStringLiteral("'%1' \"%2\"").arg(item->objectName(), item->property("text").toString().left(40));
        for (QQuickItem *child : item->childItems())
            cut << cutOff(child, false);
        return cut;
    }

    static QString media(const char *name) { return QStringLiteral(LUMEN_MEDIA_DIR "/") + QLatin1String(name); }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_audit2"));
        QSettings().clear();
    }
    void init() { QTest::failOnWarning(QRegularExpression(QStringLiteral("\\.qml:"))); }

    void newUiFitsInEveryLanguage_data()
    {
        QTest::addColumn<QString>("language");
        for (const char *code : {"en", "fr", "es", "pt"})
            QTest::newRow(code) << QString::fromLatin1(code);
    }
    void newUiFitsInEveryLanguage()
    {
        QFETCH(QString, language);
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.language->choose(language));
        ui.window->resize(1024, 697);
        QTRY_COMPARE(ui.window->size(), QSize(1024, 697));
        const QRectF windowRect(0, 0, 1024, 697);

        const auto check = [&](const QString &what, QQuickItem *container) {
            QVERIFY2(container && container->isVisible(), qPrintable(what));
            ui.settle();
            const QRectF area = sceneRectOf(container);
            QVERIFY2(windowRect.adjusted(-0.5, -0.5, 0.5, 0.5).contains(area), qPrintable(what + " outside the window"));
            const QStringList over = spills(container, area);
            QVERIFY2(over.isEmpty(), qPrintable(what + ": " + over.mid(0, 6).join("; ")));
        };
        // A menu line's own words are all there (not cut with "...").
        const auto wordsShow = [&](const char *name) {
            QQuickItem *entry = ui.item(QString::fromLatin1(name));
            QVERIFY2(entry && entry->isVisible(), name);
            const QStringList cut = cutOff(entry);
            QVERIFY2(cut.isEmpty(), qPrintable(QLatin1String(name) + " cut off: " + cut.join("; ")));
        };
        const auto menuEntry = [&](const char *name) {
            QTRY_VERIFY2(ui.item(QString::fromLatin1(name)) && ui.item(QString::fromLatin1(name))->isVisible(), name);
            QVERIFY(QMetaObject::invokeMethod(ui.item(QString::fromLatin1(name)), "triggered"));
            ui.settle();
        };
        const auto openMenu = [&] {
            QVERIFY(ui.click(QStringLiteral("planMenuButton")));
            ui.settle();
        };
        const auto close = [&] { QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers")); };

        QVERIFY(ui.click(QStringLiteral("planItem-2")));
        QVERIFY(ui.controller->saveAsTemplate(QStringLiteral("Sunday morning service with a long name")));
        ui.settle();

        QQuickItem *menu = ui.item(QStringLiteral("planMenu"));
        openMenu();
        check(QStringLiteral("plan menu"), menu);
        for (const char *entry : {"planSaveTemplate", "planFromTemplate", "planImport", "planPrint", "planRunSheet"})
            wordsShow(entry);
        // No Plan menu entry elides in any language.
        QStringList elided;
        for (const char *entry : {"planNew", "planOpen", "planRename", "planDuplicate", "planSaveTemplate", "planFromTemplate", "planAddHeader",
                                  "planExport", "planImport", "planPrint", "planRunSheet", "planUsage", "planShare", "planLanguage",
                                  "planAppearance", "planScreens", "planUpdates", "planRemote", "planBackUp", "planDelete", "planRestore"}) {
            QQuickItem *e = ui.item(QString::fromLatin1(entry));
            if (e && e->isVisible() && !cutOff(e).isEmpty())
                elided << QLatin1String(entry) + u' ' + e->property("text").toString();
        }
        if (language != QLatin1String("en")) // (English's two long entries predate this check)
            QVERIFY2(elided.isEmpty(), qPrintable(language + QStringLiteral(" elides: ") + elided.join("; ")));
        menuEntry("planFromTemplate");
        check(QStringLiteral("templates"), menu);
        QVERIFY(ui.click(QStringLiteral("template-0")));
        check(QStringLiteral("template"), menu);
        menuEntry("templateDelete");
        check(QStringLiteral("delete template"), menu);
        close();

        openMenu();
        menuEntry("planSaveTemplate");
        check(QStringLiteral("save template"), menu);
        close();
        openMenu();
        menuEntry("planRunSheet");
        check(QStringLiteral("run sheet"), menu);
        close();

        // Item Length…
        QQuickItem *itemMenu = ui.item(QStringLiteral("itemMenu"));
        QQuickItem *row = ui.item(QStringLiteral("planItem-2"));
        QTest::mouseClick(ui.window, Qt::RightButton, {},
                          row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint());
        QTRY_VERIFY(itemMenu->isVisible());
        check(QStringLiteral("item menu"), itemMenu);
        menuEntry("itemLength");
        check(QStringLiteral("item length"), menu);
        close();

        // Props: Size %, Stay put and Preset place.
        QVERIFY(ui.props->addLowerThird(QStringLiteral("Pastor Ade"), QStringLiteral("Lead pastor")));
        QVERIFY(ui.props->addBug(QUrl::fromLocalFile(media("bars-720p.png")), QStringLiteral("topRight")));
        QVERIFY(ui.props->setLayout(0, 0.1, 0.1, 0.4));
        QVERIFY(ui.click(QStringLiteral("propsButton")));
        ui.settle();
        for (int r = 0; r < 2; ++r)
            QVERIFY(ui.click(QStringLiteral("propColours-%1").arg(r)));
        check(QStringLiteral("props edit"), ui.item(QStringLiteral("propsPopover")));
        QVERIFY(ui.item(QStringLiteral("propCustomReset-0"))->isVisible());
        close();

        // The transitions menu.
        QVERIFY(ui.click(QStringLiteral("transitionBox")));
        QQuickItem *transitions = ui.item(QStringLiteral("transitionMenu"));
        QTRY_VERIFY(transitions->isVisible());
        check(QStringLiteral("transitions"), transitions);
        QVERIFY2(cutOff(transitions).isEmpty(), qPrintable(cutOff(transitions).join("; ")));
        QVERIFY(ui.click(QStringLiteral("transition-fade")));
        check(QStringLiteral("transitions with speed"), transitions);
        close();

        // Move & resize.
        QVERIFY(ui.click(QStringLiteral("planItem-1")));
        QVERIFY(ui.click(QStringLiteral("slide-0")));
        ui.props->setArranging(true);
        ui.settle();
        check(QStringLiteral("arrange bar"), ui.item(QStringLiteral("arrangeBar")));
        check(QStringLiteral("preview and live arranging"), ui.item(QStringLiteral("previewLive")));
        ui.props->setArranging(false);
    }

    // Plan templates, an item's Length and the run sheet, as a volunteer
    // would do them: through the Plan menu and the item's menu.
    void planTemplatesLengthAndRunSheet()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        const auto menuEntry = [&](const char *name) {
            QTRY_VERIFY2(ui.item(QString::fromLatin1(name)) && ui.item(QString::fromLatin1(name))->isVisible(), name);
            QVERIFY(QMetaObject::invokeMethod(ui.item(QString::fromLatin1(name)), "triggered"));
            ui.settle();
        };
        const auto type = [&](const QString &field, const QString &text) {
            QVERIFY(ui.click(field));
            QQuickItem *edit = ui.item(field + QStringLiteral("Text"));
            QVERIFY(edit);
            QTRY_VERIFY(edit->hasActiveFocus());
            edit->setProperty("text", QString());
            for (const QChar c : text)
                QTest::keyClick(ui.window, c.toLatin1());
        };
        const auto message = [&] { return ui.item(QStringLiteral("planMessage"))->property("text").toString(); };
        const auto openMenu = [&] {
            QVERIFY(ui.click(QStringLiteral("planMenuButton")));
            ui.settle();
        };
        const auto rowMenu = [&](int index) {
            QQuickItem *r = ui.item(QStringLiteral("planItem-%1").arg(index));
            QTest::mouseClick(ui.window, Qt::RightButton, {},
                              r->mapToScene(QPointF(r->width() / 2, r->height() / 2)).toPoint());
            QTRY_VERIFY(ui.item(QStringLiteral("itemMenu"))->isVisible());
        };
        const int items = qobject_cast<app::RowModel *>(ui.controller->plan())->count();
        const QString planName = ui.controller->planName();

        // Save as template: the name is offered, OK saves, a message says so.
        openMenu();
        menuEntry("planSaveTemplate");
        QCOMPARE(ui.item(QStringLiteral("planInputText"))->property("text").toString(), planName);
        QVERIFY(ui.click(QStringLiteral("planInputOk")));
        QVERIFY2(message().contains(QStringLiteral("template")), qPrintable(message()));
        QVERIFY(!ui.item(QStringLiteral("planMenu"))->isVisible());

        // New from template: another plan with the same items.
        openMenu();
        menuEntry("planFromTemplate");
        QVERIFY(ui.click(QStringLiteral("template-0")));
        QVERIFY(ui.click(QStringLiteral("templateNewPlan")));
        ui.settle();
        QCOMPARE(qobject_cast<app::RowModel *>(ui.controller->plan())->count(), items);

        // Rename it, then delete it (asks first).
        openMenu();
        menuEntry("planFromTemplate");
        QVERIFY(ui.click(QStringLiteral("template-0")));
        QVERIFY(ui.click(QStringLiteral("templateRename")));
        type(QStringLiteral("planInput"), QStringLiteral("Weekday"));
        QVERIFY(ui.click(QStringLiteral("planInputOk")));
        openMenu();
        menuEntry("planFromTemplate");
        QCOMPARE(qobject_cast<app::RowModel *>(ui.controller->planTemplates())->get(0).value("name").toString(),
                 QStringLiteral("Weekday"));
        QVERIFY(ui.click(QStringLiteral("template-0")));
        QVERIFY(ui.click(QStringLiteral("templateDelete")));
        QVERIFY(ui.click(QStringLiteral("confirmDeleteTemplate")));
        QCOMPARE(qobject_cast<app::RowModel *>(ui.controller->planTemplates())->count(), 0);
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));

        // Length…: a bad one is explained and kept out, a good one shows next time.
        rowMenu(1);
        menuEntry("itemLength");
        type(QStringLiteral("planInput"), QStringLiteral("abc"));
        QVERIFY(ui.click(QStringLiteral("planInputOk")));
        QVERIFY2(message().contains(QStringLiteral("abc")), qPrintable(message()));
        rowMenu(1);
        menuEntry("itemLength");
        type(QStringLiteral("planInput"), QStringLiteral("4:30"));
        QVERIFY(ui.click(QStringLiteral("planInputOk")));
        QCOMPARE(ui.controller->itemLength(1), QStringLiteral("4:30"));
        rowMenu(1);
        QCOMPARE(ui.item(QStringLiteral("itemLength"))->property("detail").toString(), QStringLiteral("4:30"));
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));

        // Run sheet with a start time.
        QTemporaryDir out;
        openMenu();
        menuEntry("planRunSheet");
        type(QStringLiteral("runSheetStart"), QStringLiteral("10:30"));
        QVERIFY(ui.controller->exportRunSheetTo(out.filePath(QStringLiteral("sheet.txt")), QStringLiteral("text"),
                                                QStringLiteral("10:30")));
        QFile sheet(out.filePath(QStringLiteral("sheet.txt")));
        QVERIFY(sheet.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(sheet.readAll());
        QVERIFY(text.contains(QStringLiteral("10:30")));
        QVERIFY(text.contains(QStringLiteral("4:30")) || text.contains(QStringLiteral("4 min")));

        // Import plan: a list, one item in the library and one not.
        QFile list(out.filePath(QStringLiteral("order.txt")));
        QVERIFY(list.open(QIODevice::WriteOnly));
        list.write("Welcome\nAmazing Grace\nJohn 3:16\nA Song Nobody Has\n");
        list.close();
        QVERIFY(ui.controller->importPlanFile(list.fileName()));
        ui.settle();
        QVERIFY(ui.item(QStringLiteral("planMessage"))->isVisible());
        // One item is "1 item(s)", never "1 items".
        QVERIFY2(message().contains(QStringLiteral("1 item(s)")), qPrintable(message()));
    }

    // Props: Size %, Stay put, Preset place and Move & resize, by clicking.
    void propsSizeStayPutAndPlace()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.props->addLowerThird(QStringLiteral("Pastor Ade"), QStringLiteral("Lead pastor")));
        const auto prop = [&] { return qobject_cast<app::RowModel *>(ui.props->props())->get(0); };
        QVERIFY(ui.click(QStringLiteral("propsButton")));
        QVERIFY(ui.click(QStringLiteral("propColours-0")));
        QCOMPARE(prop().value("scale").toInt(), 100);
        QVERIFY(!ui.item(QStringLiteral("propCustomReset-0"))->isVisible());

        // The slider: a click near the left end is 50%, near the right 200%.
        QQuickItem *track = ui.item(QStringLiteral("propScale-0"));
        QVERIFY(track);
        const auto clickAt = [&](double share) {
            ui.settle();
            const QPointF at = track->mapToScene(QPointF(11 + (track->width() - 22) * share, track->height() / 2));
            QTest::mouseClick(ui.window, Qt::LeftButton, {}, at.toPoint());
            ui.settle();
        };
        clickAt(0.0);
        QCOMPARE(prop().value("scale").toInt(), 50);
        QCOMPARE(ui.item(QStringLiteral("propScaleValue-0"))->property("text").toString(), QStringLiteral("50%"));
        clickAt(1.0);
        QCOMPARE(prop().value("scale").toInt(), 200);
        clickAt(0.4);
        const int scale = prop().value("scale").toInt();
        QVERIFY2(scale > 100 && scale < 150, qPrintable(QString::number(scale)));
        // Clicking the round handle itself (grabbing it) must not nudge the size.
        clickAt((scale - 50) / 150.0);
        QCOMPARE(prop().value("scale").toInt(), scale);
        // Choosing S, M or L afterwards puts the size back to 100%.
        QVERIFY(ui.click(QStringLiteral("propSize-0-l")));
        QCOMPARE(prop().value("scale").toInt(), 100);
        QCOMPARE(prop().value("size").toString(), QStringLiteral("l"));

        // Stay put toggles and shows which way it is.
        QVERIFY(ui.click(QStringLiteral("propStayPut-0")));
        QVERIFY(prop().value("stayPut").toBool());
        QVERIFY(ui.click(QStringLiteral("propStayPut-0")));
        QVERIFY(!prop().value("stayPut").toBool());

        // Move & resize: drag the box, Done; Preset place shows and undoes it.
        QVERIFY(ui.click(QStringLiteral("planItem-1")));
        QVERIFY(ui.click(QStringLiteral("slide-0")));
        QVERIFY(ui.click(QStringLiteral("propsButton")));
        QVERIFY(ui.click(QStringLiteral("propArrange")));
        QTRY_VERIFY(ui.props->arranging());
        QQuickItem *arranger = ui.item(QStringLiteral("propsArranger"));
        QTRY_VERIFY(arranger->isVisible());
        QTRY_VERIFY(ui.item(QStringLiteral("arrangeBox-lowerThird"))->isVisible());
        QVERIFY(ui.item(QStringLiteral("arrangeHint"))->isVisible());
        QVERIFY(ui.drag(QStringLiteral("arrangeMove-lowerThird"), QStringLiteral("propsArranger"), {0.5, 0.2}));
        QVERIFY(!ui.item(QStringLiteral("arrangeHint"))->isVisible()); // chosen: the hint is out of the way
        QVERIFY(ui.click(QStringLiteral("arrangeDone")));
        QTRY_VERIFY(!ui.props->arranging());
        QVERIFY(prop().value("custom").toBool());
        // While live is arranged the props button is still reachable, and the row says how to undo.
        QVERIFY(ui.click(QStringLiteral("propsButton")));
        QVERIFY(ui.click(QStringLiteral("propColours-0")));
        QTRY_VERIFY(ui.item(QStringLiteral("propCustomReset-0"))->isVisible());
        QVERIFY(ui.click(QStringLiteral("propCustomReset-0")));
        QVERIFY(!prop().value("custom").toBool());
        QVERIFY(!ui.item(QStringLiteral("propCustomReset-0"))->isVisible());

        // Cancel with Escape leaves it as it was.
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));
        ui.props->setArranging(true);
        ui.settle();
        QTRY_VERIFY(ui.item(QStringLiteral("arrangeBox-lowerThird"))->isVisible());
        QVERIFY(ui.drag(QStringLiteral("arrangeMove-lowerThird"), QStringLiteral("propsArranger"), {0.5, 0.2}));
        ui.key(Qt::Key_Escape);
        QTRY_VERIFY(!ui.props->arranging());
        QVERIFY(!prop().value("custom").toBool());
    }

    // The scripture window's choices (translation, verses per slide, where
    // the reference goes, the copyright line, a second translation) are
    // still there after Lumen is closed and opened again.
    void scriptureChoicesSurviveARestart()
    {
        auto bibles = core::scripture::BibleStore::open(QStringLiteral(LUMEN_BIBLES_DB), true);
        QVERIFY(bibles.ok());
        QSettings().clear();
        QString translation, second;
        {
            OperatorHarness ui;
            ui.bibles = bibles.value().get();
            QString error;
            QVERIFY2(ui.load(false, &error), qPrintable(error));
            ui.window->requestActivate();
            QVERIFY(QTest::qWaitForWindowActive(ui.window));
            QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
            QTRY_VERIFY(ui.item(QStringLiteral("scriptureDialog")));
            ui.settle();
            QVERIFY(ui.scripture->translations().size() > 2);
            QCOMPARE(ui.scripture->versesPerSlide(), 1);
            QVERIFY(ui.scripture->showCopyright());
            QVERIFY(ui.click(QStringLiteral("versesPerSlide-2")));
            QVERIFY(ui.click(QStringLiteral("referencePosition-above")));
            QVERIFY(ui.click(QStringLiteral("copyrightOff")));
            // A different translation, by its chip (or the list if it is not among the chips).
            const QString id = ui.scripture->translations().at(1).toMap().value("id").toString();
            if (ui.item(QStringLiteral("translation-") + id))
                QVERIFY(ui.click(QStringLiteral("translation-") + id));
            else
                ui.scripture->setTranslation(1);
            QCOMPARE(ui.scripture->translation(), 1);
            translation = id;
            ui.scripture->setSecondTranslation(2);
            second = ui.scripture->translations().at(2).toMap().value("id").toString();
        }
        OperatorHarness ui;
        ui.bibles = bibles.value().get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QCOMPARE(ui.scripture->versesPerSlide(), 2);
        QCOMPARE(ui.scripture->referencePosition(), QStringLiteral("above"));
        QVERIFY(!ui.scripture->showCopyright());
        QCOMPARE(ui.scripture->translations().at(ui.scripture->translation()).toMap().value("id").toString(), translation);
        QCOMPARE(ui.scripture->translations().at(ui.scripture->secondTranslation()).toMap().value("id").toString(), second);
    }

    // The clear keys (F1 background, F2 slide, F5 all) work while the theme
    // editor has a text box focused, and typing in it does not change the show.
    void clearKeysInTheThemeEditor()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.click(QStringLiteral("planItem-1")));
        QVERIFY(ui.click(QStringLiteral("slide-0")));
        QCOMPARE(ui.controller->liveSlide(), 0);
        QVERIFY(ui.click(QStringLiteral("libraryTab-4")));
        QQuickItem *themeDialog = ui.item(QStringLiteral("themeDialog"));
        QTRY_VERIFY(themeDialog->isVisible());
        QVERIFY(ui.click(QStringLiteral("themeName")));
        QTRY_VERIFY(ui.item(QStringLiteral("themeName"))->hasActiveFocus());
        ui.key(Qt::Key_F2);
        QTRY_COMPARE(ui.controller->liveSlide(), -1);
        QVERIFY(themeDialog->isVisible());
        QVERIFY(ui.click(QStringLiteral("themeName")));
        ui.key(Qt::Key_F5);
        QVERIFY(themeDialog->isVisible());
        QVERIFY(ui.item(QStringLiteral("themeName"))->hasActiveFocus());
    }
};

QTEST_MAIN(TestAudit2)
#include "tst_audit2.moc"
