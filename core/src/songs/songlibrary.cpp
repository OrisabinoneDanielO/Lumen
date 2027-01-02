#include "lumen/core/songs/songlibrary.h"
#include "lumen/core/songs/foreignimport.h"
#include "lumen/core/songs/songformats.h"

#include "lumen/core/data/repository.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <QUrl>
#include <QSqlError>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSqlQuery>

namespace lumen::core::songs {

using namespace data;

namespace {

Error sqlFailure(const QSqlQuery &query, const QString &context)
{
    return Error{Error::Code::Database, context + QStringLiteral(": ") + query.lastError().text()};
}

// The first lyric line of the song's first section (as stored).
QString firstLine(const ParsedSong &song)
{
    for (const ParsedSection &section : song.sections) {
        const QStringList texts = section.texts();
        if (!texts.isEmpty())
            return texts.front();
    }
    return {};
}

} // namespace

QString ImportReport::summary() const
{
    QStringList parts{QStringLiteral("%1 imported").arg(imported)};
    if (skipped > 0)
        parts << QStringLiteral("%1 skipped").arg(skipped);
    if (failed > 0)
        parts << QStringLiteral("%1 failed").arg(failed);
    return parts.join(QStringLiteral(", "));
}

SongLibrary::SongLibrary(Database &db, int linesPerSlide)
    : m_db(db), m_linesPerSlide(qMax(0, linesPerSlide))
{}

Result<ParsedSong> SongLibrary::parseFile(const QString &path) const
{
    auto all = parseFileAll(path);
    if (!all.ok())
        return all.error();
    return all.value().front();
}

Result<std::vector<ParsedSong>> SongLibrary::parseFileAll(const QString &path) const
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return Error{Error::Code::Invalid, file.errorString()};
    const QByteArray bytes = file.readAll();
    const QByteArray head = bytes.left(512).trimmed();
    const QString suffix = QFileInfo(path).suffix().toLower();
    // ProPresenter, before sniffing: versions 5 and 6 are XML, 7 is binary.
    if (suffix == QLatin1String("pro") || suffix == QLatin1String("pro6") || suffix == QLatin1String("pro5")) {
        QByteArrayView start(head);
        if (start.startsWith("\xef\xbb\xbf"))
            start = start.sliced(3);
        auto song = suffix == QLatin1String("pro") && !start.startsWith('<')
                        ? parseProPresenter7(bytes, titleFromFileName(path))
                        : parseProPresenter(bytes, titleFromFileName(path));
        if (!song.ok())
            return song.error();
        return std::vector<ParsedSong>{std::move(song).value()};
    }
    // OpenSong, SongSelect, SongBeamer, ZionWorx, VideoPsalm, Words of Worship.
    if (const SongFormat format = sniffSongFormat(bytes, path); format != SongFormat::Unknown) {
        auto songs = parseSongFormat(format, bytes, titleFromFileName(path));
        // A text file that only looks like SongSelect's is read as plain text.
        if (songs.ok() || format != SongFormat::CcliTxt)
            return songs;
    }
    return parseOneFile(path, bytes, head, suffix);
}

Result<std::vector<ParsedSong>> SongLibrary::parseOneFile(const QString &path, const QByteArray &bytes, const QByteArray &head,
                                                          const QString &suffix) const
{
    const auto one = [](Result<ParsedSong> r) -> Result<std::vector<ParsedSong>> {
        if (!r.ok())
            return r.error();
        return std::vector<ParsedSong>{std::move(r).value()};
    };
    // Word and LibreOffice documents (lyrics typed or pasted there).
    if (suffix == QLatin1String("docx") || suffix == QLatin1String("odt")) {
        auto text = textFromDocument(bytes);
        if (!text.ok())
            return text.error();
        return one(parseTextSong(text.value(), titleFromFileName(path)));
    }
    if (suffix == QLatin1String("rtf")) {
        auto text = textFromRtf(bytes);
        if (!text.ok())
            return text.error();
        return one(parseTextSong(text.value(), titleFromFileName(path)));
    }
    if (suffix == QLatin1String("doc")) {
        // Old Word: LibreOffice turns it into plain text, if installed.
        if (m_soffice.isEmpty())
            return Error{Error::Code::Invalid,
                         QStringLiteral("Old Word (.doc) files need LibreOffice to be read; install it, or in Word choose "
                                        "File > Save As > Word Document (.docx) and import that")};
        QTemporaryDir out;
        QTemporaryDir profile; // its own, so a LibreOffice the user has open is untouched
        QProcess office;
        office.start(m_soffice, {QStringLiteral("--headless"), QStringLiteral("--norestore"), QStringLiteral("--nologo"),
                                 QStringLiteral("-env:UserInstallation=") + QUrl::fromLocalFile(profile.path()).toString(),
                                 QStringLiteral("--convert-to"), QStringLiteral("txt:Text (encoded):UTF8"),
                                 QStringLiteral("--outdir"), out.path(), path});
        if (!office.waitForStarted(10000) || !office.waitForFinished(60000)) {
            office.kill();
            office.waitForFinished(3000);
            return Error{Error::Code::Unavailable, QStringLiteral("LibreOffice could not convert the .doc file")};
        }
        QFile text(QDir(out.path()).filePath(QFileInfo(path).completeBaseName() + QStringLiteral(".txt")));
        if (!text.open(QIODevice::ReadOnly))
            return Error{Error::Code::Unavailable, QStringLiteral("LibreOffice could not convert the .doc file")};
        QString words = QString::fromUtf8(text.readAll());
        if (words.startsWith(QChar(0xFEFF)))
            words.remove(0, 1);
        return one(parseTextSong(words, titleFromFileName(path)));
    }
    const bool xml = path.endsWith(QLatin1String(".xml"), Qt::CaseInsensitive)
                     || head.startsWith("<?xml") || head.startsWith("<song");
    if (xml)
        return one(parseOpenLyrics(bytes));
    return one(parseTextSong(decodeText(bytes), titleFromFileName(path)));
}

Result<QString> SongLibrary::defaultLibraryId()
{
    auto libraries = Repository<Library>(m_db).list();
    if (!libraries.ok())
        return libraries.error();
    if (!libraries.value().empty())
        return libraries.value().front().id;
    auto created = Repository<Library>(m_db).create({.name = "Main library"});
    if (!created.ok())
        return created.error();
    return created.value().id;
}

Result<ImportedSong> SongLibrary::add(const ParsedSong &song, const QString &libraryId)
{
    // Already in the library?
    {
        QSqlQuery query(m_db.connection());
        query.prepare(QStringLiteral("SELECT presentation_id FROM song_index WHERE title = ? AND first_line = ?"));
        query.addBindValue(normaliseForSearch(song.title));
        query.addBindValue(normaliseForSearch(firstLine(song)));
        if (!query.exec())
            return sqlFailure(query, QStringLiteral("Checking for duplicates"));
        if (query.next())
            return ImportedSong{query.value(0).toString(), song.title, true};
    }
    // The same words under the same title, in another order or split
    // differently (the same song from two programs).
    {
        const auto words = [](const QStringList &lines) {
            QStringList out;
            for (const QString &line : lines)
                out << normaliseForSearch(line).split(u' ', Qt::SkipEmptyParts);
            out.sort();
            out.removeDuplicates();
            return out;
        };
        QStringList lines;
        for (const ParsedSection &section : song.sections)
            lines << section.texts();
        const QStringList wanted = words(lines);
        QSqlQuery query(m_db.connection());
        query.prepare(QStringLiteral("SELECT presentation_id FROM song_index WHERE title = ?"));
        query.addBindValue(normaliseForSearch(song.title));
        if (!query.exec())
            return sqlFailure(query, QStringLiteral("Checking for duplicates"));
        while (!wanted.isEmpty() && query.next()) {
            const QString id = query.value(0).toString();
            if (auto stored = lyricLines(id); stored.ok() && words(stored.value()) == wanted)
                return ImportedSong{id, song.title, true};
        }
    }

    QString library = libraryId;
    if (library.isEmpty()) {
        auto id = defaultLibraryId();
        if (!id.ok())
            return id.error();
        library = id.value();
    }

    QJsonObject metadata;
    if (!song.alternateTitle.isEmpty())
        metadata.insert(QStringLiteral("alternateTitle"), song.alternateTitle);
    if (!song.authors.isEmpty())
        metadata.insert(QStringLiteral("author"), song.authors.join(QStringLiteral(", ")));
    if (!song.copyright.isEmpty())
        metadata.insert(QStringLiteral("copyright"), song.copyright);
    if (!song.ccli.isEmpty())
        metadata.insert(QStringLiteral("ccliNumber"), song.ccli);
    if (!song.key.isEmpty())
        metadata.insert(QStringLiteral("key"), song.key);
    if (!song.tempo.isEmpty())
        metadata.insert(QStringLiteral("tempo"), song.tempo);

    QString presentationId;
    const Status stored = m_db.inTransaction([&]() -> Status {
        auto presentation = Repository<Presentation>(m_db).create(
            {.libraryId = library, .kind = PresentationKind::Song, .title = song.title, .metadata = metadata});
        if (!presentation.ok())
            return presentation.error();
        presentationId = presentation.value().id;

        if (Status sections = storeSections(presentationId, song); !sections.ok())
            return sections;
        return reindex(presentationId);
    });
    if (!stored.ok())
        return stored.error();
    return ImportedSong{presentationId, song.title, false};
}

Status SongLibrary::storeSections(const QString &presentationId, const ParsedSong &song)
{
    QHash<QString, QString> groupIds; // label -> id
    int groupPosition = 0;
    for (const ParsedSection &section : song.sections) {
        auto group = Repository<Group>(m_db).create(
            {.presentationId = presentationId, .position = groupPosition++, .label = section.label});
        if (!group.ok())
            return group.error();
        groupIds.insert(section.label, group.value().id);

        int slidePosition = 0;
        for (const auto &block : section.blocks) {
            for (const auto &lines : split(block)) {
                auto slide = Repository<Slide>(m_db).create(
                    {.groupId = group.value().id, .position = slidePosition++, .chords = slideChords(lines)});
                QStringList texts;
                for (const LyricLine &line : lines)
                    texts << line.text;
                if (!slide.ok())
                    return slide.error();
                auto element = Repository<Element>(m_db).create(
                    {.slideId = slide.value().id, .type = ElementType::Text,
                     .frame = QRectF(96, 96, 1728, 888), .content = texts.join(u'\n')});
                if (!element.ok())
                    return element.error();
            }
        }
    }

    QStringList order;
    for (const QString &label : song.order) {
        if (groupIds.contains(label))
            order << groupIds.value(label);
    }
    // The default play order: the one there is (plans may name it), else a new one.
    auto arrangements = Repository<Arrangement>(m_db).listChildren(presentationId);
    if (arrangements.ok()) {
        for (Arrangement a : arrangements.value()) {
            if (!a.isDefault)
                continue;
            a.groupIds = order;
            if (auto updated = Repository<Arrangement>(m_db).update(a); !updated.ok())
                return updated;
            return success();
        }
    }
    auto arrangement = Repository<Arrangement>(m_db).create(
        {.presentationId = presentationId, .name = "Default", .isDefault = true, .groupIds = order});
    if (!arrangement.ok())
        return arrangement.error();
    return success();
}

std::vector<std::vector<LyricLine>> SongLibrary::split(const std::vector<LyricLine> &lines) const
{
    return splitLyricLines(lines, m_linesPerSlide, m_fits);
}

std::vector<std::vector<LyricLine>> splitLyricLines(const std::vector<LyricLine> &lines, int linesPerSlide,
                                                    const LinesFit &fits)
{
    if (linesPerSlide > 0 || !fits)
        return splitIntoSlides(lines, linesPerSlide > 0 ? linesPerSlide : 4);
    const auto texts = [&](std::size_t from, std::size_t to) {
        QStringList out;
        for (std::size_t i = from; i < to; ++i)
            out << lines[i].text;
        return out;
    };
    // As many as fit on each slide...
    std::vector<std::vector<LyricLine>> greedy;
    for (std::size_t i = 0; i < lines.size();) {
        std::size_t j = i + 1;
        while (j < lines.size() && fits(texts(i, j + 1)))
            ++j;
        greedy.emplace_back(lines.begin() + qsizetype(i), lines.begin() + qsizetype(j));
        i = j;
    }
    if (greedy.size() <= 1)
        return greedy;
    // ...then shared evenly over that many slides (5 lines: 3 + 2, not 4 + 1),
    // if those fit too.
    const int perSlide = int((lines.size() + greedy.size() - 1) / greedy.size());
    auto even = splitIntoSlides(lines, perSlide);
    if (even.size() != greedy.size())
        return greedy;
    std::size_t at = 0;
    for (const auto &slide : even) {
        if (!fits(texts(at, at + slide.size())))
            return greedy;
        at += slide.size();
    }
    return even;
}

Result<int> SongLibrary::chorusAfterEveryVerseInDefaultOrders()
{
    QStringList songIds;
    {
        QSqlQuery query(m_db.connection());
        if (!query.exec(QStringLiteral("SELECT id FROM presentations WHERE kind = 'song'")))
            return sqlFailure(query, QStringLiteral("Listing songs"));
        while (query.next())
            songIds << query.value(0).toString();
    }
    int changed = 0;
    const Status stored = m_db.inTransaction([&]() -> Status {
        for (const QString &id : songIds) {
            auto groups = Repository<Group>(m_db).listChildren(id);
            if (!groups.ok())
                return groups.error();
            QStringList written; // group ids, as written
            QStringList labels;
            QHash<QString, QString> idOf; // label -> its first group
            for (const Group &g : groups.value()) {
                written << g.id;
                labels << g.label;
                if (!idOf.contains(g.label))
                    idOf.insert(g.label, g.id);
            }
            auto arrangements = Repository<Arrangement>(m_db).listChildren(id);
            if (!arrangements.ok())
                return arrangements.error();
            for (Arrangement a : arrangements.value()) {
                if (!a.isDefault || a.groupIds != written)
                    continue;
                const QStringList expanded = chorusAfterEveryVerse(labels);
                if (expanded == labels)
                    break;
                // Each original group keeps its place; added choruses by label.
                QStringList order;
                qsizetype next = 0;
                for (const QString &label : expanded) {
                    if (next < labels.size() && labels[next] == label)
                        order << written[next++];
                    else
                        order << idOf.value(label);
                }
                a.groupIds = order;
                if (auto updated = Repository<Arrangement>(m_db).update(a); !updated.ok())
                    return updated;
                ++changed;
                break;
            }
        }
        return success();
    });
    if (!stored.ok())
        return stored.error();
    return changed;
}

Result<QString> SongLibrary::find(const ParsedSong &song) const
{
    QSqlQuery query(m_db.connection());
    query.prepare(QStringLiteral("SELECT presentation_id FROM song_index WHERE title = ? AND first_line = ?"));
    query.addBindValue(normaliseForSearch(song.title));
    query.addBindValue(normaliseForSearch(firstLine(song)));
    if (!query.exec())
        return sqlFailure(query, QStringLiteral("Finding a song"));
    return query.next() ? query.value(0).toString() : QString();
}

Result<QStringList> SongLibrary::lyricLines(const QString &presentationId) const
{
    QStringList out;
    auto groups = Repository<Group>(m_db).listChildren(presentationId);
    if (!groups.ok())
        return groups.error();
    for (const Group &group : groups.value()) {
        auto slides = Repository<Slide>(m_db).listChildren(group.id);
        if (!slides.ok())
            return slides.error();
        for (const Slide &slide : slides.value()) {
            auto elements = Repository<Element>(m_db).listChildren(slide.id);
            if (!elements.ok())
                return elements.error();
            for (const Element &e : elements.value())
                if (e.type == ElementType::Text)
                    out << e.content.split(u'\n');
        }
    }
    return out;
}

Status SongLibrary::replaceLyrics(const QString &presentationId, const ParsedSong &song)
{
    return m_db.inTransaction([&]() -> Status {
        auto groups = Repository<Group>(m_db).listChildren(presentationId);
        if (!groups.ok())
            return groups.error();
        for (const Group &g : groups.value())
            if (auto removed = Repository<Group>(m_db).remove(g.id); !removed.ok())
                return removed;
        if (Status sections = storeSections(presentationId, song); !sections.ok())
            return sections;
        return reindex(presentationId);
    });
}

namespace {
QStringList collectionNames(const QJsonObject &metadata)
{
    QStringList out;
    for (const QJsonValue &v : metadata.value(QStringLiteral("collections")).toArray())
        if (const QString name = v.toString().trimmed(); !name.isEmpty())
            out << name;
    return out;
}
} // namespace

namespace {
int countMatches(const QRegularExpression &pattern, const QString &text)
{
    int n = 0;
    for (auto it = pattern.globalMatch(text); it.hasNext(); it.next())
        ++n;
    return n;
}

QRegularExpression findPattern(const QString &text, SongLibrary::FindOptions options)
{
    QString pattern = QRegularExpression::escape(text);
    if (options.wholeWords)
        pattern = QStringLiteral("(?<![\\p{L}\\p{N}'’])") + pattern + QStringLiteral("(?![\\p{L}\\p{N}'’])");
    return QRegularExpression(pattern, (options.matchCase ? QRegularExpression::NoPatternOption
                                                          : QRegularExpression::CaseInsensitiveOption)
                                           | QRegularExpression::UseUnicodePropertiesOption);
}
} // namespace

Result<std::vector<SongLibrary::LyricMatch>> SongLibrary::findInLyrics(const QString &text, FindOptions options) const
{
    std::vector<LyricMatch> out;
    if (text.trimmed().isEmpty())
        return out;
    const QRegularExpression pattern = findPattern(text, options);
    auto all = Repository<Presentation>(m_db).list();
    if (!all.ok())
        return all.error();
    for (const Presentation &p : all.value()) {
        if (p.kind != PresentationKind::Song)
            continue;
        auto lines = lyricLines(p.id);
        if (!lines.ok())
            continue;
        LyricMatch match{p.id, p.title, 0, {}};
        for (const QString &line : lines.value()) {
            const int n = countMatches(pattern, line);
            if (n > 0 && match.sample.isEmpty())
                match.sample = line;
            match.count += n;
        }
        if (match.count > 0)
            out.push_back(match);
    }
    std::sort(out.begin(), out.end(), [](const LyricMatch &a, const LyricMatch &b) {
        return a.title.localeAwareCompare(b.title) < 0;
    });
    return out;
}

Result<int> SongLibrary::replaceInLyrics(const QStringList &presentationIds, const QString &text, const QString &with,
                                         FindOptions options)
{
    if (text.isEmpty())
        return 0;
    const QRegularExpression pattern = findPattern(text, options);
    int changed = 0;
    const Status stored = m_db.inTransaction([&]() -> Status {
        for (const QString &id : presentationIds) {
            auto groups = Repository<Group>(m_db).listChildren(id);
            if (!groups.ok())
                return groups.error();
            bool songChanged = false;
            for (const Group &group : groups.value()) {
                auto slides = Repository<Slide>(m_db).listChildren(group.id);
                if (!slides.ok())
                    return slides.error();
                for (Slide slide : slides.value()) {
                    auto elements = Repository<Element>(m_db).listChildren(slide.id);
                    if (!elements.ok())
                        return elements.error();
                    for (Element e : elements.value()) {
                        if (e.type != ElementType::Text)
                            continue;
                        const int n = countMatches(pattern, e.content);
                        if (n == 0)
                            continue;
                        e.content.replace(pattern, with);
                        if (auto updated = Repository<Element>(m_db).update(e); !updated.ok())
                            return updated;
                        changed += n;
                        songChanged = true;
                    }
                    // The band's chord chart: the same words, chords kept
                    // (a match broken by a chord is left alone there).
                    if (!slide.chords.isEmpty() && pattern.match(slide.chords).hasMatch()) {
                        slide.chords.replace(pattern, with);
                        if (auto updated = Repository<Slide>(m_db).update(slide); !updated.ok())
                            return updated;
                    }
                }
            }
            if (songChanged)
                if (Status indexed = reindex(id); !indexed.ok())
                    return indexed;
        }
        return success();
    });
    if (!stored.ok())
        return stored.error();
    return changed;
}

Result<QStringList> SongLibrary::collections() const
{
    QSqlQuery query(m_db.connection());
    if (!query.exec(QStringLiteral("SELECT metadata FROM presentations WHERE kind = 'song' AND metadata LIKE '%\"collections\"%'")))
        return sqlFailure(query, QStringLiteral("Listing collections"));
    QStringList names;
    while (query.next()) {
        for (const QString &name : collectionNames(QJsonDocument::fromJson(query.value(0).toByteArray()).object()))
            if (!names.contains(name, Qt::CaseInsensitive))
                names << name;
    }
    names.sort(Qt::CaseInsensitive);
    return names;
}

Result<QStringList> SongLibrary::collectionMembers(const QString &name) const
{
    QSqlQuery query(m_db.connection());
    if (!query.exec(QStringLiteral("SELECT id, metadata FROM presentations WHERE kind = 'song' AND metadata LIKE '%\"collections\"%'")))
        return sqlFailure(query, QStringLiteral("Listing a collection"));
    QStringList ids;
    while (query.next()) {
        if (collectionNames(QJsonDocument::fromJson(query.value(1).toByteArray()).object()).contains(name, Qt::CaseInsensitive))
            ids << query.value(0).toString();
    }
    return ids;
}

Result<int> SongLibrary::remove(const QString &presentationId, data::RemovedRows *undo)
{
    auto song = Repository<Presentation>(m_db).get(presentationId);
    if (!song.ok())
        return song.error();
    if (song.value().kind != PresentationKind::Song)
        return Error{Error::Code::Invalid, QStringLiteral("Not a song")};
    if (undo) {
        auto captured = data::capturePresentation(m_db, presentationId);
        if (!captured.ok())
            return captured.error();
        *undo = std::move(captured).value();
    }
    int planItems = 0;
    const Status removed = m_db.inTransaction([&]() -> Status {
        QSqlQuery items(m_db.connection());
        items.prepare(QStringLiteral("DELETE FROM plan_items WHERE presentation_id = ?"));
        items.addBindValue(presentationId);
        if (!items.exec())
            return sqlFailure(items, QStringLiteral("Removing the song from plans"));
        planItems = items.numRowsAffected();
        return Repository<Presentation>(m_db).remove(presentationId);
    });
    if (!removed.ok())
        return removed.error();
    return planItems;
}

Result<QStringList> SongLibrary::collectionsOf(const QString &presentationId) const
{
    auto p = Repository<Presentation>(m_db).get(presentationId);
    if (!p.ok())
        return p.error();
    return collectionNames(p.value().metadata);
}

Status SongLibrary::setInCollection(const QString &presentationId, const QString &name, bool in)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return Error{Error::Code::Invalid, QStringLiteral("A collection needs a name")};
    auto p = Repository<Presentation>(m_db).get(presentationId);
    if (!p.ok())
        return p.error();
    Presentation song = p.value();
    QStringList names = collectionNames(song.metadata);
    names.removeIf([&](const QString &n) { return n.compare(trimmed, Qt::CaseInsensitive) == 0; });
    if (in)
        names << trimmed;
    if (names.isEmpty())
        song.metadata.remove(QStringLiteral("collections"));
    else
        song.metadata.insert(QStringLiteral("collections"), QJsonArray::fromStringList(names));
    return Repository<Presentation>(m_db).update(song);
}

ImportReport SongLibrary::importFiles(const QStringList &paths)
{
    QStringList files;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        if (info.isDir()) {
            // Song files, and other programs' songs and libraries (batch 17).
            QDirIterator it(path, {QStringLiteral("*.txt"), QStringLiteral("*.docx"), QStringLiteral("*.odt"),
                                   QStringLiteral("*.rtf"), QStringLiteral("*.doc"), QStringLiteral("*.xml"), QStringLiteral("*.pro6"),
                                   QStringLiteral("*.pro5"), QStringLiteral("*.pro"), QStringLiteral("*.usr"), QStringLiteral("*.sng"),
                                   QStringLiteral("*.wow-song"), QStringLiteral("*.wsg"), QStringLiteral("songs.sqlite"),
                                   QStringLiteral("Songs.db")},
                            QDir::Files, QDirIterator::Subdirectories);
            QStringList found;
            while (it.hasNext())
                found << it.next();
            found.sort();
            files << found;
        } else {
            files << path;
        }
    }

    ImportReport report;
    const auto store = [&](const QString &name, const ParsedSong &song) {
        auto added = add(song);
        if (!added.ok()) {
            ++report.failed;
            report.failures << QStringLiteral("%1: %2").arg(name, added.error().message);
            report.messages << report.failures.last();
        } else if (added.value().duplicate) {
            ++report.skipped;
            report.duplicates << QStringLiteral("%1: \"%2\" is already in the library").arg(name, added.value().title);
            report.messages << report.duplicates.last();
        } else {
            ++report.imported;
            report.presentationIds << added.value().presentationId;
        }
    };
    for (const QString &file : files) {
        const QString name = QFileInfo(file).fileName();
        // A whole library from OpenLP or EasyWorship: every song in it.
        if (const LibraryKind kind = libraryKind(file); kind != LibraryKind::None) {
            report.fromOtherProgram = true;
            auto songs = kind == LibraryKind::OpenLP ? readOpenLP(file) : readEasyWorship(file);
            if (!songs.ok()) {
                ++report.failed;
                report.failures << QStringLiteral("%1: %2").arg(name, songs.error().message);
                report.messages << report.failures.last();
                continue;
            }
            for (const LibrarySong &song : songs.value()) {
                const QString where = QStringLiteral("%1, %2").arg(name, song.source);
                if (song.song.sections.empty()) {
                    ++report.failed;
                    report.failures << QStringLiteral("%1: \"%2\" has no lyrics").arg(where, song.song.title);
                    report.messages << report.failures.last();
                    continue;
                }
                for (const QString &warning : song.song.warnings) {
                    report.warnings << QStringLiteral("%1: %2").arg(where, warning);
                    report.messages << report.warnings.last();
                }
                store(where, song.song);
            }
            continue;
        }
        if (QFileInfo(file).suffix().startsWith(QLatin1String("pro"), Qt::CaseInsensitive))
            report.fromOtherProgram = true;
        auto parsed = parseFileAll(file);
        if (!parsed.ok()) {
            ++report.failed;
            report.failures << QStringLiteral("%1: %2").arg(name, parsed.error().message);
            report.messages << report.failures.last();
            continue;
        }
        const bool several = parsed.value().size() > 1;
        int n = 0;
        for (const ParsedSong &song : parsed.value()) {
            ++n;
            for (const QString &warning : song.warnings) {
                report.warnings << QStringLiteral("%1: %2").arg(name, warning);
                report.messages << report.warnings.last();
            }
            store(several ? QStringLiteral("%1, song %2").arg(name).arg(n) : name, song);
        }
    }
    return report;
}

Status SongLibrary::reindex(const QString &presentationId)
{
    auto presentation = Repository<Presentation>(m_db).get(presentationId);
    if (!presentation.ok())
        return presentation.error();
    auto groups = Repository<Group>(m_db).listChildren(presentationId);
    if (!groups.ok())
        return groups.error();

    QStringList lyrics;
    QString first;
    for (const Group &group : groups.value()) {
        auto slides = Repository<Slide>(m_db).listChildren(group.id);
        if (!slides.ok())
            return slides.error();
        for (const Slide &slide : slides.value()) {
            auto elements = Repository<Element>(m_db).listChildren(slide.id);
            if (!elements.ok())
                return elements.error();
            for (const Element &element : elements.value()) {
                if (element.type != ElementType::Text || element.content.isEmpty())
                    continue;
                lyrics << element.content;
                if (first.isEmpty())
                    first = element.content.section(u'\n', 0, 0);
            }
        }
    }

    const QJsonObject &meta = presentation.value().metadata;
    QSqlQuery query(m_db.connection());
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO song_index "
                                 "(presentation_id, title, author, ccli, lyrics, first_line) "
                                 "VALUES (?, ?, ?, ?, ?, ?)"));
    query.addBindValue(presentationId);
    query.addBindValue(normaliseForSearch(presentation.value().title));
    query.addBindValue(normaliseForSearch(meta.value(QStringLiteral("author")).toString()));
    query.addBindValue(normaliseForSearch(meta.value(QStringLiteral("ccliNumber")).toString()));
    query.addBindValue(normaliseForSearch(lyrics.join(u' ')));
    query.addBindValue(normaliseForSearch(first));
    if (!query.exec())
        return sqlFailure(query, QStringLiteral("Indexing song"));
    return success();
}

Status SongLibrary::indexMissing()
{
    QStringList missing;
    {
        QSqlQuery query(m_db.connection());
        // Plan copies (words kept for a plan when the library's changed) are
        // not library songs: never searched or found as duplicates.
        if (!query.exec(QStringLiteral("SELECT id FROM presentations WHERE kind = 'song' AND id NOT IN "
                                       "(SELECT presentation_id FROM song_index) "
                                       "AND metadata NOT LIKE '%\"planCopyOf\"%'")))
            return sqlFailure(query, QStringLiteral("Finding unindexed songs"));
        while (query.next())
            missing << query.value(0).toString();
    }
    return m_db.inTransaction([&]() -> Status {
        for (const QString &id : missing) {
            if (auto s = reindex(id); !s.ok())
                return s;
        }
        return success();
    });
}

Result<std::vector<SongHit>> SongLibrary::search(const QString &query, int limit) const
{
    const QStringList words = normaliseForSearch(query).split(u' ', Qt::SkipEmptyParts);
    auto pattern = [](QString word) {
        word.replace(u'\\', QStringLiteral("\\\\")).replace(u'%', QStringLiteral("\\%")).replace(u'_', QStringLiteral("\\_"));
        return QStringLiteral("% ") + word + u'%';
    };

    QString sql = QStringLiteral("SELECT p.id, p.title, p.metadata FROM presentations p "
                                 "LEFT JOIN song_index s ON s.presentation_id = p.id WHERE p.kind = 'song' "
                                 "AND p.metadata NOT LIKE '%\"planCopyOf\"%'");
    for (qsizetype i = 0; i < words.size(); ++i) {
        sql += QStringLiteral(" AND (' ' || s.title || ' ' || s.author || ' ' || s.ccli || ' ' || s.lyrics) "
                              "LIKE ? ESCAPE '\\'");
    }
    sql += words.isEmpty() ? QStringLiteral(" ORDER BY p.title COLLATE NOCASE, p.id LIMIT ?")
                           : QStringLiteral(" ORDER BY (' ' || s.title) LIKE ? ESCAPE '\\' DESC, "
                                            "p.title COLLATE NOCASE, p.id LIMIT ?");

    QSqlQuery q(m_db.connection());
    q.setForwardOnly(true);
    if (!q.prepare(sql))
        return sqlFailure(q, QStringLiteral("Searching songs"));
    for (const QString &word : words)
        q.addBindValue(pattern(word));
    if (!words.isEmpty())
        q.addBindValue(pattern(words.front()));
    q.addBindValue(limit);
    if (!q.exec())
        return sqlFailure(q, QStringLiteral("Searching songs"));

    std::vector<SongHit> hits;
    while (q.next()) {
        const QJsonObject meta = QJsonDocument::fromJson(q.value(2).toString().toUtf8()).object();
        hits.push_back({q.value(0).toString(), q.value(1).toString(),
                        meta.value(QStringLiteral("author")).toString(),
                        meta.value(QStringLiteral("copyright")).toString(),
                        meta.value(QStringLiteral("key")).toString()});
    }
    return hits;
}

} // namespace lumen::core::songs
