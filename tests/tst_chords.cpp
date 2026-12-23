#include "lumen/core/songs/chords.h"
#include "lumen/core/songs/songimport.h"

#include <QTest>

using namespace lumen::core::songs;

// Chords in lyrics (the design doc's "chords and transposition"): kept
// inline, never in the audience's text, moved up and down for the band.
class TestChords : public QObject
{
    Q_OBJECT

private slots:
    void recognisesChords()
    {
        for (const char *name : {"G", "Em", "Em7", "F#m7b5", "Csus4", "G/B", "Bb(add9)", "Dmaj7", "Ab", "C#dim"})
            QVERIFY2(isChord(QString::fromLatin1(name)), name);
        for (const char *name : {"", "Bridge", "Chorus", "H", "Go", "g", "Verse 1"})
            QVERIFY2(!isChord(QString::fromLatin1(name)), name);
        QVERIFY(isChordLine(QStringLiteral("  G        C    D  ")));
        QVERIFY(!isChordLine(QStringLiteral("Go tell it on the mountain")));
        QVERIFY(!isChordLine(QString()));
    }

    void splitsInlineChords()
    {
        const ChordedLine line = splitChords(QStringLiteral("[G]Amazing [C]grace how [G]sweet"));
        QCOMPARE(line.text, QStringLiteral("Amazing grace how sweet"));
        QCOMPARE(line.chordPro, QStringLiteral("[G]Amazing [C]grace how [G]sweet"));
        // Brackets that are not chords stay in the words.
        const ChordedLine plain = splitChords(QStringLiteral("Sing [softly] to the Lord"));
        QCOMPARE(plain.text, QStringLiteral("Sing [softly] to the Lord"));
        QVERIFY(plain.chordPro.isEmpty());
    }

    void mergesChordsAboveWords()
    {
        QCOMPARE(mergeChordLine(QStringLiteral("G       C         G"), QStringLiteral("Amazing grace how sweet")),
                 QStringLiteral("[G]Amazing [C]grace how [G]sweet"));
        // A chord after the last word.
        QCOMPARE(mergeChordLine(QStringLiteral("D          A"), QStringLiteral("Be still")),
                 QStringLiteral("[D]Be still   [A]"));
    }

    void transposes()
    {
        QCOMPARE(transposeChord(QStringLiteral("G"), 2, false), QStringLiteral("A"));
        QCOMPARE(transposeChord(QStringLiteral("G/B"), 2, false), QStringLiteral("A/C#"));
        QCOMPARE(transposeChord(QStringLiteral("Em7"), -2, false), QStringLiteral("Dm7"));
        QCOMPARE(transposeChord(QStringLiteral("C"), 3, true), QStringLiteral("Eb"));
        QCOMPARE(transposeChord(QStringLiteral("F#m7b5"), 1, false), QStringLiteral("Gm7b5"));
        QCOMPARE(transposeChord(QStringLiteral("B"), 1, false), QStringLiteral("C"));
        QCOMPARE(transposeChord(QStringLiteral("D"), 12, false), QStringLiteral("D"));
        QCOMPARE(transposeChordPro(QStringLiteral("[G]Amazing [C]grace [softly]"), 2, false),
                 QStringLiteral("[A]Amazing [D]grace [softly]"));
        QCOMPARE(transposeKey(QStringLiteral("G"), 2), QStringLiteral("A"));
        QCOMPARE(transposeKey(QStringLiteral("G"), 3), QStringLiteral("Bb")); // not A#
        QCOMPARE(transposeKey(QStringLiteral("C"), 1), QStringLiteral("Db"));
        QCOMPARE(transposeKey(QStringLiteral("E"), 2), QStringLiteral("F#"));
        QCOMPARE(transposeKey(QStringLiteral("Em"), 1), QStringLiteral("Fm"));
        QVERIFY(keyUsesFlats(QStringLiteral("Bb")) && !keyUsesFlats(QStringLiteral("D")));
    }

    // Many chords, moved: kinds, slash chords and non-chords survive.
    void transposesEveryKindOfChord()
    {
        struct Row { const char *in; int by; bool flats; const char *out; };
        const Row rows[] = {
            {"D/F#", 2, false, "E/G#"}, {"D/F#", 3, true, "F/A"}, {"Am", 3, false, "Cm"}, {"Am7", 5, false, "Dm7"},
            {"G7", 2, false, "A7"}, {"Cmaj7", 2, false, "Dmaj7"}, {"Dsus4", 1, false, "D#sus4"}, {"Dsus4", 1, true, "Ebsus4"},
            {"Dsus2", -2, false, "Csus2"}, {"Gadd9", 2, false, "Aadd9"}, {"Bdim", 1, false, "Cdim"}, {"Caug", 4, false, "Eaug"},
            {"C+", 2, false, "D+"}, {"Bb", 2, true, "C"}, {"Bb/D", 2, true, "C/E"}, {"F#m", -1, false, "Fm"},
            {"E", -4, true, "C"}, {"E", -1, true, "Eb"}, {"A", 1, true, "Bb"}, {"A", 1, false, "A#"}, {"G", -11, false, "G#"}, {"G", 11, true, "Gb"},
            {"Em7b5", 7, false, "Bm7b5"}, {"C(add9)", 2, false, "D(add9)"}, {"G/B", -2, false, "F/A"},
        };
        for (const Row &r : rows)
            QCOMPARE(transposeChord(QString::fromLatin1(r.in), r.by, r.flats), QString::fromLatin1(r.out));
        // Not chords: left alone.
        QCOMPARE(transposeChordPro(QStringLiteral("[Chorus]Sing [x2] to [Am]Him"), 2, false),
                 QStringLiteral("[Chorus]Sing [x2] to [Bm]Him"));
        QCOMPARE(transposeChord(QStringLiteral("Bridge"), 2, false), QStringLiteral("Bridge"));
    }

    // Sharps or flats chosen for the key the shapes are in.
    void spellsForTheKey()
    {
        const QString song = QStringLiteral("[G]Amazing [C]grace [D/F#]how [Em]sweet");
        QCOMPARE(chordsForBand(song, 0, 0, QStringLiteral("G")), song);
        QCOMPARE(chordsForBand(song, 3, 0, QStringLiteral("G")), QStringLiteral("[Bb]Amazing [Eb]grace [F/A]how [Gm]sweet")); // Bb, not A#
        QCOMPARE(chordsForBand(song, 2, 0, QStringLiteral("G")), QStringLiteral("[A]Amazing [D]grace [E/G#]how [F#m]sweet"));
        QCOMPARE(chordsForBand(song, 7, 0, QStringLiteral("G")), QStringLiteral("[D]Amazing [G]grace [A/C#]how [Bm]sweet"));
        // F# keys are sharp, not Gb: G up 11 is F#.
        QCOMPARE(chordsForBand(song, -1, 0, QStringLiteral("G")).left(4), QStringLiteral("[F#]"));
        // Keys D, E, A, B: sharps.
        for (const char *k : {"D", "E", "A", "B"})
            QVERIFY(!keyUsesFlats(QString::fromLatin1(k)));
        QCOMPARE(chordsForBand(QStringLiteral("[A]x [D]y [E]z"), 2, 0, QStringLiteral("A")), QStringLiteral("[B]x [E]y [F#]z"));
        QCOMPARE(chordsForBand(QStringLiteral("[A]x [D]y [E]z"), 1, 0, QStringLiteral("A")), QStringLiteral("[Bb]x [Eb]y [F]z"));
        // No key: the first chord stands for it.
        QCOMPARE(chordsForBand(QStringLiteral("[G]x [C]y"), 3, 0, QString()), QStringLiteral("[Bb]x [Eb]y"));
        QCOMPARE(chordsForBand(QStringLiteral("[E]x [A]y"), 2, 0, QString()), QStringLiteral("[F#]x [B]y"));
    }

    // A capo shows the shapes: the sounding key stays, the shapes drop.
    void capoShowsShapes()
    {
        const QString song = QStringLiteral("[A]Amazing [D]grace [E]how [F#m]sweet");
        QCOMPARE(chordsForBand(song, 0, 2, QStringLiteral("A")), QStringLiteral("[G]Amazing [C]grace [D]how [Em]sweet"));
        QCOMPARE(chordsForBand(song, 0, 4, QStringLiteral("A")), QStringLiteral("[F]Amazing [Bb]grace [C]how [Dm]sweet")); // flats in F
        QCOMPARE(chordsForBand(song, 0, 0, QStringLiteral("A")), song);
        // Transpose and capo together: up 2 then capo 2 is the written shapes.
        QCOMPARE(chordsForBand(song, 2, 2, QStringLiteral("A")), song);
        QCOMPARE(capoKey(QStringLiteral("A"), 0, 2), QStringLiteral("G"));
        QCOMPARE(capoKey(QStringLiteral("A"), 3, 2), QStringLiteral("Bb"));
    }

    // Where each chord sits in the words, for drawing.
    void chordLineParse()
    {
        const ChordLine line = parseChordLine(QStringLiteral("[G]Amazing [C]grace [softly]"));
        QCOMPARE(line.text, QStringLiteral("Amazing grace [softly]"));
        QCOMPARE(int(line.chords.size()), 2);
        QCOMPARE(line.chords[0].at, 0);
        QCOMPARE(line.chords[0].name, QStringLiteral("G"));
        QCOMPARE(line.chords[1].at, 8);
        QCOMPARE(line.chords[1].name, QStringLiteral("C"));
        // ChordPro round trip: split, parse and put back.
        const QString typed = QStringLiteral("[G]Amazing [C]grace how [G]sweet");
        const auto split = splitChords(typed);
        QCOMPARE(split.chordPro, typed);
        const ChordLine again = parseChordLine(split.chordPro);
        QCOMPARE(again.text, split.text);
        QString rebuilt = again.text;
        for (auto c = again.chords.crbegin(); c != again.chords.crend(); ++c)
            rebuilt.insert(c->at, u'[' + c->name + u']');
        QCOMPARE(rebuilt, typed);
    }

    // Plain-text songs: inline chords and chords above the words come off
    // the audience's text and are kept with the line.
    void textImportKeepsChordsApart()
    {
        const auto song = parseTextSong(QStringLiteral("Amazing Grace\n\n[Verse 1]\n"
                                                       "[G]Amazing [C]grace how [G]sweet the sound\n"
                                                       "     D\nThat saved a wretch like me\n"
                                                       "G   C   D\n\n[Chorus]\nNo chords here"),
                                        QStringLiteral("x"));
        QVERIFY(song.ok());
        const auto &verse = song.value().sections.front().blocks.front();
        QCOMPARE(int(verse.size()), 2); // the chords-only last line is left out
        QCOMPARE(verse[0].text, QStringLiteral("Amazing grace how sweet the sound"));
        QCOMPARE(verse[0].chords, QStringLiteral("[G]Amazing [C]grace how [G]sweet the sound"));
        QCOMPARE(verse[1].text, QStringLiteral("That saved a wretch like me"));
        QCOMPARE(verse[1].chords, QStringLiteral("That [D]saved a wretch like me"));
        QCOMPARE(slideChords(verse), QStringLiteral("[G]Amazing [C]grace how [G]sweet the sound\nThat [D]saved a wretch like me"));
        const auto &chorus = song.value().sections.back().blocks.front();
        QVERIFY(chorus.front().chords.isEmpty());
        QVERIFY(slideChords(chorus).isEmpty());
    }

    void openLyricsKeepsWhereChordsFall()
    {
        const auto song = parseOpenLyrics(QByteArrayLiteral(
            "<song xmlns=\"http://openlyrics.info/namespace/2009/song\" version=\"0.8\"><properties><titles><title>T</title></titles></properties>"
            "<lyrics><verse name=\"v1\"><lines><chord name=\"G\"/>Joyful, joyful, <chord name=\"C\"/>we adore Thee,<br/>God of glory</lines></verse></lyrics></song>"));
        QVERIFY(song.ok());
        const auto &lines = song.value().sections.front().blocks.front();
        QCOMPARE(lines[0].text, QStringLiteral("Joyful, joyful, we adore Thee,"));
        QCOMPARE(lines[0].chords, QStringLiteral("[G]Joyful, joyful, [C]we adore Thee,"));
        QVERIFY(lines[1].chords.isEmpty());
    }
};

QTEST_MAIN(TestChords)
#include "tst_chords.moc"
