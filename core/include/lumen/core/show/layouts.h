#pragma once

// Text slides laid out as composed content (positioned elements, see
// scene.h): scripture in two translations side by side, and songs in two
// languages. Laid out on a canvas: 1920 x 1080 by default, or the shape of
// the real output (height 1080, e.g. 1350 x 1080 for a 5:4 screen), so the
// render process can lay a slide out again for a screen that is not 16:9
// and use all of it (see reflowComposed).
//
// The first element carries how it was made, {"layout": {"kind":
// "sideBySide" | "twoLanguage", "style": TextStyle JSON, "texts": [...]}},
// so it can be laid out again.

#include "lumen/core/show/textstyle.h"

#include <QJsonArray>
#include <QSizeF>
#include <QString>

#include <optional>

namespace lumen::core::show {

// Smallest size of a side by side slide's copyright lines (1080p pixels):
// readable from the back of the room.
inline constexpr int minimumCreditSize = 22;

// Two translations side by side: a column each, and under each passage its
// own reference and its own copyright line (none if empty), placed as one
// block where the theme puts a slide's text. Elements: left text, right
// text, left reference, right reference, then the left and right credits
// (each only if any).
QJsonArray sideBySideLayout(const TextStyle &style, const QString &left, const QString &leftReference,
                              const QString &leftCredit, const QString &right, const QString &rightReference,
                              const QString &rightCredit, const QSizeF &canvas = referenceSize);

// A song in two languages: the first language's lines, the second's under
// them (smaller, in the theme's footer colour), and the credit line.
QJsonArray twoLanguageLayout(const TextStyle &style, const QString &first, const QString &second,
                               const QString &footer, const QSizeF &canvas = referenceSize);

// The canvas (height 1080) with the shape of an output of the given size.
QSizeF canvasFor(const QSizeF &output);

// Composed elements laid out again on canvas if they say how they were made
// (see above); otherwise nothing (editor slides keep their design).
std::optional<QJsonArray> reflowComposed(const QJsonArray &elements, const QSizeF &canvas);

} // namespace lumen::core::show
