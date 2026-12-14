#include "operatorharness.h"

#include "planimport.h"
#include "planprint.h"
#include "planstore.h"
#include "rowmodel.h"

#include "lumen/core/data/repository.h"
#include "lumen/core/scripture/biblestore.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPdfDocument>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <private/qzipwriter_p.h>

using namespace lumen;
using namespace lumen::app;
using namespace lumen::core::data;
using lumen::test::OperatorHarness;

// Plan templates, the run sheet, and plans imported from OpenLP or a list.
class TestPlanExtras : public QObject
{
    Q_OBJECT

    std::unique_ptr<core::scripture::BibleStore> m_bibles;

    static QStringList titles(const OperatorController &controller)
    {
        QStringList out;
        for (int i = 0; i < controller.planCount(); ++i)
            out << controller.planItemView(i)->title;
        return out;
    }
    static QStringList kinds(const OperatorController &controller)
    {
        QStringList out;
        for (int i = 0; i < controller.planCount(); ++i)
            out << (controller.planItemView(i)->presentationId.isEmpty() ? QStringLiteral("HEADER")
                                                                        : controller.planItemView(i)->kind);
        return out;
    }
    // Each of `wanted` appears in `text`, in that order.
    static bool inOrder(const QString &text, const QStringList &wanted, QString *problem)
    {
        qsizetype from = 0;
        for (const QString &w : wanted) {
            const qsizetype at = text.indexOf(w, from);
            if (at < 0) {
                *problem = QStringLiteral("\"%1\" missing or out of order").arg(w);
                return false;
            }
            from = at + w.size();
        }
        return true;
    }
    bool load(OperatorHarness &ui)
    {
        ui.bibles = m_bibles.get();
        QString error;
        if (!ui.load(false, &error)) {
            qWarning("%s", qPrintable(error));
            return false;
        }
        return true;
    }
    // The plan menu inside the window, and each named entry visible and
    // inside its sides (it scrolls up and down).
    static void checkInsideMenu(OperatorHarness &ui, const QStringList &names)
    {
        ui.settle();
        QQuickItem *menu = ui.item(QStringLiteral("planMenu"));
        QVERIFY(menu && menu->isVisible());
        const QRectF window(0, 0, ui.window->width(), ui.window->height());
        const QRectF edge = menu->mapRectToScene(QRectF(0, 0, menu->width(), menu->height()));
        QVERIFY2(window.adjusted(-0.5, -0.5, 0.5, 0.5).contains(edge), "the plan menu is outside the window");
        for (const QString &name : names) {
            QQuickItem *item = ui.item(name);
            QVERIFY2(item && item->isVisible(), qPrintable(name + QStringLiteral(" is missing or hidden")));
            const QRectF r = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
            QVERIFY2(r.left() >= edge.left() - 0.5 && r.right() <= edge.right() + 0.5,
                     qPrintable(name + QStringLiteral(" spills out of the menu")));
            QVERIFY2(r.width() > 0 && r.height() > 0, qPrintable(name + QStringLiteral(" has no size")));
        }
    }
    static QString write(const QString &path, const QByteArray &data)
    {
        QFile file(path);
        if (file.open(QIODevice::WriteOnly))
            file.write(data);
        return path;
    }
    static QByteArray openLpService()
    {
        const auto item = [](const char *plugin, const char *title, const char *notes = "") {
            return QJsonObject{{"serviceitem", QJsonObject{{"header", QJsonObject{{"name", plugin},
                                                                                  {"plugin", plugin},
                                                                                  {"title", title},
                                                                                  {"notes", notes}}},
                                                          {"data", QJsonArray()}}}};
        };
        const QJsonArray service{QJsonObject{{"openlp_core", QJsonObject{{"lite-service", false}}}},
                                 item("songs", "Amazing Grace", "Capo 2"),
                                 item("bibles", "John 3:16-18 (KJV)"),
                                 item("songs", "A Song Nobody Has"),
                                 item("custom", "Welcome slides"),
                                 item("songs", "holy holy holy")};
        return QJsonDocument(service).toJson();
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_plan_extras"));
        QSettings().clear();
        auto store = core::scripture::BibleStore::open(QStringLiteral(LUMEN_BIBLES_DB), true);
        QVERIFY2(store.ok(), store.ok() ? "" : qPrintable(store.error().message));
        m_bibles = std::move(store).value();
    }

    void init() { QTest::failOnWarning(QRegularExpression(QStringLiteral("\\.qml:"))); }

    void lengths()
    {
        QCOMPARE(parseLength(QStringLiteral("5")), 300);
        QCOMPARE(parseLength(QStringLiteral("4:30")), 270);
        QCOMPARE(parseLength(QStringLiteral("5 min")), 300);
        QCOMPARE(parseLength(QStringLiteral("1:05:00")), 3900);
        QCOMPARE(parseLength(QString()), 0);
        QCOMPARE(parseLength(QStringLiteral("soon")), -1);
        QCOMPARE(parseLength(QStringLiteral("4:75")), -1);
        QCOMPARE(lengthText(300), QStringLiteral("5 min"));
        QCOMPARE(lengthText(270), QStringLiteral("4:30"));
        QCOMPARE(lengthText(3900), QStringLiteral("1:05:00"));
        QCOMPARE(lengthText(0), QString());
    }

    void templates()
    {
        OperatorHarness ui;
        QVERIFY(load(ui));
        OperatorController &c = *ui.controller;
        Database &db = *c.database();
        auto *model = qobject_cast<RowModel *>(c.planTemplates());
        QCOMPARE(model->count(), 0);
        const int plansBefore = qobject_cast<RowModel *>(c.savedPlans())->count();

        QVERIFY(c.setItemNotes(2, QStringLiteral("Capo 2")));
        QVERIFY(c.setItemLength(2, QStringLiteral("4:30")));
        QVERIFY(!c.setItemLength(2, QStringLiteral("soon"))); // not a length: kept as it was
        QCOMPARE(c.itemLength(2), QStringLiteral("4:30"));
        const QStringList original = titles(c);
        QVERIFY(c.saveAsTemplate(QStringLiteral("Sunday morning")));
        QCOMPARE(model->count(), 1);
        QCOMPARE(model->get(0).value("name").toString(), QStringLiteral("Sunday morning"));
        QCOMPARE(model->get(0).value("items").toInt(), int(original.size()));
        // A template is not a plan.
        c.refreshSavedPlans();
        QCOMPARE(qobject_cast<RowModel *>(c.savedPlans())->count(), plansBefore);

        // Later changes to the plan do not change the template.
        QVERIFY(c.addHeader(QStringLiteral("Later")));
        const QString firstPlan = c.planId();

        QVERIFY(c.newFromTemplate(0));
        QVERIFY(c.planId() != firstPlan);
        QCOMPARE(c.planName(), QStringLiteral("Sunday morning"));
        QCOMPARE(titles(c), original);
        QCOMPARE(c.planItemView(2)->notes, QStringLiteral("Capo 2"));
        QCOMPARE(c.planItemView(2)->durationSeconds, 270);
        QCOMPARE(qobject_cast<RowModel *>(c.savedPlans())->count(), plansBefore + 1);

        QVERIFY(c.renameTemplate(0, QStringLiteral("Morning")));
        QCOMPARE(model->get(0).value("name").toString(), QStringLiteral("Morning"));
        QVERIFY(!c.renameTemplate(0, QStringLiteral("  "))); // a template needs a name
        QVERIFY(c.deleteTemplate(0));
        QCOMPARE(model->count(), 0);
        QVERIFY(!c.deleteTemplate(0));

        // A song deleted from the library since is left out (and counted).
        QString wellId;
        const auto all = Repository<Presentation>(db).list();
        for (const Presentation &p : all.value())
            if (p.title == QLatin1String("It Is Well with My Soul"))
                wellId = p.id;
        QVERIFY(!wellId.isEmpty());
        auto plan = plans::create(db, QStringLiteral("Small"), QDate::currentDate());
        QVERIFY(plan.ok());
        QVERIFY(plans::addHeader(db, plan.value().id, 0, QStringLiteral("Worship")).ok());
        auto well = Repository<PlanItem>(db).create({.planId = plan.value().id, .position = 1, .presentationId = wellId});
        QVERIFY2(well.ok(), well.ok() ? "" : qPrintable(well.error().message));
        auto saved = plans::saveTemplate(db, plan.value().id, QStringLiteral("Small"));
        QVERIFY(saved.ok());
        QVERIFY(plans::remove(db, plan.value().id).ok());
        QVERIFY(Repository<Presentation>(db).remove(wellId).ok());
        auto made = plans::newFromTemplate(db, saved.value(), QStringLiteral("Small again"), QDate::currentDate());
        QVERIFY(made.ok());
        QCOMPARE(made.value().skipped, 1);
        QCOMPARE(int(Repository<PlanItem>(db).listChildren(made.value().plan.id).value().size()), 1);
    }

    void templatesInTheMenu()
    {
        OperatorHarness ui;
        QVERIFY(load(ui));
        ui.window->resize(1024, 697);
        QTRY_COMPARE(ui.window->size(), QSize(1024, 697));
        QVERIFY(ui.click(QStringLiteral("planMenuButton")));
        QVERIFY(ui.click(QStringLiteral("planSaveTemplate")));
        QQuickItem *field = ui.item(QStringLiteral("planInput"));
        QVERIFY(field && field->isVisible());
        QVERIFY(ui.click(QStringLiteral("planInputOk"))); // named after the plan
        auto *model = qobject_cast<RowModel *>(ui.controller->planTemplates());
        QCOMPARE(model->count(), 1);
        QCOMPARE(model->get(0).value("name").toString(), ui.controller->planName());

        QVERIFY(ui.click(QStringLiteral("planMenuButton")));
        QVERIFY(ui.click(QStringLiteral("planFromTemplate")));
        QVERIFY(ui.click(QStringLiteral("template-0")));
        checkInsideMenu(ui, {"templateNewPlan", "templateRename", "templateDelete"});
        QVERIFY(ui.click(QStringLiteral("templateDelete")));
        checkInsideMenu(ui, {"confirmDeleteTemplate", "cancelDeleteTemplate"});
        QVERIFY(ui.click(QStringLiteral("cancelDeleteTemplate")));
        const QString before = ui.controller->planId();
        QVERIFY(ui.click(QStringLiteral("templateNewPlan")));
        QTRY_VERIFY(ui.controller->planId() != before);
        QVERIFY(!ui.item(QStringLiteral("planMenu"))->isVisible());
    }

    void runSheet()
    {
        OperatorHarness ui;
        QVERIFY(load(ui));
        OperatorController &c = *ui.controller;
        QTemporaryDir dir;
        QVERIFY(c.setItemNotes(2, QStringLiteral("Capo 2")));
        int song = -1;
        for (int i = 0; i < c.planCount(); ++i)
            if (c.planItemView(i)->title == QLatin1String("Amazing Grace"))
                song = i;
        QVERIFY(song >= 0);
        for (int i = 0; i < c.planCount(); ++i)
            QVERIFY(c.setItemLength(i, QStringLiteral("5")));

        // Past midnight: the next day's times say "+1".
        QVERIFY(c.exportRunSheetTo(dir.filePath(QStringLiteral("late")), QStringLiteral("text"), QStringLiteral("23:55")));
        QFile late(dir.filePath(QStringLiteral("late.txt")));
        QVERIFY(late.open(QIODevice::ReadOnly));
        const QString lateText = QString::fromUtf8(late.readAll());
        QVERIFY2(lateText.contains(QLocale().toString(QTime(0, 0), QLocale::ShortFormat) + QStringLiteral(" +1")), qPrintable(lateText));
        QVERIFY2(!lateText.contains(QLocale().toString(QTime(23, 55), QLocale::ShortFormat) + QStringLiteral(" +1")), qPrintable(lateText));

        // The foot of the plan: the total, when it ends (with a start time)
        // and whether it runs past the end time.
        {
            const int count = c.planCount();
            QCOMPARE(c.planTotal(), QStringLiteral("Total %1").arg(lengthText(count * 300)));
            QVERIFY(!c.planOverrun());
            QVERIFY(c.setItemLength(0, QStringLiteral("1:05:00")));
            const int total = 3900 + (count - 1) * 300;
            QVERIFY(c.setPlanTimes(QStringLiteral("10:30"), QString()));
            QCOMPARE(c.planTotal(), QStringLiteral("Total %1 \u00b7 ends at %2")
                                        .arg(lengthText(total), QLocale().toString(QTime(10, 30).addSecs(total), QLocale::ShortFormat)));
            QVERIFY(!c.planOverrun()); // no end time set
            QVERIFY(c.setPlanTimes(QStringLiteral("10:30"), QStringLiteral("11:30")));
            QVERIFY(c.planOverrun() == (total > 3600));
            QVERIFY(c.setPlanTimes(QStringLiteral("10:30"), QStringLiteral("23:30")));
            QVERIFY(!c.planOverrun());
            QVERIFY(!c.setPlanTimes(QStringLiteral("soon"), QString())); // not a time: nothing changed
            QCOMPARE(c.planStart(), QStringLiteral("10:30"));
            QVERIFY(c.setPlanTimes(QString(), QString()));
            QVERIFY(c.planStart().isEmpty());
            QVERIFY(!c.planTotal().contains(QStringLiteral("ends at")));
            QVERIFY(c.setItemLength(0, QStringLiteral("5"))); // as it was, for the rest of this test
        }

        // What a typed length means.
        QCOMPARE(c.lengthHint(QStringLiteral("1:30")), QStringLiteral("1 min 30 s"));
        QCOMPARE(c.lengthHint(QStringLiteral("5")), QStringLiteral("5 min"));
        QCOMPARE(c.lengthHint(QStringLiteral("1:05:00")), QStringLiteral("1 h 5 min"));
        QCOMPARE(c.lengthHint(QString()), QString());
        QCOMPARE(lumen::app::clockLengthText(2'000), QStringLiteral("0:02"));
        QCOMPARE(lumen::app::clockLengthText(75 * 60'000), QStringLiteral("1:15:00"));
        QVERIFY(c.lengthHint(QStringLiteral("soon")).startsWith(QStringLiteral("Not a length")));
        QStringList items;
        for (int i = 0; i < c.planCount(); ++i)
            items << c.planItemView(i)->title;

        // Text: every title in order, start times from 10:30, key, notes.
        QVERIFY(c.exportRunSheetTo(dir.filePath(QStringLiteral("sheet")), QStringLiteral("text"), QStringLiteral("10:30")));
        QFile text(dir.filePath(QStringLiteral("sheet.txt")));
        QVERIFY(text.open(QIODevice::ReadOnly));
        const QString sheet = QString::fromUtf8(text.readAll());
        QString problem;
        QVERIFY2(inOrder(sheet, items, &problem), qPrintable(problem + u'\n' + sheet));
        QVERIFY2(sheet.contains(QLocale().toString(QTime(10, 30), QLocale::ShortFormat)), qPrintable(sheet));
        QVERIFY2(sheet.contains(QLocale().toString(QTime(10, 35), QLocale::ShortFormat)), qPrintable(sheet));
        QVERIFY2(sheet.contains(QStringLiteral("Key G")), qPrintable(sheet));
        QVERIFY2(sheet.contains(QStringLiteral("Note: Capo 2")), qPrintable(sheet));
        QVERIFY2(sheet.contains(QStringLiteral("(5 min)")), qPrintable(sheet));
        QVERIFY(!c.exportRunSheetTo(dir.filePath(QStringLiteral("bad.txt")), QStringLiteral("text"), QStringLiteral("soon")));

        // An item with no length: later start times are unknown ("-").
        QVERIFY(c.setItemLength(song, QStringLiteral("0")));
        QVERIFY(c.exportRunSheetTo(dir.filePath(QStringLiteral("gap")), QStringLiteral("text"), QStringLiteral("10:30")));
        QFile gap(dir.filePath(QStringLiteral("gap.txt")));
        QVERIFY(gap.open(QIODevice::ReadOnly));
        const QString gapText = QString::fromUtf8(gap.readAll());
        const QString dash(QChar(0x2013));
        QVERIFY2(gapText.contains(dash + QStringLiteral("  ")), qPrintable(gapText));
        QVERIFY2(!gapText.contains(QStringLiteral("(0")), qPrintable(gapText));
        for (int i = 0; i < c.planCount(); ++i)
            QVERIFY(c.setItemLength(i, QStringLiteral("5")));

        // PDF: written, and its text has the titles in order.
        const QString pdfPath = dir.filePath(QStringLiteral("sheet.pdf"));
        QVERIFY(c.exportRunSheetTo(pdfPath, QStringLiteral("pdf")));
        QVERIFY(QFileInfo(pdfPath).size() > 0);
        QPdfDocument pdf;
        QCOMPARE(pdf.load(pdfPath), QPdfDocument::Error::None);
        QString pdfText;
        for (int page = 0; page < pdf.pageCount(); ++page)
            pdfText += pdf.getAllText(page).text() + u'\n';
        pdfText.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
        // Headers are written in capitals.
        QStringList expected;
        for (int i = 0; i < c.planCount(); ++i)
            expected << (c.planItemView(i)->presentationId.isEmpty() ? items[i].toUpper() : items[i]);
        QVERIFY2(inOrder(pdfText, expected, &problem), qPrintable(problem + u'\n' + pdfText));

        // The menu: Run sheet's page fits a small window; no file window
        // opens offscreen.
        ui.window->resize(1024, 697);
        QTRY_COMPARE(ui.window->size(), QSize(1024, 697));
        QVERIFY(ui.click(QStringLiteral("planMenuButton")));
        QVERIFY(ui.click(QStringLiteral("planRunSheet")));
        checkInsideMenu(ui, {"runSheetStart", "runSheet-pdf", "runSheet-text"});
        QVERIFY(ui.click(QStringLiteral("runSheet-pdf")));
        QVERIFY(!ui.item(QStringLiteral("planMenu"))->isVisible());
    }

    void openLpImport()
    {
        OperatorHarness ui;
        QVERIFY(load(ui));
        OperatorController &c = *ui.controller;
        QTemporaryDir dir;

        // The .osz: a zip holding service_data.osj.
        const QString osz = dir.filePath(QStringLiteral("Easter service.osz"));
        {
            QZipWriter zip(osz);
            zip.addFile(QStringLiteral("service_data.osj"), openLpService());
            zip.close();
        }
        QVERIFY(c.importPlanFile(osz));
        QCOMPARE(c.planName(), QStringLiteral("Easter service"));
        const QStringList got = titles(c);
        QCOMPARE(got.size(), 5);
        QCOMPARE(got[0], QStringLiteral("Amazing Grace"));
        QVERIFY2(got[1].startsWith(QStringLiteral("John 3:16")), qPrintable(got[1]));
        QCOMPARE(got[2], QStringLiteral("A Song Nobody Has"));
        QCOMPARE(got[3], QStringLiteral("Welcome slides"));
        QCOMPARE(got[4], QStringLiteral("Holy, Holy, Holy"));
        QCOMPARE(kinds(c), (QStringList{"SONG", "BIBLE", "HEADER", "HEADER", "SONG"}));
        QCOMPARE(c.planItemView(0)->notes, QStringLiteral("Capo 2"));
        QVERIFY2(c.planMessage().contains(QStringLiteral("A Song Nobody Has")), qPrintable(c.planMessage()));
        QVERIFY2(c.planMessage().contains(QStringLiteral("Welcome slides")), qPrintable(c.planMessage()));

        // The .osj on its own.
        QVERIFY(c.importPlanFile(write(dir.filePath(QStringLiteral("service_data.osj")), openLpService())));
        QCOMPARE(titles(c).size(), 5);

        // An old OpenLP file (pickled .osd) is refused with a reason.
        const QString old = dir.filePath(QStringLiteral("old.osz"));
        {
            QZipWriter zip(old);
            zip.addFile(QStringLiteral("service_data.osd"), QByteArray("pickle"));
            zip.close();
        }
        const QString before = c.planId();
        QVERIFY(!c.importPlanFile(old));
        QCOMPARE(c.planId(), before);
        QVERIFY2(c.planMessage().contains(QStringLiteral("OpenLP 3")), qPrintable(c.planMessage()));
    }

    void listImport()
    {
        OperatorHarness ui;
        QVERIFY(load(ui));
        OperatorController &c = *ui.controller;
        QTemporaryDir dir;

        // One item per line.
        QVERIFY(c.importPlanFile(write(dir.filePath(QStringLiteral("Order.txt")),
                                       "# Worship\nAmazing Grace\n\nholy, holy, holy\nJohn 3:16-18\nNote: Read slowly\n"
                                       "Missing Song\n")));
        QCOMPARE(c.planName(), QStringLiteral("Order"));
        QCOMPARE(kinds(c), (QStringList{"HEADER", "SONG", "SONG", "BIBLE", "HEADER"}));
        QCOMPARE(titles(c)[0], QStringLiteral("Worship"));
        QCOMPARE(titles(c)[1], QStringLiteral("Amazing Grace"));
        QCOMPARE(titles(c)[4], QStringLiteral("Missing Song"));
        QCOMPARE(c.planItemView(3)->notes, QStringLiteral("Read slowly"));
        QVERIFY2(c.planMessage().contains(QStringLiteral("Missing Song")), qPrintable(c.planMessage()));
        QVERIFY2(c.planMessage().contains(QStringLiteral("3 item(s)")), qPrintable(c.planMessage()));

        // A Planning Center plan exported as CSV (a header row names the columns).
        QVERIFY(c.importPlanFile(write(dir.filePath(QStringLiteral("pco.csv")),
                                       "Type,Title,Length,Notes\r\nHeader,Worship,,\r\nSong,Amazing Grace,4:00,Capo 2\r\n"
                                       "Song,\"Holy, Holy, Holy\",3:30,\r\nSong,Nope Song,,\r\nItem,Sermon,30:00,Pastor Jo\r\n")));
        QCOMPARE(kinds(c), (QStringList{"HEADER", "SONG", "SONG", "HEADER", "HEADER"}));
        QCOMPARE(titles(c)[2], QStringLiteral("Holy, Holy, Holy"));
        QCOMPARE(c.planItemView(1)->durationSeconds, 240);
        QCOMPARE(c.planItemView(1)->notes, QStringLiteral("Capo 2"));
        QCOMPARE(c.planItemView(4)->durationSeconds, 1800);
        QCOMPARE(c.planItemView(4)->notes, QStringLiteral("Pastor Jo"));
        QVERIFY2(c.planMessage().contains(QStringLiteral("Nope Song")), qPrintable(c.planMessage()));
        QVERIFY2(!c.planMessage().contains(QStringLiteral("Sermon")), qPrintable(c.planMessage()));

        // A CSV without a header row: the first field is the item, the rest notes.
        const auto entries = planimport::parseList(QStringLiteral("\"Holy, Holy, Holy\",Key D\nJohn 3:16\n"), true);
        QCOMPARE(int(entries.size()), 2);
        QCOMPARE(entries[0].text, QStringLiteral("Holy, Holy, Holy"));
        QCOMPARE(entries[0].notes, QStringLiteral("Key D"));

        // Not a list.
        QVERIFY(!c.importPlanFile(write(dir.filePath(QStringLiteral("empty.txt")), "\n\n")));
    }
};

QTEST_MAIN(TestPlanExtras)
#include "tst_plan_extras.moc"
