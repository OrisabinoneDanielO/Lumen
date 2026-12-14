#pragma once

// More song file formats (0.3.3): OpenSong, CCLI SongSelect (.usr and the
// .txt export), SongBeamer, ZionWorx (CSV), VideoPsalm (JSON) and Words of
// Worship. The file-format knowledge comes from the OpenLP project's
// importers (https://gitlab.com/openlp/openlp, GPL-3, openlp/plugins/songs/
// lib/importers/); the code here is written afresh in C++ for Lumen.
//
// Not read yet: SongShow Plus, PowerSong, Lyrix and SongPro.

#include "lumen/core/result.h"
#include "lumen/core/songs/songimport.h"

#include <QByteArray>
#include <QString>

#include <vector>

namespace lumen::core::songs {

enum class SongFormat { Unknown, OpenSong, CcliUsr, CcliTxt, SongBeamer, ZionWorx, VideoPsalm, WordsOfWorship };

// Which format a file is, by its extension and what it starts with. Unknown
// for plain text, OpenLyrics and anything else (those have their own readers).
SongFormat sniffSongFormat(const QByteArray &bytes, const QString &fileName);

QString songFormatName(SongFormat format);

// Reads a file of the given format: one song, or every song in a CSV or JSON
// file. A malformed file gives an error, never a crash.
Result<std::vector<ParsedSong>> parseSongFormat(SongFormat format, const QByteArray &bytes, const QString &fallbackTitle);

Result<ParsedSong> parseOpenSong(const QByteArray &xml, const QString &fallbackTitle);
Result<ParsedSong> parseCcliUsr(const QByteArray &bytes, const QString &fallbackTitle);
Result<ParsedSong> parseCcliTxt(const QByteArray &bytes, const QString &fallbackTitle);
Result<ParsedSong> parseSongBeamer(const QByteArray &bytes, const QString &fallbackTitle);
Result<std::vector<ParsedSong>> parseZionWorx(const QByteArray &bytes);
Result<std::vector<ParsedSong>> parseVideoPsalm(const QByteArray &bytes);
Result<ParsedSong> parseWordsOfWorship(const QByteArray &bytes, const QString &fallbackTitle);

// CSV text to rows of fields (quotes, doubled quotes and line breaks inside
// quotes handled). Exposed for tests.
std::vector<QStringList> parseCsv(const QString &text);

} // namespace lumen::core::songs
