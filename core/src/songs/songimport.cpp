#include "lumen/core/songs/songimport.h"
#include "lumen/core/songs/chords.h"

#include "lumen/core/textfold.h"

#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QStringDecoder>
#include <QXmlStreamReader>
#include <cctype>
#include <QBuffer>
#include <QSet>
#include <private/qzipreader_p.h>

#include <algorithm>
#include <array>
#include <optional>

namespace lumen::core::songs {

// ---- small helpers ------------------------------------------------------

int ParsedSection::lineCount() const
{
    int count = 0;
    for (const auto &block : blocks)
        count += int(block.size());
    return count;
}

QStringList ParsedSection::texts() const
{
    QStringList out;
    for (const auto &block : blocks) {
        for (const LyricLine &line : block)
            out << line.text;
    }
    return out;
}

namespace {

Error invalid(const QString &message)
{
    return Error{Error::Code::Invalid, message};
}


// Turns a section name from OpenLyrics ("v1", "c", "c2", "p", "v1a") into
// Lumen's label.
QString labelFromOpenLyricsName(const QString &name)
{
    static const QRegularExpression pattern(QStringLiteral(R"(^([a-z]+)(\d*)([a-z]?)$)"),
                                            QRegularExpression::CaseInsensitiveOption);
    const auto match = pattern.match(name.trimmed());
    if (!match.hasMatch())
        return name.trimmed();
    const QString kind = match.captured(1).toLower();
    const QString number = match.captured(2);
    const QString part = match.captured(3).toLower();

    QString base;
    if (kind == QLatin1String("v"))
        return QStringLiteral("Verse ") + (number.isEmpty() ? QStringLiteral("1") : number) + part;
    if (kind == QLatin1String("c"))
        base = QStringLiteral("Chorus");
    else if (kind == QLatin1String("p") || kind == QLatin1String("pc") || kind == QLatin1String("pre"))
        base = QStringLiteral("Pre-chorus");
    else if (kind == QLatin1String("b"))
        base = QStringLiteral("Bridge");
    else if (kind == QLatin1String("e") || kind == QLatin1String("o"))
        base = QStringLiteral("Ending");
    else if (kind == QLatin1String("i"))
        base = QStringLiteral("Intro");
    else if (kind == QLatin1String("t"))
        base = QStringLiteral("Tag");
    else
        return name.trimmed();
    if (!number.isEmpty() && number != QLatin1String("1"))
        base += u' ' + number;
    return base + part;
}

} // namespace

// Windows-1252 bytes 0x80-0x9F; the rest of the range matches Latin-1.
static constexpr std::array<char16_t, 32> cp1252High{
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178};

QString decodeWindows1252(const QByteArray &bytes)
{
    QString text;
    text.reserve(bytes.size());
    for (const char byte : bytes) {
        const auto b = static_cast<unsigned char>(byte);
        text += (b >= 0x80 && b <= 0x9F) ? QChar(cp1252High[b - 0x80]) : QChar(b);
    }
    return text;
}

// ---- encodings and names --------------------------------------------------

QString decodeText(const QByteArray &bytes)
{
    if (bytes.startsWith("\xEF\xBB\xBF"))
        return QString::fromUtf8(bytes.mid(3));
    if (bytes.startsWith("\xFF\xFE")) {
        QStringDecoder utf16(QStringDecoder::Utf16LE);
        return utf16(bytes.mid(2));
    }
    if (bytes.startsWith("\xFE\xFF")) {
        QStringDecoder utf16(QStringDecoder::Utf16BE);
        return utf16(bytes.mid(2));
    }
    QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    const QString text = utf8(bytes);
    if (!utf8.hasError())
        return text;
    return decodeWindows1252(bytes);
}

QString titleFromFileName(const QString &fileName)
{
    QString base = QFileInfo(fileName).completeBaseName();
    // Drop a leading number such as "017 " or "3_" that orders files.
    static const QRegularExpression number(QStringLiteral(R"(^\d+[\s._-]+(?=\S))"));
    base.remove(number);
    base.replace(u'_', u' ').replace(u'-', u' ');
    QStringList words = base.simplified().split(u' ', Qt::SkipEmptyParts);
    for (QString &word : words)
        word[0] = word[0].toUpper();
    return words.join(u' ');
}

QString sectionLabelFromHeader(const QString &line)
{
    // Also as Word documents write them: "VERSE ONE", "Chorus x2", "(Repeat
    // Chorus)", "Verse 2 -", "1st verse".
    static const QRegularExpression header(
        QStringLiteral(R"(^\s*[\[\(]?\s*(?:repeat\s+(?:the\s+)?)?(?:(\d+)(?:st|nd|rd|th)\s+)?)"
                       R"((verse|v|chorus|c|refrain|pre-?\s*chorus|pc|bridge|b|tag|ending|end|outro|coda|intro|interlude))"
                       R"(\s*(\d+|one|two|three|four|five|six|seven|eight|nine|ten)?\s*[\]\)]?\s*)"
                       R"((?:[\(\[]?\s*(?:x\s*\d+|\d+\s*x|repeat(?:ed)?|twice)\s*[\)\]]?\s*)?[:.\-–]?\s*$)"),
        QRegularExpression::CaseInsensitiveOption);
    const auto match = header.match(line);
    if (!match.hasMatch())
        return {};
    static const QStringList words{"one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten"};
    const QString kind = match.captured(2).toLower().remove(u' ').remove(u'-');
    QString number = !match.captured(3).isEmpty() ? match.captured(3) : match.captured(1);
    if (const qsizetype w = words.indexOf(number.toLower()); w >= 0)
        number = QString::number(w + 1);
    const bool extra = !number.isEmpty() && number != QLatin1String("1");

    if (kind == QLatin1String("verse") || kind == QLatin1String("v"))
        return number.isEmpty() ? QStringLiteral("Verse") : QStringLiteral("Verse ") + number;
    QString base;
    if (kind == QLatin1String("chorus") || kind == QLatin1String("c") || kind == QLatin1String("refrain"))
        base = QStringLiteral("Chorus");
    else if (kind == QLatin1String("prechorus") || kind == QLatin1String("pc"))
        base = QStringLiteral("Pre-chorus");
    else if (kind == QLatin1String("bridge") || kind == QLatin1String("b"))
        base = QStringLiteral("Bridge");
    else if (kind == QLatin1String("tag"))
        base = QStringLiteral("Tag");
    else if (kind == QLatin1String("intro"))
        base = QStringLiteral("Intro");
    else if (kind == QLatin1String("interlude"))
        base = QStringLiteral("Interlude");
    else
        base = QStringLiteral("Ending");
    return extra ? base + u' ' + number : base;
}

namespace {

// The kinds of section chorusAfterEveryVerse cares about, from a label as
// stored (Lumen's own "Verse 2", "Chorus 2", "Pre-chorus", or a label typed
// in another language).
enum class SectionKind { Verse, Chorus, PreChorus, Other };

struct SectionName
{
    SectionKind kind = SectionKind::Other;
    QString verse; // a verse without its part letter: "verse 1" for "Verse 1a"
    bool part = false;
};

SectionName sectionName(const QString &label)
{
    static const QRegularExpression verse(
        QStringLiteral(R"(^(verse|strophe|couplet|estrofa|verso)\s*(\d*)\s*([a-z]?)$)"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression chorus(
        QStringLiteral(R"(^(chorus|refrain|refr\x{00E3}o|coro|estribillo)\s*\d*\s*[a-z]?$)"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression preChorus(QStringLiteral(R"(^pre-?\s*(chorus|refrain)\s*\d*\s*[a-z]?$)"),
                                              QRegularExpression::CaseInsensitiveOption);
    const QString text = label.simplified();
    if (const auto m = verse.match(text); m.hasMatch())
        return {SectionKind::Verse, (m.captured(1) + u' ' + m.captured(2)).toLower(), !m.captured(3).isEmpty()};
    if (chorus.match(text).hasMatch())
        return {SectionKind::Chorus, {}, false};
    if (preChorus.match(text).hasMatch())
        return {SectionKind::PreChorus, {}, false};
    return {};
}

} // namespace

QStringList chorusAfterEveryVerse(const QStringList &order)
{
    std::vector<SectionName> names;
    names.reserve(std::size_t(order.size()));
    QString chorus; // the latest chorus; before any, the song's first
    for (const QString &label : order) {
        names.push_back(sectionName(label));
        if (chorus.isEmpty() && names.back().kind == SectionKind::Chorus)
            chorus = label;
    }
    if (chorus.isEmpty())
        return order;

    const auto kindAt = [&](qsizetype i) { return i < order.size() ? names[std::size_t(i)].kind : SectionKind::Other; };
    QStringList out;
    for (qsizetype i = 0; i < order.size(); ++i) {
        const SectionName &name = names[std::size_t(i)];
        out << order[i];
        if (name.kind == SectionKind::Chorus)
            chorus = order[i];
        if (name.kind != SectionKind::Verse)
            continue;
        // "Verse 1a" then "Verse 1b": one verse, the chorus comes after both.
        if (kindAt(i + 1) == SectionKind::Verse) {
            const SectionName &next = names[std::size_t(i + 1)];
            if ((name.part || next.part) && next.verse == name.verse)
                continue;
        }
        // A pre-chorus leads into the chorus: it goes after that.
        if (kindAt(i + 1) == SectionKind::PreChorus) {
            if (kindAt(i + 2) == SectionKind::Chorus)
                continue;
            out << order[++i] << chorus;
            continue;
        }
        if (kindAt(i + 1) != SectionKind::Chorus)
            out << chorus;
    }
    return out;
}

QString slideBreaksFromBlankLines(const QString &text)
{
    const QStringList lines = QString(text).replace(QStringLiteral("\r\n"), QStringLiteral("\n")).split(u'\n');
    QStringList out;
    bool inSection = false;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString line = lines[i].trimmed();
        if (!sectionLabelFromHeader(line).isEmpty()) {
            inSection = true;
            out << QString() << line;
            continue;
        }
        if (line.isEmpty()) {
            // The next line with text decides: lyrics continue the section.
            qsizetype next = i + 1;
            while (next < lines.size() && lines[next].trimmed().isEmpty())
                ++next;
            const bool header = next < lines.size() && !sectionLabelFromHeader(lines[next].trimmed()).isEmpty();
            if (inSection && next < lines.size() && !header) {
                if (out.isEmpty() || out.last() != QLatin1String("---"))
                    out << QStringLiteral("---");
            } else {
                out << QString();
            }
            i = next - 1;
            continue;
        }
        out << line;
    }
    return out.join(u'\n');
}

// ---- plain text ------------------------------------------------------------
//
// Accepted layouts, freely mixed:
//   Title: / Author: / Copyright: / CCLI: / Key: / Tempo: lines at the top
//   A lone first line followed by labelled sections is the title (CCLI style)
//   Section headers on their own line: "Verse 1", "[Chorus]", "V2:", "Bridge"
//   Stanzas separated by blank lines; unlabelled ones become verses
//   A header with no lines repeats that section ("Chorus" again)
//   An unlabelled stanza written out again is a chorus
//   "---" inside a section forces a slide break
//   Trailing "© ..." and "CCLI Song # ..." lines are read as details

namespace {

struct Stanza
{
    QString label; // canonical, or empty
    std::vector<std::vector<LyricLine>> blocks{{}};
    // For TextSongTrace: the source line of each lyric line (as blocks),
    // the header line and the stanza's first and last lines.
    std::vector<std::vector<int>> lineNumbers{{}};
    int header = -1;
    int first = -1;
    int last = -1;
    bool chords = false;
    bool merged = false; // its header named the stanza after it

    void add(const LyricLine &line, int number)
    {
        blocks.back().push_back(line);
        lineNumbers.back().push_back(number);
        chords = chords || line.chords.contains(u'[');
    }

    bool hasLines() const
    {
        for (const auto &block : blocks) {
            if (!block.empty())
                return true;
        }
        return false;
    }
};

ParsedSection sectionFrom(const QString &label, const Stanza &stanza)
{
    ParsedSection section{label, {}};
    for (const auto &block : stanza.blocks) {
        if (!block.empty())
            section.blocks.push_back(block);
    }
    return section;
}

} // namespace

Result<ParsedSong> parseTextSong(const QString &text, const QString &fallbackTitle, TextSongTrace *trace)
{
    TextSongTrace ignored;
    TextSongTrace &traced = trace ? *trace : ignored;
    traced = {};
    QString normalised = text;
    normalised.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(u'\r', u'\n');
    QStringList lines = normalised.split(u'\n');

    ParsedSong song;

    // Details at the top.
    static const QRegularExpression meta(
        QStringLiteral(R"(^\s*(title|authors?|words|copyright|ccli(?:\s*(?:song\s*)?(?:number|no\.?|#))?|key|tempo)\s*[:#]\s*(.*)$)"),
        QRegularExpression::CaseInsensitiveOption);
    qsizetype start = 0;
    for (; start < lines.size(); ++start) {
        const QString &line = lines[start];
        if (line.trimmed().isEmpty())
            continue;
        const auto match = meta.match(line);
        if (!match.hasMatch())
            break;
        traced.detailLines << int(start);
        const QString field = match.captured(1).toLower();
        const QString value = match.captured(2).trimmed();
        if (field == QLatin1String("title"))
            song.title = value;
        else if (field.startsWith(QLatin1String("author")) || field == QLatin1String("words"))
            song.authors << value;
        else if (field == QLatin1String("copyright"))
            song.copyright = value;
        else if (field.startsWith(QLatin1String("ccli")))
            song.ccli = value;
        else if (field == QLatin1String("key"))
            song.key = value;
        else if (field == QLatin1String("tempo"))
            song.tempo = value;
    }

    // Details at the bottom (CCLI SongSelect style).
    static const QRegularExpression footer(
        QStringLiteral(R"(^\s*(?:(©|\(c\)|copyright\b)\s*(.*)|ccli\s*song\s*(?:#|no\.?|number)?\s*:?\s*(\d+).*|ccli\s*licen[cs]e.*|for use solely.*)$)"),
        QRegularExpression::CaseInsensitiveOption);
    qsizetype end = lines.size();
    while (end > start) {
        const QString &line = lines[end - 1];
        if (line.trimmed().isEmpty()) {
            --end;
            continue;
        }
        const auto match = footer.match(line);
        if (!match.hasMatch())
            break;
        traced.creditLines.prepend(int(end - 1));
        if (!match.captured(1).isEmpty() && song.copyright.isEmpty())
            song.copyright = match.captured(2).trimmed();
        if (!match.captured(3).isEmpty() && song.ccli.isEmpty())
            song.ccli = match.captured(3);
        --end;
    }

    // Stanzas.
    std::vector<Stanza> stanzas;
    std::optional<Stanza> current;
    auto close = [&] {
        if (current && (current->hasLines() || !current->label.isEmpty()))
            stanzas.push_back(*current);
        current.reset();
    };
    for (qsizetype i = start; i < end; ++i) {
        const QString line = lines[i].trimmed();
        if (line.isEmpty()) {
            close();
            continue;
        }
        if (line == QLatin1String("---")) {
            if (current && !current->blocks.back().empty()) {
                current->blocks.push_back({});
                current->lineNumbers.push_back({});
            }
            if (current)
                current->last = int(i);
            continue;
        }
        if (const QString label = sectionLabelFromHeader(line); !label.isEmpty()) {
            close();
            current = Stanza{label};
            current->header = current->first = current->last = int(i);
            continue;
        }
        // "Verse 1: Amazing grace…": the label, then the words.
        static const QRegularExpression inlineHeader(QStringLiteral(R"(^\s*(\S[^:]{0,20}):\s+(\S.*)$)"));
        if (const auto m = inlineHeader.match(line); m.hasMatch()) {
            if (const QString label = sectionLabelFromHeader(m.captured(1)); !label.isEmpty()) {
                close();
                current = Stanza{label};
                current->first = current->last = int(i);
                const ChordedLine words = splitChords(m.captured(2));
                current->add({words.text, words.chordPro}, int(i));
                continue;
            }
        }
        if (!current) {
            current = Stanza{};
            current->first = int(i);
        }
        current->last = int(i);
        // Chords: inline ("[G]Amazing [C]grace"), or on their own line
        // above the words; never shown to the audience.
        if (isChordLine(line)) {
            const QString next = i + 1 < end ? lines[i + 1] : QString();
            if (!next.trimmed().isEmpty() && !isChordLine(next) && sectionLabelFromHeader(next.trimmed()).isEmpty()
                && next.trimmed() != QLatin1String("---")) {
                const ChordedLine merged = splitChords(mergeChordLine(lines[i], next));
                current->add({merged.text, merged.chordPro}, int(i + 1));
                current->last = int(i + 1);
                ++i;
            }
            current->chords = true;
            continue; // chords with no words under them: left out
        }
        const ChordedLine split = splitChords(line);
        current->add({split.text, split.chordPro}, int(i));
    }
    close();

    // A lone first line before sections that are all labelled is the title
    // (the CCLI SongSelect layout). Otherwise it is lyrics.
    const bool restLabelled =
        stanzas.size() > 1
        && std::all_of(stanzas.begin() + 1, stanzas.end(),
                       [](const Stanza &s) { return !s.label.isEmpty() || !s.hasLines(); });
    if (!stanzas.empty() && stanzas.front().label.isEmpty() && restLabelled
        && stanzas.front().blocks.size() == 1 && stanzas.front().blocks.front().size() == 1) {
        if (song.title.isEmpty())
            song.title = stanzas.front().blocks.front().front().text;
        traced.titleLine = stanzas.front().first;
        stanzas.erase(stanzas.begin());
    }

    // A header on its own, then an unlabelled stanza: the header names it
    // (unless the header repeats a section seen before).
    QStringList seen;
    for (std::size_t i = 0; i < stanzas.size(); ++i) {
        Stanza &s = stanzas[i];
        if (!s.label.isEmpty() && !s.hasLines() && !seen.contains(s.label) && i + 1 < stanzas.size()
            && stanzas[i + 1].label.isEmpty() && stanzas[i + 1].hasLines()) {
            stanzas[i + 1].label = s.label;
            stanzas[i + 1].header = s.header;
            stanzas[i + 1].first = s.first;
            s.label.clear(); // now an empty stanza: dropped below
            s.merged = true;
            continue;
        }
        if (!s.label.isEmpty() && s.hasLines())
            seen << s.label;
    }

    // Sections and play order. Unlabelled stanzas get placeholder keys and are
    // named once we know which ones repeat.
    const QString autoPrefix = QStringLiteral("\x01auto");
    QHash<QString, bool> mayBeChorus; // placeholder -> unlabelled (not "Verse")
    auto findByLyrics = [&song](const Stanza &stanza) -> QString {
        const ParsedSection candidate = sectionFrom({}, stanza);
        for (const ParsedSection &section : song.sections) {
            if (section.texts() == candidate.texts())
                return section.label;
        }
        return {};
    };
    auto exists = [&song](const QString &label) {
        return std::any_of(song.sections.begin(), song.sections.end(),
                           [&](const ParsedSection &s) { return s.label == label; });
    };
    int autoCount = 0;

    // The trace: one part per stanza, as it plays.
    auto part = [&traced](const Stanza &stanza, TextPart::Kind kind, const QString &label, bool sameWords = false) {
        TextPart p;
        p.kind = kind;
        p.label = label;
        p.headerLine = stanza.header;
        p.firstLine = stanza.first;
        p.lastLine = stanza.last;
        p.sameWords = sameWords;
        p.chords = stanza.chords;
        if (kind == TextPart::Kind::Section) {
            for (std::size_t b = 0; b < stanza.blocks.size(); ++b)
                if (!stanza.blocks[b].empty())
                    p.lineNumbers.push_back(stanza.lineNumbers[b]);
        }
        traced.parts.push_back(std::move(p));
    };

    for (const Stanza &stanza : stanzas) {
        if (stanza.merged)
            continue;
        if (stanza.label.isEmpty() || stanza.label == QLatin1String("Verse")) {
            if (!stanza.hasLines()) {
                part(stanza, TextPart::Kind::Missing, stanza.label);
                continue;
            }
            if (const QString same = findByLyrics(stanza); !same.isEmpty()) {
                song.order << same;
                part(stanza, TextPart::Kind::Repeat, same, true);
                continue;
            }
            const QString key = autoPrefix + QString::number(autoCount++);
            mayBeChorus.insert(key, stanza.label.isEmpty());
            song.sections.push_back(sectionFrom(key, stanza));
            song.order << key;
            part(stanza, TextPart::Kind::Section, key);
            continue;
        }
        if (!stanza.hasLines()) {
            if (exists(stanza.label)) {
                song.order << stanza.label;
                part(stanza, TextPart::Kind::Repeat, stanza.label);
            } else {
                song.warnings << QStringLiteral("\"%1\" has no lines and was skipped").arg(stanza.label);
                part(stanza, TextPart::Kind::Missing, stanza.label);
            }
            continue;
        }
        if (exists(stanza.label)) {
            if (findByLyrics(stanza) == stanza.label) {
                song.order << stanza.label;
                part(stanza, TextPart::Kind::Repeat, stanza.label, true);
                continue;
            }
            int n = 2;
            while (exists(stanza.label + u' ' + QString::number(n)))
                ++n;
            const QString label = stanza.label + u' ' + QString::number(n);
            song.sections.push_back(sectionFrom(label, stanza));
            song.order << label;
            part(stanza, TextPart::Kind::Section, label);
            continue;
        }
        song.sections.push_back(sectionFrom(stanza.label, stanza));
        song.order << stanza.label;
        part(stanza, TextPart::Kind::Section, stanza.label);
    }

    // Name the placeholders: unlabelled stanzas that repeat are choruses, the
    // rest are verses numbered around any verses the file labelled itself.
    QHash<QString, QString> names;
    int choruses = 0;
    for (const ParsedSection &section : song.sections) {
        if (section.label.startsWith(autoPrefix) && mayBeChorus.value(section.label)
            && song.order.count(section.label) > 1) {
            QString name = QStringLiteral("Chorus");
            if (choruses > 0 || exists(name))
                name += u' ' + QString::number(choruses + (exists(QStringLiteral("Chorus")) ? 2 : 1));
            ++choruses;
            names.insert(section.label, name);
        }
    }
    int verse = 1;
    for (const ParsedSection &section : song.sections) {
        if (!section.label.startsWith(autoPrefix) || names.contains(section.label))
            continue;
        while (exists(QStringLiteral("Verse %1").arg(verse)))
            ++verse;
        names.insert(section.label, QStringLiteral("Verse %1").arg(verse++));
    }
    for (ParsedSection &section : song.sections)
        section.label = names.value(section.label, section.label);
    for (QString &label : song.order)
        label = names.value(label, label);
    for (TextPart &p : traced.parts) {
        p.namedByLumen = p.label.startsWith(autoPrefix) || p.label == QLatin1String("Verse");
        p.label = names.value(p.label, p.label);
        for (std::size_t k = 0; k < song.sections.size(); ++k)
            if (p.kind != TextPart::Kind::Missing && song.sections[k].label == p.label)
                p.section = int(k);
    }
    // The play order as written, with the chorus after every verse.
    song.order = chorusAfterEveryVerse(song.order);

    if (song.sections.empty())
        return invalid(QStringLiteral("No lyrics found"));
    if (song.title.isEmpty())
        song.title = fallbackTitle;
    return song;
}

// ---- OpenLyrics -------------------------------------------------------------

namespace {

// Reads one <lines> element into lines, splitting at <br/> and collecting
// chord names. Formatting whitespace from pretty-printed XML is collapsed.
std::vector<LyricLine> readLines(QXmlStreamReader &xml)
{
    std::vector<LyricLine> out;
    LyricLine line;
    bool chorded = false; // line.chords holds the line in ChordPro form
    auto finish = [&] {
        line.text = line.text.simplified();
        line.chords = chorded ? line.chords.simplified() : QString();
        if (!line.text.isEmpty())
            out.push_back(line);
        line = {};
        chorded = false;
    };
    int depth = 1;
    while (depth > 0 && !xml.atEnd()) {
        switch (xml.readNext()) {
        case QXmlStreamReader::StartElement: {
            const auto name = xml.name();
            if (name == QLatin1String("br")) {
                finish();
                xml.skipCurrentElement();
            } else if (name == QLatin1String("comment")) {
                xml.skipCurrentElement();
            } else if (name == QLatin1String("chord")) {
                const auto attrs = xml.attributes();
                QString chord = attrs.value(QStringLiteral("name")).toString();
                if (chord.isEmpty()) {
                    chord = attrs.value(QStringLiteral("root")).toString();
                    if (const auto bass = attrs.value(QStringLiteral("bass")); !bass.isEmpty())
                        chord += u'/' + bass.toString();
                }
                if (!chord.isEmpty()) {
                    line.chords += u'[' + chord + u']';
                    chorded = true;
                }
                ++depth; // chords may wrap text in OpenLyrics 0.9
            } else {
                ++depth; // formatting tags: keep their text
            }
            break;
        }
        case QXmlStreamReader::EndElement:
            --depth;
            break;
        case QXmlStreamReader::Characters:
            line.text += xml.text();
            line.chords += xml.text();
            break;
        default:
            break;
        }
    }
    finish();
    return out;
}

} // namespace

Result<ParsedSong> parseOpenLyrics(const QByteArray &bytes)
{
    QXmlStreamReader xml(bytes);
    if (!xml.readNextStartElement() || xml.name() != QLatin1String("song"))
        return invalid(QStringLiteral("Not an OpenLyrics file (no <song> element)"));

    ParsedSong song;
    QStringList orderNames;
    QStringList sectionNames;
    QString language; // the first language met; other languages are skipped

    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        const auto name = xml.name();
        if (name == QLatin1String("title")) {
            const QString title = xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
            if (song.title.isEmpty())
                song.title = title;
        } else if (name == QLatin1String("author")) {
            const QString author = xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
            if (!author.isEmpty())
                song.authors << author;
        } else if (name == QLatin1String("copyright")) {
            song.copyright = xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
        } else if (name == QLatin1String("ccliNo")) {
            song.ccli = xml.readElementText().simplified();
        } else if (name == QLatin1String("key")) {
            song.key = xml.readElementText().simplified();
        } else if (name == QLatin1String("tempo")) {
            const QString type = xml.attributes().value(QStringLiteral("type")).toString();
            const QString value = xml.readElementText().simplified();
            song.tempo = type == QLatin1String("bpm") ? value + QStringLiteral(" bpm") : value;
        } else if (name == QLatin1String("verseOrder")) {
            orderNames = xml.readElementText().simplified().split(u' ', Qt::SkipEmptyParts);
        } else if (name == QLatin1String("verse")) {
            const QString verseName = xml.attributes().value(QStringLiteral("name")).toString();
            const QString lang = xml.attributes().value(QStringLiteral("lang")).toString();
            if (language.isEmpty())
                language = lang;
            const bool otherLanguage = !lang.isEmpty() && !language.isEmpty() && lang != language;
            const QString key = verseName.toLower();
            if (otherLanguage || sectionNames.contains(key)) {
                xml.skipCurrentElement();
                continue;
            }
            ParsedSection section{labelFromOpenLyricsName(verseName), {}};
            while (xml.readNextStartElement()) {
                if (xml.name() == QLatin1String("lines")) {
                    auto block = readLines(xml);
                    if (!block.empty())
                        section.blocks.push_back(std::move(block));
                } else {
                    xml.skipCurrentElement();
                }
            }
            if (section.blocks.empty()) {
                song.warnings << QStringLiteral("Verse \"%1\" has no lines").arg(verseName);
                continue;
            }
            sectionNames << key;
            song.sections.push_back(std::move(section));
        }
    }
    if (xml.hasError()) {
        return invalid(QStringLiteral("Line %1: %2").arg(xml.lineNumber()).arg(xml.errorString()));
    }
    if (song.sections.empty())
        return invalid(QStringLiteral("No lyrics found"));
    if (song.title.isEmpty())
        return invalid(QStringLiteral("The song has no title"));

    for (const QString &name : orderNames) {
        const qsizetype index = sectionNames.indexOf(name.toLower());
        if (index < 0)
            song.warnings << QStringLiteral("verseOrder names \"%1\", which is not in the song").arg(name);
        else
            song.order << song.sections[std::size_t(index)].label;
    }
    if (song.order.isEmpty()) { // no verseOrder: as written, a chorus after every verse
        for (const ParsedSection &section : song.sections)
            song.order << section.label;
        song.order = chorusAfterEveryVerse(song.order);
    }
    return song;
}

// ---- slides and search ------------------------------------------------------

std::vector<std::vector<LyricLine>> splitIntoSlides(const std::vector<LyricLine> &lines, int maxLines)
{
    std::vector<std::vector<LyricLine>> slides;
    const int total = int(lines.size());
    if (total == 0)
        return slides;
    const int limit = qMax(1, maxLines);
    const int count = (total + limit - 1) / limit;
    const int base = total / count;
    const int extra = total % count; // the first `extra` slides take one more line
    int next = 0;
    for (int i = 0; i < count; ++i) {
        const int size = base + (i < extra ? 1 : 0);
        slides.emplace_back(lines.begin() + next, lines.begin() + next + size);
        next += size;
    }
    return slides;
}

QString normaliseForSearch(const QString &text)
{
    return foldForSearch(text);
}

QString slideChords(const std::vector<LyricLine> &lines)
{
    QStringList out;
    bool any = false;
    for (const LyricLine &line : lines) {
        any = any || !line.chords.isEmpty();
        out << (line.chords.isEmpty() ? line.text : line.chords);
    }
    return any ? out.join(u'\n') : QString();
}

Result<QString> textFromDocument(const QByteArray &bytes)
{
    QBuffer buffer;
    buffer.setData(bytes);
    buffer.open(QIODevice::ReadOnly);
    QZipReader zip(&buffer);
    if (!zip.isReadable())
        return invalid(QStringLiteral("Not a Word or OpenDocument file"));
    // Word: paragraphs <w:p>, text <w:t>, tabs and line breaks inside.
    // OpenDocument: paragraphs and headings <text:p>, <text:h>.
    const bool word = !zip.fileData(QStringLiteral("word/document.xml")).isEmpty();
    const QByteArray xmlBytes = zip.fileData(word ? QStringLiteral("word/document.xml") : QStringLiteral("content.xml"));
    if (xmlBytes.isEmpty())
        return invalid(QStringLiteral("No document text found"));
    QXmlStreamReader xml(xmlBytes);
    QStringList lines;
    QString line;
    int paragraphDepth = 0;
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        const auto name = xml.name();
        if (token == QXmlStreamReader::StartElement) {
            if (word ? name == QLatin1String("p") : (name == QLatin1String("p") || name == QLatin1String("h")))
                ++paragraphDepth;
            else if (word && name == QLatin1String("t"))
                line += xml.readElementText();
            else if (name == QLatin1String("tab"))
                line += u' ';
            else if (name == QLatin1String("br") || name == QLatin1String("line-break")) {
                lines << line;
                line.clear();
            } else if (!word && name == QLatin1String("s"))
                line += u' ';
        } else if (token == QXmlStreamReader::Characters && !word && paragraphDepth > 0) {
            line += xml.text();
        } else if (token == QXmlStreamReader::EndElement
                   && (word ? name == QLatin1String("p") : (name == QLatin1String("p") || name == QLatin1String("h")))) {
            --paragraphDepth;
            lines << line;
            line.clear();
        }
    }
    if (xml.hasError())
        return invalid(QStringLiteral("The document could not be read: %1").arg(xml.errorString()));
    return lines.join(u'\n');
}

Result<QString> textFromRtf(const QByteArray &bytes)
{
    if (!bytes.startsWith("{\\rtf"))
        return invalid(QStringLiteral("Not an RTF file"));
    // Groups whose text is not the document's: fonts, colours, styles,
    // document details, pictures, and any {\\* ...} destination.
    static const QSet<QByteArray> skipped{"fonttbl", "colortbl", "stylesheet", "info", "pict", "header", "footer",
                                          "headerl", "headerr", "footerl", "footerr", "listtable", "listoverridetable",
                                          "rsidtbl", "themedata", "colorschememapping", "latentstyles", "datastore",
                                          "xmlnstbl", "generator", "object", "fldinst"};
    QString out;
    QByteArray pendingBytes; // \'hh bytes, decoded together (Windows-1252)
    struct State { bool skip = false; int ucSkip = 1; };
    std::vector<State> stack{{}};
    int skipChars = 0; // after \uN: the fallback characters to leave out
    auto flush = [&] {
        if (!pendingBytes.isEmpty()) {
            if (!stack.back().skip) {
                // Windows-1252 for the common characters (curly quotes, dashes).
                for (unsigned char b : pendingBytes) {
                    static const char16_t cp1252[32] = {0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                                        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
                                                        0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                                        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178};
                    out += (b >= 0x80 && b < 0xA0 && cp1252[b - 0x80]) ? QChar(cp1252[b - 0x80]) : QChar(b);
                }
            }
            pendingBytes.clear();
        }
    };
    for (qsizetype i = 0; i < bytes.size(); ++i) {
        const char c = bytes[i];
        if (c == '{') {
            flush();
            stack.push_back(stack.back());
            // {\\* ...}: an optional destination, never text.
            if (i + 2 < bytes.size() && bytes[i + 1] == '\\' && bytes[i + 2] == '*')
                stack.back().skip = true;
        } else if (c == '}') {
            flush();
            if (stack.size() > 1)
                stack.pop_back();
        } else if (c == '\\' && i + 1 < bytes.size()) {
            const char n = bytes[i + 1];
            if (n == '\'' && i + 3 < bytes.size()) { // \'hh
                if (skipChars > 0) {
                    --skipChars;
                } else {
                    pendingBytes += char(bytes.mid(i + 2, 2).toInt(nullptr, 16));
                }
                i += 3;
                continue;
            }
            flush();
            if (n == '\\' || n == '{' || n == '}') {
                if (!stack.back().skip)
                    out += QChar::fromLatin1(n);
                ++i;
                continue;
            }
            if (n == '~') { if (!stack.back().skip) out += QChar(0xA0); ++i; continue; }
            if (n == '-' || n == '_' || n == '*') { ++i; continue; }
            if (n == '\n' || n == '\r') { if (!stack.back().skip) out += u'\n'; ++i; continue; }
            // A control word and its number.
            qsizetype j = i + 1;
            while (j < bytes.size() && std::isalpha(static_cast<unsigned char>(bytes[j])))
                ++j;
            const QByteArray word = bytes.mid(i + 1, j - i - 1);
            qsizetype k = j;
            if (k < bytes.size() && (bytes[k] == '-' || std::isdigit(static_cast<unsigned char>(bytes[k])))) {
                ++k;
                while (k < bytes.size() && std::isdigit(static_cast<unsigned char>(bytes[k])))
                    ++k;
            }
            const int number = bytes.mid(j, k - j).toInt();
            if (k < bytes.size() && bytes[k] == ' ')
                ++k; // the space ending a control word
            i = k - 1;
            if (skipped.contains(word)) {
                stack.back().skip = true;
            } else if (stack.back().skip) {
                // nothing
            } else if (word == "par" || word == "line" || word == "sect" || word == "page") {
                out += u'\n';
            } else if (word == "tab") {
                out += u' ';
            } else if (word == "uc") {
                stack.back().ucSkip = number;
            } else if (word == "u") {
                out += QChar(char16_t(number < 0 ? number + 65536 : number));
                skipChars = stack.back().ucSkip;
            } else if (word == "emdash") {
                out += QChar(0x2014);
            } else if (word == "endash") {
                out += QChar(0x2013);
            } else if (word == "lquote") {
                out += QChar(0x2018);
            } else if (word == "rquote") {
                out += QChar(0x2019);
            } else if (word == "ldblquote") {
                out += QChar(0x201C);
            } else if (word == "rdblquote") {
                out += QChar(0x201D);
            }
        } else if (c == '\r' || c == '\n') {
            // line breaks in the file itself mean nothing
        } else {
            flush();
            if (skipChars > 0) {
                --skipChars;
                continue;
            }
            if (!stack.back().skip)
                out += QChar::fromLatin1(c);
        }
    }
    flush();
    // Trailing spaces on each line, and runs of blank lines, go.
    QStringList lines = out.split(u'\n');
    for (QString &line : lines)
        line = line.trimmed();
    return lines.join(u'\n').trimmed();
}

} // namespace lumen::core::songs
