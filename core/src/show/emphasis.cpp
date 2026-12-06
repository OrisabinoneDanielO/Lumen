#include "lumen/core/show/emphasis.h"

#include <QJsonObject>

#include <algorithm>
#include <vector>

namespace lumen::core::show {

namespace {

struct Mark
{
    bool bold = false;
    bool underline = false;
    QRgb colour = 0; // 0: none (colours are stored opaque)

    bool any() const { return bold || underline || colour != 0; }
    bool operator==(const Mark &) const = default;
};

std::vector<Mark> marksOf(const QJsonArray &spans, int textLength)
{
    std::vector<Mark> marks(std::size_t(std::max(0, textLength)));
    for (const QJsonValue &value : spans) {
        const QJsonObject span = value.toObject();
        const int start = span.value(QStringLiteral("start")).toInt(-1);
        const int length = span.value(QStringLiteral("length")).toInt();
        if (start < 0 || length <= 0)
            continue;
        const int end = std::min(textLength, start + length);
        const QColor colour = QColor::fromString(span.value(QStringLiteral("colour")).toString());
        for (int i = start; i < end; ++i) {
            Mark &m = marks[std::size_t(i)];
            m.bold = m.bold || span.value(QStringLiteral("bold")).toBool();
            m.underline = m.underline || span.value(QStringLiteral("underline")).toBool();
            if (colour.isValid())
                m.colour = colour.rgb() | 0xFF000000u;
        }
    }
    return marks;
}

QJsonArray spansOf(const std::vector<Mark> &marks)
{
    QJsonArray spans;
    std::size_t i = 0;
    while (i < marks.size()) {
        std::size_t j = i + 1;
        while (j < marks.size() && marks[j] == marks[i])
            ++j;
        const Mark &m = marks[i];
        if (m.any()) {
            QJsonObject span{{QStringLiteral("start"), int(i)}, {QStringLiteral("length"), int(j - i)}};
            if (m.bold)
                span.insert(QStringLiteral("bold"), true);
            if (m.underline)
                span.insert(QStringLiteral("underline"), true);
            if (m.colour != 0)
                span.insert(QStringLiteral("colour"), QColor::fromRgb(m.colour).name(QColor::HexRgb).toUpper());
            spans.append(span);
        }
        i = j;
    }
    return spans;
}

void appendEscaped(QString &out, QStringView text)
{
    bool lastWasSpace = false;
    for (const QChar c : text) {
        if (c == u'\n') {
            out += QStringLiteral("<br>");
            lastWasSpace = false;
            continue;
        }
        if (c == u' ' || c == u'\t') {
            // Styled text joins runs of spaces as HTML does: keep them.
            out += lastWasSpace ? QStringLiteral("&nbsp;") : QStringLiteral(" ");
            lastWasSpace = true;
            continue;
        }
        lastWasSpace = false;
        switch (c.unicode()) {
        case u'&': out += QStringLiteral("&amp;"); break;
        case u'<': out += QStringLiteral("&lt;"); break;
        case u'>': out += QStringLiteral("&gt;"); break;
        case u'"': out += QStringLiteral("&quot;"); break;
        default: out += c;
        }
    }
}

} // namespace

QJsonArray normalisedEmphasis(const QJsonArray &spans, int textLength)
{
    return spansOf(marksOf(spans, textLength));
}

QJsonArray applyEmphasis(const QJsonArray &spans, int textLength, int start, int length, const QString &how,
                         const QColor &colour)
{
    std::vector<Mark> marks = marksOf(spans, textLength);
    const int size = std::max(0, textLength);
    int from = std::clamp(start, 0, size);
    int to = std::clamp(start + std::max(0, length), from, size);
    if (how == QLatin1String("clear") && length <= 0) {
        from = 0;
        to = size;
    }
    if (from >= to)
        return spansOf(marks);
    const auto begin = marks.begin() + from;
    const auto end = marks.begin() + to;
    if (how == QLatin1String("bold")) {
        const bool all = std::all_of(begin, end, [](const Mark &m) { return m.bold; });
        std::for_each(begin, end, [&](Mark &m) { m.bold = !all; });
    } else if (how == QLatin1String("underline")) {
        const bool all = std::all_of(begin, end, [](const Mark &m) { return m.underline; });
        std::for_each(begin, end, [&](Mark &m) { m.underline = !all; });
    } else if (how == QLatin1String("colour")) {
        if (!colour.isValid())
            return spansOf(marks);
        const QRgb rgb = colour.rgb() | 0xFF000000u;
        const bool all = std::all_of(begin, end, [&](const Mark &m) { return m.colour == rgb; });
        std::for_each(begin, end, [&](Mark &m) { m.colour = all ? 0 : rgb; });
    } else if (how == QLatin1String("clear")) {
        std::fill(begin, end, Mark{});
    }
    return spansOf(marks);
}

QString emphasisMarkup(const QString &text, const QJsonArray &spans, bool colours)
{
    const std::vector<Mark> marks = marksOf(spans, int(text.size()));
    QString out;
    out.reserve(text.size() + 32);
    std::size_t i = 0;
    while (i < marks.size()) {
        std::size_t j = i + 1;
        // A run of the same emphasis, ended at a line break (tags are
        // closed before each <br>).
        while (j < marks.size() && marks[j] == marks[i] && text.at(qsizetype(j)) != u'\n'
               && text.at(qsizetype(j - 1)) != u'\n')
            ++j;
        if (text.at(qsizetype(i)) == u'\n') {
            out += QStringLiteral("<br>"); // a line break carries no emphasis
            i = j;
            continue;
        }
        Mark m = marks[i];
        if (!colours)
            m.colour = 0;
        if (m.colour != 0)
            out += QStringLiteral("<font color=\"%1\">").arg(QColor::fromRgb(m.colour).name(QColor::HexRgb));
        if (m.bold)
            out += QStringLiteral("<b>");
        if (m.underline)
            out += QStringLiteral("<u>");
        appendEscaped(out, QStringView(text).mid(qsizetype(i), qsizetype(j - i)));
        if (m.underline)
            out += QStringLiteral("</u>");
        if (m.bold)
            out += QStringLiteral("</b>");
        if (m.colour != 0)
            out += QStringLiteral("</font>");
        i = j;
    }
    return out;
}

} // namespace lumen::core::show
