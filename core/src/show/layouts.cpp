#include "lumen/core/show/layouts.h"

#include <QJsonObject>

#include <algorithm>
#include <cmath>

namespace lumen::core::show {

namespace {

QString colourName(const QColor &c)
{
    return c.name(c.alpha() == 255 ? QColor::HexRgb : QColor::HexArgb);
}

QJsonArray frameOf(const QRectF &r)
{
    return QJsonArray{std::round(r.x()), std::round(r.y()), std::round(r.width()), std::round(r.height())};
}

// The theme's shadow and outline settings that are not the default, so the
// generated words are drawn as the theme's own would be.
void addEdges(QJsonObject &element, const TextStyle &style)
{
    const QJsonObject theme = style.toJson();
    for (const char *key : {"shadowDistance", "shadowBlur", "shadowOpacity", "shadowAngle", "outlineOpacity"}) {
        if (theme.contains(QLatin1String(key)))
            element.insert(QLatin1String(key), theme.value(QLatin1String(key)));
    }
}

// The layout record on the first element (see layouts.h).
void remember(QJsonArray &elements, const QString &kind, const TextStyle &style, const QStringList &texts)
{
    if (elements.isEmpty())
        return;
    QJsonObject first = elements.first().toObject();
    first.insert(QStringLiteral("layout"), QJsonObject{{"kind", kind},
                                                      {"style", style.toJson()},
                                                      {"texts", QJsonArray::fromStringList(texts)}});
    elements.replace(0, first);
}

} // namespace

QJsonArray sideBySideLayout(const TextStyle &style, const QString &left, const QString &leftReference,
                              const QString &leftCredit, const QString &right, const QString &rightReference,
                              const QString &rightCredit, const QSizeF &canvas)
{
    // No footer band: each column carries its reference and credit under
    // its passage, and the whole block sits where the theme puts a slide's
    // text (centred, top or bottom), like a normal scripture slide.
    TextStyle plain = style;
    plain.footerPosition = QStringLiteral("none");
    const auto areas = textAreas(plain, canvas, false);
    const bool above = style.footerPosition == QLatin1String("above");
    const bool credits = !leftCredit.isEmpty() || !rightCredit.isEmpty();
    const double gap = 64;
    const double column = (areas.body.width() - gap) / 2;
    const double referenceHeight = std::ceil(style.footerSize * 1.5);
    // Copyright lines readable from a distance: never below
    // minimumCreditSize, with room for as many lines as the longer needs
    // (at least two).
    const int creditSize = qMax(minimumCreditSize, style.footerSize * 4 / 5);
    TextStyle creditMeasure = plain;
    creditMeasure.weight = 400;
    creditMeasure.lineHeight = 1.0;
    creditMeasure.outline = 0;
    const double creditWrap = column * 0.97 - 2.0 * style.outline;
    const double creditLines = credits ? std::max({textHeight(leftCredit, creditMeasure, creditSize, creditWrap),
                                                   textHeight(rightCredit, creditMeasure, creditSize, creditWrap),
                                                   textHeight(QStringLiteral("A\nA"), creditMeasure, creditSize, creditWrap)})
                                       : 0;
    const double creditHeight = credits ? std::ceil(creditLines * 1.05) + 4 : 0;
    const double referenceGap = std::ceil(style.footerSize * 0.4);
    const double captions = referenceHeight + creditHeight; // reference, then credit, per column

    // One size for both columns: the largest at which each fits beside the
    // other (with room for its captions).
    TextStyle columnStyle = plain;
    columnStyle.safeArea = QRectF(areas.body.left() / canvas.width(), areas.body.top() / canvas.height(),
                                  column / canvas.width(),
                                  (areas.body.height() - captions - referenceGap) / canvas.height());
    // A passage that does not fit at the smallest size (a fixed number of
    // verses per slide) is drawn smaller rather than over the screen's edge:
    // the columns are not shrunk again by the renderer.
    Fit fitLeft = fitText(left, columnStyle, false, canvas);
    Fit fitRight = fitText(right, columnStyle, false, canvas);
    if (!fitLeft.fits || !fitRight.fits) {
        columnStyle.minSize = qMin(columnStyle.minSize, 24);
        fitLeft = fitText(left, columnStyle, false, canvas);
        fitRight = fitText(right, columnStyle, false, canvas);
    }
    const int size = qMin(fitLeft.pixelSize, fitRight.pixelSize);
    const double wrapWidth = column * 0.97 - 2.0 * style.outline;
    const double textHeightNeeded = std::min(areas.body.height() - captions - referenceGap,
                                             std::ceil(std::max(textHeight(left, style, size, wrapWidth),
                                                                textHeight(right, style, size, wrapWidth)))
                                                 + 4);
    const double block = textHeightNeeded + referenceGap + captions;
    const double top = style.valign == QLatin1String("top")      ? areas.body.top()
                       : style.valign == QLatin1String("bottom") ? areas.body.bottom() - block
                                                                 : areas.body.top() + (areas.body.height() - block) / 2;
    // Captions under the passages (or, reference above, over them).
    const double textTop = above ? top + captions + referenceGap : top;
    const double referenceTop = above ? top : top + textHeightNeeded + referenceGap;
    const double creditTop = referenceTop + referenceHeight;
    const auto columnAt = [&](int i) { return areas.body.left() + i * (column + gap); };

    QJsonObject textStyle{{"font", style.font},
                                {"size", size},
                                {"bold", style.weight >= 600},
                                {"colour", colourName(style.colour)},
                                {"align", style.align},
                                {"valign", "top"}, // both columns start on the same line
                                {"shadow", style.shadow},
                                {"outline", style.outline},
                                {"outlineColour", colourName(style.outlineColour)},
                                {"lineHeight", style.lineHeight},
                                {"fit", false}};
    addEdges(textStyle, style);
    QJsonObject referenceStyle = textStyle;
    if (style.scripture)
        textStyle.insert("scripture", true); // the passages, not their captions
    referenceStyle.insert("size", style.footerSize);
    referenceStyle.insert("colour", colourName(style.footerColour));
    referenceStyle.insert("bold", true);
    referenceStyle.insert("lineHeight", 1.0);
    referenceStyle.insert("fit", true);
    referenceStyle.insert("minSize", qMin(style.footerSize, minimumCreditSize));
    QJsonObject creditStyle = referenceStyle;
    creditStyle.insert("size", creditSize);
    creditStyle.insert("minSize", minimumCreditSize);
    creditStyle.insert("bold", false);

    QJsonArray elements;
    for (const auto &[i, text] : {std::pair(0, left), std::pair(1, right)})
        elements.append(QJsonObject{{"type", "text"},
                                    {"frame", frameOf(QRectF(columnAt(i), textTop, column, textHeightNeeded))},
                                    {"style", textStyle},
                                    {"text", text}});
    for (const auto &[i, reference] : {std::pair(0, leftReference), std::pair(1, rightReference)})
        elements.append(QJsonObject{{"type", "text"},
                                    {"frame", frameOf(QRectF(columnAt(i), referenceTop, column, referenceHeight))},
                                    {"style", referenceStyle},
                                    {"text", reference}});
    for (const auto &[i, credit] : {std::pair(0, leftCredit), std::pair(1, rightCredit)}) {
        if (credit.isEmpty())
            continue;
        elements.append(QJsonObject{{"type", "text"},
                                    {"frame", frameOf(QRectF(columnAt(i), creditTop, column, creditHeight))},
                                    {"style", creditStyle},
                                    {"text", credit},
                                    {"column", i}});
    }
    remember(elements, QStringLiteral("sideBySide"), style,
             {left, leftReference, leftCredit, right, rightReference, rightCredit});
    return elements;
}

QJsonArray twoLanguageLayout(const TextStyle &style, const QString &first, const QString &second,
                               const QString &footer, const QSizeF &canvas)
{
    const auto areas = textAreas(style, canvas, !footer.isEmpty());
    // One size for the pair: the largest at which the first language and the
    // second (at 3/4 of it) both fit, one under the other.
    const double gap = 36;
    const QRectF body = areas.body;
    const bool both = !second.trimmed().isEmpty();
    const double wrap = body.width() * 0.97 - 2.0 * style.outline;
    TextStyle secondMeasure = style;
    secondMeasure.uppercase = style.secondUppercase;
    if (style.secondLineHeight > 0)
        secondMeasure.lineHeight = style.secondLineHeight;
    int firstSize = qMax(8, style.minSize / 2);
    for (int size = style.maxSize; size >= qMax(8, style.minSize / 2); size -= 2) {
        const double need = textHeight(first, style, size, wrap)
                            + (both ? gap + textHeight(second, secondMeasure, size * 3 / 4, wrap) : 0);
        if (need <= body.height()) {
            firstSize = size;
            break;
        }
    }
    const int secondSize = both ? firstSize * 3 / 4 : 0;
    const double h1 = std::ceil(textHeight(first, style, firstSize, wrap)) + 4;
    const double h2 = both ? std::ceil(textHeight(second, secondMeasure, secondSize, wrap)) + 4 : 0;
    const double block = h1 + (h2 > 0 ? gap + h2 : 0);
    const double top = style.valign == QLatin1String("top")      ? body.top()
                       : style.valign == QLatin1String("bottom") ? body.bottom() - block
                                                                 : body.top() + (body.height() - block) / 2;
    QJsonObject textStyle{{"font", style.font},          {"size", firstSize},
                          {"bold", style.weight >= 600}, {"colour", colourName(style.colour)},
                          {"align", style.align},        {"valign", "top"},
                          {"shadow", style.shadow},      {"outline", style.outline},
                          {"outlineColour", colourName(style.outlineColour)},
                          {"lineHeight", style.lineHeight}, {"fit", false}};
    addEdges(textStyle, style);
    QJsonArray elements;
    elements.append(QJsonObject{{"type", "text"}, {"frame", frameOf(QRectF(body.left(), top, body.width(), h1))},
                                {"style", textStyle}, {"text", first}});
    if (h2 > 0) {
        QJsonObject secondStyle = textStyle;
        secondStyle.insert("size", secondSize);
        secondStyle.insert("colour", colourName(style.footerColour));
        secondStyle.insert("bold", false);
        if (style.secondUppercase)
            secondStyle.insert("uppercase", true);
        if (style.secondLineHeight > 0)
            secondStyle.insert("lineHeight", style.secondLineHeight);
        elements.append(QJsonObject{{"type", "text"}, {"frame", frameOf(QRectF(body.left(), top + h1 + gap, body.width(), h2))},
                                    {"style", secondStyle}, {"text", second}, {"language", 2}});
    }
    if (!footer.isEmpty() && !areas.footer.isEmpty()) {
        QJsonObject footerStyle = textStyle;
        footerStyle.insert("size", style.footerSize);
        footerStyle.insert("colour", colourName(style.footerColour));
        footerStyle.insert("bold", false);
        footerStyle.insert("lineHeight", 1.0);
        footerStyle.insert("fit", true);
        elements.append(QJsonObject{{"type", "text"}, {"frame", frameOf(areas.footer)}, {"style", footerStyle}, {"text", footer}});
    }
    remember(elements, QStringLiteral("twoLanguage"), style, {first, second, footer});
    return elements;
}

QSizeF canvasFor(const QSizeF &output)
{
    if (output.width() <= 0 || output.height() <= 0)
        return referenceSize;
    return QSizeF(std::round(referenceHeight * output.width() / output.height()), referenceHeight);
}

std::optional<QJsonArray> reflowComposed(const QJsonArray &elements, const QSizeF &canvas)
{
    if (elements.isEmpty() || canvas.width() <= 0 || canvas.height() <= 0)
        return std::nullopt;
    const QJsonObject layout = elements.first().toObject().value(QStringLiteral("layout")).toObject();
    const QString kind = layout.value(QStringLiteral("kind")).toString();
    const TextStyle style = TextStyle::fromJson(layout.value(QStringLiteral("style")).toObject());
    QStringList texts;
    for (const QJsonValue &t : layout.value(QStringLiteral("texts")).toArray())
        texts << t.toString();
    if (kind == QLatin1String("sideBySide") && texts.size() == 6)
        return sideBySideLayout(style, texts[0], texts[1], texts[2], texts[3], texts[4], texts[5], canvas);
    if (kind == QLatin1String("twoLanguage") && texts.size() == 3)
        return twoLanguageLayout(style, texts[0], texts[1], texts[2], canvas);
    return std::nullopt;
}

} // namespace lumen::core::show
