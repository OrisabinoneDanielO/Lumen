#pragma once

// Song words as typed in the song words dialog, read the way Lumen stores
// them: the plain-text importer's rules (parseTextSong) for the parts, and
// the library's slide split (splitLyricLines) for the slides. Fast enough to
// run as the operator types.

#include "lumen/core/songs/songimport.h"
#include "lumen/core/songs/songlibrary.h"

#include <QString>
#include <QStringList>

#include <vector>

namespace lumen::core::songs {

struct WordsSlide
{
    std::vector<LyricLine> lines;
    int firstLine = 0; // where its words are in the text
    int lastLine = 0;
    bool forced = false; // starts after a "---" break the operator typed
};

// One slide as the song plays (sections repeat, so their slides do too).
struct PlayedSlide
{
    int part = 0;    // index in SongWords::trace.parts
    int section = 0; // index in SongWords::song.sections
    int index = 0;   // the slide's place in its section
};

struct SongWords
{
    bool ok = false; // false: no lyrics yet (error says why)
    QString error;
    ParsedSong song; // as the importer reads it (empty when !ok)
    TextSongTrace trace;
    std::vector<std::vector<WordsSlide>> slides; // per section
    std::vector<PlayedSlide> played;             // in play order
    std::vector<int> firstPlayed;                // per part: its first played slide, or -1
};

// linesPerSlide: 2 or 4 (at most that many lines on a slide), or 0 (as many
// as fits says fit). fallbackTitle: used when the text names no title.
SongWords readSongWords(const QString &text, int linesPerSlide, const LinesFit &fits,
                        const QString &fallbackTitle = {});

} // namespace lumen::core::songs
