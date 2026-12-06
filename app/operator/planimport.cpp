#include "planimport.h"

#include "planprint.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringDecoder>
#include <private/qzipreader_p.h>

namespace lumen::app::planimport {

using namespace core;

namespace {

Error invalid(const QString &message)
{
    return Error{Error::Code::Invalid, message};
}

// One CSV line into fields ("a, \"b, c\"" -> a, b, c). Quotes inside quoted
// fields are doubled.
QStringList csvFields(const QString &line)
{
    QStringList fields;
    QString field;
    bool quoted = false;
    for (qsizetype i = 0; i < line.size(); ++i) {
        const QChar c = line.at(i);
        if (quoted) {
            if (c == u'"' && i + 1 < line.size() && line.at(i + 1) == u'"') {
                field += u'"';
                ++i;
            } else if (c == u'"') {
                quoted = false;
            } else {
                field += c;
            }
        } else if (c == u'"') {
            quoted = true;
        } else if (c == u',' || c == u'\t') {
            fields << field.trimmed();
            field.clear();
        } else {
            field += c;
        }
    }
    fields << field.trimmed();
    return fields;
}

// The column whose header is one of `names` (case ignored), or -1.
int column(const QStringList &header, std::initializer_list<const char *> names)
{
    for (int i = 0; i < header.size(); ++i) {
        for (const char *name : names) {
            if (header[i].compare(QLatin1String(name), Qt::CaseInsensitive) == 0)
                return i;
        }
    }
    return -1;
}

Entry::Kind kindOfType(const QString &type)
{
    const QString t = type.trimmed().toLower();
    if (t.isEmpty())
        return Entry::Kind::Line;
    if (t == QLatin1String("item"))
        return Entry::Kind::Item;
    if (t.contains(QLatin1String("song")))
        return Entry::Kind::Song;
    if (t.contains(QLatin1String("header")) || t.contains(QLatin1String("section")))
        return Entry::Kind::Header;
    if (t.contains(QLatin1String("scripture")) || t.contains(QLatin1String("bible")) || t.contains(QLatin1String("reading")))
        return Entry::Kind::Scripture;
    if (t.contains(QLatin1String("media")) || t.contains(QLatin1String("video")))
        return Entry::Kind::Other;
    return Entry::Kind::Line;
}

} // namespace

std::vector<Entry> parseList(const QString &text, bool csv)
{
    std::vector<Entry> entries;
    QStringList lines = text.split(u'\n');
    for (QString &line : lines) {
        line.remove(u'\r');
        if (line.startsWith(QChar(0xFEFF)))
            line.remove(0, 1);
    }

    // Planning Center (and similar) CSV: a header row naming the columns.
    int title = -1, type = -1, length = -1, notes = -1;
    qsizetype first = 0;
    while (first < lines.size() && lines[first].trimmed().isEmpty())
        ++first;
    if (csv && first < lines.size()) {
        const QStringList header = csvFields(lines[first]);
        title = column(header, {"title", "item", "name", "song"});
        if (title >= 0) {
            type = column(header, {"type", "item type", "kind", "category"});
            length = column(header, {"length", "duration", "time"});
            notes = column(header, {"notes", "note", "description", "details"});
            ++first;
        }
    }

    for (qsizetype i = first; i < lines.size(); ++i) {
        const QString line = lines[i].trimmed();
        if (line.isEmpty())
            continue;
        if (line.startsWith(QLatin1String("note:"), Qt::CaseInsensitive)) {
            const QString note = line.mid(5).trimmed();
            if (!entries.empty() && !note.isEmpty())
                entries.back().notes += (entries.back().notes.isEmpty() ? QString() : QStringLiteral("\n")) + note;
            continue;
        }
        Entry entry;
        if (title >= 0) {
            const QStringList fields = csvFields(line);
            const auto at = [&fields](int c) { return c >= 0 && c < fields.size() ? fields[c] : QString(); };
            entry.text = at(title);
            entry.kind = kindOfType(at(type));
            entry.notes = at(notes);
            entry.seconds = std::max(0, parseLength(at(length)));
            if (entry.text.isEmpty())
                continue;
        } else if (line.startsWith(u'#')) {
            entry.kind = Entry::Kind::Header;
            entry.text = line.mid(1).trimmed();
        } else if (csv) {
            const QStringList fields = csvFields(line);
            entry.text = fields.value(0);
            QStringList rest = fields.mid(1);
            rest.removeAll(QString());
            entry.notes = rest.join(QStringLiteral(", "));
        } else {
            entry.text = line;
            if (entry.text.size() > 1 && entry.text.startsWith(u'"') && entry.text.endsWith(u'"'))
                entry.text = entry.text.mid(1, entry.text.size() - 2);
        }
        if (!entry.text.isEmpty())
            entries.push_back(entry);
    }
    return entries;
}

Result<std::vector<Entry>> parseOpenLp(const QByteArray &json)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (doc.isNull() || !doc.isArray())
        return invalid(QStringLiteral("This is not an OpenLP service file"));
    std::vector<Entry> entries;
    for (const QJsonValue &value : doc.array()) {
        const QJsonObject item = value.toObject().value(QStringLiteral("serviceitem")).toObject();
        if (item.isEmpty())
            continue; // e.g. {"openlp_core": {...}}
        const QJsonObject header = item.value(QStringLiteral("header")).toObject();
        const QString plugin = header.value(QStringLiteral("name")).toString().toLower();
        Entry entry;
        entry.text = header.value(QStringLiteral("title")).toString().trimmed();
        entry.notes = header.value(QStringLiteral("notes")).toString().trimmed();
        if (entry.text.isEmpty())
            continue;
        if (plugin == QLatin1String("songs")) {
            entry.kind = Entry::Kind::Song;
        } else if (plugin == QLatin1String("bibles")) {
            entry.kind = Entry::Kind::Scripture;
        } else {
            entry.kind = Entry::Kind::Other;
            const QString what = plugin == QLatin1String("custom")          ? QObject::tr("Custom slides")
                                 : plugin == QLatin1String("images")        ? QObject::tr("Pictures")
                                 : plugin == QLatin1String("media")         ? QObject::tr("Video or sound")
                                 : plugin == QLatin1String("presentations") ? QObject::tr("Presentation")
                                                                            : plugin;
            const QString note = QObject::tr("%1 in OpenLP: add it from the library").arg(what);
            entry.notes = entry.notes.isEmpty() ? note : note + u'\n' + entry.notes;
            entry.seconds = std::max(0, header.value(QStringLiteral("media_length")).toInt());
        }
        entries.push_back(entry);
    }
    return entries;
}

Result<Read> readFile(const QString &path)
{
    const QFileInfo info(path);
    const QString suffix = info.suffix().toLower();
    Read read;
    read.name = info.completeBaseName();
    if (suffix == QLatin1String("osz")) {
        QZipReader zip(path);
        if (!zip.isReadable() || zip.status() != QZipReader::NoError)
            return invalid(QObject::tr("%1 is not an OpenLP service file").arg(info.fileName()));
        QString osj;
        bool old = false;
        for (const QZipReader::FileInfo &entry : zip.fileInfoList()) {
            if (entry.filePath.endsWith(QLatin1String(".osj"), Qt::CaseInsensitive))
                osj = entry.filePath;
            else if (entry.filePath.endsWith(QLatin1String(".osd"), Qt::CaseInsensitive))
                old = true;
        }
        if (osj.isEmpty())
            return invalid(old ? QObject::tr("%1 was saved by an older OpenLP; open it in OpenLP 3 and save it again")
                                     .arg(info.fileName())
                               : QObject::tr("%1 is not an OpenLP service file").arg(info.fileName()));
        auto entries = parseOpenLp(zip.fileData(osj));
        if (!entries.ok())
            return entries.error();
        read.entries = std::move(entries).value();
        return read;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return invalid(QObject::tr("%1 could not be read").arg(info.fileName()));
    const QByteArray data = file.readAll();
    if (suffix == QLatin1String("osj")) {
        auto entries = parseOpenLp(data);
        if (!entries.ok())
            return entries.error();
        read.entries = std::move(entries).value();
        return read;
    }
    // A list: UTF-8 (or UTF-16 with a byte-order mark), else Latin-1.
    QString text;
    if (auto encoding = QStringConverter::encodingForData(data)) {
        text = QStringDecoder(*encoding).decode(data);
    } else {
        QStringDecoder utf8(QStringDecoder::Utf8);
        text = utf8.decode(data);
        if (utf8.hasError())
            text = QString::fromLatin1(data);
    }
    if (text.contains(QChar(0)))
        return invalid(QObject::tr("%1 is not a list of items").arg(info.fileName()));
    read.entries = parseList(text, suffix == QLatin1String("csv"));
    if (read.entries.empty())
        return invalid(QObject::tr("%1 has no items").arg(info.fileName()));
    return read;
}

} // namespace lumen::app::planimport
