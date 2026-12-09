#include "planprint.h"

#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QTextDocument>

namespace lumen::app {

using namespace core;

namespace {

QString esc(const QString &text)
{
    return text.toHtmlEscaped();
}

// Each group once, in the order it first plays (a chorus sung three times
// is printed once), with its slides' lines.
std::vector<std::pair<QString, QStringList>> groupsOf(const ItemView &item, bool chords)
{
    std::vector<std::pair<QString, QStringList>> groups;
    QString previous;
    for (const SlideView &slide : item.slides) {
        const bool repeat = slide.group != previous
                            && std::any_of(groups.begin(), groups.end(), [&](const auto &g) { return g.first == slide.group; });
        previous = slide.group;
        if (repeat)
            continue;
        if (groups.empty() || groups.back().first != slide.group)
            groups.push_back({slide.group, {}});
        const QString text = chords && !slide.chords.isEmpty() ? slide.chords : slide.text;
        for (const QString &line : text.split(u'\n'))
            groups.back().second << line;
    }
    return groups;
}

// A ChordPro line as two monospaced lines: chords above their syllables.
QString chordLines(const QString &line)
{
    static const QRegularExpression chord(QStringLiteral(R"(\[([^\[\]\s]{1,12})\])"));
    QString above;
    QString words;
    qsizetype from = 0;
    auto it = chord.globalMatch(line);
    while (it.hasNext()) {
        const auto m = it.next();
        words += line.mid(from, m.capturedStart() - from);
        if (above.size() > words.size())
            words += QString(above.size() - words.size(), u' ');
        above += QString(words.size() - above.size(), u' ') + m.captured(1) + u' ';
        from = m.capturedEnd();
    }
    words += line.mid(from);
    if (above.trimmed().isEmpty())
        return esc(words);
    return QStringLiteral("<span style=\"color:#B4560A;font-weight:bold\">%1</span>\n%2").arg(esc(above.trimmed().isEmpty() ? QString() : above), esc(words));
}

} // namespace

QString planHtml(const PlanView &plan, PrintKind kind)
{
    const QString heading = kind == PrintKind::ServiceOrder ? QObject::tr("Order of service")
                            : kind == PrintKind::Lyrics     ? QObject::tr("Lyrics")
                                                            : QObject::tr("Chord charts");
    QString html = QStringLiteral("<html><body style=\"font-family:'Noto Sans'; font-size:11pt\">");
    html += QStringLiteral("<h1 style=\"font-size:18pt;margin-bottom:0\">%1</h1>").arg(esc(plan.name));
    html += QStringLiteral("<p style=\"color:#555;margin-top:2px\">%1 · %2</p>")
                .arg(esc(heading), esc(QLocale().toString(plan.date, QLocale::LongFormat)));

    if (kind == PrintKind::ServiceOrder) {
        html += QStringLiteral("<table width=\"100%\" cellpadding=\"5\" style=\"border-collapse:collapse\">");
        int number = 0;
        for (const ItemView &item : plan.items) {
            if (item.presentationId.isEmpty()) { // a header
                html += QStringLiteral("<tr><td colspan=\"3\" style=\"padding-top:12px;font-weight:bold;font-size:12pt;"
                                       "border-bottom:1px solid #999\">%1</td></tr>").arg(esc(item.title.toUpper()));
                continue;
            }
            QStringList detail;
            if (!item.key.isEmpty())
                detail << QObject::tr("Key %1").arg(item.key);
            if (!item.subtitle.isEmpty())
                detail << item.subtitle;
            html += QStringLiteral("<tr><td width=\"6%\" style=\"color:#777\">%1</td><td width=\"14%\" style=\"color:#777;font-size:9pt\">%2</td>"
                                   "<td><b>%3</b>%4%5</td></tr>")
                        .arg(++number)
                        .arg(esc(item.kind), esc(item.title),
                             detail.isEmpty() ? QString() : QStringLiteral("<br><span style=\"color:#555;font-size:9pt\">%1</span>").arg(esc(detail.join(QStringLiteral(" · ")))),
                             item.notes.isEmpty() ? QString() : QStringLiteral("<br><i style=\"color:#1F5FBF\">%1</i>").arg(esc(item.notes)));
        }
        html += QStringLiteral("</table>");
    } else {
        bool first = true;
        for (const ItemView &item : plan.items) {
            const bool song = item.kind == QLatin1String("SONG");
            const bool scripture = item.kind == QLatin1String("BIBLE");
            if (!song && !(scripture && kind == PrintKind::Lyrics))
                continue;
            if (kind == PrintKind::ChordCharts && !std::any_of(item.slides.begin(), item.slides.end(),
                                                                [](const SlideView &s) { return !s.chords.isEmpty(); }))
                continue; // a song without chords has no chart
            html += QStringLiteral("<h2 style=\"font-size:15pt;margin-bottom:0;%1\">%2</h2>")
                        .arg(first ? QString() : QStringLiteral("page-break-before:always"), esc(item.title));
            first = false;
            QStringList detail;
            if (!item.key.isEmpty())
                detail << QObject::tr("Key %1").arg(item.key);
            // The credit (author, copyright), not the operator's notes on it
            // (its theme).
            for (const QString &part : item.detail.split(QStringLiteral(" · "), Qt::SkipEmptyParts)) {
                if (!part.startsWith(QObject::tr("Theme:")) && !part.startsWith(QLatin1String("Theme:")))
                    detail << part;
            }
            if (!detail.isEmpty())
                html += QStringLiteral("<p style=\"color:#555;font-size:9pt;margin-top:2px\">%1</p>").arg(esc(detail.join(QStringLiteral(" · "))));
            if (item.chips.size() > 1) {
                QStringList order;
                for (const ArrangementChip &chip : item.chips)
                    order << chip.label;
                html += QStringLiteral("<p style=\"font-size:9pt\"><b>%1</b> %2</p>").arg(esc(QObject::tr("Order:")), esc(order.join(u' ')));
            }
            for (const auto &[group, lines] : groupsOf(item, kind == PrintKind::ChordCharts)) {
                if (!group.isEmpty() && !scripture)
                    html += QStringLiteral("<p style=\"margin-bottom:2px;font-weight:bold;color:#444\">%1</p>").arg(esc(group));
                if (kind == PrintKind::ChordCharts) {
                    QStringList out;
                    for (const QString &line : lines)
                        out << chordLines(line);
                    html += QStringLiteral("<pre style=\"font-family:'Noto Sans Mono','DejaVu Sans Mono',monospace;font-size:10.5pt;margin-top:0\">%1</pre>")
                                .arg(out.join(u'\n'));
                } else {
                    QStringList out;
                    for (const QString &line : lines)
                        out << esc(line);
                    html += QStringLiteral("<p style=\"margin-top:0;line-height:130%\">%1</p>").arg(out.join(QStringLiteral("<br>")));
                }
            }
        }
        if (first)
            html += QStringLiteral("<p>%1</p>").arg(esc(kind == PrintKind::ChordCharts ? QObject::tr("No song in this plan has chords.")
                                                                                     : QObject::tr("No songs or scripture in this plan.")));
    }
    html += QStringLiteral("</body></html>");
    return html;
}


namespace {

Status writePdf(const QString &title, const QString &html, const QString &file)
{
    QPdfWriter writer(file);
    if (!writer.setPageSize(QPageSize(QLocale().measurementSystem() == QLocale::ImperialUSSystem ? QPageSize::Letter : QPageSize::A4)))
        return Error{Error::Code::Invalid, QStringLiteral("The page size could not be set")};
    writer.setPageMargins(QMarginsF(18, 18, 18, 18), QPageLayout::Millimeter);
    writer.setTitle(title);
    writer.setCreator(QStringLiteral("Lumen Presenter"));
    QTextDocument document;
    document.setHtml(html);
    document.print(&writer);
    if (!QFileInfo(file).exists() || QFileInfo(file).size() == 0)
        return Error{Error::Code::Invalid, QStringLiteral("%1 could not be written").arg(file)};
    return success();
}

QString kindLabel(const QString &kind)
{
    if (kind == QLatin1String("SONG"))
        return QObject::tr("Song");
    if (kind == QLatin1String("BIBLE"))
        return QObject::tr("Scripture");
    if (kind == QLatin1String("SLIDES"))
        return QObject::tr("Presentation");
    if (kind == QLatin1String("MEDIA"))
        return QObject::tr("Video or picture");
    if (kind == QLatin1String("TIMER"))
        return QObject::tr("Countdown");
    return kind;
}

// One run sheet row, worked out once for both the text and the PDF.
struct SheetRow
{
    bool header = false;
    int number = 0;
    QString start; // "10:35", or empty
    QString kind;
    QString title;
    QString detail; // key and order
    QString length;
    QString notes;
};

struct Sheet
{
    QString name;
    QString subtitle; // date, start and total
    std::vector<SheetRow> rows;
};

Sheet sheetOf(const PlanView &plan, const QTime &start)
{
    Sheet sheet;
    sheet.name = plan.name;
    int total = 0;
    for (const ItemView &item : plan.items)
        total += item.durationSeconds;
    QStringList sub{QObject::tr("Run sheet")};
    if (plan.date.isValid())
        sub << QLocale().toString(plan.date, QLocale::LongFormat);
    if (start.isValid())
        sub << QObject::tr("Starts %1").arg(QLocale().toString(start, QLocale::ShortFormat));
    if (total > 0)
        sub << QObject::tr("Total %1").arg(lengthText(total));
    sheet.subtitle = sub.join(QStringLiteral(" · "));

    int number = 0;
    int elapsed = 0;
    bool known = true; // false from the first item with no length onwards
    for (const ItemView &item : plan.items) {
        SheetRow row;
        row.header = item.presentationId.isEmpty();
        row.title = item.title;
        row.notes = item.notes;
        row.length = lengthText(item.durationSeconds);
        if (start.isValid() && total > 0) {
            // Past midnight: "+1" after the time (the next day).
            const int days = (start.msecsSinceStartOfDay() / 1000 + elapsed) / 86400;
            row.start = known ? QLocale().toString(start.addSecs(elapsed), QLocale::ShortFormat) +
                                    (days > 0 ? QStringLiteral(" +%1").arg(days) : QString())
                              : QString(QChar(0x2013));
        }
        elapsed += item.durationSeconds;
        if (!row.header && item.durationSeconds <= 0)
            known = false;
        if (!row.header) {
            row.number = ++number;
            row.kind = kindLabel(item.kind);
            QStringList detail;
            if (!item.key.isEmpty())
                detail << QObject::tr("Key %1").arg(item.key);
            if (item.kind == QLatin1String("SONG") && item.chips.size() > 1) {
                QStringList order;
                for (const ArrangementChip &chip : item.chips)
                    order << chip.label;
                detail << QObject::tr("Order: %1").arg(order.join(u' '));
            }
            row.detail = detail.join(QStringLiteral(" · "));
        }
        sheet.rows.push_back(row);
    }
    return sheet;
}

} // namespace

Status writePlanPdf(const PlanView &plan, PrintKind kind, const QString &file)
{
    return writePdf(plan.name, planHtml(plan, kind), file);
}

QString lengthText(int seconds)
{
    if (seconds <= 0)
        return {};
    const QChar zero(u'0');
    if (seconds >= 3600)
        return QStringLiteral("%1:%2:%3").arg(seconds / 3600).arg(seconds / 60 % 60, 2, 10, zero).arg(seconds % 60, 2, 10, zero);
    if (seconds % 60 == 0)
        return QObject::tr("%1 min").arg(seconds / 60);
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, zero);
}

QString clockLengthText(qint64 ms)
{
    const qint64 seconds = (ms + 500) / 1000;
    const QChar zero(u'0');
    if (seconds >= 3600)
        return QStringLiteral("%1:%2:%3").arg(seconds / 3600).arg(seconds / 60 % 60, 2, 10, zero).arg(seconds % 60, 2, 10, zero);
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, zero);
}

QString lengthHint(const QString &text)
{
    const int seconds = parseLength(text);
    if (seconds < 0)
        return QObject::tr("Not a length: type 5 (minutes), 4:30 or 1:05:00");
    if (seconds == 0)
        return {};
    QStringList parts;
    if (seconds >= 3600)
        parts << QObject::tr("%1 h").arg(seconds / 3600);
    if (seconds / 60 % 60)
        parts << QObject::tr("%1 min").arg(seconds / 60 % 60);
    if (seconds % 60)
        parts << QObject::tr("%1 s").arg(seconds % 60);
    return parts.join(u' ');
}

int parseLength(const QString &text)
{
    static const QRegularExpression unit(QStringLiteral("\\s*(minutes|minute|mins|min|m)\\.?$"),
                                         QRegularExpression::CaseInsensitiveOption);
    QString t = text.trimmed();
    t.remove(unit);
    if (t.isEmpty())
        return 0;
    const QStringList parts = t.split(u':');
    if (parts.size() > 3)
        return -1;
    int seconds = 0;
    for (int i = 0; i < parts.size(); ++i) {
        bool ok = false;
        const int n = parts[i].trimmed().toInt(&ok);
        if (!ok || n < 0 || (i > 0 && n >= 60))
            return -1;
        seconds = seconds * 60 + n;
    }
    // One number is minutes; "m:ss" and "h:mm:ss" as written.
    return parts.size() == 1 ? seconds * 60 : seconds;
}

QString runSheetText(const PlanView &plan, const QTime &start)
{
    const Sheet sheet = sheetOf(plan, start);
    QStringList lines{sheet.name, sheet.subtitle, QString()};
    for (const SheetRow &row : sheet.rows) {
        const QString when = row.start.isEmpty() ? QString() : row.start + QStringLiteral("  ");
        if (row.header) {
            lines << QString() << when + row.title.toUpper();
        } else {
            QString line = QStringLiteral("%1. %2%3: %4").arg(row.number).arg(when, row.kind, row.title);
            if (!row.length.isEmpty())
                line += QStringLiteral(" (%1)").arg(row.length);
            lines << line;
            if (!row.detail.isEmpty())
                lines << QStringLiteral("    ") + row.detail;
        }
        if (!row.notes.isEmpty()) {
            for (const QString &note : row.notes.split(u'\n'))
                lines << QStringLiteral("    ") + QObject::tr("Note: %1").arg(note);
        }
    }
    if (sheet.rows.empty())
        lines << QObject::tr("This plan is empty.");
    return lines.join(u'\n') + u'\n';
}

QString runSheetHtml(const PlanView &plan, const QTime &start)
{
    const Sheet sheet = sheetOf(plan, start);
    const bool times = std::any_of(sheet.rows.begin(), sheet.rows.end(), [](const SheetRow &r) { return !r.start.isEmpty(); });
    const bool lengths = std::any_of(sheet.rows.begin(), sheet.rows.end(), [](const SheetRow &r) { return !r.length.isEmpty(); });
    const int columns = 3 + (times ? 1 : 0) + (lengths ? 1 : 0);
    QString html = QStringLiteral("<html><body style=\"font-family:'Noto Sans'; font-size:11pt\">");
    html += QStringLiteral("<h1 style=\"font-size:18pt;margin-bottom:0\">%1</h1>").arg(esc(sheet.name));
    html += QStringLiteral("<p style=\"color:#555;margin-top:2px\">%1</p>").arg(esc(sheet.subtitle));
    html += QStringLiteral("<table width=\"100%\" cellpadding=\"5\" style=\"border-collapse:collapse\"><tr style=\"color:#555;font-size:9pt\">");
    html += QStringLiteral("<th align=\"left\" width=\"5%\">#</th>");
    if (times)
        html += QStringLiteral("<th align=\"left\" width=\"9%\">%1</th>").arg(esc(QObject::tr("Start")));
    html += QStringLiteral("<th align=\"left\" width=\"14%\">%1</th><th align=\"left\">%2</th>")
                .arg(esc(QObject::tr("Kind")), esc(QObject::tr("Item")));
    if (lengths)
        html += QStringLiteral("<th align=\"right\" width=\"10%\">%1</th>").arg(esc(QObject::tr("Length")));
    html += QStringLiteral("</tr>");
    for (const SheetRow &row : sheet.rows) {
        const QString notes = row.notes.isEmpty()
                                  ? QString()
                                  : QStringLiteral("<br><i style=\"color:#1F5FBF\">%1</i>").arg(esc(row.notes).replace(u'\n', QStringLiteral("<br>")));
        if (row.header) {
            html += QStringLiteral("<tr><td colspan=\"%1\" style=\"padding-top:12px;font-weight:bold;font-size:12pt;"
                                   "border-bottom:1px solid #999\">%2%3%4</td></tr>")
                        .arg(columns)
                        .arg(row.start.isEmpty() ? QString() : esc(row.start) + QStringLiteral(" &nbsp; "), esc(row.title.toUpper()), notes);
            continue;
        }
        html += QStringLiteral("<tr><td style=\"color:#777\">%1</td>").arg(row.number);
        if (times)
            html += QStringLiteral("<td>%1</td>").arg(esc(row.start));
        html += QStringLiteral("<td style=\"color:#777;font-size:9pt\">%1</td><td><b>%2</b>%3%4</td>")
                    .arg(esc(row.kind), esc(row.title),
                         row.detail.isEmpty() ? QString()
                                              : QStringLiteral("<br><span style=\"color:#555;font-size:9pt\">%1</span>").arg(esc(row.detail)),
                         notes);
        if (lengths)
            html += QStringLiteral("<td align=\"right\">%1</td>").arg(row.length.isEmpty() ? QString(QChar(0x2013)) : esc(row.length));
        html += QStringLiteral("</tr>");
    }
    html += QStringLiteral("</table>");
    if (sheet.rows.empty())
        html += QStringLiteral("<p>%1</p>").arg(esc(QObject::tr("This plan is empty.")));
    html += QStringLiteral("</body></html>");
    return html;
}

Status writeRunSheet(const PlanView &plan, const QString &file, const QString &format, const QTime &start)
{
    if (format == QLatin1String("pdf"))
        return writePdf(plan.name, runSheetHtml(plan, start), file);
    QFile out(file);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return Error{Error::Code::Invalid, QStringLiteral("%1 could not be written: %2").arg(file, out.errorString())};
    if (out.write(runSheetText(plan, start).toUtf8()) < 0 || !out.flush())
        return Error{Error::Code::Invalid, QStringLiteral("%1 could not be written").arg(file)};
    return success();
}

} // namespace lumen::app
