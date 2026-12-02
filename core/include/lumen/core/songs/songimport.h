#pragma once

// Reading songs from files: plain text and OpenLyrics, plus the shared rules
// for section labels, splitting sections into slides, and search text.

#include "lumen/core/result.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <vector>

namespace lumen::core::songs {

struct LyricLine
{
    QString text;
    QString chords; // the line with inline chords, "[G]Amazing [C]grace"; empty if none

    bool operator==(const LyricLine &) const = default;
};

// One section of a song ("Verse 1", "Chorus"). Its lines come in blocks: the
// operator's explicit slide breaks ("---" in text, separate <lines> in
// OpenLyrics). Each block is then split into slides by line count.
struct ParsedSection
{
    QString label;
    std::vector<std::vector<LyricLine>> blocks;

    int lineCount() const;
    QStringList texts() const; // every line's text, in order
    bool operator==(const ParsedSection &) const = default;
};

struct ParsedSong
{
    QString title;
    QStringList authors;
    QString copyright;
    QString ccli;
    QString key;
    QString tempo;
    std::vector<ParsedSection> sections; // each label once, in first-seen order
    QStringList order;                   // labels in play order (repeats allowed)
    QStringList warnings;                // things the importer could not use
};

// Bytes to text: UTF-8 (with or without BOM), UTF-16 (BOM), otherwise
// Windows-1252, the usual encoding of older Windows tools.
QString decodeText(const QByteArray &bytes);

// Windows-1252 bytes to text. Written out rather than through QStringDecoder,
// which only knows the codepage where Qt was built with ICU (not on macOS
// or Windows).
QString decodeWindows1252(const QByteArray &bytes);

// "my_song-title.txt" -> "My Song Title".
QString titleFromFileName(const QString &fileName);

// A section header in any common spelling, as Lumen's canonical label:
// "V1:", "[verse 1]", "VERSE 1" -> "Verse 1"; "c", "Refrain" -> "Chorus";
// "PC", "Pre-Chorus" -> "Pre-chorus"; "B" -> "Bridge"; "End", "Outro" ->
// "Ending". Returns an empty string if the line is not a header.
QString sectionLabelFromHeader(const QString &line);

// The play order with the chorus sung after every verse: a verse (or the
// pre-chorus right after it) not followed by a chorus gets one inserted,
// the latest chorus before it in the order (the song's first chorus for
// verses before any). Parts of one verse ("Verse 1a", "Verse 1b") count as
// one verse. Unchanged for songs without a chorus; running it again changes
// nothing. V1 C V2 V3 -> V1 C V2 C V3 C.
QStringList chorusAfterEveryVerse(const QStringList &order);

// Lyrics where a blank line inside a section starts a new slide (the slide
// editor's rule, and EasyWorship's): turns those blank lines into the
// explicit slide breaks ("---") plain-text import understands. A blank line
// before a section header still ends the section.
QString slideBreaksFromBlankLines(const QString &text);

// The text of a word-processor document, one paragraph per line: Word
// (.docx) or OpenDocument (.odt). Errors for anything else.
Result<QString> textFromDocument(const QByteArray &bytes);
// The text of an RTF document (WordPad, older Word, Pages exports), one
// paragraph per line.
Result<QString> textFromRtf(const QByteArray &bytes);

// Plain-text lyrics. See songimport.cpp for the accepted layouts.
Result<ParsedSong> parseTextSong(const QString &text, const QString &fallbackTitle);

// OpenLyrics 0.8/0.9 XML (http://openlyrics.info).
Result<ParsedSong> parseOpenLyrics(const QByteArray &xml);

// Splits lines into slides of at most maxLines, as evenly as possible:
// 5 lines at 2 per slide -> 2 + 2 + 1; 6 at 4 -> 3 + 3.
std::vector<std::vector<LyricLine>> splitIntoSlides(const std::vector<LyricLine> &lines, int maxLines);

// A slide's chords as stored (Slide::chords): its lines in ChordPro form,
// one per line (lines without chords as plain text, so they stay in step),
// or empty if no line has chords.
QString slideChords(const std::vector<LyricLine> &lines);

// Text as stored in the search index: case-folded, accents and tone marks
// removed (Yoruba ẹ -> e), Hausa hooked letters plain (ɗ -> d), punctuation
// as single spaces.
QString normaliseForSearch(const QString &text);

} // namespace lumen::core::songs
