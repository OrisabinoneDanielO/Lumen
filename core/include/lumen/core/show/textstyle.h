#pragma once

// How a theme draws text on the audience output, and fitting text into it.
// Sizes are in pixels on a 1920x1080 output and scale with the real output.

#include <QColor>
#include <QJsonObject>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>

namespace lumen::core::show {

inline constexpr double referenceHeight = 1080.0;
inline const QSizeF referenceSize{1920.0, 1080.0};

struct TextStyle
{
    QString font = QStringLiteral("Noto Sans");
    int weight = 600;       // CSS-style: 400 regular, 600 semibold, 700 bold
    int maxSize = 72;       // largest text size
    int minSize = 40;       // never smaller; longer text is split across slides
    QColor colour = Qt::white;
    QString align = QStringLiteral("center");   // left | center | right
    QString valign = QStringLiteral("middle");  // top | middle | bottom
    double lineHeight = 1.2;
    int outline = 0;        // outline width in pixels (0: none)
    QColor outlineColour = Qt::black;
    bool shadow = true;
    // The shadow: how far it falls and how soft it is (pixels at 1080p), how
    // dark (0 to 1) and which way (degrees clockwise from the right; 45 is
    // down and right). The outline's opacity, 0 to 1. In JSON only when not
    // the default.
    double shadowDistance = 4.0;
    double shadowBlur = 3.0;
    double shadowOpacity = 0.75;
    double shadowAngle = 45.0;
    double outlineOpacity = 1.0;
    // Keep the words readable over pictures and video: "off" (the colours as
    // chosen), "help" (adds a soft band behind the words when they would be
    // hard to read) or "auto" (also picks light or dark words). In JSON only
    // when not "help".
    QString readable = QStringLiteral("help");
    // Ready-made looks over pictures and video (in JSON only when not the
    // default): a dark box behind each line of text; the picture darkened
    // behind the words (0 to 0.8, a soft-edged scrim over the words only);
    // and that part of the picture blurred (dimmed where the renderer has no
    // shader effects).
    bool lineBox = false;
    QColor lineBoxColour = Qt::black;
    double lineBoxOpacity = 0.8; // dark enough to read over a white sky (the user, 2026-12-25)
    double backdropDim = 0.0;
    bool backdropBlur = false;
    QRectF safeArea{0.05, 0.05, 0.9, 0.9}; // fractions of the output

    QString footerPosition = QStringLiteral("below"); // below | above | none
    int footerSize = 28;
    QColor footerColour{0xF2, 0xC3, 0x8B};
    bool italic = false;    // a song's own look may set it (in JSON only when true)
    // The footer sits just under (or over) the words, the two centred
    // together, instead of at the edge of the safe area (in JSON only when true).
    bool footerFollowsText = false;
    // The words in capitals (ALL CAPS), drawn and fitted that way; the text
    // itself is kept as typed (in JSON only when true).
    bool uppercase = false;
    // The second language line of a two-language song (bilingual slides):
    // ALL CAPS on or off, and its own line spacing (0: the same as the
    // words). In JSON only when not the default.
    bool secondUppercase = false;
    double secondLineHeight = 0.0;
    // Set by scriptureStyle, never stored in a theme: long reading text. It is
    // measured (and drawn over a picture or video) at least semibold unless
    // readable is "off", and gets the stronger help over a video (in JSON,
    // "scripture", only when true).
    bool scripture = false;

    QJsonObject toJson() const;
    static TextStyle fromJson(const QJsonObject &json); // missing fields keep defaults
    bool operator==(const TextStyle &) const = default;
};

// The output's bundled fonts (Noto Sans, Noto Serif: SIL OFL 1.1, wide Latin
// coverage including Yoruba, Igbo and Hausa; Noto Sans Devanagari and
// Malayalam stand in for letters they lack). Registers them with Qt once;
// returns their family names.
QStringList registerOutputFonts();

// Where a style puts body text and its footer on an output of the given size.
struct TextAreas
{
    QRectF body;
    QRectF footer; // empty if the footer is off or there is no footer text
};
TextAreas textAreas(const TextStyle &style, const QSizeF &output, bool hasFooter);

// The largest size from maxSize down to minSize at which text fits the body
// area of a 1920x1080 output. fits is false if it does not fit even at
// minSize (then the caller should split the text across slides).
struct Fit
{
    int pixelSize = 0;
    bool fits = false;
};
Fit fitText(const QString &text, const TextStyle &style, bool hasFooter);
// The same on an output of another shape (in 1080p-height pixels, e.g.
// 1350 x 1080 for a 5:4 screen).
Fit fitText(const QString &text, const TextStyle &style, bool hasFooter, const QSizeF &output);

// Height (1080p pixels) the text takes at pixelSize, wrapped to width, with
// the style's font and line spacing; as the output measures it.
double textHeight(const QString &text, const TextStyle &style, int pixelSize, double width);

// Splits text that does not fit into parts that do, at sentence, then clause,
// then word boundaries. Returns the text unchanged (one part) if it fits.
QStringList splitToFit(const QString &text, const TextStyle &style, bool hasFooter, int maxParts = 6);

// For a lower third (the stream, 2026-12-14): packs the text into parts that
// each fit the style's body area (the band) at its maxSize: whole lyric lines
// (split at newlines) are grouped while they fit, and a line that does not fit
// alone is split with splitToFit. Empty text gives no parts.
QStringList packIntoBand(const QString &text, const TextStyle &style);

} // namespace lumen::core::show
