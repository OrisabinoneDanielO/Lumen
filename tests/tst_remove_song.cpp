// "Remove song": out of the library, collections, search and plans; Undo puts
// it back exactly; what is on screen never changes.
#include "operatorharness.h"

#include "lumen/core/data/repository.h"

#include <QSettings>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTest>

using namespace lumen;
using namespace lumen::core::data;
using namespace lumen::core::songs;
using lumen::test::OperatorHarness;

namespace {

ParsedSong makeSong(const QString &title, const QString &first)
{
    ParsedSong song;
    song.title = title;
    song.sections = {{QStringLiteral("Verse 1"), {{{first, {}}, {first + " again", {}}, {first + " three", {}}, {first + " four", {}}}}},
                     {QStringLiteral("Chorus"), {{{first + " chorus", QStringLiteral("[G]") + first + " chorus"}}}}};
    song.order = {QStringLiteral("Verse 1"), QStringLiteral("Chorus")};
    return song;
}

// Every stored row of every table a song touches.
QStringList dump(Database &db)
{
    QStringList out;
    for (const char *table : {"presentations", "slide_groups", "arrangements", "arrangement_groups", "slides",
                              "elements", "song_index", "plan_items"}) {
        QSqlQuery query(db.connection());
        if (!query.exec(QStringLiteral("SELECT * FROM %1").arg(QLatin1String(table))))
            return {};
        while (query.next()) {
            QString row = QLatin1String(table);
            for (int i = 0; i < query.record().count(); ++i)
                row += u'|' + (query.value(i).isNull() ? QStringLiteral("NULL") : query.value(i).toString());
            out << row;
        }
    }
    out.sort();
    return out;
}

} // namespace

class TestRemoveSong : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<OperatorHarness> m_ui;

    QString add(const QString &title, const QString &first)
    {
        const auto added = m_ui->songs->add(makeSong(title, first));
        return added.ok() ? added.value().presentationId : QString();
    }

    int row(const QString &title) const
    {
        auto *songs = qobject_cast<app::RowModel *>(m_ui->controller->songs());
        for (int i = 0; i < songs->count(); ++i)
            if (songs->get(i).value(QStringLiteral("title")).toString() == title)
                return i;
        return -1;
    }

    QStringList planTitles() const
    {
        auto *plan = qobject_cast<app::RowModel *>(m_ui->controller->plan());
        QStringList out;
        for (int i = 0; i < plan->count(); ++i)
            out << plan->get(i).value(QStringLiteral("title")).toString();
        return out;
    }

    void open()
    {
        m_ui = std::make_unique<OperatorHarness>();
        QString error;
        QVERIFY2(m_ui->load(false, &error), qPrintable(error));
    }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_remove_song"));
        QSettings().clear();
    }

    void cleanup() { m_ui.reset(); }

    // The repository: remove, then restore, gives back the same rows.
    void removeAndRestore()
    {
        auto db = Database::open(Database::inMemory());
        QVERIFY(db.ok());
        Database &d = *db.value();
        SongLibrary songs(d);
        const auto added = songs.add(makeSong("Keeper", "keep"));
        const auto other = songs.add(makeSong("Other", "other"));
        QVERIFY(added.ok() && other.ok());
        const QString id = added.value().presentationId;
        QVERIFY(songs.setInCollection(id, "Christmas", true).ok());
        auto p = Repository<Presentation>(d).get(id);
        p.value().metadata.insert("secondLanguage", other.value().presentationId);
        QVERIFY(Repository<Presentation>(d).update(p.value()).ok());
        const auto plan = Repository<Plan>(d).create({.name = "Sunday"});
        QVERIFY(plan.ok());
        QVERIFY(Repository<PlanItem>(d).create({.planId = plan.value().id, .position = 0, .presentationId = id}).ok());
        const QStringList before = dump(d);

        RemovedRows rows;
        const auto removed = songs.remove(id, &rows);
        QVERIFY(removed.ok());
        QCOMPARE(removed.value(), 1);
        QVERIFY(!Repository<Presentation>(d).get(id).ok());
        QCOMPARE(songs.search(QString()).value().size(), 1u);
        QVERIFY(songs.search("keep").value().empty());
        QVERIFY(songs.collections().value().isEmpty());
        QVERIFY(Repository<PlanItem>(d).listChildren(plan.value().id).value().empty());

        QVERIFY(restoreRemoved(d, rows).ok());
        QCOMPARE(dump(d), before);
        QCOMPARE(songs.collectionsOf(id).value(), QStringList{"Christmas"});
        QCOMPARE(songs.search("keep").value().size(), 1u);
    }

    // Right-click, two clicks, the Undo bar, Ctrl+Z and the Delete key.
    void removeFromTheWindow()
    {
        open();
        QVERIFY(!add("Aaa Song", "zed").isEmpty());
        m_ui->controller->searchSongs(QString());
        const int total = m_ui->controller->songTotal();
        QVERIFY(m_ui->controller->addSongToPlan(row("Aaa Song")));
        const QStringList before = planTitles();
        const QStringList stored = dump(m_ui->database());

        const auto askInMenu = [&] {
            m_ui->settle();
            QQuickItem *line = m_ui->item(QStringLiteral("songRow-%1").arg(row("Aaa Song")));
            QVERIFY(line);
            OperatorHarness::scrollIntoView(line);
            m_ui->settle();
            QTest::mouseClick(m_ui->window, Qt::RightButton, {},
                              line->mapToScene(QPointF(line->width() / 2, line->height() / 2)).toPoint());
            QTRY_VERIFY(m_ui->item("removeSong") && m_ui->item("removeSong")->isVisible());
            QTRY_COMPARE(m_ui->item("librarySongMenu")->scale(), 1.0);
        };
        askInMenu();
        QVERIFY(m_ui->click("removeSong"));
        QVERIFY(row("Aaa Song") >= 0); // only "Sure?"
        QVERIFY(m_ui->click("removeSong"));
        QTRY_COMPARE(row("Aaa Song"), -1);
        QCOMPARE(m_ui->controller->songTotal(), total - 1);
        QVERIFY(!planTitles().contains("Aaa Song"));
        m_ui->settle();
        QVERIFY(m_ui->item("removalBar")->isVisible());
        QVERIFY(m_ui->controller->removalNotice().contains("Aaa Song"));

        QVERIFY(m_ui->click("removalUndo"));
        QVERIFY(row("Aaa Song") >= 0);
        QCOMPARE(m_ui->controller->songTotal(), total);
        QCOMPARE(planTitles(), before);
        QCOMPARE(dump(m_ui->database()), stored);

        // Delete asks first; Delete again removes; Ctrl+Z puts it back.
        m_ui->settle();
        QVERIFY(m_ui->clickSongRow("Aaa Song"));
        m_ui->key(Qt::Key_Delete);
        QVERIFY(row("Aaa Song") >= 0);
        QTRY_VERIFY(m_ui->item("removeSong")->property("armed").toBool());
        m_ui->key(Qt::Key_Delete);
        QTRY_COMPARE(row("Aaa Song"), -1);
        QTest::keyClick(m_ui->window, Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(row("Aaa Song") >= 0);
        QCOMPARE(dump(m_ui->database()), stored);

        // After a click on the plan, Delete leaves the library alone.
        QVERIFY(m_ui->clickSongRow("Aaa Song"));
        QVERIFY(m_ui->click("planItem-0"));
        m_ui->key(Qt::Key_Delete);
        QVERIFY(!m_ui->item("librarySongMenu")->isVisible());
    }

    // Removing the song that is live leaves the screen as it is; Next carries
    // on through it, and Undo gives it its place in the plan again.
    void liveSongStaysUp()
    {
        open();
        QVERIFY(!add("Aaa Song", "zed").isEmpty());
        auto &op = *m_ui->controller;
        op.searchSongs(QString());
        QVERIFY(op.addSongToPlan(row("Aaa Song")));
        const int at = int(planTitles().size()) - 1;
        op.selectItem(at);
        QVERIFY(op.goLive(0));
        const QString words = op.liveText();
        const quint64 sequence = m_ui->show.scene().sequence;

        QVERIFY(op.removeSong(row("Aaa Song")));
        m_ui->settle();
        QCOMPARE(m_ui->show.scene().sequence, sequence);
        QCOMPARE(op.liveText(), words);
        QVERIFY(op.onAir());
        QCOMPARE(op.liveSlide(), 0); // still in the slide grid
        QCOMPARE(op.stageState().value("item").toString(), QStringLiteral("Aaa Song"));
        QVERIFY(!planTitles().contains("Aaa Song"));

        QVERIFY(op.next());
        QVERIFY(op.liveText() != words);
        const quint64 second = m_ui->show.scene().sequence;

        QVERIFY(op.undoRemoval());
        QCOMPARE(m_ui->show.scene().sequence, second);
        QCOMPARE(planTitles().constLast(), QStringLiteral("Aaa Song"));
        QCOMPARE(op.liveItem(), at);
        QCOMPARE(op.currentItem(), at);
        QCOMPARE(op.liveSlide(), 1);
    }

    // The same for a song shown from the library, and for one only in Preview;
    // Page Down goes on from where a removed live song was.
    void previewAndPageDown()
    {
        open();
        QVERIFY(!add("Aaa Song", "zed").isEmpty());
        auto &op = *m_ui->controller;
        op.searchSongs(QString());
        const quint64 sequence = m_ui->show.scene().sequence;
        QVERIFY(op.showSong(row("Aaa Song")));
        QVERIFY(op.removeSong(row("Aaa Song")));
        QCOMPARE(m_ui->show.scene().sequence, sequence);
        QVERIFY(op.itemTitle() != QStringLiteral("Aaa Song"));
        QVERIFY(op.undoRemoval());

        QVERIFY(op.playSong(row("Aaa Song")));
        const QString words = op.liveText();
        QVERIFY(op.removeSong(row("Aaa Song")));
        QCOMPARE(op.liveText(), words);
        QVERIFY(op.next());
        QVERIFY(op.undoRemoval());
        QCOMPARE(op.liveSlide(), 1);

        // In the middle of the plan: Page Down shows the item after it.
        QVERIFY(op.addSongToPlan(row("Aaa Song")));
        QVERIFY(op.moveItem(int(planTitles().size()) - 1, 1));
        const QString after = planTitles().at(2);
        op.selectItem(1);
        QVERIFY(op.goLive(0));
        QVERIFY(op.removeSong(row("Aaa Song")));
        op.nextItem();
        QCOMPARE(op.itemTitle(), after);
    }
};

QTEST_MAIN(TestRemoveSong)
#include "tst_remove_song.moc"
