#pragma once

#include "lumen/core/result.h"

#include <QByteArray>
#include <QString>

#include <vector>

namespace lumen::app::planimport {

// A service order made elsewhere, read offline: an OpenLP service file
// (.osz, a zip holding service_data.osj; or the .osj itself), or a list
// (.txt, .csv; one item per line, or a Planning Center plan exported as CSV
// with a header row naming its columns). The entries are matched against
// the library when the plan is made (OperatorController::importPlan).
struct Entry
{
    enum class Kind {
        Line,      // from a plain list: a song title, a scripture reference, or a label
        Item,      // no stated kind (Planning Center's "Item"): a song or scripture if found, else a header (not reported)
        Song,      // said to be a song: matched by title, else reported
        Scripture, // a reference ("John 3:16-18")
        Header,    // a section label ("Worship")
        Other,     // something not brought in (a video, custom slides): a header with a note
    };
    Kind kind = Kind::Line;
    QString text;
    QString notes;
    int seconds = 0; // planned length, if the file has one
};

struct Read
{
    QString name; // the plan's name (from the file name)
    std::vector<Entry> entries;
};

// Reads a file by its extension (.osz, .osj, else a list).
core::Result<Read> readFile(const QString &path);
// OpenLP's service_data.osj (a JSON list of service items).
core::Result<std::vector<Entry>> parseOpenLp(const QByteArray &json);
// A list, one item per line. csv: fields split as CSV; a first row naming
// a "Title" column (Planning Center) picks the title, type, length and notes
// columns. Lines starting with "#" are headers; "Note:" adds notes to the
// item above.
std::vector<Entry> parseList(const QString &text, bool csv);

} // namespace lumen::app::planimport
