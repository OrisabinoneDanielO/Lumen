#pragma once

// Emphasis on a slide's words (scripture): a word or phrase in bold,
// underlined or in a colour, chosen by the operator while the passage shows.
// Kept as spans over the slide's plain text, never as markup, so the words
// themselves can never be read as markup:
//   [{"start": 4, "length": 5, "bold": true, "underline": true,
//     "colour": "#FFD24A"}]
// Spans are normalised: in order, not overlapping, each with some emphasis.
// The render process and the operator's frames turn them into Qt's styled
// text with emphasisMarkup, escaping the words.

#include <QColor>
#include <QJsonArray>
#include <QString>

namespace lumen::core::show {

// Applies one change to the characters [start, start + length) of a text of
// textLength characters (the range is clamped to the text):
//   "bold", "underline": on, or off if the whole range already has it;
//   "colour": that colour (off if the whole range already has it; an
//       invalid colour does nothing);
//   "clear": no emphasis in the range (length 0: in the whole text).
QJsonArray applyEmphasis(const QJsonArray &spans, int textLength, int start, int length, const QString &how,
                         const QColor &colour = {});

// The spans, normalised and clamped to a text of textLength characters
// (anything unreadable dropped).
QJsonArray normalisedEmphasis(const QJsonArray &spans, int textLength);

// Qt styled text (Text.StyledText) for the text with its emphasis: the words
// escaped (&, <, >, ", runs of spaces), line breaks as <br>, emphasis as
// <b>, <u> and <font color="#RRGGBB">. Without colours (a shadow drawn under
// the words) colour is left out. Empty spans: the text escaped the same way.
QString emphasisMarkup(const QString &text, const QJsonArray &spans, bool colours = true);

} // namespace lumen::core::show
