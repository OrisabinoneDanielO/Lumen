#include "operatorharness.h"

#include "lumen/core/songs/songimport.h"

#include <QElapsedTimer>
#include <QRegularExpression>
#include <QTest>

using lumen::test::OperatorHarness;
using namespace lumen;

// The operator window with a big church library (1,200 songs, as a church
// that has used EasyWorship for years brings): typing in the library search
// stays quick and the song list only makes rows for what is on screen. The
// times are printed (for comparing builds); the limits are loose so a busy
// test machine does not fail them, and the row count is exact.
class TestLibraryScale : public QObject
{
    Q_OBJECT

    static constexpr int songCount = 1200;

    static QString word(quint32 &seed)
    {
        static const QStringList words = {
            QStringLiteral("grace"),  QStringLiteral("glory"),   QStringLiteral("holy"),   QStringLiteral("light"),
            QStringLiteral("praise"), QStringLiteral("mercy"),   QStringLiteral("king"),   QStringLiteral("heart"),
            QStringLiteral("love"),   QStringLiteral("song"),    QStringLiteral("name"),   QStringLiteral("cross"),
            QStringLiteral("river"),  QStringLiteral("morning"), QStringLiteral("faith"),  QStringLiteral("hope"),
            QStringLiteral("shine"),  QStringLiteral("forever"), QStringLiteral("worthy"), QStringLiteral("lamb"),
            QStringLiteral("rise"),   QStringLiteral("power"),   QStringLiteral("peace"),  QStringLiteral("joy")};
        seed = seed * 1664525u + 1013904223u;
        return words.at(int((seed >> 16) % quint32(words.size())));
    }

    static QString line(quint32 &seed)
    {
        QStringList out;
        for (int i = 0; i < 6; ++i)
            out << word(seed);
        return out.join(u' ');
    }

    // A song like the ones churches have: four verses and a chorus.
    static QString songText(int number)
    {
        quint32 seed = quint32(number) * 2654435761u;
        // A title word of its own (from syllables), so typing part of a
        // title narrows the list as it does in a real library.
        static const char *syllables[] = {"ka", "lo", "mi", "ne", "ru", "sa", "te", "vo", "ba", "di",
                                          "fe", "go", "hu", "ji", "ko", "la", "ma", "no", "pe", "ri"};
        const QString titleWord = QLatin1String(syllables[number % 20]) + QLatin1String(syllables[(number / 20) % 20])
                                  + QLatin1String(syllables[(number / 400) % 20]);
        QString text = QStringLiteral("%1 %2 %3\nAuthor %4\n\n").arg(titleWord, word(seed), word(seed), word(seed));
        for (int verse = 1; verse <= 4; ++verse) {
            text += QStringLiteral("Verse %1\n").arg(verse);
            for (int l = 0; l < 4; ++l)
                text += line(seed) + u'\n';
            text += u'\n';
            if (verse == 1) {
                text += QStringLiteral("Chorus\n");
                for (int l = 0; l < 4; ++l)
                    text += line(seed) + u'\n';
                text += u'\n';
            }
        }
        return text;
    }

    std::unique_ptr<core::data::Database> bigLibrary()
    {
        auto db = core::data::Database::open(core::data::Database::inMemory());
        if (!db.ok() || !app::seedSampleService(*db.value()).ok())
            return nullptr;
        core::songs::SongLibrary songs(*db.value());
        for (int i = 0; i < songCount; ++i) {
            auto parsed = core::songs::parseTextSong(songText(i), QStringLiteral("Song %1").arg(i));
            if (!parsed.ok() || !songs.add(parsed.value()).ok())
                return nullptr;
        }
        return std::move(db).value();
    }

    int songRowsMade(QQuickItem *item) const
    {
        if (!item)
            return 0;
        int n = item->objectName().startsWith(QLatin1String("songRow-")) ? 1 : 0;
        for (QQuickItem *child : item->childItems())
            n += songRowsMade(child);
        return n;
    }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_library_scale"));
    }

    void init() { QTest::failOnWarning(QRegularExpression(QStringLiteral("\\.qml:"))); }

    void typingInTheSearchStaysQuick()
    {
        QElapsedTimer made;
        made.start();
        auto library = bigLibrary();
        QVERIFY(library);
        qInfo("library of %d songs made in %lld ms", songCount, made.elapsed());

        OperatorHarness ui;
        QString error;
        QElapsedTimer loading;
        loading.start();
        QVERIFY2(ui.load(true, &error, std::move(library)), qPrintable(error));
        ui.window->resize(1280, 984);
        ui.settle();
        qInfo("window with the library loaded in %lld ms", loading.elapsed());
        QVERIFY(ui.controller->songs()->property("count").toInt() >= 500);

        // Only the rows on screen are made, however many songs are listed.
        const int rows = songRowsMade(ui.window->contentItem());
        qInfo("song rows made for %d listed songs: %d", ui.controller->songs()->property("count").toInt(), rows);
        QVERIFY2(rows > 0 && rows < 100, qPrintable(QStringLiteral("%1 song rows made").arg(rows)));

        // The database's part: every song by title, and a word.
        for (const QString &query : {QString(), QStringLiteral("k"), QStringLiteral("kalo")}) {
            QElapsedTimer sql;
            sql.start();
            const auto hits = ui.songs->search(query);
            QVERIFY(hits.ok());
            qInfo("library search \"%s\": %lld ms, %d songs", qPrintable(query), sql.elapsed(), int(hits.value().size()));
        }

        // Typing "kalo" a letter at a time, then deleting it again: each
        // keystroke searches and the list shows the result.
        qint64 slowest = 0;
        const QString typed = QStringLiteral("kalo");
        QStringList steps;
        for (int i = 1; i <= typed.size(); ++i)
            steps << typed.left(i);
        for (int i = typed.size() - 1; i >= 0; --i)
            steps << typed.left(i);
        for (const QString &text : steps) {
            QElapsedTimer key;
            key.start();
            ui.controller->searchSongs(text);
            const qint64 searched = key.elapsed();
            ui.settle();
            slowest = std::max(slowest, key.elapsed());
            qInfo("search \"%s\": %lld ms (%lld ms searching), %d songs", qPrintable(text), key.elapsed(), searched,
                  ui.controller->songs()->property("count").toInt());
            QVERIFY(songRowsMade(ui.window->contentItem()) < 100);
        }
        QVERIFY2(slowest < 1500, qPrintable(QStringLiteral("a keystroke took %1 ms").arg(slowest)));

        // Going through the plan (each step updates the whole window) does
        // not depend on the library's size.
        QElapsedTimer stepping;
        stepping.start();
        for (int i = 0; i < 20; ++i) {
            ui.controller->selectItem(i % 3);
            ui.settle();
        }
        qInfo("20 plan items selected in %lld ms", stepping.elapsed());
        QVERIFY2(stepping.elapsed() < 10000, qPrintable(QStringLiteral("%1 ms").arg(stepping.elapsed())));
    }
};

QTEST_MAIN(TestLibraryScale)
#include "tst_library_scale.moc"
