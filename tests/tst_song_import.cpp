#include "lumen/core/data/repository.h"
#include "lumen/core/songs/songimport.h"
#include "lumen/core/songs/songlibrary.h"

#include <QBuffer>
#include <QElapsedTimer>
#include <private/qzipwriter_p.h>
#include <QFile>
#include <QTemporaryDir>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>
#include <QTest>

using namespace lumen::core;
using namespace lumen::core::data;
using namespace lumen::core::songs;

namespace {

QStringList labels(const ParsedSong &song)
{
    QStringList out;
    for (const auto &section : song.sections)
        out << section.label;
    return out;
}

std::vector<LyricLine> lines(int count)
{
    std::vector<LyricLine> out;
    for (int i = 1; i <= count; ++i)
        out.push_back({QString::number(i), {}});
    return out;
}

QList<int> sizes(const std::vector<std::vector<LyricLine>> &slides)
{
    QList<int> out;
    for (const auto &slide : slides)
        out << int(slide.size());
    return out;
}

ParsedSong parse(const QString &text)
{
    auto song = parseTextSong(text, QStringLiteral("Fallback"));
    if (!song.ok())
        qFatal("parse failed: %s", qPrintable(song.error().message));
    return song.value();
}

// A made-up test song in Yoruba, Igbo and Hausa (test data, not a real hymn).
const QString africanSong = QStringLiteral(
    "Title: Ẹ jẹ́ ká yin Olúwa\n"
    "Author: Ọ̀mọ̀wé Adéwálé\n\n"
    "Verse 1\nẸ jẹ́ ká yin Olúwa,\nỌba ògo, Ọba ìyè.\n\n"
    "Verse 2\nỌ dị mma, Chineke m,\nỊ dị ukwuu n'ezie.\n\n"
    "Verse 3\nƊaukaka ga Allah,\nƙauna ta ƴanci.\n");

} // namespace

class TestSongImport : public QObject
{
    Q_OBJECT

private slots:
    // ---- shared rules ---------------------------------------------------

    void sectionHeaders_data()
    {
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("label");
        QTest::newRow("verse") << "Verse 1" << "Verse 1";
        QTest::newRow("upper") << "VERSE 2" << "Verse 2";
        QTest::newRow("short colon") << "V3:" << "Verse 3";
        QTest::newRow("brackets") << "[Verse 4]" << "Verse 4";
        QTest::newRow("unnumbered") << "Verse" << "Verse";
        QTest::newRow("chorus") << "Chorus" << "Chorus";
        QTest::newRow("chorus 1") << "Chorus 1" << "Chorus";
        QTest::newRow("chorus 2") << "(Chorus 2)" << "Chorus 2";
        QTest::newRow("c") << "C:" << "Chorus";
        QTest::newRow("refrain") << "Refrain" << "Chorus";
        QTest::newRow("pre-chorus") << "Pre-Chorus" << "Pre-chorus";
        QTest::newRow("prechorus") << "prechorus" << "Pre-chorus";
        QTest::newRow("pc") << "PC" << "Pre-chorus";
        QTest::newRow("bridge") << "Bridge" << "Bridge";
        QTest::newRow("b2") << "B2" << "Bridge 2";
        QTest::newRow("tag") << "Tag" << "Tag";
        QTest::newRow("ending") << "Ending" << "Ending";
        QTest::newRow("outro") << "Outro:" << "Ending";
        QTest::newRow("intro") << "Intro" << "Intro";
        // As Word documents write them.
        QTest::newRow("number word") << "VERSE ONE" << "Verse 1";
        QTest::newRow("number word 2") << "Verse Two:" << "Verse 2";
        QTest::newRow("ordinal") << "1st Verse" << "Verse 1";
        QTest::newRow("times") << "Chorus x2" << "Chorus";
        QTest::newRow("times brackets") << "CHORUS (x2)" << "Chorus";
        QTest::newRow("repeat") << "(Repeat Chorus)" << "Chorus";
        QTest::newRow("repeat bridge") << "Repeat Bridge" << "Bridge";
        QTest::newRow("dash") << "Verse 2 -" << "Verse 2";
        QTest::newRow("full stop") << "Bridge." << "Bridge";
        QTest::newRow("lyric") << "Verse of the day is here" << "";
        QTest::newRow("lyric 3") << "Repeat after me" << "";
        QTest::newRow("lyric 2") << "Chorus of angels singing" << "";
        QTest::newRow("empty") << "" << "";
    }
    void sectionHeaders()
    {
        QFETCH(QString, line);
        QFETCH(QString, label);
        QCOMPARE(sectionLabelFromHeader(line), label);
    }

    void titlesFromFileNames()
    {
        QCOMPARE(titleFromFileName("/songs/amazing_grace.txt"), QStringLiteral("Amazing Grace"));
        QCOMPARE(titleFromFileName("017 be-still my soul.txt"), QStringLiteral("Be Still My Soul"));
        QCOMPARE(titleFromFileName("3_doxology.txt"), QStringLiteral("Doxology"));
        QCOMPARE(titleFromFileName("1999.txt"), QStringLiteral("1999"));
    }

    void encodings()
    {
        const QString yoruba = QStringLiteral("Ẹ jẹ́ ká yin Olúwa");
        QCOMPARE(decodeText(yoruba.toUtf8()), yoruba);
        QCOMPARE(decodeText("\xEF\xBB\xBF" + yoruba.toUtf8()), yoruba);

        QByteArray utf16le("\xFF\xFE", 2);
        for (QChar c : yoruba) {
            utf16le.append(char(c.unicode() & 0xFF));
            utf16le.append(char(c.unicode() >> 8));
        }
        QCOMPARE(decodeText(utf16le), yoruba);

        QByteArray utf16be("\xFE\xFF", 2);
        for (QChar c : yoruba) {
            utf16be.append(char(c.unicode() >> 8));
            utf16be.append(char(c.unicode() & 0xFF));
        }
        QCOMPARE(decodeText(utf16be), yoruba);

        // Windows-1252: curly quotes, an em dash and an é (not valid UTF-8).
        QCOMPARE(decodeText("\x93Hallelujah\x94 \x97 caf\xE9"),
                 QStringLiteral("“Hallelujah” — café"));
    }

    void autoSplit_data()
    {
        QTest::addColumn<int>("count");
        QTest::addColumn<int>("max");
        QTest::addColumn<QList<int>>("expected");
        QTest::newRow("none") << 0 << 2 << QList<int>{};
        QTest::newRow("1 at 2") << 1 << 2 << QList<int>{1};
        QTest::newRow("2 at 2") << 2 << 2 << QList<int>{2};
        QTest::newRow("3 at 2") << 3 << 2 << QList<int>{2, 1};
        QTest::newRow("4 at 2") << 4 << 2 << QList<int>{2, 2};
        QTest::newRow("5 at 2") << 5 << 2 << QList<int>{2, 2, 1};
        QTest::newRow("6 at 4: even") << 6 << 4 << QList<int>{3, 3};
        QTest::newRow("7 at 4") << 7 << 4 << QList<int>{4, 3};
        QTest::newRow("9 at 4") << 9 << 4 << QList<int>{3, 3, 3};
        QTest::newRow("max 0 means 1") << 2 << 0 << QList<int>{1, 1};
    }
    void autoSplit()
    {
        QFETCH(int, count);
        QFETCH(int, max);
        QFETCH(QList<int>, expected);
        const auto slides = splitIntoSlides(lines(count), max);
        QCOMPARE(sizes(slides), expected);
        // Order is kept.
        int next = 1;
        for (const auto &slide : slides) {
            for (const auto &line : slide)
                QCOMPARE(line.text, QString::number(next++));
        }
    }

    void searchNormalisation()
    {
        QCOMPARE(normaliseForSearch(QStringLiteral("Ẹ jẹ́ ká yin Olúwa!")), QStringLiteral("e je ka yin oluwa"));
        QCOMPARE(normaliseForSearch(QStringLiteral("Ọ dị mma, Chineke")), QStringLiteral("o di mma chineke"));
        QCOMPARE(normaliseForSearch(QStringLiteral("Ɗaukaka ƙauna ƴanci Ɓ")), QStringLiteral("daukaka kauna yanci b"));
        QCOMPARE(normaliseForSearch(QStringLiteral("  'Tis   GRACE—hath ")), QStringLiteral("tis grace hath"));
        QCOMPARE(normaliseForSearch(QStringLiteral("blessèd")), QStringLiteral("blessed"));
    }

    // ---- plain text -----------------------------------------------------

    void textDetailsAtTopAndBottom()
    {
        const ParsedSong song = parse(QStringLiteral(
            "Title: Test\nAuthor: A. Writer\nCCLI Number: 1234567\nKey: D\nTempo: 72\n\n"
            "Line one\nLine two\n\n"
            "CCLI Song # 7654321\n© 2001 Example Music\nFor use solely with the SongSelect Terms of Use.\n"
            "CCLI License # 99\n"));
        QCOMPARE(song.title, QStringLiteral("Test"));
        QCOMPARE(song.authors, QStringList{"A. Writer"});
        QCOMPARE(song.ccli, QStringLiteral("1234567")); // the top line wins
        QCOMPARE(song.key, QStringLiteral("D"));
        QCOMPARE(song.tempo, QStringLiteral("72"));
        QCOMPARE(song.copyright, QStringLiteral("2001 Example Music"));
        QCOMPARE(labels(song), QStringList{"Verse 1"});
        QCOMPARE(song.sections.front().texts(), (QStringList{"Line one", "Line two"}));
    }

    void textUnlabelledStanzasAreVerses()
    {
        // (Lyrics are words: lone letters such as "b" or "c" are section headers.)
        const ParsedSong song = parse(QStringLiteral("one\ntwo\n\nthree\nfour\n\nfive\n"));
        QCOMPARE(labels(song), (QStringList{"Verse 1", "Verse 2", "Verse 3"}));
        QCOMPARE(song.order, (QStringList{"Verse 1", "Verse 2", "Verse 3"}));
        QCOMPARE(song.title, QStringLiteral("Fallback"));
    }

    void textVerseNumbersFitAroundLabelledVerses()
    {
        const ParsedSong song = parse(QStringLiteral("one\n\nVerse 2\ntwo\n\nthree\n"));
        QCOMPARE(labels(song), (QStringList{"Verse 1", "Verse 2", "Verse 3"}));
    }

    void textLabelOnTheLyricLine()
    {
        const ParsedSong song = parse(QStringLiteral(
            "Verse 1: Amazing grace, how sweet\nthat saved a wretch\n\nChorus: My chains are gone\nI've been set free\n"));
        QCOMPARE(labels(song), (QStringList{"Verse 1", "Chorus"}));
        QCOMPARE(song.sections[0].blocks[0][0].text, QStringLiteral("Amazing grace, how sweet"));
        QCOMPARE(song.sections[1].blocks[0][1].text, QStringLiteral("I've been set free"));
        // A lyric with a colon stays a lyric.
        QCOMPARE(labels(parse(QStringLiteral("Lord: you are good\n"))), (QStringList{"Verse 1"}));
    }

    // A song typed in Word, with its parts labelled, imports as text.
    void wordAndOpenDocumentSongs()
    {
        auto zip = [](const QString &name, const QByteArray &xml) {
            QBuffer buffer;
            buffer.open(QIODevice::WriteOnly);
            QZipWriter writer(&buffer);
            writer.addFile(name, xml);
            writer.close();
            return buffer.data();
        };
        const QByteArray docx = zip(QStringLiteral("word/document.xml"),
            "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:body>"
            "<w:p><w:r><w:t>VERSE ONE</w:t></w:r></w:p>"
            "<w:p><w:r><w:t>Amazing </w:t></w:r><w:r><w:t>grace</w:t></w:r><w:r><w:br/><w:t>how sweet</w:t></w:r></w:p>"
            "<w:p/>"
            "<w:p><w:r><w:t>Chorus x2</w:t></w:r></w:p>"
            "<w:p><w:r><w:t>My chains are gone</w:t></w:r></w:p>"
            "</w:body></w:document>");
        auto text = textFromDocument(docx);
        QVERIFY(text.ok());
        QCOMPARE(text.value(), QStringLiteral("VERSE ONE\nAmazing grace\nhow sweet\n\nChorus x2\nMy chains are gone"));

        const QByteArray odt = zip(QStringLiteral("content.xml"),
            "<office:document-content xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
            "xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\"><office:body><office:text>"
            "<text:p>Verse 1</text:p><text:p>Be<text:s/>still</text:p></office:text></office:body></office:document-content>");
        text = textFromDocument(odt);
        QVERIFY(text.ok());
        QCOMPARE(text.value(), QStringLiteral("Verse 1\nBe still"));
        QVERIFY(!textFromDocument("not a zip").ok());

        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("Amazing Grace.docx")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(docx);
        file.close();
        auto db = std::move(Database::open(Database::inMemory())).value();
        SongLibrary library(*db);
        auto song = library.parseFile(file.fileName());
        QVERIFY(song.ok());
        QCOMPARE(song.value().title, QStringLiteral("Amazing Grace"));
        QCOMPARE(labels(song.value()), (QStringList{"Verse 1", "Chorus"}));
        QFile old(dir.filePath(QStringLiteral("Old.doc")));
        QVERIFY(old.open(QIODevice::WriteOnly));
        old.write("x");
        old.close();
        auto refused = library.parseFile(old.fileName());
        QVERIFY(!refused.ok());
        QVERIFY(refused.error().message.contains(QLatin1String(".docx")));
    }

    // RTF (WordPad, older Word, Pages): the text, paragraph by paragraph,
    // without fonts, colours or document details; curly quotes and accents.
    void rtfSongs()
    {
        const QByteArray rtf =
            "{\\rtf1\\ansi\\ansicpg1252\\deff0{\\fonttbl{\\f0\\fswiss Arial;}}{\\colortbl;\\red0\\green0\\blue0;}"
            "{\\*\\generator Riched20 10.0;}{\\info{\\title Hidden}}\\viewkind4\\uc1\\pard\\f0\\fs24 "
            "VERSE 1\\par\r\nIt\\'92s well\\line with my \\b soul\\b0\\par\r\n\\par\r\n"
            "Chorus x2\\par\r\n\\u8220?O\\u8221? Jes\\'f9 \\{amen\\}\\par\r\n}";
        auto text = textFromRtf(rtf);
        QVERIFY(text.ok());
        QCOMPARE(text.value(), QStringLiteral("VERSE 1\nIt\u2019s well\nwith my soul\n\nChorus x2\n\u201cO\u201d Jes\u00f9 {amen}"));
        QVERIFY(!textFromRtf("plain text").ok());

        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("It Is Well.rtf")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(rtf);
        file.close();
        auto db = std::move(Database::open(Database::inMemory())).value();
        SongLibrary library(*db);
        auto song = library.parseFile(file.fileName());
        QVERIFY2(song.ok(), song.ok() ? "" : qPrintable(song.error().message));
        QCOMPARE(song.value().title, QStringLiteral("It Is Well"));
        QCOMPARE(labels(song.value()), (QStringList{"Verse 1", "Chorus"}));

        // Old Word .doc: needs LibreOffice; without it, how to get on.
        QFile doc(dir.filePath(QStringLiteral("Old.doc")));
        QVERIFY(doc.open(QIODevice::WriteOnly));
        doc.write("x");
        doc.close();
        library.setOfficeConverter(QString());
        auto refused = library.parseFile(doc.fileName());
        QVERIFY(!refused.ok());
        QVERIFY(refused.error().message.contains(QLatin1String("LibreOffice")));
        QVERIFY(refused.error().message.contains(QLatin1String(".docx")));
        // With LibreOffice (where installed): a .doc made from the RTF reads
        // the same.
        const QString soffice = QStandardPaths::findExecutable(QStringLiteral("soffice"));
        if (soffice.isEmpty())
            return;
        QProcess make;
        QTemporaryDir profile;
        make.start(soffice, {QStringLiteral("--headless"), QStringLiteral("-env:UserInstallation=") + QUrl::fromLocalFile(profile.path()).toString(),
                             QStringLiteral("--convert-to"), QStringLiteral("doc"), QStringLiteral("--outdir"), dir.path(), file.fileName()});
        if (!make.waitForFinished(120000) || !QFile::exists(dir.filePath(QStringLiteral("It Is Well.doc"))))
            QSKIP("LibreOffice could not make a .doc here");
        library.setOfficeConverter(soffice);
        auto fromDoc = library.parseFile(dir.filePath(QStringLiteral("It Is Well.doc")));
        QVERIFY2(fromDoc.ok(), fromDoc.ok() ? "" : qPrintable(fromDoc.error().message));
        QCOMPARE(labels(fromDoc.value()), (QStringList{"Verse 1", "Chorus"}));
        QCOMPARE(fromDoc.value().sections[0].blocks[0][0].text, QStringLiteral("It\u2019s well"));
    }

    void textHeaderOnlyRepeatsASection()
    {
        const ParsedSong song = parse(QStringLiteral(
            "Verse 1\nfirst words\n\nChorus\npraise him\n\nVerse 2\nsecond words\n\nChorus\n\nChorus\n"));
        QCOMPARE(labels(song), (QStringList{"Verse 1", "Chorus", "Verse 2"}));
        QCOMPARE(song.order, (QStringList{"Verse 1", "Chorus", "Verse 2", "Chorus", "Chorus"}));
    }

    void textHeaderThenBlankLineStillNamesTheStanza()
    {
        const ParsedSong song = parse(QStringLiteral("Chorus\n\nsing one\nsing two\n\nVerse 1\nwords here\n"));
        QCOMPARE(labels(song), (QStringList{"Chorus", "Verse 1"}));
        QCOMPARE(song.sections.front().texts(), (QStringList{"sing one", "sing two"}));
    }

    void textRepeatedStanzaBecomesChorus()
    {
        const ParsedSong song = parse(QStringLiteral("first\n\nsing on\nsing more\n\nsecond\n\nsing on\nsing more\n"));
        QCOMPARE(labels(song), (QStringList{"Verse 1", "Chorus", "Verse 2"}));
        QCOMPARE(song.order, (QStringList{"Verse 1", "Chorus", "Verse 2", "Chorus"}));
    }

    void textWrittenOutRepeatOfALabelledSection()
    {
        const ParsedSong same = parse(QStringLiteral("Chorus\npraise him\n\nVerse 1\nwords here\n\nChorus\npraise him\n"));
        QCOMPARE(labels(same), (QStringList{"Chorus", "Verse 1"}));
        QCOMPARE(same.order, (QStringList{"Chorus", "Verse 1", "Chorus"}));

        const ParsedSong different = parse(QStringLiteral("Chorus\npraise him\n\nChorus\nother words\n"));
        QCOMPARE(labels(different), (QStringList{"Chorus", "Chorus 2"}));
    }

    // The chorus after every verse (docs/decisions.md, 2026-12-02).
    void chorusAfterEveryVerse_data()
    {
        QTest::addColumn<QStringList>("order");
        QTest::addColumn<QStringList>("expected");
        const auto row = [](const char *name, const QStringList &order, const QStringList &expected) {
            QTest::newRow(name) << order << expected;
        };
        row("hymn", {"Verse 1", "Chorus", "Verse 2", "Verse 3", "Verse 4"},
            {"Verse 1", "Chorus", "Verse 2", "Chorus", "Verse 3", "Chorus", "Verse 4", "Chorus"});
        row("pre-chorus", {"Verse 1", "Pre-chorus", "Chorus", "Verse 2", "Pre-chorus"},
            {"Verse 1", "Pre-chorus", "Chorus", "Verse 2", "Pre-chorus", "Chorus"});
        row("pre-chorus then something else", {"Verse 1", "Pre-chorus", "Chorus", "Verse 2", "Pre-chorus", "Bridge"},
            {"Verse 1", "Pre-chorus", "Chorus", "Verse 2", "Pre-chorus", "Chorus", "Bridge"});
        row("already there", {"Verse 1", "Chorus", "Verse 2", "Chorus"}, {"Verse 1", "Chorus", "Verse 2", "Chorus"});
        row("several choruses", {"Verse 1", "Chorus", "Verse 2", "Chorus 2", "Verse 3", "Verse 4"},
            {"Verse 1", "Chorus", "Verse 2", "Chorus 2", "Verse 3", "Chorus 2", "Verse 4", "Chorus 2"});
        row("verses before the first chorus", {"Verse 1", "Verse 2", "Chorus", "Verse 3"},
            {"Verse 1", "Chorus", "Verse 2", "Chorus", "Verse 3", "Chorus"});
        row("chorus first", {"Chorus", "Verse 1", "Verse 2"}, {"Chorus", "Verse 1", "Chorus", "Verse 2", "Chorus"});
        row("no chorus", {"Verse 1", "Verse 2", "Bridge", "Verse 3"}, {"Verse 1", "Verse 2", "Bridge", "Verse 3"});
        row("bridge, tag and ending stay", {"Verse 1", "Chorus", "Verse 2", "Bridge", "Chorus", "Tag", "Verse 3", "Ending"},
            {"Verse 1", "Chorus", "Verse 2", "Chorus", "Bridge", "Chorus", "Tag", "Verse 3", "Chorus", "Ending"});
        row("parts of one verse", {"Verse 1a", "Verse 1b", "Chorus", "Verse 2a", "Verse 2b"},
            {"Verse 1a", "Verse 1b", "Chorus", "Verse 2a", "Verse 2b", "Chorus"});
        row("unnumbered verse and refrain", {"Verse", "Refrain", "Verse"}, {"Verse", "Refrain", "Verse", "Refrain"});
        row("empty", {}, {});
    }

    void chorusAfterEveryVerse()
    {
        QFETCH(QStringList, order);
        QFETCH(QStringList, expected);
        const QStringList once = songs::chorusAfterEveryVerse(order);
        QCOMPARE(once, expected);
        QCOMPARE(songs::chorusAfterEveryVerse(once), once); // idempotent
    }

    void textHymnPlaysTheChorusAfterEveryVerse()
    {
        const ParsedSong song = parse(QStringLiteral("Verse 1\nfirst\n\nChorus\npraise him\n\nVerse 2\nsecond\n\n"
                                                     "Verse 3\nthird\n\nVerse 4\nfourth\n"));
        QCOMPARE(labels(song), (QStringList{"Verse 1", "Chorus", "Verse 2", "Verse 3", "Verse 4"}));
        QCOMPARE(song.order, (QStringList{"Verse 1", "Chorus", "Verse 2", "Chorus", "Verse 3", "Chorus", "Verse 4",
                                          "Chorus"}));
        // OpenLyrics without a verseOrder plays as written, with the rule;
        // with one, exactly as it says.
        const QByteArray body = R"(<lyrics>
    <verse name="v1"><lines>a</lines></verse>
    <verse name="c"><lines>b</lines></verse>
    <verse name="v2"><lines>c</lines></verse>
  </lyrics>
</song>)";
        auto written = parseOpenLyrics(
            R"(<song xmlns="http://openlyrics.info/namespace/2009/song"><properties><titles><title>T</title></titles></properties>)"
            + body);
        QVERIFY(written.ok());
        QCOMPARE(written.value().order, (QStringList{"Verse 1", "Chorus", "Verse 2", "Chorus"}));
        auto explicitOrder = parseOpenLyrics(
            R"(<song xmlns="http://openlyrics.info/namespace/2009/song"><properties><titles><title>T</title></titles><verseOrder>v1 c v2</verseOrder></properties>)"
            + body);
        QVERIFY(explicitOrder.ok());
        QCOMPARE(explicitOrder.value().order, (QStringList{"Verse 1", "Chorus", "Verse 2"}));
    }

    // Libraries from before the rule: the default order as written gets the
    // chorus after every verse; an order set by hand is left alone.
    void chorusAfterEveryVerseInLibrary()
    {
        auto db = std::move(Database::open(Database::inMemory())).value();
        SongLibrary library(*db);
        const auto addAsWritten = [&](const QString &title) {
            ParsedSong song = parse(QStringLiteral("Title: %1\n\nVerse 1\nfirst %1\n\nChorus\npraise\n\n"
                                                   "Verse 2\nsecond\n\nVerse 3\nthird\n")
                                        .arg(title));
            // As stored before the rule: the groups as written.
            song.order = labels(song);
            auto added = library.add(song);
            if (!added.ok())
                qFatal("add failed");
            return added.value().presentationId;
        };
        const QString plain = addAsWritten(QStringLiteral("Plain"));
        const QString custom = addAsWritten(QStringLiteral("Custom"));
        const QString noChorus = library.add(parse(QStringLiteral("Title: None\n\nVerse 1\nfirst line\n\nVerse 2\nsecond line\n")))
                                     .value()
                                     .presentationId;

        const auto groupIds = [&](const QString &id) {
            QHash<QString, QString> out;
            for (const Group &g : std::vector<Group>(Repository<Group>(*db).listChildren(id).value()))
                out.insert(g.label, g.id);
            return out;
        };
        const auto defaultOrder = [&](const QString &id) {
            QHash<QString, QString> labelOf;
            for (const Group &g : std::vector<Group>(Repository<Group>(*db).listChildren(id).value()))
                labelOf.insert(g.id, g.label);
            QStringList out;
            for (const Arrangement &a : std::vector<Arrangement>(Repository<Arrangement>(*db).listChildren(id).value()))
                if (a.isDefault)
                    for (const QString &g : a.groupIds)
                        out << labelOf.value(g);
            return out;
        };
        // Set by hand: the chorus only at the end.
        {
            const auto ids = groupIds(custom);
            for (Arrangement a : std::vector<Arrangement>(Repository<Arrangement>(*db).listChildren(custom).value())) {
                a.groupIds = {ids["Verse 1"], ids["Verse 2"], ids["Verse 3"], ids["Chorus"]};
                QVERIFY(Repository<Arrangement>(*db).update(a).ok());
            }
        }
        const QString arrangementId = Repository<Arrangement>(*db).listChildren(plain).value().front().id;

        auto changed = library.chorusAfterEveryVerseInDefaultOrders();
        QVERIFY2(changed.ok(), changed.ok() ? "" : qPrintable(changed.error().message));
        QCOMPARE(changed.value(), 1);
        QCOMPARE(defaultOrder(plain),
                 (QStringList{"Verse 1", "Chorus", "Verse 2", "Chorus", "Verse 3", "Chorus"}));
        // The same arrangement (plans may name it), updated in place.
        QCOMPARE(Repository<Arrangement>(*db).listChildren(plain).value().front().id, arrangementId);
        QCOMPARE(defaultOrder(custom), (QStringList{"Verse 1", "Verse 2", "Verse 3", "Chorus"}));
        QCOMPARE(defaultOrder(noChorus), (QStringList{"Verse 1", "Verse 2"}));

        // Again: nothing more to do.
        QCOMPARE(library.chorusAfterEveryVerseInDefaultOrders().value(), 0);
    }

    void textForcedSlideBreaks()
    {
        const ParsedSong song = parse(QStringLiteral("Verse 1\none\ntwo\nthree\n---\nfour\n"));
        QCOMPARE(song.sections.front().blocks.size(), std::size_t(2));
        QCOMPARE(song.sections.front().blocks[0].size(), std::size_t(3));
        QCOMPARE(song.sections.front().blocks[1].size(), std::size_t(1));
    }

    void textLoneFirstLineIsTheTitle()
    {
        const ParsedSong song = parse(QStringLiteral("My Song\n\nVerse 1\nwords here\n\nChorus\npraise him\n"));
        QCOMPARE(song.title, QStringLiteral("My Song"));
        QCOMPARE(labels(song), (QStringList{"Verse 1", "Chorus"}));
        // Without labelled sections a one-line first stanza is lyrics.
        QCOMPARE(parse(QStringLiteral("Alleluia\n\nAmen\n")).sections.size(), std::size_t(2));
    }

    void textWithoutLyricsFails()
    {
        auto song = parseTextSong(QStringLiteral("Title: Nothing\n\n"), QStringLiteral("x"));
        QVERIFY(!song.ok());
        QCOMPARE(song.error().code, Error::Code::Invalid);
        QVERIFY(!parseTextSong(QString(), QStringLiteral("x")).ok());
    }

    void textWindowsLineEndings()
    {
        const ParsedSong song = parse(QStringLiteral("Verse 1\r\none\r\ntwo\r\n\r\nChorus\r\nthree\r\n"));
        QCOMPARE(labels(song), (QStringList{"Verse 1", "Chorus"}));
        QCOMPARE(song.sections.front().texts(), (QStringList{"one", "two"}));
    }

    // ---- OpenLyrics -----------------------------------------------------

    void openLyricsOrderNamesAndWarnings()
    {
        auto song = parseOpenLyrics(R"(<?xml version="1.0"?>
<song xmlns="http://openlyrics.info/namespace/2009/song" version="0.9">
  <properties><titles><title>T</title></titles><verseOrder>v1 c p1 c2 b v1a x9 c</verseOrder></properties>
  <lyrics>
    <verse name="v1"><lines>a</lines></verse>
    <verse name="c"><lines>b</lines></verse>
    <verse name="p1"><lines>c</lines></verse>
    <verse name="c2"><lines>d</lines></verse>
    <verse name="b"><lines>e</lines></verse>
    <verse name="v1a"><lines>f</lines></verse>
  </lyrics>
</song>)");
        QVERIFY(song.ok());
        QCOMPARE(labels(song.value()),
                 (QStringList{"Verse 1", "Chorus", "Pre-chorus", "Chorus 2", "Bridge", "Verse 1a"}));
        QCOMPARE(song.value().order,
                 (QStringList{"Verse 1", "Chorus", "Pre-chorus", "Chorus 2", "Bridge", "Verse 1a", "Chorus"}));
        QCOMPARE(song.value().warnings.size(), 1); // x9
    }

    void openLyricsLinesChordsAndLanguages()
    {
        auto song = parseOpenLyrics(R"(<song xmlns="http://openlyrics.info/namespace/2009/song">
  <properties><titles><title>T</title></titles><ccliNo>123</ccliNo><key>A</key><tempo type="text">Slow</tempo></properties>
  <lyrics>
    <verse name="v1" lang="en">
      <lines><chord name="A"/>First <chord name="E"/>line<br/>Second <chord root="D" bass="F#">line</chord></lines>
      <lines>Third</lines>
    </verse>
    <verse name="v1" lang="fr"><lines>Première</lines></verse>
    <verse name="v2" lang="fr"><lines>Deuxième</lines></verse>
  </lyrics>
</song>)");
        QVERIFY(song.ok());
        const ParsedSong &s = song.value();
        QCOMPARE(s.ccli, QStringLiteral("123"));
        QCOMPARE(s.key, QStringLiteral("A"));
        QCOMPARE(s.tempo, QStringLiteral("Slow"));
        QCOMPARE(labels(s), QStringList{"Verse 1"}); // French verses skipped
        const auto &blocks = s.sections.front().blocks;
        QCOMPARE(blocks.size(), std::size_t(2));
        QCOMPARE(blocks[0][0], (LyricLine{"First line", "A E"}));
        QCOMPARE(blocks[0][1], (LyricLine{"Second line", "D/F#"}));
        QCOMPARE(blocks[1][0].text, QStringLiteral("Third"));
    }

    void openLyricsErrors()
    {
        QVERIFY(!parseOpenLyrics("<html><body/></html>").ok());
        QVERIFY(!parseOpenLyrics("not xml at all").ok());
        auto broken = parseOpenLyrics("<song><properties><titles><title>T</title></titles></properties><lyrics><verse name=\"v1\"><lines>a</verse></lyrics></song>");
        QVERIFY(!broken.ok());
        QVERIFY(broken.error().message.startsWith(QLatin1String("Line")));
        QVERIFY(!parseOpenLyrics("<song><properties><titles><title>T</title></titles></properties><lyrics/></song>").ok());
    }

    // ---- the song library -------------------------------------------------

    void addStoresTheWholeSong()
    {
        auto db = std::move(Database::open(Database::inMemory())).value();
        SongLibrary library(*db, 2);
        const ParsedSong song = parse(QStringLiteral(
            "Title: Stored\nAuthor: A\nCCLI: 42\n\nVerse 1\none\ntwo\nthree\n\nChorus\nfour\n\nChorus\n"));
        auto added = library.add(song);
        QVERIFY2(added.ok(), added.ok() ? "" : qPrintable(added.error().message));
        QVERIFY(!added.value().duplicate);

        auto presentation = Repository<Presentation>(*db).get(added.value().presentationId);
        QVERIFY(presentation.ok());
        QCOMPARE(presentation.value().kind, PresentationKind::Song);
        QCOMPARE(presentation.value().metadata.value("author").toString(), QStringLiteral("A"));
        QCOMPARE(presentation.value().metadata.value("ccliNumber").toString(), QStringLiteral("42"));

        auto groups = Repository<Group>(*db).listChildren(presentation.value().id);
        QCOMPARE(groups.value().size(), std::size_t(2));
        auto verseSlides = Repository<Slide>(*db).listChildren(groups.value()[0].id);
        QCOMPARE(verseSlides.value().size(), std::size_t(2)); // 3 lines at 2 per slide
        auto elements = Repository<Element>(*db).listChildren(verseSlides.value()[0].id);
        QCOMPARE(elements.value().front().content, QStringLiteral("one\ntwo"));

        auto arrangements = Repository<Arrangement>(*db).listChildren(presentation.value().id);
        QCOMPARE(arrangements.value().size(), std::size_t(1));
        QVERIFY(arrangements.value().front().isDefault);
        QCOMPARE(arrangements.value().front().groupIds,
                 (QStringList{groups.value()[0].id, groups.value()[1].id, groups.value()[1].id}));
    }

    void duplicatesAreSkipped()
    {
        auto db = std::move(Database::open(Database::inMemory())).value();
        SongLibrary library(*db);
        const ParsedSong song = parse(QStringLiteral("Title: Twice\n\nOnly line\n"));
        const QString first = library.add(song).value().presentationId;
        auto again = library.add(song);
        QVERIFY(again.ok());
        QVERIFY(again.value().duplicate);
        QCOMPARE(again.value().presentationId, first);
        // Same title, different words: a different song.
        QVERIFY(!library.add(parse(QStringLiteral("Title: Twice\n\nOther words\n"))).value().duplicate);
        QCOMPARE(Repository<Presentation>(*db).list().value().size(), std::size_t(2));
    }

    void searchFindsWordStartsIgnoringAccents()
    {
        auto db = std::move(Database::open(Database::inMemory())).value();
        SongLibrary library(*db);
        for (const QString &text : {QStringLiteral("Title: Amazing Grace\nAuthor: John Newton\n\nHow sweet the sound\n"),
                                    QStringLiteral("Title: Grace Alone\nAuthor: Someone\n\nAmazing love\n"),
                                    QStringLiteral("Title: Holy\nAuthor: Reginald Heber\nCCLI: 1156\n\nBlessèd Trinity\n"),
                                    africanSong})
            QVERIFY(library.add(parse(text)).ok());

        auto titles = [&library](const QString &query) {
            QStringList out;
            const auto hits = library.search(query);
            for (const auto &hit : hits.value())
                out << hit.title;
            return out;
        };
        QCOMPARE(titles(""), (QStringList{"Amazing Grace", "Grace Alone", "Holy", "Ẹ jẹ́ ká yin Olúwa"}));
        QCOMPARE(titles("gra"), (QStringList{"Amazing Grace", "Grace Alone"})); // both titles
        // Title matches come first: "amaz" is in one title and one lyric.
        QCOMPARE(titles("amaz"), (QStringList{"Amazing Grace", "Grace Alone"}));
        QCOMPARE(titles("sweet sou"), QStringList{"Amazing Grace"}); // every word must match
        QCOMPARE(titles("race"), QStringList{});                   // word starts only
        QCOMPARE(titles("newton"), QStringList{"Amazing Grace"});  // author
        QCOMPARE(titles("1156"), QStringList{"Holy"});             // CCLI number
        QCOMPARE(titles("BLESSED"), QStringList{"Holy"});          // accents and case
        QCOMPARE(titles("oluwa"), QStringList{"Ẹ jẹ́ ká yin Olúwa"});  // Yoruba, typed plainly
        QCOMPARE(titles("Olúwa"), QStringList{"Ẹ jẹ́ ká yin Olúwa"});  // Yoruba, with marks
        QCOMPARE(titles("chineke"), QStringList{"Ẹ jẹ́ ká yin Olúwa"}); // Igbo lyric
        QCOMPARE(titles("daukaka"), QStringList{"Ẹ jẹ́ ká yin Olúwa"}); // Hausa ɗ typed as d
    }

    void reindexAndIndexMissing()
    {
        auto db = std::move(Database::open(Database::inMemory())).value();
        SongLibrary library(*db);
        const QString id = library.add(parse(QStringLiteral("Title: Old Name\n\nWords\n"))).value().presentationId;

        // An edit made elsewhere shows up in search after reindex.
        auto presentation = Repository<Presentation>(*db).get(id).value();
        presentation.title = QStringLiteral("New Name");
        QVERIFY(Repository<Presentation>(*db).update(presentation).ok());
        QCOMPARE(library.search("new").value().size(), std::size_t(0));
        QVERIFY(library.reindex(id).ok());
        QCOMPARE(library.search("new").value().size(), std::size_t(1));

        // Songs made without the library (e.g. before this batch) get indexed.
        const auto libraryId = Repository<Library>(*db).list().value().front().id;
        const auto bare = Repository<Presentation>(*db).create(
            {.libraryId = libraryId, .kind = PresentationKind::Song, .title = "Unindexed"}).value();
        QCOMPARE(library.search("unindexed").value().size(), std::size_t(0));
        QVERIFY(library.indexMissing().ok());
        QCOMPARE(library.search("unindexed").value().size(), std::size_t(1));

        // Deleting a song removes its index entry.
        QVERIFY(Repository<Presentation>(*db).remove(bare.id).ok());
        QCOMPARE(library.search("unindexed").value().size(), std::size_t(0));
    }

    // Collections: a church's groups of songs (Christmas, Youth), several
    // per song, names compared ignoring case.
    void collections()
    {
        auto db = std::move(Database::open(Database::inMemory())).value();
        SongLibrary library(*db);
        const QString a = library.add(parse(QStringLiteral("Title: Joy\n\nJoy to the world\n"))).value().presentationId;
        const QString b = library.add(parse(QStringLiteral("Title: Silent\n\nSilent night\n"))).value().presentationId;
        QCOMPARE(library.collections().value(), QStringList());
        QVERIFY(library.setInCollection(a, QStringLiteral("Christmas"), true).ok());
        QVERIFY(library.setInCollection(b, QStringLiteral("christmas"), true).ok());
        QVERIFY(library.setInCollection(a, QStringLiteral("Youth"), true).ok());
        QCOMPARE(library.collections().value(), (QStringList{"Christmas", "Youth"}));
        QCOMPARE(library.collectionMembers(QStringLiteral("CHRISTMAS")).value().size(), 2);
        QCOMPARE(library.collectionsOf(a).value(), (QStringList{"Christmas", "Youth"}));
        QVERIFY(library.setInCollection(a, QStringLiteral("Christmas"), false).ok());
        QCOMPARE(library.collectionMembers(QStringLiteral("Christmas")).value(), QStringList{b});
        QVERIFY(!library.setInCollection(a, QStringLiteral("  "), true).ok());
        // The song's other details are kept.
        auto hits = library.search(QStringLiteral("joy"));
        QVERIFY(hits.ok() && !hits.value().empty());
    }

    // Find and replace in every song's words: whole words or not, case or
    // not; chords stay; search follows.
    void findAndReplaceInLyrics()
    {
        auto db = std::move(Database::open(Database::inMemory())).value();
        SongLibrary library(*db);
        const QString a = library.add(parse(QStringLiteral("Title: One\n\n[G]Thou art my [C]God\nthou art holy\n"))).value().presentationId;
        const QString b = library.add(parse(QStringLiteral("Title: Two\n\nThough the night\nThou art near\n"))).value().presentationId;
        library.add(parse(QStringLiteral("Title: Three\n\nNothing here\n")));
        SongLibrary::FindOptions whole{false, true};
        auto found = library.findInLyrics(QStringLiteral("thou"), whole);
        QVERIFY(found.ok());
        QCOMPARE(int(found.value().size()), 2);
        QCOMPARE(found.value()[0].title, QStringLiteral("One"));
        QCOMPARE(found.value()[0].count, 2);
        QCOMPARE(found.value()[1].count, 1); // "Though" is another word
        QCOMPARE(found.value()[1].sample, QStringLiteral("Thou art near"));
        // Not whole words: "Though" too.
        QCOMPARE(library.findInLyrics(QStringLiteral("thou"), {false, false}).value()[1].count, 2);
        // Match case: "thou" only, not "Thou".
        QCOMPARE(library.findInLyrics(QStringLiteral("thou"), {true, true}).value()[0].count, 1);

        // Replace in song One only.
        auto changed = library.replaceInLyrics({a}, QStringLiteral("thou art"), QStringLiteral("You are"), whole);
        QVERIFY(changed.ok());
        QCOMPARE(changed.value(), 2);
        QCOMPARE(library.lyricLines(a).value(), (QStringList{"You are my God", "You are holy"}));
        QCOMPARE(library.lyricLines(b).value(), (QStringList{"Though the night", "Thou art near"}));
        // Chords kept where they were.
        const auto groups = Repository<Group>(*db).listChildren(a).value();
        const auto slides = Repository<Slide>(*db).listChildren(groups.front().id).value();
        QVERIFY2(slides.front().chords.contains(QStringLiteral("[C]God")), qPrintable(slides.front().chords));
        // Search finds the new words.
        auto hits = library.search(QStringLiteral("you are holy"));
        QVERIFY(hits.ok() && !hits.value().empty());
        QCOMPARE(hits.value().front().presentationId, a);
        QCOMPARE(library.replaceInLyrics({a}, QString(), QStringLiteral("x"), whole).value(), 0);
    }

    // Slide size "fit": as many lines as fit, shared evenly; without a fit
    // check, 4 lines.
    void splitToFit()
    {
        auto db = std::move(Database::open(Database::inMemory())).value();
        SongLibrary library(*db, 0);
        std::vector<LyricLine> mixed;
        for (const char *t : {"short one", "short two", "a much longer line of words here", "short four", "five", "six"})
            mixed.push_back({QString::fromLatin1(t), {}});
        QCOMPARE(sizes(library.split(mixed)), (QList<int>{3, 3})); // no check: 4 at most, evenly
        // Fits: at most 40 letters a slide.
        library.setFitCheck([](const QStringList &l) { return l.join(QString()).size() <= 40; });
        const auto slides = library.split(mixed);
        int total = 0;
        for (const auto &slide : slides) {
            QStringList texts;
            for (const LyricLine &l : slide)
                texts << l.text;
            QVERIFY2(texts.join(QString()).size() <= 40, qPrintable(texts.join(u'|')));
            total += int(slide.size());
        }
        QCOMPARE(total, 6);
        QVERIFY(slides.size() >= 3);
        // Short lines: several to a slide, evenly (7 lines that fit 4 at a
        // time: 4 + 3, not 4 + 2 + 1).
        library.setFitCheck([](const QStringList &l) { return l.size() <= 4; });
        QCOMPARE(sizes(library.split(lines(7))), (QList<int>{4, 3}));
        // A line too long for any slide still goes on one, alone.
        library.setFitCheck([](const QStringList &l) { return l.size() <= 1 && l.front().size() < 20; });
        QCOMPARE(int(library.split(std::vector<LyricLine>{{QStringLiteral("x").repeated(50), {}}, {QStringLiteral("y"), {}}}).size()), 2);
        // Lines a slide: as set.
        library.setLinesPerSlide(2);
        QCOMPARE(sizes(library.split(lines(5))), (QList<int>{2, 2, 1}));
    }

    void importFilesReportsEachFile()
    {
        QTemporaryDir dir;
        auto write = [&dir](const QString &name, const QByteArray &bytes) {
            QFile file(dir.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(bytes);
        };
        QDir(dir.path()).mkpath(QStringLiteral("more"));
        write("good.txt", "Title: Good\n\nLine\n");
        write("more/deeper.txt", "Deeper line\n");
        write("broken.xml", "<song><lyrics>");
        write("empty.txt", "\n\n");
        write("notes.pdf", "ignored: not a song type");

        auto db = std::move(Database::open(Database::inMemory())).value();
        SongLibrary library(*db);
        ImportReport report = library.importFiles({dir.path()});
        QCOMPARE(report.imported, 2);
        QCOMPARE(report.failed, 2);
        QCOMPARE(report.skipped, 0);
        QCOMPARE(report.summary(), QStringLiteral("2 imported, 2 failed"));
        QVERIFY(report.messages.join(u' ').contains(QLatin1String("broken.xml")));

        report = library.importFiles({dir.filePath("good.txt"), dir.filePath("missing.txt")});
        QCOMPARE(report.skipped, 1);
        QCOMPARE(report.failed, 1);
        QCOMPARE(report.summary(), QStringLiteral("0 imported, 1 skipped, 1 failed"));
    }

    // A church-sized library searches in a few milliseconds.
    void searchIsFast()
    {
        auto db = std::move(Database::open(Database::inMemory())).value();
        SongLibrary library(*db);
        QVERIFY(db->inTransaction([&]() -> Status {
            for (int i = 0; i < 1000; ++i) {
                auto added = library.add(parse(QStringLiteral(
                    "Title: Song number %1\nAuthor: Writer %2\n\nVerse %1 has words of praise\n"
                    "and lines of worship and grace\n").arg(i).arg(i % 37)));
                if (!added.ok())
                    return added.error();
            }
            return success();
        }).ok());

        QElapsedTimer timer;
        timer.start();
        for (int i = 0; i < 10; ++i)
            QVERIFY(library.search(QStringLiteral("wor gra %1").arg(i)).ok());
        const double perSearch = double(timer.elapsed()) / 10.0;
        qInfo("Search over 1000 songs: %.1f ms", perSearch);
        QVERIFY2(perSearch < 50.0, qPrintable(QString::number(perSearch)));
    }
};

QTEST_GUILESS_MAIN(TestSongImport)
#include "tst_song_import.moc"
