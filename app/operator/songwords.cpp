#include "songwords.h"

#include "operatorcontroller.h"
#include "rowmodel.h"
#include "servicedata.h"
#include "themes.h"

#include "lumen/core/data/repository.h"
#include "lumen/core/songs/songlibrary.h"

#include <QColor>
#include <QHash>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

namespace lumen::app {

using namespace core;
using namespace core::data;

// The dialog belongs to the operator window's controller (one per window),
// made when QML first asks for it.
QObject *OperatorController::songWords()
{
    auto *dialog = findChild<SongWordsController *>(QString(), Qt::FindDirectChildrenOnly);
    return dialog ? dialog : new SongWordsController(*this, this);
}

namespace {

QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(float(a.redF() * (1 - t) + b.redF() * t), float(a.greenF() * (1 - t) + b.greenF() * t),
                            float(a.blueF() * (1 - t) + b.blueF() * t));
}

// Keeps the library's split settings while it stores a song split this
// dialog's way.
class SplitSettings
{
public:
    SplitSettings(songs::SongLibrary &library, int lines, songs::LinesFit fits)
        : m_library(library), m_lines(library.linesPerSlide()), m_fits(library.fitCheck())
    {
        library.setLinesPerSlide(lines);
        library.setFitCheck(std::move(fits));
    }
    ~SplitSettings()
    {
        m_library.setLinesPerSlide(m_lines);
        m_library.setFitCheck(m_fits);
    }
    SplitSettings(const SplitSettings &) = delete;
    SplitSettings &operator=(const SplitSettings &) = delete;

private:
    songs::SongLibrary &m_library;
    int m_lines;
    songs::LinesFit m_fits;
};

const QStringList styleKeys{QStringLiteral("font"), QStringLiteral("weight"), QStringLiteral("maxSize"),
                            QStringLiteral("italic"), QStringLiteral("align")};

} // namespace

SongWordsController::SongWordsController(OperatorController &op, QObject *parent) : QObject(parent), m_op(op)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(120);
    connect(&m_debounce, &QTimer::timeout, this, &SongWordsController::analyse);
}

// ---- details -----------------------------------------------------------------

void SongWordsController::setTitle(const QString &value)
{
    if (value == m_title)
        return;
    m_title = value;
    emit detailsChanged();
    schedule(); // the credit line on the preview
}

void SongWordsController::setAuthor(const QString &value)
{
    if (value == m_author)
        return;
    m_author = value;
    emit detailsChanged();
    schedule();
}

void SongWordsController::setCopyright(const QString &value)
{
    if (value == m_copyright)
        return;
    m_copyright = value;
    emit detailsChanged();
    schedule();
}

void SongWordsController::setCcli(const QString &value)
{
    if (value == m_ccli)
        return;
    m_ccli = value;
    emit detailsChanged();
}

void SongWordsController::setText(const QString &value)
{
    if (value == m_text)
        return;
    m_text = value;
    emit textChanged();
    schedule();
}

void SongWordsController::setLinesPerSlide(int lines)
{
    lines = lines == 4 ? 4 : lines == 0 ? 0 : 2;
    if (lines == m_linesPerSlide)
        return;
    m_linesPerSlide = lines;
    emit lookChanged();
    analyse();
}

void SongWordsController::setApplyToPlan(bool on)
{
    if (on == m_applyToPlan)
        return;
    m_applyToPlan = on;
    emit optionsChanged();
}

void SongWordsController::setAddToPlan(bool on)
{
    if (on == m_addToPlan)
        return;
    m_addToPlan = on;
    emit optionsChanged();
}

void SongWordsController::setMessage(const QString &message)
{
    if (message == m_message)
        return;
    m_message = message;
    emit messageChanged();
}

// ---- theme, background and the song's own look -------------------------------

QVariantList SongWordsController::themes() const
{
    QVariantList out;
    for (const ThemeChoice &t : m_themes)
        out << QVariantMap{{"id", t.id}, {"name", t.name}};
    return out;
}

void SongWordsController::setTheme(int index)
{
    if (index < 0 || index >= int(m_themes.size()) || index == m_theme)
        return;
    m_theme = index;
    m_own = {}; // as in the mockup: a new theme starts from its own look
    emit lookChanged();
    analyse();
}

void SongWordsController::setBackground(int index)
{
    if (index < -1 || index >= int(m_backgrounds.size()) || index == m_background)
        return;
    m_background = index;
    m_keptBackground = {};
    emit lookChanged();
}

QJsonObject SongWordsController::themeBackground() const
{
    return m_theme >= 0 ? m_themes[std::size_t(m_theme)].background : QJsonObject{};
}

QJsonObject SongWordsController::ownBackground() const
{
    if (!m_keptBackground.isEmpty())
        return m_keptBackground;
    if (m_background < 0 || m_background >= int(m_backgrounds.size()))
        return {};
    const QVariantMap media = m_backgrounds.at(m_background).toMap();
    const QString kind = media.value(QStringLiteral("kind")).toString();
    QJsonObject background{{kind, media.value(QStringLiteral("path")).toString()}};
    if (kind == QLatin1String("video"))
        background.insert(QStringLiteral("poster"), media.value(QStringLiteral("thumbnail")).toUrl().toLocalFile());
    return background;
}

QVariantMap SongWordsController::backgroundView() const
{
    const QJsonObject own = ownBackground();
    const QJsonObject bg = own.isEmpty() ? themeBackground() : own;
    QString image = bg.value(QStringLiteral("image")).toString();
    if (bg.contains(QStringLiteral("video")))
        image = bg.value(QStringLiteral("poster")).toString();
    const QString colour = bg.value(QStringLiteral("colour")).toString();
    return {{"colour", colour.isEmpty() ? QStringLiteral("#000000") : colour},
            {"image", image.isEmpty() ? QUrl() : QUrl::fromLocalFile(image)},
            {"own", !own.isEmpty()}};
}

QString SongWordsController::backgroundName() const
{
    if (!m_keptBackground.isEmpty())
        return tr("The song's own");
    if (m_background >= 0 && m_background < int(m_backgrounds.size()))
        return m_backgrounds.at(m_background).toMap().value(QStringLiteral("name")).toString();
    return tr("From the theme");
}

show::TextStyle SongWordsController::themeStyle() const
{
    return m_theme >= 0 ? m_themes[std::size_t(m_theme)].style : show::TextStyle{};
}

show::TextStyle SongWordsController::effectiveStyle() const
{
    return withOwnStyle(themeStyle(), m_own);
}

QJsonObject SongWordsController::ownStyle() const
{
    // Only what differs from the theme is the song's own.
    const QJsonObject theme = themeStyle().toJson();
    QJsonObject out;
    for (const QString &key : styleKeys) {
        if (!m_own.contains(key))
            continue;
        const QJsonValue value = m_own.value(key);
        const QJsonValue themed = key == QLatin1String("italic") ? QJsonValue(theme.value(key).toBool(false)) : theme.value(key);
        if (value != themed)
            out.insert(key, value);
    }
    return out;
}

QVariantMap SongWordsController::look() const
{
    const show::TextStyle s = effectiveStyle();
    const QJsonObject own = ownStyle();
    return {{"font", s.font},
            {"size", s.maxSize},
            {"bold", s.weight >= 600},
            {"italic", s.italic},
            {"align", s.align},
            {"fontOwn", own.contains(QStringLiteral("font"))},
            {"sizeOwn", own.contains(QStringLiteral("maxSize"))},
            {"boldOwn", own.contains(QStringLiteral("weight"))},
            {"italicOwn", own.contains(QStringLiteral("italic"))},
            {"alignOwn", own.contains(QStringLiteral("align"))},
            {"backgroundOwn", !ownBackground().isEmpty()}};
}

QStringList SongWordsController::fonts() const
{
    return {QStringLiteral("Noto Sans"), QStringLiteral("Noto Serif")}; // the output's bundled fonts
}

void SongWordsController::setStyle(const QString &key, const QVariant &value)
{
    if (key == QLatin1String("font"))
        m_own.insert(QStringLiteral("font"), value.toString());
    else if (key == QLatin1String("size"))
        m_own.insert(QStringLiteral("maxSize"), std::clamp(value.toInt(), 24, 200));
    else if (key == QLatin1String("bold"))
        m_own.insert(QStringLiteral("weight"), value.toBool() ? std::max(700, themeStyle().weight) : 400);
    else if (key == QLatin1String("italic"))
        m_own.insert(QStringLiteral("italic"), value.toBool());
    else if (key == QLatin1String("align") && QStringList{"left", "center", "right"}.contains(value.toString()))
        m_own.insert(QStringLiteral("align"), value.toString());
    else
        return;
    // Bold back to the theme's own weight when the theme is bold.
    if (key == QLatin1String("bold") && value.toBool() == (themeStyle().weight >= 600))
        m_own.remove(QStringLiteral("weight"));
    emit lookChanged();
    analyse();
}

void SongWordsController::useThemeLook()
{
    m_own = {};
    m_background = -1;
    m_keptBackground = {};
    emit lookChanged();
    analyse();
}

songs::LinesFit SongWordsController::fitCheck() const
{
    // As the app's "Fit screen" (main.cpp), with this song's look: what fits
    // at a size the back of the room reads.
    const show::TextStyle style = effectiveStyle();
    return [style](const QStringList &lines) {
        const show::Fit fit = show::fitText(lines.join(u'\n'), style, true);
        return fit.fits && fit.pixelSize >= (style.minSize + style.maxSize) / 2;
    };
}

// ---- reading the words --------------------------------------------------------

QString SongWordsController::credit() const
{
    // The details typed in the fields, else those in the text.
    QJsonObject meta;
    const QString author = m_author.trimmed().isEmpty() ? m_words.song.authors.join(QStringLiteral(", ")) : m_author.trimmed();
    const QString copyright = m_copyright.trimmed().isEmpty() ? m_words.song.copyright : m_copyright.trimmed();
    if (!author.isEmpty())
        meta.insert(QStringLiteral("author"), author);
    if (!copyright.isEmpty())
        meta.insert(QStringLiteral("copyright"), copyright);
    const QString title = m_title.trimmed().isEmpty() ? m_words.song.title : m_title.trimmed();
    return title.isEmpty() && meta.isEmpty() ? QString() : songCredit(title, meta);
}

void SongWordsController::schedule()
{
    if (m_open)
        m_debounce.start();
}

void SongWordsController::flush()
{
    if (m_debounce.isActive()) {
        m_debounce.stop();
        analyse();
    }
}

void SongWordsController::analyse()
{
    m_debounce.stop();
    m_words = songs::readSongWords(m_text, m_linesPerSlide, fitCheck(), m_title);
    const auto &trace = m_words.trace;
    const show::TextStyle style = effectiveStyle();
    const QString creditLine = credit();

    m_lineStarts.clear();
    {
        m_lineStarts << 0;
        for (qsizetype i = 0; i < m_text.size(); ++i)
            if (m_text.at(i) == u'\n')
                m_lineStarts << int(i + 1);
    }

    auto colours = [](const QString &label) {
        const QColor c = defaultGroupColour(label);
        return std::pair{c.name(), mix(c, Qt::white, 0.6).name()};
    };

    // Slides as played.
    m_slides.clear();
    const int total = int(m_words.played.size());
    std::vector<int> slideCounts(trace.parts.size(), 0);
    for (int n = 0; n < total; ++n) {
        const songs::PlayedSlide &p = m_words.played[std::size_t(n)];
        const songs::TextPart &part = trace.parts[std::size_t(p.part)];
        const auto &sectionSlides = m_words.slides[std::size_t(p.section)];
        const songs::WordsSlide &slide = sectionSlides[std::size_t(p.index)];
        QStringList lines;
        for (const songs::LyricLine &line : slide.lines)
            lines << line.text;
        const QString text = lines.join(u'\n');
        const QString footer = n == 0 || n == total - 1 ? creditLine : QString();
        const show::Fit fit = show::fitText(text, style, !footer.isEmpty());
        const auto [colour, textColour] = colours(part.label);
        const bool repeat = part.kind == songs::TextPart::Kind::Repeat;
        m_slides << QVariantMap{{"number", n + 1},
                                {"part", p.part},
                                {"label", part.label},
                                {"colour", colour},
                                {"textColour", textColour},
                                {"text", text},
                                {"footer", footer},
                                {"style", styleWithSize(style, fit.pixelSize).toVariantMap()},
                                {"repeat", repeat},
                                {"index", p.index},
                                {"of", int(sectionSlides.size())},
                                {"firstLine", repeat ? part.firstLine : slide.firstLine},
                                {"forced", slide.forced},
                                {"tooFull", !fit.fits}};
        ++slideCounts[std::size_t(p.part)];
    }

    // Parts, for the gutter.
    m_parts.clear();
    QStringList missing;
    for (std::size_t i = 0; i < trace.parts.size(); ++i) {
        const songs::TextPart &part = trace.parts[i];
        const auto [colour, textColour] = part.kind == songs::TextPart::Kind::Missing
                                              ? std::pair{QStringLiteral("#5B6576"), QStringLiteral("#A3ACBA")}
                                              : colours(part.label);
        QVariantList slideMarks;
        const int first = m_words.firstPlayed[i];
        if (part.kind == songs::TextPart::Kind::Section && part.section >= 0) {
            const auto &slides = m_words.slides[std::size_t(part.section)];
            for (std::size_t k = 0; k < slides.size(); ++k)
                slideMarks << QVariantMap{{"number", first + int(k) + 1},
                                          {"line", k == 0 && part.headerLine >= 0 ? part.headerLine : slides[k].firstLine},
                                          {"forced", slides[k].forced}};
        }
        if (part.kind == songs::TextPart::Kind::Missing)
            missing << (part.label.isEmpty() ? tr("Verse") : part.label);
        m_parts << QVariantMap{{"kind", part.kind == songs::TextPart::Kind::Section  ? QStringLiteral("section")
                                        : part.kind == songs::TextPart::Kind::Repeat ? QStringLiteral("repeat")
                                                                                       : QStringLiteral("missing")},
                               {"label", part.label.isEmpty() ? tr("Verse") : part.label},
                               {"colour", colour},
                               {"textColour", textColour},
                               {"firstLine", part.firstLine},
                               {"lastLine", part.lastLine},
                               {"headerLine", part.headerLine},
                               {"sameWords", part.sameWords},
                               {"namedByLumen", part.namedByLumen},
                               {"chords", part.chords},
                               {"slideCount", slideCounts[i]},
                               {"firstSlide", first},
                               {"slides", slideMarks}};
    }

    // Lines that are not slides.
    m_marks.clear();
    if (trace.titleLine >= 0)
        m_marks << QVariantMap{{"line", trace.titleLine}, {"label", tr("Title")}};
    if (!trace.detailLines.isEmpty())
        m_marks << QVariantMap{{"line", trace.detailLines.front()}, {"label", tr("Details")}};
    if (!trace.creditLines.isEmpty())
        m_marks << QVariantMap{{"line", trace.creditLines.front()}, {"label", tr("Credits")}};

    // Warnings and the count.
    m_warnings.clear();
    for (const QString &label : missing)
        m_warnings << tr("\"%1\" has no words and there is no %1 above it to repeat.").arg(label);
    if (m_title.trimmed().isEmpty())
        m_warnings << tr("The song needs a title before it can be saved.");
    const int sections = int(m_words.song.sections.size());
    m_summary = total == 0 ? QString()
                           : (sections == 1 ? tr("1 part") : tr("%1 parts").arg(sections)) + QStringLiteral(" · ")
                                 + (total == 1 ? tr("1 slide as played") : tr("%1 slides as played").arg(total));
    if (m_slide >= total)
        m_slide = std::max(0, total - 1);
    emit analysisChanged();
    emit slideChanged();
}

int SongWordsController::slideAtLine(int line) const
{
    const auto &parts = m_words.trace.parts;
    // The part the line is in; on a blank line, the part above it.
    int found = -1;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (line >= parts[i].firstLine && line <= parts[i].lastLine) {
            found = int(i);
            break;
        }
        if (parts[i].lastLine < line)
            found = int(i);
    }
    if (found < 0)
        found = parts.empty() ? -1 : 0;
    if (found < 0 || m_words.firstPlayed[std::size_t(found)] < 0)
        return -1;
    const songs::TextPart &part = parts[std::size_t(found)];
    int k = 0;
    if (part.kind == songs::TextPart::Kind::Section) {
        const auto &slides = m_words.slides[std::size_t(part.section)];
        for (std::size_t i = 0; i < slides.size(); ++i)
            if (slides[i].firstLine <= line)
                k = int(i);
    }
    return m_words.firstPlayed[std::size_t(found)] + k;
}

int SongWordsController::lineOfSlide(int index) const
{
    if (index < 0 || index >= int(m_words.played.size()))
        return -1;
    const songs::PlayedSlide &p = m_words.played[std::size_t(index)];
    const songs::TextPart &part = m_words.trace.parts[std::size_t(p.part)];
    if (part.kind != songs::TextPart::Kind::Section)
        return part.headerLine >= 0 ? part.headerLine : part.firstLine;
    return m_words.slides[std::size_t(p.section)][std::size_t(p.index)].firstLine;
}

void SongWordsController::setSlide(int index)
{
    index = std::clamp(index, 0, std::max(0, int(m_words.played.size()) - 1));
    if (index == m_slide)
        return;
    m_slide = index;
    emit slideChanged();
}

QVariantMap SongWordsController::insertLabel(const QString &text, int cursor, const QString &label) const
{
    cursor = std::clamp(cursor, 0, int(text.size()));
    // The part the cursor is in starts after the last blank line above it.
    const qsizetype gap = cursor > 0 ? text.lastIndexOf(QStringLiteral("\n\n"), cursor - 1) : -1;
    const int start = gap < 0 ? 0 : int(gap) + 2;
    QString name = label;
    if (label == QLatin1String("Verse")) {
        int verses = 0;
        for (const QString &line : text.left(start).split(u'\n'))
            if (songs::sectionLabelFromHeader(line.trimmed()).startsWith(QLatin1String("Verse")))
                ++verses;
        name += u' ' + QString::number(verses + 1);
    }
    const qsizetype lineEnd = text.indexOf(u'\n', start);
    const QString first = text.mid(start, lineEnd < 0 ? -1 : lineEnd - start);
    QString out = text;
    int at = 0;
    if (!songs::sectionLabelFromHeader(first.trimmed()).isEmpty()) {
        out.replace(start, first.size(), name);
        at = start + int(name.size());
    } else {
        out.insert(start, name + u'\n');
        at = start + int(name.size()) + 1;
    }
    return {{"text", out}, {"cursor", at}};
}

QVariantMap SongWordsController::insertBreak(const QString &text, int cursor) const
{
    cursor = std::clamp(cursor, 0, int(text.size()));
    const int lineStart = cursor > 0 ? int(text.lastIndexOf(u'\n', cursor - 1)) + 1 : 0;
    QString out = text;
    out.insert(lineStart, QStringLiteral("---\n"));
    return {{"text", out}, {"cursor", lineStart + 4}};
}

// ---- opening -----------------------------------------------------------------

void SongWordsController::reset()
{
    m_presentationId.clear();
    m_originalThemeId.clear();
    m_isPlanCopy = false;
    m_title.clear();
    m_author.clear();
    m_copyright.clear();
    m_ccli.clear();
    m_text.clear();
    m_own = {};
    m_background = -1;
    m_keptBackground = {};
    m_slide = 0;
    m_applyToPlan = true;
    m_planUses = 0;
    m_addToPlan = false;
    m_addAfter.clear();
    m_message.clear();
    // The app's slide size (songs/linesPerSlide, 2 by default).
    m_linesPerSlide = m_op.songLibrary() ? m_op.songLibrary()->linesPerSlide() : 2;
    if (m_linesPerSlide != 0 && m_linesPerSlide != 4)
        m_linesPerSlide = 2;
}

void SongWordsController::loadChoices(const QString &themeId)
{
    Database *db = m_op.database();
    m_themes.clear();
    m_theme = -1;
    m_defaultThemeId.clear();
    if (db) {
        if (auto def = defaultTheme(*db, ThemeTarget::Song))
            m_defaultThemeId = def->id;
        if (auto all = listThemes(*db); all.ok()) {
            for (const ThemeView &t : all.value()) {
                if (t.appliesTo != ThemeTarget::Song && t.appliesTo != ThemeTarget::Any && t.id != themeId)
                    continue;
                m_themes.push_back({t.id, t.name, t.style, t.background});
            }
        }
    }
    const QString wanted = themeId.isEmpty() ? m_defaultThemeId : themeId;
    for (std::size_t i = 0; i < m_themes.size(); ++i)
        if (m_themes[i].id == wanted)
            m_theme = int(i);
    if (m_theme < 0 && !m_themes.empty())
        m_theme = 0;

    // Pictures and videos for the background.
    m_backgrounds.clear();
    if (auto *media = qobject_cast<RowModel *>(m_op.media())) {
        for (int row = 0; row < media->count(); ++row) {
            const QVariantMap m = media->get(row);
            const QString kind = m.value(QStringLiteral("kind")).toString();
            if (kind != QLatin1String("image") && kind != QLatin1String("video"))
                continue;
            m_backgrounds << QVariantMap{{"name", m.value(QStringLiteral("title"))},
                                         {"kind", kind},
                                         {"path", m.value(QStringLiteral("path"))},
                                         {"thumbnail", m.value(QStringLiteral("thumbnail"))}};
        }
    }
}

bool SongWordsController::openNew()
{
    if (!m_op.database() || !m_op.songLibrary())
        return false;
    reset();
    loadChoices({});
    // After the selected plan item, when there is one.
    const int current = m_op.currentItem();
    if (current >= 0) {
        if (auto *plan = qobject_cast<RowModel *>(m_op.plan()); plan && current < plan->count())
            m_addAfter = plan->get(current).value(QStringLiteral("title")).toString();
    }
    m_addToPlan = !m_addAfter.isEmpty();
    m_open = true;
    analyse();
    emit openChanged();
    emit detailsChanged();
    emit textChanged();
    emit lookChanged();
    emit optionsChanged();
    emit messageChanged();
    return true;
}

bool SongWordsController::openSong(int row)
{
    auto *songs = qobject_cast<RowModel *>(m_op.songs());
    if (!songs || row < 0 || row >= songs->count())
        return false;
    return openPresentation(songs->get(row).value(QStringLiteral("presentationId")).toString());
}

bool SongWordsController::openPlanItem(int index)
{
    Database *db = m_op.database();
    if (!db || m_op.planId().isEmpty())
        return false;
    auto plan = loadPlan(*db, m_op.planId());
    if (!plan.ok() || index < 0 || index >= int(plan.value().items.size()))
        return false;
    const ItemView &item = plan.value().items[std::size_t(index)];
    if (item.kind != QLatin1String("SONG"))
        return false;
    return openPresentation(item.presentationId);
}

bool SongWordsController::openPresentation(const QString &presentationId)
{
    return start(presentationId);
}

bool SongWordsController::start(const QString &presentationId)
{
    Database *db = m_op.database();
    if (!db || !m_op.songLibrary() || presentationId.isEmpty())
        return false;
    auto stored = Repository<Presentation>(*db).get(presentationId);
    if (!stored.ok() || stored.value().kind != PresentationKind::Song)
        return false;
    reset();
    const Presentation &p = stored.value();
    m_presentationId = p.id;
    m_originalThemeId = p.themeId;
    m_isPlanCopy = p.metadata.contains(QStringLiteral("planCopyOf"));
    m_title = p.title;
    m_author = p.metadata.value(QStringLiteral("author")).toString();
    m_copyright = p.metadata.value(QStringLiteral("copyright")).toString();
    m_ccli = p.metadata.value(QStringLiteral("ccliNumber")).toString();
    loadChoices(p.themeId);
    m_own = p.metadata.value(QStringLiteral("style")).toObject();
    const QJsonObject own = p.metadata.value(QStringLiteral("background")).toObject();
    if (!own.isEmpty()) {
        const QString path = own.value(QStringLiteral("image")).toString(own.value(QStringLiteral("video")).toString());
        for (int i = 0; i < m_backgrounds.size(); ++i)
            if (m_backgrounds.at(i).toMap().value(QStringLiteral("path")).toString() == path)
                m_background = i;
        if (m_background < 0)
            m_keptBackground = own;
    }
    m_text = wordsOf(*db, p.id, m_linesPerSlide, fitCheck());

    // The open plan's items that use it.
    if (!m_op.planId().isEmpty() && !m_isPlanCopy) {
        if (auto items = Repository<PlanItem>(*db).listChildren(m_op.planId()); items.ok())
            m_planUses = int(std::count_if(items.value().begin(), items.value().end(),
                                           [&](const PlanItem &i) { return i.presentationId == p.id; }));
    }
    m_open = true;
    analyse();
    emit openChanged();
    emit detailsChanged();
    emit textChanged();
    emit lookChanged();
    emit optionsChanged();
    emit messageChanged();
    return true;
}

QString SongWordsController::wordsOf(Database &db, const QString &presentationId, int linesPerSlide,
                                     const songs::LinesFit &fits)
{
    auto groups = Repository<Group>(db).listChildren(presentationId);
    if (!groups.ok())
        return {};
    struct GroupWords
    {
        QString label;
        QString words;
    };
    QHash<QString, GroupWords> byId;
    QStringList written; // group ids in stored order
    for (const Group &g : groups.value()) {
        auto slides = Repository<Slide>(db).listChildren(g.id);
        std::vector<std::vector<songs::LyricLine>> stored;
        for (const Slide &s : slides.ok() ? slides.value() : std::vector<Slide>{}) {
            QStringList texts;
            if (auto elements = Repository<Element>(db).listChildren(s.id); elements.ok())
                for (const Element &e : elements.value())
                    if (e.type == ElementType::Text && !e.content.isEmpty())
                        texts << e.content.split(u'\n');
            // Chords inline, as the importer reads them back.
            const QStringList chords = s.chords.contains(u'[') ? s.chords.split(u'\n') : QStringList();
            std::vector<songs::LyricLine> lines;
            for (qsizetype i = 0; i < texts.size(); ++i)
                lines.push_back({texts[i], chords.size() == texts.size() ? chords[i] : QString()});
            if (!lines.empty())
                stored.push_back(std::move(lines));
        }
        // "---" only where the stored slides are not what the split makes.
        std::vector<songs::LyricLine> all;
        for (const auto &slide : stored)
            all.insert(all.end(), slide.begin(), slide.end());
        const auto again = songs::splitLyricLines(all, linesPerSlide, fits);
        bool same = again.size() == stored.size();
        for (std::size_t i = 0; same && i < stored.size(); ++i)
            same = again[i].size() == stored[i].size();
        QStringList out;
        for (std::size_t i = 0; i < stored.size(); ++i) {
            if (i > 0 && !same)
                out << QStringLiteral("---");
            for (const songs::LyricLine &line : stored[i])
                out << (line.chords.contains(u'[') ? line.chords : line.text);
        }
        byId.insert(g.id, {g.label, out.join(u'\n')});
        written << g.id;
    }

    // The play order: the default arrangement, else the groups as stored.
    QStringList order;
    if (auto arrangements = Repository<Arrangement>(db).listChildren(presentationId); arrangements.ok()) {
        const auto &list = arrangements.value();
        const auto chosen = std::find_if(list.begin(), list.end(), [](const Arrangement &a) { return a.isDefault; });
        if (chosen != list.end())
            order = chosen->groupIds;
        else if (!list.empty())
            order = list.front().groupIds;
    }
    order.removeIf([&](const QString &id) { return !byId.contains(id); });
    if (order.isEmpty())
        order = written;
    // Groups left out of the order are kept, at the end (their words would
    // otherwise be lost on saving).
    for (const QString &id : written)
        if (!order.contains(id))
            order << id;

    QStringList parts;
    QStringList done;
    for (const QString &id : order) {
        const GroupWords &g = byId.value(id);
        if (done.contains(id)) {
            parts << g.label; // plays again
            continue;
        }
        done << id;
        parts << (g.words.isEmpty() ? g.label : g.label + u'\n' + g.words);
    }
    return parts.join(QStringLiteral("\n\n"));
}

// ---- saving ------------------------------------------------------------------

Status SongWordsController::storeLook(const QString &presentationId)
{
    Database &db = *m_op.database();
    auto stored = Repository<Presentation>(db).get(presentationId);
    if (!stored.ok())
        return stored.error();
    Presentation p = stored.value();
    const ThemeChoice *theme = m_theme >= 0 ? &m_themes[std::size_t(m_theme)] : nullptr;
    // The default song theme stays "the default" unless one was chosen.
    if (theme)
        p.themeId = theme->id == m_defaultThemeId && m_originalThemeId.isEmpty() ? QString() : theme->id;
    const auto setOrRemove = [&p](const QString &key, const QString &value) {
        if (value.trimmed().isEmpty())
            p.metadata.remove(key);
        else
            p.metadata.insert(key, value.trimmed());
    };
    if (!m_author.trimmed().isEmpty() || editing())
        setOrRemove(QStringLiteral("author"), m_author);
    if (!m_copyright.trimmed().isEmpty() || editing())
        setOrRemove(QStringLiteral("copyright"), m_copyright);
    if (!m_ccli.trimmed().isEmpty() || editing())
        setOrRemove(QStringLiteral("ccliNumber"), m_ccli);
    if (const QJsonObject own = ownStyle(); own.isEmpty())
        p.metadata.remove(QStringLiteral("style"));
    else
        p.metadata.insert(QStringLiteral("style"), own);
    if (const QJsonObject own = ownBackground(); own.isEmpty())
        p.metadata.remove(QStringLiteral("background"));
    else
        p.metadata.insert(QStringLiteral("background"), own);
    p.metadata.insert(QStringLiteral("creditSlides"), QStringLiteral("firstLast"));
    if (!m_title.trimmed().isEmpty())
        p.title = m_title.trimmed();
    return Repository<Presentation>(db).update(p);
}

Result<QString> SongWordsController::copyForPlan(const QString &presentationId, QHash<QString, QString> &arrangementIds)
{
    // The words as they were, for the plan: a copy of the song (groups,
    // slides, elements, arrangements), marked so the library leaves it out.
    Database &db = *m_op.database();
    auto stored = Repository<Presentation>(db).get(presentationId);
    if (!stored.ok())
        return stored.error();
    Presentation copy = stored.value();
    copy.id.clear();
    copy.metadata.insert(QStringLiteral("planCopyOf"), presentationId);
    auto made = Repository<Presentation>(db).create(copy);
    if (!made.ok())
        return made.error();
    const QString id = made.value().id;
    QHash<QString, QString> groupIds;
    auto groups = Repository<Group>(db).listChildren(presentationId);
    if (!groups.ok())
        return groups.error();
    for (Group g : groups.value()) {
        const QString old = g.id;
        g.id.clear();
        g.presentationId = id;
        auto group = Repository<Group>(db).create(g);
        if (!group.ok())
            return group.error();
        groupIds.insert(old, group.value().id);
        auto slides = Repository<Slide>(db).listChildren(old);
        for (Slide s : slides.ok() ? slides.value() : std::vector<Slide>{}) {
            const QString oldSlide = s.id;
            s.id.clear();
            s.groupId = group.value().id;
            auto slide = Repository<Slide>(db).create(s);
            if (!slide.ok())
                return slide.error();
            auto elements = Repository<Element>(db).listChildren(oldSlide);
            for (Element e : elements.ok() ? elements.value() : std::vector<Element>{}) {
                e.id.clear();
                e.slideId = slide.value().id;
                if (auto element = Repository<Element>(db).create(e); !element.ok())
                    return element.error();
            }
        }
    }
    auto arrangements = Repository<Arrangement>(db).listChildren(presentationId);
    for (Arrangement a : arrangements.ok() ? arrangements.value() : std::vector<Arrangement>{}) {
        const QString old = a.id;
        a.id.clear();
        a.presentationId = id;
        for (QString &g : a.groupIds)
            g = groupIds.value(g);
        auto arrangement = Repository<Arrangement>(db).create(a);
        if (!arrangement.ok())
            return arrangement.error();
        arrangementIds.insert(old, arrangement.value().id);
    }
    return id;
}

bool SongWordsController::save()
{
    Database *db = m_op.database();
    songs::SongLibrary *library = m_op.songLibrary();
    if (!m_open || !db || !library)
        return false;
    flush();
    if (m_title.trimmed().isEmpty()) {
        setMessage(tr("The song needs a title before it can be saved."));
        return false;
    }
    auto parsed = songs::parseTextSong(m_text, m_title.trimmed());
    if (!parsed.ok()) {
        setMessage(tr("Type the words first."));
        return false;
    }
    songs::ParsedSong song = std::move(parsed).value();
    // The fields win over details written in the text.
    song.title = m_title.trimmed();
    if (!m_author.trimmed().isEmpty())
        song.authors = QStringList{m_author.trimmed()};
    if (!m_copyright.trimmed().isEmpty())
        song.copyright = m_copyright.trimmed();
    if (!m_ccli.trimmed().isEmpty())
        song.ccli = m_ccli.trimmed();
    // Details found only in the text fill the empty fields.
    if (m_author.trimmed().isEmpty() && !song.authors.isEmpty())
        m_author = song.authors.join(QStringLiteral(", "));
    if (m_copyright.trimmed().isEmpty())
        m_copyright = song.copyright;
    if (m_ccli.trimmed().isEmpty())
        m_ccli = song.ccli;

    const SplitSettings split(*library, m_linesPerSlide, fitCheck());
    QString id = m_presentationId;
    const bool adding = !editing();
    const Status saved = db->inTransaction([&]() -> Status {
        if (adding) {
            auto added = library->add(song);
            if (!added.ok())
                return added.error();
            if (added.value().duplicate)
                return Error{Error::Code::Invalid,
                             tr("\"%1\" with these words is already in the library").arg(song.title)};
            id = added.value().presentationId;
        } else if (!m_applyToPlan && m_planUses > 0) {
            // The plan keeps the old words: its items move to a copy.
            QHash<QString, QString> arrangementIds;
            auto copy = copyForPlan(id, arrangementIds);
            if (!copy.ok())
                return copy.error();
            auto items = Repository<PlanItem>(*db).listChildren(m_op.planId());
            if (!items.ok())
                return items.error();
            for (PlanItem item : items.value()) {
                if (item.presentationId != id)
                    continue;
                item.presentationId = copy.value();
                item.arrangementId = arrangementIds.value(item.arrangementId);
                if (auto updated = Repository<PlanItem>(*db).update(item); !updated.ok())
                    return updated;
            }
            m_op.forgetPlanRedo();
        }
        if (Status look = storeLook(id); !look.ok())
            return look;
        if (!adding)
            return library->replaceLyrics(id, song); // also reindexes (new title, credits)
        return library->reindex(id);
    });
    if (!saved.ok()) {
        setMessage(tr("Not saved: %1").arg(saved.error().message));
        return false;
    }

    m_op.refreshLibrary();
    m_op.refreshAfterEdit();
    if (adding && m_addToPlan) {
        // After the selected item (the end if none is selected).
        const int current = m_op.currentItem();
        const int at = current >= 0 ? current + 1 : -1;
        int row = -1;
        if (auto *songs = qobject_cast<RowModel *>(m_op.songs()))
            for (int r = 0; r < songs->count() && row < 0; ++r)
                if (songs->get(r).value(QStringLiteral("presentationId")).toString() == id)
                    row = r;
        if (row >= 0) {
            m_op.addToPlanAt(QStringLiteral("song"), row, at);
        } else if (m_op.addPresentationToPlan(id) && at >= 0 && at < m_op.planCount() - 1) {
            m_op.moveItem(m_op.planCount() - 1, at);
        }
    }
    m_open = false;
    m_debounce.stop();
    setMessage({});
    emit openChanged();
    return true;
}

void SongWordsController::cancel()
{
    if (!m_open)
        return;
    m_open = false;
    m_debounce.stop();
    setMessage({});
    emit openChanged();
}

} // namespace lumen::app
