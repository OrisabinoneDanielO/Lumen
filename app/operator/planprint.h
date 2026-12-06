#pragma once

#include "servicedata.h"

#include "lumen/core/result.h"

#include <QString>
#include <QTime>

namespace lumen::app {

// The plan on paper (EasyWorship prints these): a PDF the operator prints
// from the system's viewer or keeps.
//   ServiceOrder: the items in order, with their kind, notes, key and
//                 credit, and the headers dividing the service.
//   Lyrics:       each song's words, section by section (and its order),
//                 and each scripture passage, for the musicians or a
//                 printed handout.
//   ChordCharts:  each song with its chords above the words.
enum class PrintKind { ServiceOrder, Lyrics, ChordCharts };

// The document as HTML (also what the tests check).
QString planHtml(const PlanView &plan, PrintKind kind);
// Writes it to a PDF file (A4 or US Letter, as the system's locale prefers).
core::Status writePlanPdf(const PlanView &plan, PrintKind kind, const QString &file);

// The run sheet: what happens when, for the team running the service. Each
// item in order with its number, kind, title, planned length and start time
// (from `start`, when given and the items have lengths), a song's key and
// order, and the item's notes; headers divide it.
QString runSheetText(const PlanView &plan, const QTime &start = {});
QString runSheetHtml(const PlanView &plan, const QTime &start = {});
// Writes it as "pdf" or "text" (UTF-8) to `file`.
core::Status writeRunSheet(const PlanView &plan, const QString &file, const QString &format,
                           const QTime &start = {});
// "5 min", "4:30", "1:05:00"; empty for 0.
QString lengthText(int seconds);
// "5" (minutes), "4:30", "1:05:00", "5 min" as seconds; 0 for empty, -1 if
// not a length.
int parseLength(const QString &text);

} // namespace lumen::app
