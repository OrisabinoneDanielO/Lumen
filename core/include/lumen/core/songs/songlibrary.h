#pragma once

#include <functional>

#include "lumen/core/data/database.h"
#include "lumen/core/data/removal.h"
#include "lumen/core/result.h"
#include "lumen/core/songs/songimport.h"

#include <QStringList>

#include <vector>

namespace lumen::core::songs {

struct ImportedSong
{
    QString presentationId;
    QString title;
    bool duplicate = false; // already in the library; nothing was added
};

struct ImportReport
{
    int imported = 0;
    int skipped = 0; // duplicates
    int failed = 0;
    QStringList messages;        // one line per skipped or failed file
    QStringList failures;        // the same lines by kind: could not be imported,
    QStringList duplicates;      // already in the library,
    QStringList warnings;        // and imported with something to check
    QStringList presentationIds; // songs added
    bool fromOtherProgram = false; // an OpenLP, EasyWorship or ProPresenter library or document was read

    // "18 imported, 1 skipped, 1 failed"
    QString summary() const;
};

struct SongHit
{
    QString presentationId;
    QString title;
    QString author;
    QString copyright;
    QString key;
};

// Whether these lines fit one slide (see SongLibrary::setFitCheck).
using LinesFit = std::function<bool(const QStringList &lines)>;

// A block of lines into slides: at most linesPerSlide each, shared evenly;
// 0: as many as fit (by fits; without one, 4), shared evenly when the even
// split fits too. SongLibrary::split with its own settings.
std::vector<std::vector<LyricLine>> splitLyricLines(const std::vector<LyricLine> &lines, int linesPerSlide,
                                                    const LinesFit &fits);

// The songs in the library: importing, the search index and searching.
class SongLibrary
{
public:
    // linesPerSlide: the auto-split limit (2 by default, for readability at
    // the back of the room).
    explicit SongLibrary(data::Database &db, int linesPerSlide = 2);

    // 0: as many lines as fit the screen at a comfortable size (the fit
    // check below says what fits), shared evenly between the slides.
    int linesPerSlide() const { return m_linesPerSlide; }
    void setLinesPerSlide(int lines) { m_linesPerSlide = qMax(0, lines); }
    // Whether these lines fit one slide (the song theme's text at a size the
    // back of the room can read); without one, "fit" means 4 lines.
    using FitCheck = LinesFit;
    const FitCheck &fitCheck() const { return m_fits; }
    void setFitCheck(FitCheck check) { m_fits = std::move(check); }
    // A block of lines into slides, by the setting above.
    std::vector<std::vector<LyricLine>> split(const std::vector<LyricLine> &lines) const;

    // LibreOffice (soffice), to read old Word .doc files by converting them;
    // without it they are refused with how to save them as .docx.
    void setOfficeConverter(const QString &soffice) { m_soffice = soffice; }

    // Reads a .txt or OpenLyrics .xml file.
    Result<ParsedSong> parseFile(const QString &path) const;
    // The same, for files that can hold several songs (ZionWorx CSV, VideoPsalm
    // JSON); the others give one.
    Result<std::vector<ParsedSong>> parseFileAll(const QString &path) const;

    // Stores a song: groups, slides split by line count, text elements, the
    // default arrangement and its search entry, all or nothing. A song with
    // the same title and first line (or the same title and words) as one in the
    // library is not added again.
    Result<ImportedSong> add(const ParsedSong &song, const QString &libraryId = {});

    // The song with this one's title and first line (the duplicate rule), or
    // an empty id.
    Result<QString> find(const ParsedSong &song) const;
    // Every line of a song's lyrics, in group and slide order.
    Result<QStringList> lyricLines(const QString &presentationId) const;
    // New lyrics for a song already stored: its groups and slides are made
    // again and its default play order follows the new lyrics; the song
    // keeps its id, title, details and the plans it is in.
    Status replaceLyrics(const QString &presentationId, const ParsedSong &song);

    // Removes a song with its words, arrangements and search entry, and the
    // items of saved plans that use it; returns how many those were. With
    // `undo`, what is removed is recorded there (data::restoreRemoved puts
    // it back). Songs paired with it keep the pairing for then; usage
    // already recorded stays.
    Result<int> remove(const QString &presentationId, data::RemovedRows *undo = nullptr);

    // Collections ("Christmas", "Communion", "Youth"): names a church gives
    // groups of songs; a song can be in several. Kept in the song's details.
    Result<QStringList> collections() const;                       // every name, sorted
    Result<QStringList> collectionMembers(const QString &name) const; // song ids
    Result<QStringList> collectionsOf(const QString &presentationId) const;
    Status setInCollection(const QString &presentationId, const QString &name, bool in);

    // Find and replace in every song's words (not titles or credits), as
    // the audience sees them; chords stay where they are.
    struct LyricMatch
    {
        QString presentationId;
        QString title;
        int count = 0;  // places in the song
        QString sample; // the first line it is in
    };
    struct FindOptions
    {
        bool matchCase = false;
        bool wholeWords = false;
    };
    Result<std::vector<LyricMatch>> findInLyrics(const QString &text, FindOptions options) const;
    // In the songs given; returns how many places changed.
    Result<int> replaceInLyrics(const QStringList &presentationIds, const QString &text, const QString &with,
                                FindOptions options);

    // Imports files and folders (folders: every .txt and .xml inside).
    ImportReport importFiles(const QStringList &paths);

    // Songs whose title, author, CCLI number or lyrics contain words starting
    // with every word of the query, ignoring case and accents. Title matches
    // first. An empty query lists every song by title.
    Result<std::vector<SongHit>> search(const QString &query, int limit = 500) const;

    // Rebuilds one song's search entry (after edits made elsewhere).
    Status reindex(const QString &presentationId);
    // Adds search entries for songs that have none (e.g. after upgrading).
    Status indexMissing();

    // Once, for libraries from before the rule (main.cpp keeps the
    // "songs/chorusAfterVerse" setting): every song whose default play order
    // is still its groups as written, each once, plays the chorus after every
    // verse (chorusAfterEveryVerse). Orders set by hand are left alone.
    // Returns how many songs changed.
    Result<int> chorusAfterEveryVerseInDefaultOrders();

    // The library new songs go into: the first one, or a new "Main library".
    Result<QString> defaultLibraryId();

private:
    Result<std::vector<ParsedSong>> parseOneFile(const QString &path, const QByteArray &bytes, const QByteArray &head,
                                                 const QString &suffix) const;
    // Groups, slides and the default play order for a stored song.
    Status storeSections(const QString &presentationId, const ParsedSong &song);
    data::Database &m_db;
    int m_linesPerSlide;
    FitCheck m_fits;
    QString m_soffice;
};

} // namespace lumen::core::songs
