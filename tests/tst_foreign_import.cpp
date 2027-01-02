#include "lumen/core/data/database.h"
#include "lumen/core/data/repository.h"
#include "lumen/core/songs/foreignimport.h"
#include "lumen/core/songs/songlibrary.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace lumen::core;
using namespace lumen::core::songs;

// Batch 17 "Done when": real libraries from each program import without
// errors. The libraries are test files made by tests/data/libraries/
// make_libraries.py in each program's layout (no real libraries were
// available): OpenLP, EasyWorship 6/7 and ProPresenter 5 and 6.
namespace {

const QString root = QStringLiteral(LUMEN_LIBRARIES_DIR);

QStringList labels(const ParsedSong &song)
{
    QStringList out;
    for (const ParsedSection &s : song.sections)
        out << s.label;
    return out;
}

const ParsedSong *byTitle(const std::vector<LibrarySong> &songs, const QString &title)
{
    for (const LibrarySong &s : songs) {
        if (s.song.title == title)
            return &s.song;
    }
    return nullptr;
}

// The protobuf wire format, as ProPresenter 7 writes it (field numbers in
// propresenter7.cpp).
QByteArray varint(quint64 value)
{
    QByteArray out;
    do {
        char byte = char(value & 0x7f);
        value >>= 7;
        if (value)
            byte = char(byte | 0x80);
        out += byte;
    } while (value);
    return out;
}
QByteArray field(int number, const QByteArray &bytes)
{
    return varint(quint64(number) << 3 | 2) + varint(quint64(bytes.size())) + bytes;
}
QByteArray number(int n, quint64 value) { return varint(quint64(n) << 3) + varint(value); }
QByteArray uuid(const char *id) { return field(1, id); }

QByteArray rtf(const QByteArray &body)
{
    return "{\\rtf1\\ansi\\ansicpg1252\\cocoartf2511\n{\\fonttbl\\f0\\fswiss\\fcharset0 Helvetica;}\n"
           "{\\colortbl;\\red255\\green255\\blue255;}\n{\\*\\expandedcolortbl;;}\n\\pard\\qc\\f0\\fs84 \\cf1 "
           + body + "}";
}

// One slide: a cue whose action holds a presentation slide with text elements.
QByteArray cue(const char *id, const QList<QByteArray> &texts)
{
    QByteArray slide;
    for (const QByteArray &body : texts) {
        const QByteArray text = number(6, 1) + field(5, rtf(body));
        const QByteArray graphics = field(1, uuid("e")) + field(2, "Text") + field(13, text);
        slide += field(1, field(1, graphics) + number(4, 3));
    }
    const QByteArray presentationSlide = field(1, slide);
    const QByteArray action = field(1, uuid("a")) + number(9, 11) + field(23, field(2, presentationSlide));
    return field(13, field(1, uuid(id)) + field(10, action) + number(12, 1));
}

QByteArray cueGroup(const char *id, const QByteArray &name, const QList<const char *> &cues)
{
    QByteArray out = field(1, field(1, uuid(id)) + field(2, name));
    for (const char *c : cues)
        out += field(2, uuid(c));
    return field(12, out);
}

// Verse 1 (two slides), Chorus, Verse 2, with an arrangement.
QByteArray proPresenter7Song()
{
    const QByteArray ccli = field(1, "Jane Writer") + field(3, "Morning Light") + field(4, "Test Music") + number(5, 2020)
                            + number(6, 4242);
    const QByteArray arrangement = field(1, uuid("AR")) + field(2, "Sunday") + field(3, uuid("g2")) + field(3, uuid("g1"))
                                   + field(3, uuid("g2"));
    const float opacity = 1;
    return field(1, number(1, 1)) + field(3, "Morning Light (PP7)") + field(10, uuid("ar")) + field(11, arrangement)
           + cueGroup("g1", "Verse 1", {"c1", "c2"}) + cueGroup("g2", "Chorus", {"c3"}) + cueGroup("g3", "Verse 2", {"c4"})
           + cueGroup("g4", "Blank", {"c5"}) + cue("c1", {"Morning light\\\nis breaking"})
           + cue("c2", {"over every hill", "and \\'e9very \\uc0\\u7865  valley"})
           + cue("c3", {"Sing\\uc0\\u8232 again"}) + cue("c4", {"Evening comes"}) + cue("c5", {})
           + field(14, ccli) + field(22, "G")
           // Unknown fields of every wire type are passed over.
           + number(99, 7) + varint(100 << 3 | 5) + QByteArray(reinterpret_cast<const char *>(&opacity), 4)
           + varint(101 << 3 | 1) + QByteArray(8, 'x') + field(102, "later version");
}

} // namespace

class TestForeignImport : public QObject
{
    Q_OBJECT

private slots:
    void rtf()
    {
        const QByteArray text = "{\\rtf1\\ansi\\ansicpg1252{\\fonttbl{\\f0 Tahoma;}}{\\*\\generator Test;}"
                                "\\uc1\\pard Caf\\'e9 \\'97 \\u7865?yin\\par\r\nOl\\'faw\\u-28?a\\line done\\par}";
        // \u-28 is U+FFE4 written as a negative 16-bit number.
        QCOMPARE(rtfToText(text), QStringLiteral("Café — ẹyin\nOlúw￤a\ndone"));
        QCOMPARE(rtfToText("{\\rtf1 a\\{b\\}c\\\\}"), QStringLiteral("a{b}c\\"));
    }

    void openLp()
    {
        const QString path = root + QStringLiteral("/openlp/songs.sqlite");
        QCOMPARE(libraryKind(path), LibraryKind::OpenLP);
        auto songs = readOpenLP(path);
        QVERIFY2(songs.ok(), songs.ok() ? "" : qPrintable(songs.error().message));
        QCOMPARE(int(songs.value().size()), 3);

        const ParsedSong *blessed = byTitle(songs.value(), QStringLiteral("Blessed Assurance"));
        QVERIFY(blessed);
        QCOMPARE(labels(*blessed), (QStringList{"Verse 1", "Chorus", "Verse 2"}));
        QCOMPARE(blessed->order, (QStringList{"Verse 1", "Chorus", "Verse 2", "Chorus"}));
        QCOMPARE(int(blessed->sections[0].blocks.size()), 2); // split at [---]
        QCOMPARE(blessed->authors, QStringList{"Fanny Crosby"});
        QCOMPARE(blessed->ccli, QStringLiteral("22324"));

        const ParsedSong *friendSong = byTitle(songs.value(), QStringLiteral("What a Friend We Have in Jesus"));
        QVERIFY(friendSong);
        QCOMPARE(friendSong->authors, (QStringList{"Joseph M. Scriven", "Charles C. Converse"}));

        const ParsedSong *yoruba = byTitle(songs.value(), QStringLiteral("Ẹ Yin Olúwa"));
        QVERIFY(yoruba);
        QCOMPARE(labels(*yoruba), (QStringList{"Verse 1", "Chorus", "Bridge"}));
        QCOMPARE(yoruba->sections[0].blocks[0][0].text, QStringLiteral("Ẹ yin Olúwa, ẹ̀yin ènìyàn rẹ̀,"));
        QCOMPARE(yoruba->authors, QStringList{"Adé Ọlálékan"});
    }

    void easyWorship()
    {
        const QString path = root + QStringLiteral("/easyworship/Databases/Data/Songs.db");
        QCOMPARE(libraryKind(path), LibraryKind::EasyWorship);
        auto songs = readEasyWorship(path);
        QVERIFY2(songs.ok(), songs.ok() ? "" : qPrintable(songs.error().message));
        QCOMPARE(int(songs.value().size()), 2);

        const ParsedSong *well = byTitle(songs.value(), QStringLiteral("It Is Well with My Soul"));
        QVERIFY(well);
        QCOMPARE(labels(*well), (QStringList{"Verse 1", "Chorus", "Verse 2"}));
        QCOMPARE(int(well->sections[0].blocks.size()), 2); // a blank line: a new slide
        QCOMPARE(well->sections[0].blocks[0][0].text, QStringLiteral("When peace like a river attendeth my way,"));
        QCOMPARE(well->authors, (QStringList{"Horatio Spafford", "Philip Bliss"}));
        QCOMPARE(well->ccli, QStringLiteral("25376"));

        const ParsedSong *cafe = byTitle(songs.value(), QStringLiteral("Café Praise"));
        QVERIFY(cafe);
        QCOMPARE(cafe->copyright, QStringLiteral("© 2026 Lumen (admin. Lumen Music)"));
        QCOMPARE(cafe->sections[1].blocks[0][0].text, QStringLiteral("Ẹ yin Olúwa — praise the Lord!"));
    }

    void proPresenter()
    {
        QFile six(root + QStringLiteral("/propresenter/Come Thou Fount.pro6"));
        QVERIFY(six.open(QIODevice::ReadOnly));
        auto fount = parseProPresenter(six.readAll(), QStringLiteral("Come Thou Fount"));
        QVERIFY2(fount.ok(), fount.ok() ? "" : qPrintable(fount.error().message));
        QCOMPARE(fount.value().title, QStringLiteral("Come, Thou Fount of Every Blessing"));
        QCOMPARE(labels(fount.value()), (QStringList{"Verse 1", "Chorus", "Verse 2"}));
        QCOMPARE(fount.value().order, (QStringList{"Verse 1", "Chorus", "Verse 2", "Chorus"}));
        QCOMPARE(int(fount.value().sections[0].blocks.size()), 2);
        QCOMPARE(fount.value().copyright, QStringLiteral("1758 Public domain"));
        QCOMPARE(fount.value().ccli, QStringLiteral("108389"));
        QCOMPARE(fount.value().authors, QStringList{"Robert Robinson"});

        QFile five(root + QStringLiteral("/propresenter/Nearer My God.pro5"));
        QVERIFY(five.open(QIODevice::ReadOnly));
        auto nearer = parseProPresenter(five.readAll(), QStringLiteral("Nearer My God"));
        QVERIFY2(nearer.ok(), nearer.ok() ? "" : qPrintable(nearer.error().message));
        QCOMPARE(int(nearer.value().sections[0].blocks.size()), 2); // from RTF
        QCOMPARE(nearer.value().sections[0].blocks[1][0].text, QStringLiteral("E'en though it be a cross"));

        QVERIFY(!parseProPresenter("<html/>", QStringLiteral("x")).ok());
    }

    void proPresenter7()
    {
        auto song = parseProPresenter7(proPresenter7Song(), QStringLiteral("file name"));
        QVERIFY2(song.ok(), song.ok() ? "" : qPrintable(song.error().message));
        const ParsedSong &s = song.value();
        QCOMPARE(s.title, QStringLiteral("Morning Light"));
        QCOMPARE(labels(s), (QStringList{"Verse 1", "Chorus", "Verse 2"}));
        QCOMPARE(s.order, (QStringList{"Chorus", "Verse 1", "Chorus"}));
        QCOMPARE(s.sections[0].texts(), (QStringList{"Morning light", "is breaking", "over every hill",
                                                      "and évery ẹ valley"}));
        QCOMPARE(int(s.sections[0].blocks.size()), 2);
        QCOMPARE(s.sections[1].texts(), (QStringList{"Sing", "again"}));
        QCOMPARE(s.authors, QStringList{"Jane Writer"});
        QCOMPARE(s.copyright, QStringLiteral("2020 Test Music"));
        QCOMPARE(s.ccli, QStringLiteral("4242"));
        QCOMPARE(s.key, QStringLiteral("G"));

        // No CCLI details, groups or arrangement: the name, one verse.
        auto plain = parseProPresenter7(field(3, "Plain One") + cue("c1", {"First"}) + cue("c2", {"Second"}),
                                        QStringLiteral("file name"));
        QVERIFY(plain.ok());
        QCOMPARE(plain.value().title, QStringLiteral("Plain One"));
        QCOMPARE(labels(plain.value()), QStringList{"Verse 1"});
        QCOMPARE(int(plain.value().sections[0].blocks.size()), 2);
    }

    void proPresenter7BadData()
    {
        const QByteArray good = proPresenter7Song();
        // Cut short anywhere, or with bytes changed: never a crash.
        for (qsizetype n = 0; n < good.size(); ++n)
            parseProPresenter7(good.left(n), QStringLiteral("x"));
        for (qsizetype i = 0; i < good.size(); ++i) {
            QByteArray bad = good;
            bad[i] = char(0xff);
            parseProPresenter7(bad, QStringLiteral("x"));
        }
        for (const QByteArray &junk : {QByteArray(), QByteArray("plain words, not protobuf"), QByteArray(64, '\xff'),
                                       QByteArray("\x6a\xff\xff\xff\xff\x0f"), QByteArray("\x00\x01", 2)}) {
            auto song = parseProPresenter7(junk, QStringLiteral("x"));
            QVERIFY(!song.ok());
            QVERIFY(song.error().message.startsWith(QStringLiteral("ProPresenter 7")));
        }
    }

    // A .pro file is imported whether it is version 7 (binary) or XML.
    void proPresenterFilesByContent()
    {
        QTemporaryDir dir;
        const auto write = [&](const QString &name, const QByteArray &bytes) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(bytes);
        };
        write(QStringLiteral("seven.pro"), proPresenter7Song());
        QFile six(root + QStringLiteral("/propresenter/Come Thou Fount.pro6"));
        QVERIFY(six.open(QIODevice::ReadOnly));
        write(QStringLiteral("xml.pro"), six.readAll());
        auto db = data::Database::open(data::Database::inMemory());
        QVERIFY(db.ok());
        SongLibrary library(*db.value());
        const ImportReport report = library.importFiles({dir.path()});
        QVERIFY2(report.imported == 2 && report.failed == 0, qPrintable(report.messages.join(u'\n')));
    }

    // The same title and words again (another program: other order) is not
    // added twice; the same title with other words is.
    void sameWordsAreNotAddedTwice()
    {
        auto db = data::Database::open(data::Database::inMemory());
        QVERIFY(db.ok());
        SongLibrary library(*db.value());
        ParsedSong song;
        song.title = QStringLiteral("Twice");
        song.sections = {{QStringLiteral("Verse 1"), {{{QStringLiteral("one two"), {}}}}},
                         {QStringLiteral("Chorus"), {{{QStringLiteral("three four"), {}}}}}};
        song.order = {QStringLiteral("Verse 1"), QStringLiteral("Chorus")};
        QVERIFY(!library.add(song).value().duplicate);
        ParsedSong swapped = song;
        std::swap(swapped.sections[0], swapped.sections[1]);
        QVERIFY(library.add(swapped).value().duplicate);
        swapped.sections[0].blocks[0][0].text = QStringLiteral("five six");
        QVERIFY(!library.add(swapped).value().duplicate);
    }

    void findEasyWorship()
    {
        QTemporaryDir dir;
        const QString data = root + QStringLiteral("/easyworship/Databases/Data");
        const auto copy = [&](const QString &to) {
            QVERIFY(QDir().mkpath(dir.filePath(to)));
            for (const char *file : {"Songs.db", "SongWords.db"})
                QVERIFY(QFile::copy(data + u'/' + QLatin1String(file), dir.filePath(to) + u'/' + QLatin1String(file)));
        };
        copy(QStringLiteral("Easyworship/Default/v6.1/Databases/Data"));
        copy(QStringLiteral("Easyworship/Youth/Databases/Data"));
        // Songs.db with no words beside it is not a library.
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("Easyworship/Broken/Databases/Data"))));
        QVERIFY(QFile::copy(data + QStringLiteral("/Songs.db"),
                            dir.filePath(QStringLiteral("Easyworship/Broken/Databases/Data/Songs.db"))));

        const auto found = findEasyWorshipLibraries(dir.filePath(QStringLiteral("Easyworship")));
        QCOMPARE(int(found.size()), 2);
        QCOMPARE(found[0].profile, QStringLiteral("Default/v6.1"));
        QCOMPARE(found[1].profile, QStringLiteral("Youth"));
        QCOMPARE(found[0].songs, 2);
        QCOMPARE(libraryKind(found[1].songsDb), LibraryKind::EasyWorship);
        QVERIFY(findEasyWorshipLibraries(dir.filePath(QStringLiteral("nowhere"))).empty());
        QVERIFY(findEasyWorshipLibraries(QString()).empty());
    }

    // Done when: each library imports without errors, and again without
    // duplicates.
    void librariesImportIntoLumen()
    {
        auto db = data::Database::open(data::Database::inMemory());
        QVERIFY(db.ok());
        SongLibrary library(*db.value());
        for (const QString &folder : {QStringLiteral("/openlp"), QStringLiteral("/easyworship"),
                                      QStringLiteral("/propresenter/Come Thou Fount.pro6"),
                                      QStringLiteral("/propresenter/Ọlọrun Tobi.pro6"),
                                      QStringLiteral("/propresenter/Nearer My God.pro5")}) {
            const ImportReport report = library.importFiles({root + folder});
            QVERIFY2(report.failed == 0 && report.imported > 0,
                     qPrintable(folder + QStringLiteral(": ") + report.summary() + QStringLiteral("\n")
                                + report.messages.join(u'\n')));
        }
        auto all = library.search(QString());
        QVERIFY(all.ok());
        QCOMPARE(int(all.value().size()), 3 + 2 + 3);

        // The lyrics are searchable, accents and tone marks or not.
        for (const char *word : {"Ebenezer", "olorun", "cafe", "foretaste"}) {
            auto hits = library.search(QLatin1String(word));
            QVERIFY2(hits.ok() && !hits.value().empty(), word);
        }

        // Importing the whole folder again adds nothing; the ProPresenter 7
        // stand-in (no slides in it) is the one file with nothing to read, and
        // says why.
        const ImportReport again = library.importFiles({root});
        QCOMPARE(again.imported, 0);
        QCOMPARE(again.skipped, 8);
        QCOMPARE(again.failed, 1);
        QVERIFY(again.messages.join(u'\n').contains(QStringLiteral("Modern Song.pro: ProPresenter 7")));
    }
};

QTEST_GUILESS_MAIN(TestForeignImport)
#include "tst_foreign_import.moc"
