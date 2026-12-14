#include "lumen/core/data/database.h"
#include "lumen/core/songs/songformats.h"
#include "lumen/core/songs/songlibrary.h"

#include <QFile>
#include <QTest>

using namespace lumen::core;
using namespace lumen::core::songs;

// 0.3.3 #8: song files from OpenSong, SongSelect, SongBeamer, ZionWorx,
// VideoPsalm and Words of Worship. The samples (tests/data/import, made by
// make_samples.py in each program's documented layout) hold public-domain
// hymns only.
namespace {

const QString root = QStringLiteral(LUMEN_IMPORT_DIR);

QByteArray read(const QString &relative)
{
    QFile f(root + u'/' + relative);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QStringList labels(const ParsedSong &song)
{
    QStringList out;
    for (const ParsedSection &s : song.sections)
        out << s.label;
    return out;
}

const QStringList amazingOrder{"Verse 1", "Chorus", "Verse 2", "Chorus"};

// Every file comes through the same detection the import dialog uses.
ParsedSong load(const QString &relative, SongFormat expected)
{
    const QByteArray bytes = read(relative);
    const SongFormat format = sniffSongFormat(bytes, relative);
    if (format != expected)
        qWarning("%s sniffed as %s", qPrintable(relative), qPrintable(songFormatName(format)));
    auto songs = parseSongFormat(format, bytes, QStringLiteral("Fallback"));
    if (!songs.ok() || songs.value().empty()) {
        qWarning("%s: %s", qPrintable(relative), songs.ok() ? "no songs" : qPrintable(songs.error().message));
        return {};
    }
    return songs.value().front();
}

} // namespace

class TestSongFormats : public QObject
{
    Q_OBJECT

private slots:
    void openSong()
    {
        const ParsedSong s = load(QStringLiteral("opensong/amazing-grace.xml"), SongFormat::OpenSong);
        QCOMPARE(s.title, QStringLiteral("Amazing Grace"));
        QCOMPARE(s.alternateTitle, QStringLiteral("New Britain"));
        QCOMPARE(s.authors, (QStringList{"John Newton", "Edwin Excell"}));
        QCOMPARE(s.copyright, QStringLiteral("Public Domain"));
        QCOMPARE(s.ccli, QStringLiteral("22025"));
        QCOMPARE(labels(s), (QStringList{"Verse 1", "Chorus", "Verse 2"}));
        QCOMPARE(s.order, amazingOrder);
        QCOMPARE(int(s.sections[0].blocks.size()), 2); // "---" splits the slide
        QCOMPARE(s.sections[0].texts().first(), QStringLiteral("Amazing grace, how sweet the sound,"));
        QCOMPARE(s.sections[0].lineCount(), 4); // chord and comment lines left out
    }

    void ccliUsr()
    {
        const ParsedSong s = load(QStringLiteral("ccli/amazing-grace.usr"), SongFormat::CcliUsr);
        QCOMPARE(s.title, QStringLiteral("Amazing Grace"));
        QCOMPARE(s.authors, (QStringList{"John Newton", "Edwin Excell"}));
        QCOMPARE(s.copyright, QStringLiteral("Public Domain"));
        QCOMPARE(s.ccli, QStringLiteral("22025"));
        QCOMPARE(labels(s), (QStringList{"Verse 1", "Chorus", "Verse 2"}));
        QCOMPARE(s.order, (QStringList{"Verse 1", "Chorus", "Verse 2"}));
        QCOMPARE(s.sections[1].texts(), (QStringList{"Praise God, praise God", "His grace abounds"}));
    }

    void ccliTxt()
    {
        const ParsedSong s = load(QStringLiteral("ccli/amazing-grace-export.txt"), SongFormat::CcliTxt);
        QCOMPARE(s.title, QStringLiteral("Amazing Grace"));
        QCOMPARE(s.authors, (QStringList{"John Newton", "Edwin Excell"}));
        QCOMPARE(s.copyright, QStringLiteral("Public Domain"));
        QCOMPARE(s.ccli, QStringLiteral("22025"));
        QCOMPARE(labels(s), (QStringList{"Verse 1", "Chorus", "Verse 2"}));
        QCOMPARE(s.order, labels(s));
        QCOMPARE(s.sections[2].lineCount(), 2);
    }

    void songBeamer()
    {
        const ParsedSong s = load(QStringLiteral("songbeamer/amazing-grace.sng"), SongFormat::SongBeamer);
        QCOMPARE(s.title, QStringLiteral("Amazing Grace"));
        QCOMPARE(s.authors, QStringList{"John Newton"});
        QCOMPARE(s.copyright, QStringLiteral("Public Domain"));
        QCOMPARE(s.ccli, QStringLiteral("22025"));
        QCOMPARE(labels(s), (QStringList{"Verse 1", "Chorus", "Verse 2"}));
        QCOMPARE(s.order, amazingOrder);
        QCOMPARE(int(s.sections[0].blocks.size()), 2); // the unnamed slide continues Verse 1
    }

    void songBeamerWithoutNamesAndInUtf8()
    {
        const QByteArray file = "\xEF\xBB\xBF#Title=Caf\xC3\xA9\r\n---\r\nOne\r\n---\r\nTwo\r\n";
        auto s = parseSongBeamer(file, QStringLiteral("x"));
        QVERIFY(s.ok());
        QCOMPARE(s.value().title, QStringLiteral("Café"));
        QCOMPARE(labels(s.value()), (QStringList{"Verse 1", "Verse 2"}));
    }

    void zionWorx()
    {
        const QByteArray csv = read(QStringLiteral("zionworx/songs.csv"));
        QCOMPARE(sniffSongFormat(csv, QStringLiteral("songs.csv")), SongFormat::ZionWorx);
        auto songs = parseZionWorx(csv);
        QVERIFY(songs.ok());
        QCOMPARE(int(songs.value().size()), 2);
        const ParsedSong &s = songs.value()[0];
        QCOMPARE(s.title, QStringLiteral("Amazing Grace"));
        QCOMPARE(s.authors, QStringList{"John Newton"});
        QCOMPARE(s.copyright, QStringLiteral("Public Domain"));
        QCOMPARE(labels(s), (QStringList{"Verse 1", "Verse 2"}));
        QCOMPARE(s.order, labels(s));
        QCOMPARE(s.sections[0].lineCount(), 2);
        QCOMPARE(songs.value()[1].title, QStringLiteral("Rock of Ages"));
        // No header row: the columns are id, title, author, copyright, notes, lyrics.
        auto bare = parseZionWorx("1,Song,Someone,(c) X,,\"Line one\nLine two\"\r\n");
        QVERIFY(bare.ok());
        QCOMPARE(bare.value()[0].title, QStringLiteral("Song"));
        QCOMPARE(bare.value()[0].copyright, QStringLiteral("(c) X"));
    }

    void csvQuotes()
    {
        const auto rows = parseCsv(QStringLiteral("a,\"b,\"\"c\"\"\nd\",e\n\nf,g"));
        QCOMPARE(int(rows.size()), 2);
        QCOMPARE(rows[0], (QStringList{"a", "b,\"c\"\nd", "e"}));
        QCOMPARE(rows[1], (QStringList{"f", "g"}));
    }

    void videoPsalm()
    {
        const ParsedSong s = load(QStringLiteral("videopsalm/songs.json"), SongFormat::VideoPsalm);
        QCOMPARE(s.title, QStringLiteral("Amazing Grace"));
        QCOMPARE(s.authors, (QStringList{"John Newton", "Edwin Excell"}));
        QCOMPARE(s.copyright, QStringLiteral("Public Domain"));
        QCOMPARE(s.ccli, QStringLiteral("22025"));
        QCOMPARE(labels(s), (QStringList{"Verse 1", "Verse 2", "Verse 3"}));
        QCOMPARE(s.order, (QStringList{"Verse 1", "Verse 2", "Verse 3", "Verse 2"}));
    }

    void wordsOfWorship()
    {
        const QByteArray bytes = read(QStringLiteral("wow/Amazing Grace.wow-song"));
        QCOMPARE(sniffSongFormat(bytes, QStringLiteral("x.bin")), SongFormat::WordsOfWorship); // by content
        auto s = parseWordsOfWorship(bytes, QStringLiteral("Amazing Grace"));
        QVERIFY2(s.ok(), s.ok() ? "" : qPrintable(s.error().message));
        QCOMPARE(s.value().title, QStringLiteral("Amazing Grace"));
        QCOMPARE(s.value().authors, QStringList{"John Newton"});
        QCOMPARE(s.value().copyright, QStringLiteral("Public Domain"));
        QCOMPARE(labels(s.value()), (QStringList{"Verse 1", "Chorus", "Verse 2"}));
        QCOMPARE(s.value().order, labels(s.value()));
        QCOMPARE(s.value().sections[2].texts().first(), QStringLiteral("'Twas grace that taught my heart to fear"));
    }

    // Older files are Windows-1252, newer UTF-8 or UTF-16 with a BOM.
    void encodings()
    {
        const QByteArray latin = "#Title=Caf\xE9\r\n---\r\nVerse 1\r\nSe\xF1or\r\n";
        auto a = parseSongBeamer(latin, {});
        QVERIFY(a.ok());
        QCOMPARE(a.value().title, QStringLiteral("Café"));
        QCOMPARE(a.value().sections[0].texts(), QStringList{"Señor"});
        const QString text = QStringLiteral("#Title=Café\r\n---\r\nVerse 1\r\nSeñor\r\n");
        QByteArray utf16("\xFF\xFE", 2);
        utf16.append(reinterpret_cast<const char *>(text.utf16()), text.size() * 2);
        auto b = parseSongBeamer(utf16, {});
        QVERIFY(b.ok());
        QCOMPARE(b.value().title, QStringLiteral("Café"));
    }

    void malformedFilesGiveErrors()
    {
        const QByteArray junk = "\x01\x02garbage<<<{{{\xFF";
        QVERIFY(!parseOpenSong(junk, {}).ok());
        QVERIFY(!parseOpenSong("<song><title>x</title></song>", {}).ok()); // no lyrics
        QVERIFY(!parseCcliUsr(junk, {}).ok());
        QVERIFY(!parseCcliUsr("[S A1]\nTitle=x\n", {}).ok());
        QVERIFY(!parseCcliTxt(junk, {}).ok());
        QVERIFY(!parseSongBeamer(junk, {}).ok());
        QVERIFY(!parseZionWorx(junk).ok());
        QVERIFY(!parseZionWorx("").ok());
        QVERIFY(!parseVideoPsalm(junk).ok());
        QVERIFY(!parseVideoPsalm("{\"Songs\":[{\"Text\":\"x\"}]}").ok());
        QVERIFY(!parseWordsOfWorship(junk, {}).ok());
        // Every truncation of a real Words of Worship file is an error or a song, never a crash.
        const QByteArray wow = read(QStringLiteral("wow/Amazing Grace.wow-song"));
        for (qsizetype n = 0; n < wow.size(); ++n)
            (void) parseWordsOfWorship(wow.left(n), {});
        QVERIFY(!parseWordsOfWorship(wow.left(100), {}).ok());
        for (SongFormat f : {SongFormat::OpenSong, SongFormat::CcliUsr, SongFormat::CcliTxt, SongFormat::SongBeamer, SongFormat::ZionWorx,
                             SongFormat::VideoPsalm, SongFormat::WordsOfWorship})
            QVERIFY(!parseSongFormat(f, QByteArray(), {}).ok());
    }

    void openLyricsAndPlainTextAreLeftAlone()
    {
        QCOMPARE(sniffSongFormat("<?xml version=\"1.0\"?><song xmlns=\"http://openlyrics.info/namespace/2009/song\"><lyrics><verse>"
                                 "<lines>a</lines></verse></lyrics></song>",
                                 "a.xml"),
                 SongFormat::Unknown);
        QCOMPARE(sniffSongFormat("Verse 1\nHello\n", "a.txt"), SongFormat::Unknown);
    }

    // The import dialog's path: every sample imports, a folder is scanned.
    void importFiles()
    {
        auto db = data::Database::open(data::Database::inMemory());
        QVERIFY(db.ok());
        SongLibrary library(*db.value());
        const ImportReport report = library.importFiles({root + QStringLiteral("/opensong/amazing-grace.xml"),
                                                         root + QStringLiteral("/ccli/amazing-grace.usr"),
                                                         root + QStringLiteral("/songbeamer/amazing-grace.sng"),
                                                         root + QStringLiteral("/zionworx/songs.csv"),
                                                         root + QStringLiteral("/videopsalm/songs.json"),
                                                         root + QStringLiteral("/wow/Amazing Grace.wow-song")});
        QCOMPARE(report.failed, 0);
        QVERIFY2(report.imported == 2 && report.skipped >= 4,  qPrintable(report.messages.join(u'\n')));
        const ImportReport again = library.importFiles({root + QStringLiteral("/ccli/amazing-grace-export.txt")});
        QCOMPARE(again.failed, 0);
        const ImportReport folder = library.importFiles({root});
        QCOMPARE(folder.failed, 0);
    }
};

QTEST_GUILESS_MAIN(TestSongFormats)
#include "tst_song_formats.moc"
