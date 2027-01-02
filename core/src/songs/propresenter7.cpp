// ProPresenter 7 (.pro) documents: protocol buffers (rv.data.Presentation).
// Only the parts a song needs are read, with a small wire-format reader, so
// Lumen needs no protobuf library. Field numbers are those of the community
// ProPresenter7-Proto definitions (github.com/greyshirtguy/ProPresenter7-Proto):
//
//   Presentation     name 3, selected_arrangement 10, arrangements 11,
//                    cue_groups 12, cues 13, ccli 14, music_key 22
//   Arrangement      uuid 1, group_identifiers 3
//   CueGroup         group 1 (uuid 1, name 2), cue_identifiers 2
//   Cue              uuid 1, actions 10
//   Action           slide 23 -> SlideType presentation 2
//   PresentationSlide base_slide 1 -> Slide elements 1 -> Slide.Element
//                    element 1 -> Graphics.Element text 13 -> rtf_data 5
//   UUID             string 1

#include "lumen/core/songs/foreignimport.h"

#include <QHash>

namespace lumen::core::songs {

namespace {

// One message's fields, in order. Anything that does not add up (a number
// cut off, a length past the end, a wire type that protobuf no longer has)
// stops the reading and marks the whole document as damaged.
class Message
{
public:
    struct Field
    {
        quint64 number = 0;
        int wire = 0;
        quint64 value = 0; // wire type 0
        QByteArrayView bytes; // wire type 2
    };

    Message(QByteArrayView data, bool &damaged) : m_data(data), m_damaged(damaged) {}

    bool next(Field &field)
    {
        if (m_damaged || m_at >= m_data.size())
            return false;
        quint64 key = 0;
        if (!varint(key) || (key >> 3) == 0)
            return fail();
        field = {key >> 3, int(key & 7), 0, {}};
        switch (field.wire) {
        case 0:
            return varint(field.value) || fail();
        case 1:
            return skip(8) || fail();
        case 2: {
            quint64 length = 0;
            if (!varint(length) || length > quint64(m_data.size() - m_at))
                return fail();
            field.bytes = m_data.sliced(m_at, qsizetype(length));
            m_at += qsizetype(length);
            return true;
        }
        case 5:
            return skip(4) || fail();
        default:
            return fail();
        }
    }

private:
    bool varint(quint64 &out)
    {
        out = 0;
        for (int shift = 0; shift < 64 && m_at < m_data.size(); shift += 7) {
            const auto byte = quint8(m_data[m_at++]);
            out |= quint64(byte & 0x7f) << shift;
            if (!(byte & 0x80))
                return true;
        }
        return false;
    }
    bool skip(qsizetype n)
    {
        if (n > m_data.size() - m_at)
            return false;
        m_at += n;
        return true;
    }
    bool fail()
    {
        m_damaged = true;
        return false;
    }

    QByteArrayView m_data;
    qsizetype m_at = 0;
    bool &m_damaged;
};

// Every length-delimited value of one field number.
QList<QByteArrayView> all(QByteArrayView data, quint64 number, bool &damaged)
{
    QList<QByteArrayView> out;
    Message message(data, damaged);
    Message::Field f;
    while (message.next(f)) {
        if (f.number == number && f.wire == 2)
            out << f.bytes;
    }
    return out;
}

// The last value of a field (protobuf's rule for one that is not repeated).
QByteArrayView one(QByteArrayView data, quint64 number, bool &damaged)
{
    const auto found = all(data, number, damaged);
    return found.isEmpty() ? QByteArrayView() : found.last();
}

QString stringOf(QByteArrayView data, quint64 number, bool &damaged)
{
    return QString::fromUtf8(one(data, number, damaged)).trimmed();
}

quint64 numberOf(QByteArrayView data, quint64 number, bool &damaged)
{
    quint64 value = 0;
    Message message(data, damaged);
    Message::Field f;
    while (message.next(f)) {
        if (f.number == number && f.wire == 0)
            value = f.value;
    }
    return value;
}

QString uuidOf(QByteArrayView uuidMessage, bool &damaged)
{
    return stringOf(uuidMessage, 1, damaged).toUpper();
}

// The words of one cue's slide: the text of its elements, in order.
std::vector<LyricLine> cueLines(QByteArrayView cue, bool &damaged)
{
    std::vector<LyricLine> lines;
    for (QByteArrayView action : all(cue, 10, damaged)) {
        const QByteArrayView presentation = one(one(action, 23, damaged), 2, damaged);
        const QByteArrayView slide = one(presentation, 1, damaged);
        for (QByteArrayView element : all(slide, 1, damaged)) {
            const QByteArrayView text = one(one(element, 1, damaged), 13, damaged);
            const QByteArrayView rtf = one(text, 5, damaged);
            if (rtf.isEmpty())
                continue;
            QString words = rtfToText(rtf.toByteArray());
            // The Mac writes a soft line break as U+2028.
            words.replace(QChar(0x2028), u'\n').replace(QChar(0x2029), u'\n');
            for (const QString &line : words.split(u'\n')) {
                if (!line.trimmed().isEmpty())
                    lines.push_back({line.trimmed(), {}});
            }
        }
    }
    return lines;
}

QString uniqueName(const QString &label, const ParsedSong &song)
{
    QString candidate = label;
    for (int n = 2; std::any_of(song.sections.begin(), song.sections.end(),
                                [&](const ParsedSection &s) { return s.label == candidate; });
         ++n)
        candidate = QStringLiteral("%1 %2").arg(label).arg(n);
    return candidate;
}

Error problem(const QString &what)
{
    return Error{Error::Code::Invalid, QStringLiteral("ProPresenter 7 document %1").arg(what)};
}

} // namespace

Result<ParsedSong> parseProPresenter7(const QByteArray &bytes, const QString &fallbackTitle)
{
    bool damaged = false;
    const QByteArrayView doc(bytes);
    const auto cues = all(doc, 13, damaged);
    const auto cueGroups = all(doc, 12, damaged);
    const auto arrangements = all(doc, 11, damaged);
    const QString name = stringOf(doc, 3, damaged);
    const QString selected = uuidOf(one(doc, 10, damaged), damaged);
    const QByteArrayView ccli = one(doc, 14, damaged);

    ParsedSong song;
    song.title = stringOf(ccli, 3, damaged);
    if (song.title.isEmpty())
        song.title = name.isEmpty() ? fallbackTitle : name;
    for (quint64 field : {1u, 2u}) { // author, artist credits
        const QString author = stringOf(ccli, field, damaged);
        if (!author.isEmpty() && !song.authors.contains(author))
            song.authors << author;
    }
    const quint64 year = numberOf(ccli, 5, damaged);
    const QString publisher = stringOf(ccli, 4, damaged);
    song.copyright = QStringList{year ? QString::number(year) : QString(), publisher}.join(u' ').trimmed();
    if (const quint64 number = numberOf(ccli, 6, damaged))
        song.ccli = QString::number(number);
    song.key = stringOf(doc, 22, damaged);

    QHash<QString, QByteArrayView> cueById;
    QStringList cueOrder;
    for (QByteArrayView cue : cues) {
        const QString id = uuidOf(one(cue, 1, damaged), damaged);
        cueById.insert(id, cue);
        cueOrder << id;
    }

    QHash<QString, QString> labelOf; // group uuid -> section label
    QStringList grouped;
    const auto addSection = [&](const QString &label, const QStringList &ids, const QString &groupId) {
        ParsedSection section{uniqueName(label, song), {}};
        for (const QString &id : ids) {
            if (!cueById.contains(id))
                continue;
            auto lines = cueLines(cueById.value(id), damaged);
            if (!lines.empty())
                section.blocks.push_back(std::move(lines));
        }
        if (section.blocks.empty())
            return; // a blank slide group, media only, ...
        if (!groupId.isEmpty())
            labelOf.insert(groupId, section.label);
        song.sections.push_back(std::move(section));
    };
    for (QByteArrayView cueGroup : cueGroups) {
        const QByteArrayView group = one(cueGroup, 1, damaged);
        const QString groupName = stringOf(group, 2, damaged);
        QStringList ids;
        for (QByteArrayView id : all(cueGroup, 2, damaged))
            ids << uuidOf(id, damaged);
        grouped << ids;
        QString label = sectionLabelFromHeader(groupName);
        if (label.isEmpty())
            label = groupName.isEmpty() ? QStringLiteral("Verse") : groupName;
        addSection(label, ids, uuidOf(one(group, 1, damaged), damaged));
    }
    // Slides in no group are kept too.
    QStringList loose;
    for (const QString &id : cueOrder) {
        if (!grouped.contains(id))
            loose << id;
    }
    if (!loose.isEmpty())
        addSection(song.sections.empty() ? QStringLiteral("Verse 1") : QStringLiteral("Other"), loose, {});

    // The arrangement chosen in ProPresenter, else the first one; without one,
    // the groups as written with the chorus after every verse.
    if (!arrangements.isEmpty()) {
        QByteArrayView chosen = arrangements.front();
        for (QByteArrayView a : arrangements) {
            if (!selected.isEmpty() && uuidOf(one(a, 1, damaged), damaged) == selected)
                chosen = a;
        }
        for (QByteArrayView id : all(chosen, 3, damaged)) {
            if (const QString label = labelOf.value(uuidOf(id, damaged)); !label.isEmpty())
                song.order << label;
        }
    }

    if (damaged)
        return problem(QStringLiteral("is damaged, or is not a ProPresenter document"));
    if (song.sections.empty())
        return problem(QStringLiteral("has no lyrics"));
    if (song.order.isEmpty()) {
        for (const ParsedSection &s : song.sections)
            song.order << s.label;
        song.order = chorusAfterEveryVerse(song.order);
    }
    return song;
}

} // namespace lumen::core::songs
