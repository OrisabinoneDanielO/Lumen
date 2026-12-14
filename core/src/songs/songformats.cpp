// File-format knowledge from the OpenLP project (GPL-3,
// https://gitlab.com/openlp/openlp, openlp/plugins/songs/lib/importers/);
// the code is Lumen's own, written in C++ from that knowledge.

#include "lumen/core/songs/songformats.h"

#include <QDomDocument>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>

namespace lumen::core::songs {

namespace {

using Block = std::vector<LyricLine>;

Error invalid(const QString &message)
{
    return Error{Error::Code::Invalid, message};
}

QString canonicalLabel(const QString &raw)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty())
        return QStringLiteral("Verse");
    const QString known = sectionLabelFromHeader(trimmed);
    if (!known.isEmpty())
        return known;
    // OpenSong's "P" (pre-chorus) and "T" (tag), and bare numbers.
    if (trimmed.compare(u"P", Qt::CaseInsensitive) == 0)
        return QStringLiteral("Pre-chorus");
    if (trimmed.compare(u"T", Qt::CaseInsensitive) == 0)
        return QStringLiteral("Tag");
    static const QRegularExpression number(QStringLiteral("^\\d+$"));
    if (number.match(trimmed).hasMatch())
        return QStringLiteral("Verse ") + trimmed;
    static const QRegularExpression pre(QStringLiteral("^P(\\d+)$"), QRegularExpression::CaseInsensitiveOption);
    if (const auto m = pre.match(trimmed); m.hasMatch())
        return QStringLiteral("Pre-chorus ") + m.captured(1);
    return trimmed;
}

Block blockOf(const QStringList &lines)
{
    Block block;
    for (const QString &line : lines) {
        if (!line.trimmed().isEmpty())
            block.push_back({line.trimmed(), {}});
    }
    return block;
}

QStringList splitLines(QString text)
{
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(u'\r', u'\n');
    return text.split(u'\n');
}

ParsedSection *findSection(ParsedSong &song, const QString &label)
{
    for (ParsedSection &s : song.sections) {
        if (s.label == label)
            return &s;
    }
    return nullptr;
}

// Adds a section and returns its label. A label already there takes the new
// lines as more slides (append), or, when append is false, is reused if the
// words are the same and otherwise gets a number ("Chorus 2").
QString addSection(ParsedSong &song, const QString &rawLabel, std::vector<Block> blocks, bool append)
{
    blocks.erase(std::remove_if(blocks.begin(), blocks.end(), [](const Block &b) { return b.empty(); }), blocks.end());
    QString label = canonicalLabel(rawLabel);
    if (ParsedSection *same = findSection(song, label)) {
        if (append) {
            for (Block &b : blocks)
                same->blocks.push_back(std::move(b));
            return label;
        }
        ParsedSection probe{label, blocks};
        if (probe.texts() == same->texts())
            return label;
        for (int n = 2;; ++n) {
            const QString candidate = QStringLiteral("%1 %2").arg(label).arg(n);
            if (!findSection(song, candidate)) {
                label = candidate;
                break;
            }
        }
    }
    if (blocks.empty())
        return {};
    song.sections.push_back({label, std::move(blocks)});
    return label;
}

QStringList splitAuthors(const QString &text)
{
    static const QRegularExpression sep(QStringLiteral("\\s*(?:;|\\||&|/|\\band\\b)\\s*"),
                                        QRegularExpression::CaseInsensitiveOption);
    QStringList out;
    for (const QString &part : text.split(sep, Qt::SkipEmptyParts)) {
        const QString a = part.trimmed();
        if (!a.isEmpty() && !out.contains(a))
            out << a;
    }
    return out;
}

void defaultOrder(ParsedSong &song)
{
    if (song.order.isEmpty()) {
        for (const ParsedSection &s : song.sections)
            song.order << s.label;
    }
}

// A verse order written as a list of names, mapped to the labels in use.
void applyOrder(ParsedSong &song, const QStringList &names)
{
    for (const QString &name : names) {
        const QString label = canonicalLabel(name);
        if (findSection(song, label))
            song.order << label;
        else
            song.warnings << QStringLiteral("unknown part \"%1\" in the verse order").arg(name);
    }
}

Result<ParsedSong> needLyrics(ParsedSong song, const QString &what)
{
    if (song.sections.empty())
        return invalid(QStringLiteral("the %1 has no lyrics").arg(what));
    defaultOrder(song);
    return song;
}

// OpenSong lyric lines: a leading space marks words; "." chord lines and ";"
// comments are skipped; "---" starts a new slide.
std::vector<Block> openSongBlocks(const QStringList &lines)
{
    std::vector<Block> blocks{{}};
    for (const QString &raw : lines) {
        if (raw.startsWith(u';') || raw.startsWith(u'.'))
            continue;
        const QString line = raw.trimmed();
        if (line.startsWith(u"---") || line.isEmpty()) {
            if (line.startsWith(u"---") && !blocks.back().empty())
                blocks.emplace_back();
            continue;
        }
        // "||" or "|" inside a line is a break kept on one line.
        QString text = line;
        text.replace(QStringLiteral("||"), QStringLiteral(" ")).replace(u'|', u' ');
        blocks.back().push_back({text.simplified(), {}});
    }
    return blocks;
}

// Bounds-checked reader: any read past the end sets failed.
struct Reader
{
    const QByteArray &data;
    qsizetype pos = 0;
    bool failed = false;
    QByteArray take(qsizetype n)
    {
        if (n < 0 || pos + n > data.size()) {
            failed = true;
            return {};
        }
        QByteArray out = data.mid(pos, n);
        pos += n;
        return out;
    }
    int byte()
    {
        const QByteArray b = take(1);
        return b.isEmpty() ? 0 : uchar(b[0]);
    }
    void skip(qsizetype n) { take(n); }
};

} // namespace

// ---- OpenSong ---------------------------------------------------------------

Result<ParsedSong> parseOpenSong(const QByteArray &xml, const QString &fallbackTitle)
{
    QDomDocument doc;
    if (!doc.setContent(xml) || doc.documentElement().tagName() != QLatin1String("song"))
        return invalid(QStringLiteral("not an OpenSong song"));
    const QDomElement root = doc.documentElement();
    const auto field = [&](const char *name) { return root.firstChildElement(QLatin1String(name)).text().trimmed(); };
    ParsedSong song;
    song.title = field("title");
    if (song.title.isEmpty())
        song.title = fallbackTitle;
    song.alternateTitle = field("aka");
    song.authors = splitAuthors(field("author"));
    song.copyright = field("copyright");
    song.ccli = field("ccli");
    song.key = field("key");
    song.tempo = field("tempo");

    const QStringList lines = splitLines(root.firstChildElement(QStringLiteral("lyrics")).text());
    static const QRegularExpression tag(QStringLiteral("^\\[([^\\]]+)\\]\\s*$"));
    QString current;
    QStringList body;
    const auto flush = [&] {
        if (!current.isEmpty())
            addSection(song, current, openSongBlocks(body), true);
        body.clear();
    };
    for (const QString &line : lines) {
        if (const auto m = tag.match(line.trimmed()); m.hasMatch() && !line.startsWith(u' ')) {
            flush();
            current = m.captured(1);
        } else if (!current.isEmpty()) {
            body << line;
        }
    }
    flush();

    // <presentation>: "V1 C V2 C"; tokens may be separated by spaces or commas.
    applyOrder(song, field("presentation").split(QRegularExpression(QStringLiteral("[\\s,]+")), Qt::SkipEmptyParts));
    return needLyrics(std::move(song), QStringLiteral("song"));
}

// ---- CCLI SongSelect .usr ---------------------------------------------------

Result<ParsedSong> parseCcliUsr(const QByteArray &bytes, const QString &fallbackTitle)
{
    const QStringList lines = splitLines(decodeText(bytes));
    static const QRegularExpression header(QStringLiteral("^\\[S\\s*A?(\\d*)\\]"), QRegularExpression::CaseInsensitiveOption);
    ParsedSong song;
    QString words, fields;
    bool seen = false;
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (const auto m = header.match(line); m.hasMatch()) {
            seen = true;
            song.ccli = m.captured(1);
            continue;
        }
        const qsizetype eq = line.indexOf(u'=');
        if (eq <= 0)
            continue;
        const QString key = line.left(eq).trimmed().toLower();
        const QString value = line.mid(eq + 1).trimmed();
        if (key == QLatin1String("title"))
            song.title = value;
        else if (key == QLatin1String("author"))
            song.authors = splitAuthors(value);
        else if (key == QLatin1String("copyright"))
            song.copyright = value;
        else if (key == QLatin1String("fields"))
            fields = value;
        else if (key == QLatin1String("words"))
            words = value;
    }
    if (!seen)
        return invalid(QStringLiteral("not a SongSelect .usr file"));
    if (song.title.isEmpty())
        song.title = fallbackTitle;
    // Sections are separated by "/t" and lines by "/n".
    const QStringList names = fields.split(QStringLiteral("/t"));
    const QStringList texts = words.split(QStringLiteral("/t"));
    for (qsizetype i = 0; i < texts.size(); ++i) {
        const QString name = i < names.size() ? names[i].trimmed() : QString();
        const QString label = addSection(song, name, {blockOf(texts[i].split(QStringLiteral("/n")))}, false);
        if (!label.isEmpty())
            song.order << label;
    }
    return needLyrics(std::move(song), QStringLiteral(".usr file"));
}

// ---- CCLI SongSelect .txt ---------------------------------------------------

Result<ParsedSong> parseCcliTxt(const QByteArray &bytes, const QString &fallbackTitle)
{
    const QStringList lines = splitLines(decodeText(bytes));
    std::vector<QStringList> paragraphs{{}};
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty()) {
            if (!paragraphs.back().isEmpty())
                paragraphs.emplace_back();
        } else {
            paragraphs.back() << line;
        }
    }
    if (paragraphs.back().isEmpty())
        paragraphs.pop_back();
    static const QRegularExpression ccliLine(QStringLiteral("^CCLI\\s+Song\\s*#\\s*(\\d+)"), QRegularExpression::CaseInsensitiveOption);
    ParsedSong song;
    std::size_t first = 0;
    if (!paragraphs.empty() && paragraphs[0].size() == 1 && sectionLabelFromHeader(paragraphs[0][0]).isEmpty()) {
        song.title = paragraphs[0][0];
        first = 1;
    }
    if (song.title.isEmpty())
        song.title = fallbackTitle;
    bool footerSeen = false, afterCcli = false;
    for (std::size_t i = first; i < paragraphs.size(); ++i) {
        const QStringList &p = paragraphs[i];
        if (!footerSeen && !sectionLabelFromHeader(p.first()).isEmpty()) {
            const QString added = addSection(song, p.first(), {blockOf(p.mid(1))}, false);
            if (!added.isEmpty())
                song.order << added;
            continue;
        }
        // The footer: authors, then "CCLI Song # n", then the copyright.
        QStringList before, after;
        for (const QString &line : p) {
            if (const auto m = ccliLine.match(line); m.hasMatch()) {
                song.ccli = m.captured(1);
                afterCcli = true;
            } else if (line.startsWith(u"For use solely", Qt::CaseInsensitive) || line.startsWith(u"CCLI License", Qt::CaseInsensitive)
                       || line.startsWith(u"www.", Qt::CaseInsensitive)) {
                afterCcli = true;
            } else {
                (afterCcli ? after : before) << line;
            }
        }
        footerSeen = true;
        for (const QString &a : before) {
            for (const QString &author : splitAuthors(a)) {
                if (!song.authors.contains(author))
                    song.authors << author;
            }
        }
        if (!after.isEmpty())
            song.copyright = song.copyright.isEmpty() ? after.join(u' ') : song.copyright + u' ' + after.join(u' ');
    }
    if (song.ccli.isEmpty())
        return invalid(QStringLiteral("not a SongSelect text export (no \"CCLI Song #\" line)"));
    return needLyrics(std::move(song), QStringLiteral("song"));
}

// ---- SongBeamer ---------------------------------------------------------------

Result<ParsedSong> parseSongBeamer(const QByteArray &bytes, const QString &fallbackTitle)
{
    const QStringList lines = splitLines(decodeText(bytes));
    ParsedSong song;
    int langCount = 1;
    QString order;
    std::vector<QStringList> slides{{}};
    bool header = true, any = false;
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith(u'#')) {
            const qsizetype eq = line.indexOf(u'=');
            if (eq < 0)
                continue;
            any = true;
            const QString key = line.mid(1, eq - 1).trimmed().toLower();
            const QString value = line.mid(eq + 1).trimmed();
            if (key == QLatin1String("title"))
                song.title = value;
            else if (key == QLatin1String("author"))
                song.authors = splitAuthors(value);
            else if (key == QLatin1String("(c)"))
                song.copyright = value;
            else if (key == QLatin1String("ccli"))
                song.ccli = value;
            else if (key == QLatin1String("verseorder"))
                order = value;
            else if (key == QLatin1String("langcount"))
                langCount = std::clamp(value.toInt(), 1, 8);
            continue;
        }
        if (line == QLatin1String("---")) {
            header = false;
            if (!slides.back().isEmpty())
                slides.emplace_back();
            continue;
        }
        if (line == QLatin1String("--"))
            continue; // a soft break inside a slide
        if (line.isEmpty() && header)
            continue;
        header = false;
        slides.back() << line;
    }
    if (!any)
        return invalid(QStringLiteral("not a SongBeamer file (no #Key=value lines)"));
    if (song.title.isEmpty())
        song.title = fallbackTitle;

    // Slides name their section on their first line ("Verse 1", "Chorus"); a
    // slide without a name continues the section before it, unless no slide
    // in the file has a name: then each is a verse.
    bool labelled = false;
    for (const QStringList &s : slides)
        labelled = labelled || (!s.isEmpty() && !sectionLabelFromHeader(s.first()).isEmpty());
    std::vector<std::pair<QString, std::vector<Block>>> parts;
    int verses = 0;
    for (QStringList body : slides) {
        if (body.isEmpty())
            continue;
        QString name;
        if (!sectionLabelFromHeader(body.first()).isEmpty())
            name = body.takeFirst();
        else if (!labelled)
            name = QStringLiteral("Verse %1").arg(++verses);
        // More than one language: lines alternate; the first language is kept.
        if (langCount > 1) {
            QStringList firstLanguage;
            for (qsizetype i = 0; i < body.size(); i += langCount)
                firstLanguage << body[i];
            body = firstLanguage;
        }
        if (!name.isEmpty() || parts.empty())
            parts.push_back({name.isEmpty() ? QStringLiteral("Verse") : name, {}});
        parts.back().second.push_back(blockOf(body));
    }
    for (auto &[name, blocks] : parts) {
        const QString label = addSection(song, name, std::move(blocks), false);
        if (!label.isEmpty())
            song.order << label;
    }
    if (!order.isEmpty()) {
        song.order.clear();
        applyOrder(song, order.split(QRegularExpression(QStringLiteral("\\s*,\\s*")), Qt::SkipEmptyParts));
    }
    return needLyrics(std::move(song), QStringLiteral("file"));
}

// ---- ZionWorx (CSV) -----------------------------------------------------------

std::vector<QStringList> parseCsv(const QString &text)
{
    std::vector<QStringList> rows;
    QStringList row;
    QString field;
    bool quoted = false, any = false;
    const auto endRow = [&] {
        row << field;
        field.clear();
        if (any || row.size() > 1)
            rows.push_back(std::move(row));
        row.clear();
        any = false;
    };
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (quoted) {
            if (c == u'"') {
                if (i + 1 < text.size() && text[i + 1] == u'"') {
                    field += u'"';
                    ++i;
                } else {
                    quoted = false;
                }
            } else {
                field += c;
            }
        } else if (c == u'"') {
            quoted = true;
            any = true;
        } else if (c == u',') {
            row << field;
            field.clear();
            any = true;
        } else if (c == u'\n' || c == u'\r') {
            if (c == u'\r' && i + 1 < text.size() && text[i + 1] == u'\n')
                ++i;
            endRow();
        } else {
            field += c;
            any = true;
        }
    }
    if (any || !field.isEmpty() || !row.isEmpty())
        endRow();
    return rows;
}

Result<std::vector<ParsedSong>> parseZionWorx(const QByteArray &bytes)
{
    const auto rows = parseCsv(decodeText(bytes));
    if (rows.empty())
        return invalid(QStringLiteral("the CSV file is empty"));
    // Columns by name when there is a header row, else ZionWorx's own order:
    // id, title, author, copyright, notes, lyrics.
    int title = 1, author = 2, copyright = 3, lyrics = 5, ccli = -1;
    std::size_t start = 0;
    if (const QStringList &h = rows[0];
        h.contains(QStringLiteral("title"), Qt::CaseInsensitive) || h.contains(QStringLiteral("lyrics"), Qt::CaseInsensitive)) {
        title = author = copyright = lyrics = -1;
        for (qsizetype i = 0; i < h.size(); ++i) {
            const QString n = h[i].trimmed().toLower();
            if (n == u"title" || n == u"song title" || n == u"songtitle")
                title = int(i);
            else if (n == u"author" || n == u"authors")
                author = int(i);
            else if (n == u"copyright")
                copyright = int(i);
            else if (n == u"lyrics" || n == u"words" || n == u"text")
                lyrics = int(i);
            else if (n == u"ccli" || n == u"ccli number" || n == u"ccli song number")
                ccli = int(i);
        }
        start = 1;
        if (title < 0 || lyrics < 0)
            return invalid(QStringLiteral("the CSV file has no Title and Lyrics columns"));
    }
    std::vector<ParsedSong> songs;
    const auto cell = [](const QStringList &r, int i) { return i >= 0 && i < r.size() ? r[i].trimmed() : QString(); };
    for (std::size_t r = start; r < rows.size(); ++r) {
        const QStringList &row = rows[r];
        ParsedSong song;
        song.title = cell(row, title);
        song.authors = splitAuthors(cell(row, author));
        song.copyright = cell(row, copyright);
        song.ccli = cell(row, ccli);
        // Verses are the paragraphs of the lyrics (no names are kept).
        QStringList block;
        int verse = 0;
        const auto flush = [&] {
            if (!block.isEmpty()) {
                const QString label = addSection(song, QStringLiteral("Verse %1").arg(verse + 1), {blockOf(block)}, false);
                if (!label.isEmpty()) {
                    ++verse;
                    song.order << label;
                }
            }
            block.clear();
        };
        for (const QString &line : splitLines(cell(row, lyrics))) {
            if (line.trimmed().isEmpty())
                flush();
            else
                block << line;
        }
        flush();
        if (song.title.isEmpty() || song.sections.empty())
            continue; // a row with no name or words is not a song
        songs.push_back(std::move(song));
    }
    if (songs.empty())
        return invalid(QStringLiteral("no songs with a title and lyrics in the CSV file"));
    return songs;
}

// ---- VideoPsalm (JSON) --------------------------------------------------------

Result<std::vector<ParsedSong>> parseVideoPsalm(const QByteArray &bytes)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(decodeText(bytes).toUtf8(), &err);
    if (doc.isNull() || !doc.isObject())
        return invalid(QStringLiteral("not a VideoPsalm file: %1").arg(err.errorString()));
    const QJsonArray array = doc.object().value(QStringLiteral("Songs")).toArray();
    if (array.isEmpty())
        return invalid(QStringLiteral("not a VideoPsalm file (no \"Songs\")"));
    std::vector<ParsedSong> songs;
    for (const QJsonValue &value : array) {
        const QJsonObject o = value.toObject();
        ParsedSong song;
        song.title = o.value(QStringLiteral("Text")).toString().trimmed();
        for (const char *k : {"Author", "Composer"}) {
            for (const QString &a : splitAuthors(o.value(QLatin1String(k)).toString())) {
                if (!song.authors.contains(a))
                    song.authors << a;
            }
        }
        song.copyright = o.value(QStringLiteral("Copyright")).toString().trimmed();
        const QJsonValue ccli = o.value(QStringLiteral("CCLI"));
        song.ccli = ccli.isString() ? ccli.toString().trimmed() : (ccli.isDouble() ? QString::number(qint64(ccli.toDouble())) : QString());
        if (song.ccli == QLatin1String("0"))
            song.ccli.clear();
        const QJsonArray verses = o.value(QStringLiteral("Verses")).toArray();
        QStringList labels; // by position in the file
        for (qsizetype i = 0; i < verses.size(); ++i) {
            labels << addSection(song, QStringLiteral("Verse %1").arg(i + 1),
                                 {blockOf(splitLines(verses[i].toObject().value(QStringLiteral("Text")).toString()))}, false);
        }
        // "Sequence" lists verses by position (from 0).
        for (const QJsonValue &s : o.value(QStringLiteral("Sequence")).toArray()) {
            const int at = s.toInt(-1);
            if (at >= 0 && at < labels.size() && !labels[at].isEmpty())
                song.order << labels[at];
            else
                song.warnings << QStringLiteral("unknown part %1 in the verse order").arg(s.toVariant().toString());
        }
        if (song.title.isEmpty() || song.sections.empty())
            continue;
        defaultOrder(song);
        songs.push_back(std::move(song));
    }
    if (songs.empty())
        return invalid(QStringLiteral("no songs with a title and lyrics in the file"));
    return songs;
}

// ---- Words of Worship -----------------------------------------------------------

Result<ParsedSong> parseWordsOfWorship(const QByteArray &bytes, const QString &fallbackTitle)
{
    static const QByteArray magic("WoW File\nSong Words");
    if (!bytes.startsWith(magic))
        return invalid(QStringLiteral("not a Words of Worship song"));
    if (bytes.size() < 82 || bytes.mid(66, 16) != "CSongDoc::CBlock")
        return invalid(QStringLiteral("the Words of Worship file is damaged"));
    Reader in{bytes};
    in.pos = 56;
    const int blocks = in.byte();
    in.pos = 82;
    ParsedSong song;
    song.title = fallbackTitle;
    static const char *const kinds[] = {"Verse", "Chorus", "Bridge"};
    int counts[3] = {0, 0, 0};
    for (int b = 0; b < blocks; ++b) {
        const int lineCount = in.byte();
        in.skip(3);
        QStringList lines;
        for (int l = 0; l < lineCount && !in.failed; ++l) {
            const int length = in.byte();
            lines << decodeWindows1252(in.take(length));
            in.skip(1);
        }
        const int kind = in.byte();
        in.skip(3);
        if (b + 1 < blocks)
            in.skip(2); // blocks are separated by two bytes
        if (in.failed)
            return invalid(QStringLiteral("the Words of Worship file ends in the middle of a verse"));
        const int k = kind >= 0 && kind <= 2 ? kind : 0;
        ++counts[k];
        QString name = QLatin1String(kinds[k]);
        if (k == 0 || counts[k] > 1)
            name += QStringLiteral(" %1").arg(counts[k]);
        const QString label = addSection(song, name, {blockOf(lines)}, false);
        if (!label.isEmpty())
            song.order << label;
    }
    // The author and the copyright follow the last block, each with a length.
    const int authorLength = in.byte();
    if (authorLength && !in.failed)
        song.authors = splitAuthors(decodeWindows1252(in.take(authorLength)));
    const int copyrightLength = in.byte();
    if (copyrightLength && !in.failed)
        song.copyright = decodeWindows1252(in.take(copyrightLength)).trimmed();
    return needLyrics(std::move(song), QStringLiteral("file"));
}

// ---- detection and entry points ----------------------------------------------

QString songFormatName(SongFormat format)
{
    switch (format) {
    case SongFormat::OpenSong: return QStringLiteral("OpenSong");
    case SongFormat::CcliUsr: return QStringLiteral("SongSelect .usr");
    case SongFormat::CcliTxt: return QStringLiteral("SongSelect text");
    case SongFormat::SongBeamer: return QStringLiteral("SongBeamer");
    case SongFormat::ZionWorx: return QStringLiteral("ZionWorx");
    case SongFormat::VideoPsalm: return QStringLiteral("VideoPsalm");
    case SongFormat::WordsOfWorship: return QStringLiteral("Words of Worship");
    case SongFormat::Unknown: break;
    }
    return {};
}

SongFormat sniffSongFormat(const QByteArray &bytes, const QString &fileName)
{
    const QString suffix = QFileInfo(fileName).suffix().toLower();
    if (bytes.startsWith("WoW File\nSong Words") || suffix == QLatin1String("wow-song") || suffix == QLatin1String("wsg"))
        return SongFormat::WordsOfWorship;
    const QString head = decodeText(bytes.left(4096)).trimmed();
    if (suffix == QLatin1String("usr") || head.startsWith(u"[S ", Qt::CaseInsensitive))
        return SongFormat::CcliUsr;
    if (suffix == QLatin1String("sng") || head.startsWith(u"#LangCount", Qt::CaseInsensitive) || head.startsWith(u"#Title=", Qt::CaseInsensitive))
        return SongFormat::SongBeamer;
    if (suffix == QLatin1String("csv"))
        return SongFormat::ZionWorx;
    if (suffix == QLatin1String("json") || (head.startsWith(u'{') && head.contains(QStringLiteral("\"Songs\""))))
        return SongFormat::VideoPsalm;
    if (head.startsWith(u"<?xml") || head.startsWith(u"<song")) {
        // OpenLyrics has a namespace and <verse> elements; OpenSong a <lyrics> with text.
        const QString text = decodeText(bytes);
        const qsizetype song = text.indexOf(QStringLiteral("<song"));
        const qsizetype open = song < 0 ? -1 : text.indexOf(u'>', song);
        const bool openLyrics = open > 0 && text.mid(song, open - song).contains(QStringLiteral("openlyrics"), Qt::CaseInsensitive);
        if (song >= 0 && !openLyrics && !text.contains(QStringLiteral("<verse")) && text.contains(QStringLiteral("<lyrics")))
            return SongFormat::OpenSong;
        return SongFormat::Unknown;
    }
    if (suffix == QLatin1String("txt")) {
        static const QRegularExpression ccli(QStringLiteral("^CCLI\\s+Song\\s*#"),
                                             QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
        if (ccli.match(decodeText(bytes)).hasMatch())
            return SongFormat::CcliTxt;
    }
    return SongFormat::Unknown;
}

Result<std::vector<ParsedSong>> parseSongFormat(SongFormat format, const QByteArray &bytes, const QString &fallbackTitle)
{
    const auto one = [](Result<ParsedSong> r) -> Result<std::vector<ParsedSong>> {
        if (!r.ok())
            return r.error();
        return std::vector<ParsedSong>{std::move(r).value()};
    };
    switch (format) {
    case SongFormat::OpenSong: return one(parseOpenSong(bytes, fallbackTitle));
    case SongFormat::CcliUsr: return one(parseCcliUsr(bytes, fallbackTitle));
    case SongFormat::CcliTxt: return one(parseCcliTxt(bytes, fallbackTitle));
    case SongFormat::SongBeamer: return one(parseSongBeamer(bytes, fallbackTitle));
    case SongFormat::WordsOfWorship: return one(parseWordsOfWorship(bytes, fallbackTitle));
    case SongFormat::ZionWorx: return parseZionWorx(bytes);
    case SongFormat::VideoPsalm: return parseVideoPsalm(bytes);
    case SongFormat::Unknown: break;
    }
    return invalid(QStringLiteral("not a song format Lumen reads"));
}

} // namespace lumen::core::songs
