#include "lumen/core/show/textstyle.h"

#include <QFontDatabase>
#include <QGuiApplication>
#include <QFontMetricsF>
#include <QRegularExpression>
#include <QTextLayout>

#include <cmath>

namespace lumen::core::show {

QJsonObject TextStyle::toJson() const
{
    QJsonObject json{{"font", font},
            {"weight", weight},
            {"maxSize", maxSize},
            {"minSize", minSize},
            {"colour", colour.name(QColor::HexArgb)},
            {"align", align},
            {"valign", valign},
            {"lineHeight", lineHeight},
            {"outline", outline},
            {"outlineColour", outlineColour.name(QColor::HexArgb)},
            {"shadow", shadow},
            {"safeArea", QJsonObject{{"x", safeArea.x()}, {"y", safeArea.y()},
                                     {"w", safeArea.width()}, {"h", safeArea.height()}}},
            {"footerPosition", footerPosition},
            {"footerSize", footerSize},
            {"footerColour", footerColour.name(QColor::HexArgb)}};
    if (italic)
        json.insert("italic", true);
    const TextStyle defaults;
    if (shadowDistance != defaults.shadowDistance)
        json.insert("shadowDistance", shadowDistance);
    if (shadowBlur != defaults.shadowBlur)
        json.insert("shadowBlur", shadowBlur);
    if (shadowOpacity != defaults.shadowOpacity)
        json.insert("shadowOpacity", shadowOpacity);
    if (shadowAngle != defaults.shadowAngle)
        json.insert("shadowAngle", shadowAngle);
    if (outlineOpacity != defaults.outlineOpacity)
        json.insert("outlineOpacity", outlineOpacity);
    if (footerFollowsText)
        json.insert("footerFollowsText", true);
    if (uppercase)
        json.insert("uppercase", true);
    if (scripture)
        json.insert("scripture", true);
    if (secondUppercase)
        json.insert("secondUppercase", true);
    if (secondLineHeight > 0)
        json.insert("secondLineHeight", secondLineHeight);
    if (readable != QLatin1String("help"))
        json.insert("readable", readable);
    if (lineBox)
        json.insert("lineBox", true);
    if (lineBoxColour != defaults.lineBoxColour)
        json.insert("lineBoxColour", lineBoxColour.name(QColor::HexArgb));
    if (lineBoxOpacity != defaults.lineBoxOpacity)
        json.insert("lineBoxOpacity", lineBoxOpacity);
    if (backdropDim != defaults.backdropDim)
        json.insert("backdropDim", backdropDim);
    if (backdropBlur)
        json.insert("backdropBlur", true);
    return json;
}

TextStyle TextStyle::fromJson(const QJsonObject &json)
{
    TextStyle s;
    auto colour = [&json](const char *key, const QColor &fallback) {
        const QColor c = QColor::fromString(json.value(QLatin1String(key)).toString());
        return c.isValid() ? c : fallback;
    };
    s.font = json.value("font").toString(s.font);
    s.weight = json.value("weight").toInt(s.weight);
    s.maxSize = qMax(8, json.value("maxSize").toInt(s.maxSize));
    s.minSize = qBound(8, json.value("minSize").toInt(s.minSize), s.maxSize);
    s.colour = colour("colour", s.colour);
    s.align = json.value("align").toString(s.align);
    s.valign = json.value("valign").toString(s.valign);
    s.lineHeight = json.value("lineHeight").toDouble(s.lineHeight);
    s.outline = json.value("outline").toInt(s.outline);
    s.outlineColour = colour("outlineColour", s.outlineColour);
    s.shadow = json.value("shadow").toBool(s.shadow);
    const auto number = [&json](const char *key, double fallback, double low, double high) {
        return qBound(low, json.value(QLatin1String(key)).toDouble(fallback), high);
    };
    s.shadowDistance = number("shadowDistance", s.shadowDistance, 0.0, 40.0);
    s.shadowBlur = number("shadowBlur", s.shadowBlur, 0.0, 40.0);
    s.shadowOpacity = number("shadowOpacity", s.shadowOpacity, 0.0, 1.0);
    s.shadowAngle = number("shadowAngle", s.shadowAngle, -360.0, 360.0);
    s.outlineOpacity = number("outlineOpacity", s.outlineOpacity, 0.0, 1.0);
    if (json.contains("safeArea")) {
        const QJsonObject a = json.value("safeArea").toObject();
        const QRectF area(a.value("x").toDouble(), a.value("y").toDouble(), a.value("w").toDouble(),
                          a.value("h").toDouble());
        if (area.width() > 0.1 && area.height() > 0.1 && QRectF(0, 0, 1, 1).contains(area))
            s.safeArea = area;
    }
    s.footerPosition = json.value("footerPosition").toString(s.footerPosition);
    s.footerSize = qMax(8, json.value("footerSize").toInt(s.footerSize));
    s.footerColour = colour("footerColour", s.footerColour);
    s.italic = json.value("italic").toBool(false);
    s.footerFollowsText = json.value("footerFollowsText").toBool(false);
    s.uppercase = json.value("uppercase").toBool(false);
    s.scripture = json.value("scripture").toBool(false);
    s.secondUppercase = json.value("secondUppercase").toBool(false);
    if (const double h = json.value("secondLineHeight").toDouble(0.0); h >= 0.8 && h <= 2.5)
        s.secondLineHeight = h;
    if (const QString r = json.value("readable").toString(); r == QLatin1String("off") || r == QLatin1String("auto"))
        s.readable = r;
    s.lineBox = json.value("lineBox").toBool(false);
    s.lineBoxColour = colour("lineBoxColour", s.lineBoxColour);
    s.lineBoxOpacity = number("lineBoxOpacity", s.lineBoxOpacity, 0.0, 1.0);
    s.backdropDim = number("backdropDim", s.backdropDim, 0.0, 0.8);
    s.backdropBlur = json.value("backdropBlur").toBool(false);
    return s;
}

namespace {

// Fonts and text layout need a GUI application (not, e.g., a console tool).
bool canUseFonts()
{
    return qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr;
}

} // namespace

QStringList registerOutputFonts()
{
    if (!canUseFonts())
        return {};
    static const QStringList families = [] {
        QStringList out;
        for (const char *file : {"NotoSans-Regular", "NotoSans-Bold", "NotoSerif-Regular", "NotoSerif-Bold",
                                 "NotoSansDevanagari-Regular", "NotoSansDevanagari-Bold", "NotoSansMalayalam-Regular",
                                 "NotoSansMalayalam-Bold"}) {
            const int id = QFontDatabase::addApplicationFont(QStringLiteral(":/lumen/fonts/%1.ttf").arg(QLatin1String(file)));
            if (id >= 0) {
                for (const QString &family : QFontDatabase::applicationFontFamilies(id)) {
                    if (!out.contains(family))
                        out << family;
                }
            }
        }
        // Hindi and Malayalam Bibles: letters Noto Sans and Serif lack come
        // from these, never from whatever the system has, so text is
        // measured with the same glyphs it is drawn with.
        const QStringList scripts{QStringLiteral("Noto Sans Devanagari"), QStringLiteral("Noto Sans Malayalam")};
        for (const QString &family : {QStringLiteral("Noto Sans"), QStringLiteral("Noto Serif")})
            QFont::insertSubstitutions(family, scripts);
        return out;
    }();
    return families;
}

TextAreas textAreas(const TextStyle &style, const QSizeF &output, bool hasFooter)
{
    const double scale = output.height() / referenceHeight;
    const QRectF safe(style.safeArea.x() * output.width(), style.safeArea.y() * output.height(),
                      style.safeArea.width() * output.width(), style.safeArea.height() * output.height());
    TextAreas areas{safe, {}};
    if (!hasFooter || style.footerPosition == QLatin1String("none"))
        return areas;
    const double footerHeight = std::ceil(style.footerSize * 1.6 * scale);
    const double gap = std::ceil(style.footerSize * 0.5 * scale);
    if (style.footerPosition == QLatin1String("above")) {
        areas.footer = QRectF(safe.left(), safe.top(), safe.width(), footerHeight);
        areas.body = QRectF(safe.left(), safe.top() + footerHeight + gap, safe.width(),
                            safe.height() - footerHeight - gap);
    } else {
        areas.footer = QRectF(safe.left(), safe.bottom() - footerHeight, safe.width(), footerHeight);
        areas.body = QRectF(safe.left(), safe.top(), safe.width(), safe.height() - footerHeight - gap);
    }
    return areas;
}

namespace {

QFont styleFont(const TextStyle &style, int pixelSize)
{
    registerOutputFonts();
    // A font this PC lacks falls back to Noto Sans, as the output draws it.
    const bool installed = style.font.isEmpty() ? false
                                                : QFontDatabase::families().contains(style.font, Qt::CaseInsensitive);
    QFont font(installed ? style.font : QStringLiteral("Noto Sans"));
    font.setPixelSize(pixelSize);
    // Scripture is measured as it is drawn over a picture: at least semibold.
    const int weight = style.scripture && style.readable != QLatin1String("off") ? qMax(style.weight, 600) : style.weight;
    font.setWeight(QFont::Weight(qBound(100, weight, 900)));
    font.setItalic(style.italic);
    font.setCapitalization(style.uppercase ? QFont::AllUppercase : QFont::MixedCase);
    return font;
}

// Height the text takes when wrapped to width at the given size, with the
// style's line spacing (as Qt Quick's proportional lineHeight applies it).
double wrappedHeight(const QString &text, const QFont &font, double width, double lineHeight)
{
    const QFontMetricsF metrics(font);
    double height = 0;
    for (const QString &paragraph : text.split(u'\n')) {
        QTextLayout layout(paragraph.isEmpty() ? QStringLiteral(" ") : paragraph, font);
        QTextOption option;
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(option);
        layout.beginLayout();
        int lines = 0;
        double widest = 0;
        while (true) {
            QTextLine line = layout.createLine();
            if (!line.isValid())
                break;
            line.setLineWidth(width);
            widest = qMax(widest, line.naturalTextWidth());
            ++lines;
        }
        layout.endLayout();
        if (widest > width + 0.5)
            return 1e9; // a word wider than the box
        height += lines * metrics.height() * lineHeight;
    }
    return height;
}

bool fitsAt(const QString &text, const TextStyle &style, const QRectF &body, int size)
{
    // Leave a little room for the outline and differences between renderers.
    const QFont font = styleFont(style, size);
    const double slack = 0.97;
    return wrappedHeight(text, font, body.width() * slack - 2.0 * style.outline, style.lineHeight)
           <= body.height() * slack;
}

} // namespace

double textHeight(const QString &text, const TextStyle &style, int pixelSize, double width)
{
    if (!canUseFonts())
        return pixelSize * style.lineHeight * qMax<qsizetype>(1, text.count(u'\n') + 1);
    return wrappedHeight(text, styleFont(style, pixelSize), width, style.lineHeight);
}

Fit fitText(const QString &text, const TextStyle &style, bool hasFooter)
{
    return fitText(text, style, hasFooter, referenceSize);
}

Fit fitText(const QString &text, const TextStyle &style, bool hasFooter, const QSizeF &output)
{
    if (!canUseFonts())
        return {style.maxSize, true}; // cannot measure; the renderer still shrinks to fit
    const QRectF body = textAreas(style, output, hasFooter).body;
    if (fitsAt(text, style, body, style.maxSize))
        return {style.maxSize, true};
    if (!fitsAt(text, style, body, style.minSize))
        return {style.minSize, false};
    int low = style.minSize;   // fits
    int high = style.maxSize;  // does not
    while (high - low > 1) {
        const int mid = (low + high) / 2;
        (fitsAt(text, style, body, mid) ? low : high) = mid;
    }
    return {low, true};
}

QStringList splitToFit(const QString &text, const TextStyle &style, bool hasFooter, int maxParts)
{
    if (fitText(text, style, hasFooter).fits || maxParts <= 1)
        return {text};

    // Candidate break points, best first: sentence ends, then clauses, then
    // any space. Choose the one nearest the middle.
    static const QRegularExpression sentence(QStringLiteral(R"([.!?;:]["”’)]*\s)"));
    static const QRegularExpression clause(QStringLiteral(R"([,–—]\s)"));
    static const QRegularExpression space(QStringLiteral(R"(\s)"));
    const qsizetype middle = text.size() / 2;
    for (const QRegularExpression *pattern : {&sentence, &clause, &space}) {
        qsizetype best = -1;
        for (auto it = pattern->globalMatch(text); it.hasNext();) {
            const qsizetype at = it.next().capturedEnd();
            if (at <= 0 || at >= text.size())
                continue;
            if (best < 0 || std::abs(at - middle) < std::abs(best - middle))
                best = at;
        }
        // Avoid very lopsided parts.
        if (best > text.size() / 5 && best < text.size() * 4 / 5) {
            const int half = qMax(1, maxParts / 2);
            return splitToFit(text.left(best).trimmed(), style, hasFooter, half)
                   + splitToFit(text.mid(best).trimmed(), style, hasFooter, maxParts - half);
        }
    }
    return {text};
}

QStringList packIntoBand(const QString &text, const TextStyle &style)
{
    QStringList lines;
    for (const QString &line : text.split(u'\n')) {
        if (!line.trimmed().isEmpty())
            lines << line.trimmed();
    }
    QStringList parts;
    QString current;
    const auto flush = [&] {
        if (!current.isEmpty())
            parts << current;
        current.clear();
    };
    for (const QString &line : lines) {
        const QString joined = current.isEmpty() ? line : current + u'\n' + line;
        if (fitText(joined, style, false).fits) {
            current = joined;
            continue;
        }
        flush();
        if (fitText(line, style, false).fits) {
            current = line;
            continue;
        }
        const QStringList pieces = splitToFit(line, style, false, 8);
        for (int i = 0; i < pieces.size(); ++i) {
            if (i + 1 < pieces.size())
                parts << pieces.at(i);
            else
                current = pieces.at(i); // the next line may join the last piece
        }
    }
    flush();
    return parts;
}

} // namespace lumen::core::show
