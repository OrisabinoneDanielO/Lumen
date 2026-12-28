#include "scripturecontroller.h"

#include "themes.h"

#include "lumen/core/data/repository.h"
#include "lumen/core/show/emphasis.h"

#include <QDir>
#include <QJsonArray>
#include <QPointer>
#include <QJsonObject>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>

namespace lumen::app {

using namespace core;
using namespace core::scripture;

namespace {

const QColor scriptureColour(0x3F, 0xB7, 0xA6);

// "John 3:16" or "John 3:16–17" for the verses on one slide.
QString slideReference(const Passage &passage, const std::vector<PassageVerse> &verses)
{
    Reference ref = passage.reference;
    ref.chapter = verses.front().chapter;
    ref.verse = verses.front().verse;
    ref.endChapter = verses.back().chapter;
    ref.endVerse = verses.back().last;
    return formatReference(ref, passage.bookName);
}

QString slideText(const std::vector<PassageVerse> &verses)
{
    if (verses.size() == 1)
        return verses.front().text;
    QStringList parts;
    for (const PassageVerse &verse : verses)
        parts << QStringLiteral("%1 %2").arg(verse.verse).arg(verse.text);
    return parts.join(u' ');
}

// How many recent passages the Scripture panel keeps as chips.
constexpr qsizetype kMaxRecent = 5;

} // namespace

ScriptureController::ScriptureController(OperatorController &op, QObject *parent)
    : QObject(parent), m_op(op)
{
    const QSettings settings;
    m_uses = settings.value(QStringLiteral("scripture/translationUses")).toMap();
    m_recent = settings.value(QStringLiteral("scripture/recent")).toList();
    while (m_recent.size() > kMaxRecent) // older versions kept ten
        m_recent.removeLast();
    m_bookmarks = settings.value(QStringLiteral("scripture/bookmarks")).toList();
    // Plans imported from a list or OpenLP look their scripture up here.
    m_op.setScriptureAdder([self = QPointer<ScriptureController>(this)](const QString &reference) {
        if (!self || !self->isReference(reference))
            return false;
        self->lookup(reference);
        return self->addToPlan();
    });
    // What is on air changes what emphasis goes to.
    connect(&m_op, &OperatorController::stateChanged, this, &ScriptureController::emphasisChanged);
    connect(this, &ScriptureController::changed, this, &ScriptureController::emphasisChanged);
    connect(&m_op, &OperatorController::stateChanged, this, &ScriptureController::followLive);
    connect(this, &ScriptureController::changed, this, &ScriptureController::liveChanged);
    m_keepReading = settings.value(QStringLiteral("scripture/keepReading"), false).toBool();
    m_op.setPassageContinuer([self = QPointer<ScriptureController>(this)](const ItemView &live) {
        return self && self->continueReading(live);
    });
    m_translationId = settings.value(QStringLiteral("scripture/translation")).toString();
    // The window's other choices come back too (2026-12-06).
    m_versesPerSlide = qBound(0, settings.value(QStringLiteral("scripture/versesPerSlide"), 1).toInt(), 2);
    const QString position = settings.value(QStringLiteral("scripture/referencePosition")).toString();
    if (position == QLatin1String("below") || position == QLatin1String("above") || position == QLatin1String("lowerThird"))
        m_referencePosition = position;
    m_secondId = settings.value(QStringLiteral("scripture/secondTranslation")).toString();
    m_showCopyright = settings.value(QStringLiteral("scripture/showCopyright"), true).toBool();
}

void ScriptureController::setStores(BibleStore *bundled, BibleStore *user)
{
    m_bundled = bundled;
    m_user = user;
    reload();
}

void ScriptureController::reload()
{
    m_sources.clear();
    m_names = BookNames();
    for (BibleStore *store : {m_bundled, m_user}) {
        if (!store)
            continue;
        auto list = store->translations();
        if (!list.ok()) {
            qWarning("Bibles not read: %s", qPrintable(list.error().message));
            continue;
        }
        for (const Translation &t : list.value())
            m_sources.push_back({store, t});
        (void)store->addBookNames(m_names);
    }
    m_translation = qBound(0, m_translation, qMax(0, int(m_sources.size()) - 1));
    // The translation chosen last (in an earlier run, too) stays chosen.
    for (size_t i = 0; i < m_sources.size(); ++i)
        if (!m_translationId.isEmpty() && m_sources[i].translation.id == m_translationId)
            m_translation = int(i);
    if (m_second >= int(m_sources.size()))
        m_second = -1;
    // The second translation of side by side, by id (as the first).
    if (!m_secondId.isEmpty()) {
        m_second = -1;
        for (size_t i = 0; i < m_sources.size(); ++i)
            if (m_sources[i].translation.id == m_secondId)
                m_second = int(i);
    }
    refresh();
}

QVariantList ScriptureController::translations() const
{
    QVariantList list;
    for (const Source &source : m_sources) {
        list << QVariantMap{{"id", source.translation.id},
                            {"abbreviation", source.translation.abbreviation},
                            {"title", source.translation.title},
                            {"language", source.translation.language},
                            {"licence", source.translation.licence},
                            {"copyright", source.translation.copyright}};
    }
    return list;
}

void ScriptureController::setTranslation(int index)
{
    if (index < 0 || index >= int(m_sources.size()) || index == m_translation)
        return;
    m_translation = index;
    m_translationId = m_sources[size_t(index)].translation.id;
    QSettings().setValue(QStringLiteral("scripture/translation"), m_translationId);
    refresh();
    if (!m_wordQuery.trimmed().isEmpty())
        findWords(m_wordQuery); // the same words in the new translation
}

void ScriptureController::setReferencePosition(const QString &position)
{
    static const QStringList known{QStringLiteral("below"), QStringLiteral("above"), QStringLiteral("lowerThird")};
    if (!known.contains(position) || position == m_referencePosition)
        return;
    m_referencePosition = position;
    QSettings().setValue(QStringLiteral("scripture/referencePosition"), position);
    rebuild();
    emit changed();
}

void ScriptureController::setSecondTranslation(int index)
{
    if (index < -1 || index >= int(m_sources.size()))
        index = -1;
    if (index == m_second)
        return;
    m_second = index;
    m_secondId = index < 0 ? QString() : m_sources[size_t(index)].translation.id;
    QSettings().setValue(QStringLiteral("scripture/secondTranslation"), m_secondId);
    refresh();
}

void ScriptureController::findWords(const QString &query)
{
    m_wordQuery = query;
    m_wordResults.clear();
    m_wordSummary.clear();
    if (!query.trimmed().isEmpty() && !m_sources.empty()) {
        const Source &source = m_sources[std::size_t(m_translation)];
        int total = 0;
        auto hits = source.store->search(source.translation.id, query, 100, &total);
        if (!hits.ok()) {
            m_wordSummary = hits.error().message;
        } else {
            for (const VerseHit &hit : hits.value())
                m_wordResults << QVariantMap{{"label", QStringLiteral("%1 %2:%3").arg(hit.bookName).arg(hit.chapter).arg(hit.verse)},
                                             {"book", hit.bookName},
                                             {"chapter", hit.chapter},
                                             {"verse", hit.verse},
                                             {"text", hit.text}};
            m_wordSummary = total == 0       ? tr("No verses in %1 have those words").arg(source.translation.abbreviation)
                            : total > 100    ? tr("%1 verses in %2; the first 100 shown").arg(total).arg(source.translation.abbreviation)
                            : total == 1     ? tr("1 verse in %1").arg(source.translation.abbreviation)
                                             : tr("%1 verses in %2").arg(total).arg(source.translation.abbreviation);
        }
    }
    emit changed();
}

void ScriptureController::setShowCopyright(bool show)
{
    if (show == m_showCopyright)
        return;
    m_showCopyright = show;
    QSettings().setValue(QStringLiteral("scripture/showCopyright"), show);
    rebuild();
    emit changed();
}

QString ScriptureController::shortCredit(const Translation &t)
{
    static const QRegularExpression holder(QStringLiteral(R"(©\s*(?:\d{4}[,\s]*)*([^.,]+?)(?:,?\s*Inc)?\.)"));
    const auto m = holder.match(t.copyright);
    if (!m.hasMatch() || t.licence.isEmpty())
        return t.copyright;
    return QStringLiteral("%1 © %2, %3").arg(t.abbreviation, m.captured(1).trimmed(), t.licence);
}

namespace {
// A Bible added from a file: its line on the slides is the file's own
// notice, or nothing; the reminder to check its licence is shown to the
// operator only (Bibles added before this kept it in their line).
bool addedFromFile(const Translation &t) { return t.id.startsWith(QLatin1String("user-")); }
QString slideLine(const Translation &t)
{
    // No notice in the file: the reference already names it ("John 1:1
    // (NKJV)"), so nothing more.
    if (addedFromFile(t) && t.notice.isEmpty())
        return {};
    return t.copyright;
}
} // namespace

QString ScriptureController::creditFor(const Translation &given, bool firstSlide) const
{
    Translation t = given;
    t.copyright = slideLine(given);
    // Shown: the full line on every slide. Hidden: public domain needs no
    // credit; anything else (CC BY-SA) a short one, on the first slide.
    if (t.copyright.isEmpty())
        return {};
    if (m_showCopyright)
        return t.copyright;
    const bool required = !t.licence.startsWith(QLatin1String("Public domain"), Qt::CaseInsensitive);
    return required && firstSlide ? shortCredit(t) : QString();
}

QString ScriptureController::credit(bool firstSlide) const
{
    QStringList lines;
    for (const auto *passage : {m_passage ? &*m_passage : nullptr, m_secondPassage ? &*m_secondPassage : nullptr}) {
        if (passage) {
            if (const QString line = creditFor(passage->translation, firstSlide); !line.isEmpty())
                lines << line;
        }
    }
    return lines.join(QStringLiteral(" · "));
}

QVariantMap ScriptureController::previewSlide() const
{
    if (m_item.slides.empty())
        return {};
    const SlideView &slide = m_item.slides[std::size_t(m_page)];
    return {{"text", slide.text},
            {"style", m_item.style ? styleWithSize(*m_item.style, slide.fontSize).toVariantMap() : QVariantMap()},
            {"footer", slide.footer},
            {"emphasis", slide.emphasis.toVariantList()},
            {"elements", slide.elements.toVariantList()}};
}

QString ScriptureController::previewSecondText() const
{
    if (m_item.slides.empty() || m_item.slides[std::size_t(m_page)].elements.size() < 2)
        return {};
    return m_item.slides[std::size_t(m_page)].elements.at(1).toObject().value(QStringLiteral("text")).toString();
}

void ScriptureController::setVersesPerSlide(int count)
{
    count = qBound(0, count, 2);
    if (count == m_versesPerSlide)
        return;
    // On air: the verse on the screen stays there, in its new slide.
    std::optional<SlideVerses> onAir;
    if (const int live = liveSlide(); live >= 0 && live < int(m_slideVerses.size()))
        onAir = m_slideVerses[std::size_t(live)];
    m_versesPerSlide = count;
    QSettings().setValue(QStringLiteral("scripture/versesPerSlide"), count);
    m_page = 0;
    rebuild();
    if (onAir) {
        m_page = slideHolding(*onAir);
        m_op.resendLive(m_item, m_page);
    }
    emit changed();
}

int ScriptureController::slideHolding(const SlideVerses &was) const
{
    for (int i = 0; i < int(m_slideVerses.size()); ++i) {
        const SlideVerses &now = m_slideVerses[std::size_t(i)];
        if (was.first < now.first || was.first > now.last)
            continue;
        // The same verses as before, split: the same part of them.
        if (now.first == was.first && now.last == was.last) {
            const int same = i + was.part;
            if (same < int(m_slideVerses.size()) && m_slideVerses[std::size_t(same)].first == was.first)
                return same;
        }
        return i;
    }
    return 0;
}

QString ScriptureController::bookFor(const QString &typed) const
{
    const QString text = typed.trimmed();
    if (text.isEmpty() || m_sources.empty())
        return {};
    const Source &source = m_sources[std::size_t(m_translation)];
    auto books = source.store->books(source.translation.id);
    if (!books.ok())
        return {};
    // The suggestion for the book alone is "<Name> 1:1".
    const QString suggestion = completeReference(text, m_names, books.value()).suggestion;
    return suggestion.endsWith(QLatin1String(" 1:1")) ? suggestion.chopped(4) : QString();
}

bool ScriptureController::isReference(const QString &text) const
{
    static const QRegularExpression digit(QStringLiteral("\\d"));
    if (m_sources.empty() || !text.contains(digit))
        return false;
    auto reference = parseReference(text, m_names);
    return reference.ok() && reference.value().chapter > 0;
}

bool ScriptureController::previewTyped(const QString &text)
{
    if (!isReference(text))
        return false;
    lookup(text);
    m_page = 0;
    return preview();
}

QJsonObject ScriptureController::find(const QString &text, int translation) const
{
    if (m_sources.empty())
        return {{"ok", false}, {"error", tr("No Bibles are installed.")}};
    const int index = translation >= 0 && translation < int(m_sources.size()) ? translation : m_translation;
    const Source &source = m_sources[std::size_t(index)];
    const QString query = text.trimmed();
    if (query.isEmpty())
        return {{"ok", false}, {"error", tr("Type a reference or some words")}};
    if (isReference(query)) {
        auto reference = parseReference(query, m_names);
        auto passage = reference.ok() ? source.store->passage(source.translation.id, reference.value())
                                      : Result<Passage>(reference.error());
        if (!passage.ok())
            return {{"ok", false}, {"error", passage.error().message}};
        QJsonArray verses;
        const bool manyChapters = passage.value().reference.endChapter != passage.value().reference.chapter;
        for (const PassageVerse &v : passage.value().verses)
            verses.append(QJsonObject{{"number", manyChapters ? QStringLiteral("%1:%2").arg(v.chapter).arg(v.verse)
                                                              : QString::number(v.verse)},
                                      {"text", v.text}});
        return {{"ok", true}, {"kind", "passage"}, {"label", passage.value().label},
                {"translation", source.translation.abbreviation}, {"verses", verses}};
    }
    int total = 0;
    auto hits = source.store->search(source.translation.id, query, 30, &total);
    if (!hits.ok())
        return {{"ok", false}, {"error", hits.error().message}};
    QJsonArray results;
    for (const VerseHit &hit : hits.value())
        results.append(QJsonObject{{"label", QStringLiteral("%1 %2:%3").arg(hit.bookName).arg(hit.chapter).arg(hit.verse)},
                                   {"text", hit.text}});
    return {{"ok", true}, {"kind", "words"}, {"translation", source.translation.abbreviation}, {"results", results},
            {"summary", total == 0 ? tr("No verses in %1 have those words").arg(source.translation.abbreviation)
                        : total > 30 ? tr("%1 verses in %2; the first 30 shown").arg(total).arg(source.translation.abbreviation)
                                     : tr("%1 verses in %2").arg(total).arg(source.translation.abbreviation)}};
}

bool ScriptureController::showFor(const QString &text, int translation, bool show, QString *error)
{
    if (!isReference(text.trimmed())) {
        if (error)
            *error = tr("Not a reference: %1").arg(text);
        return false;
    }
    if (translation >= 0 && translation < int(m_sources.size()) && translation != m_translation)
        setTranslation(translation);
    lookup(text.trimmed());
    m_page = 0;
    if (!m_passage) {
        if (error)
            *error = m_error;
        return false;
    }
    return show ? showNow() : preview();
}

void ScriptureController::lookup(const QString &text)
{
    if (m_continued && text == m_query && m_passage) {
        emit changed();
        return;
    }
    const QString before = m_passage ? m_passage->label : QString();
    m_query = text;
    const int page = m_page;
    refresh();
    // Another passage: Verse ▶ follows the screen again only once it is shown.
    if (!m_passage || m_passage->label != before)
        m_followLive = false;
    else if (page > 0 && page < int(m_item.slides.size())) {
        m_page = page;
        emit changed();
    }
}

void ScriptureController::refresh()
{
    m_continued = false;
    m_page = 0;
    m_passage.reset();
    m_secondPassage.reset();
    m_error.clear();
    m_completion = {};
    if (!m_sources.empty() && !m_query.trimmed().isEmpty()) {
        const Source &source = m_sources[std::size_t(m_translation)];
        if (auto books = source.store->books(source.translation.id); books.ok())
            m_completion = completeReference(m_query, m_names, books.value());
    }
    if (m_sources.empty()) {
        m_error = tr("No Bibles are installed.");
    } else if (!m_query.trimmed().isEmpty()) {
        auto reference = parseReference(m_query, m_names);
        if (!reference.ok()) {
            m_error = reference.error().message;
        } else {
            const Source &source = m_sources[std::size_t(m_translation)];
            auto passage = source.store->passage(source.translation.id, reference.value());
            if (passage.ok())
                m_passage = std::move(passage).value();
            else
                m_error = passage.error().message;
            // The same verses in the second translation (it may lack some).
            if (m_passage && m_second >= 0 && m_second != m_translation) {
                const Source &other = m_sources[std::size_t(m_second)];
                if (auto second = other.store->passage(other.translation.id, reference.value()); second.ok())
                    m_secondPassage = std::move(second).value();
            }
        }
    }
    rebuild();
    emit changed();
}

QVariantList ScriptureController::verses() const
{
    QVariantList list;
    if (!m_passage)
        return list;
    const bool manyChapters = m_passage->reference.endChapter != m_passage->reference.chapter;
    for (const PassageVerse &verse : m_passage->verses) {
        const QString number = manyChapters ? QStringLiteral("%1:%2").arg(verse.chapter).arg(verse.verse)
                                            : QString::number(verse.verse);
        list << QVariantMap{{"number", verse.last > verse.verse ? number + u'-' + QString::number(verse.last) : number},
                            {"text", verse.text}};
    }
    return list;
}

QString ScriptureController::copyright() const
{
    if (m_sources.empty())
        return {};
    const Translation &t = m_sources[std::size_t(m_translation)].translation;
    // Under the preview, for the operator: a Bible added from a file without
    // a notice of its own is a reminder to check its licence (never on the
    // slides).
    if (addedFromFile(t) && t.notice.isEmpty())
        return tr("%1. Added from a file: check its licence before public use.").arg(t.title);
    return slideLine(t);
}

void ScriptureController::rebuild()
{
    m_item = {};
    m_slideVerses.clear();
    m_firstSlideVerses = 0;
    if (!m_passage) {
        m_page = 0;
        emit slidesChanged();
        return;
    }
    const Translation &t = m_passage->translation;
    ItemView &view = m_item;
    view.kind = QStringLiteral("BIBLE");
    view.title = m_passage->label;
    view.subtitle = t.title;
    view.detail = t.copyright;
    view.presentationId = QStringLiteral("scripture:%1:%2").arg(t.id, m_passage->label);

    // The scripture theme: the library's default, else the built-in one.
    ThemeView theme = builtInTheme(core::data::ThemeTarget::Scripture);
    if (m_op.database()) {
        if (const auto stored = defaultTheme(*m_op.database(), core::data::ThemeTarget::Scripture))
            theme = *stored;
    }

    const core::show::TextStyle style = scriptureStyle(theme.style, m_referencePosition);
    // Side by side: each column is a little under half the width.
    core::show::TextStyle column = style;
    column.safeArea.setWidth(style.safeArea.width() / 2 - 0.02);
    const bool sideBySide = m_secondPassage.has_value();
    const Translation *second = sideBySide ? &m_secondPassage->translation : nullptr;

    // The second translation's verses for the same range.
    const auto secondText = [&](const std::vector<PassageVerse> &chunk) {
        std::vector<PassageVerse> matching;
        const auto key = [](const PassageVerse &v) { return std::pair(v.chapter, v.verse); };
        for (const PassageVerse &v : m_secondPassage->verses) {
            if (key(v) >= key(chunk.front()) && key(v) <= std::pair(chunk.back().chapter, chunk.back().last))
                matching.push_back(v);
        }
        return matching.empty() ? QString() : slideText(matching);
    };
    const auto fits = [&](const std::vector<PassageVerse> &chunk) {
        if (!sideBySide)
            return core::show::fitText(slideText(chunk), style, true).fits;
        return core::show::fitText(slideText(chunk), column, true).fits
               && core::show::fitText(secondText(chunk), column, true).fits;
    };

    // Verses per slide: 1 or 2, or 0: as many as fit.
    const auto &verses = m_passage->verses;
    std::vector<std::vector<PassageVerse>> chunks;
    for (std::size_t i = 0; i < verses.size();) {
        std::size_t end = i + 1;
        if (m_versesPerSlide > 0) {
            end = qMin(i + std::size_t(m_versesPerSlide), verses.size());
        } else {
            while (end < verses.size()
                   && fits(std::vector<PassageVerse>(verses.begin() + qsizetype(i), verses.begin() + qsizetype(end + 1))))
                ++end;
        }
        chunks.emplace_back(verses.begin() + qsizetype(i), verses.begin() + qsizetype(end));
        i = end;
    }

    m_firstSlideVerses = chunks.empty() ? 0 : int(chunks.front().size());
    for (const auto &chunk : chunks) {
        const bool firstSlide = view.slides.empty();
        const QString reference = slideReference(*m_passage, chunk);
        const SlideVerses held{{chunk.front().chapter, chunk.front().verse}, {chunk.back().chapter, chunk.back().last}};
        if (sideBySide) {
            // Each column names its own passage, in its own language.
            std::vector<PassageVerse> matching;
            for (const PassageVerse &v : m_secondPassage->verses) {
                if (std::pair(v.chapter, v.verse) >= std::pair(chunk.front().chapter, chunk.front().verse)
                    && std::pair(v.chapter, v.verse) <= std::pair(chunk.back().chapter, chunk.back().last))
                    matching.push_back(v);
            }
            const QString leftReference = QStringLiteral("%1 (%2)").arg(reference, t.abbreviation);
            const QString rightReference = matching.empty()
                                               ? second->abbreviation
                                               : QStringLiteral("%1 (%2)").arg(slideReference(*m_secondPassage, matching), second->abbreviation);
            const QString footer = credit(firstSlide);
            SlideView slide{{}, reference, scriptureColour, slideText(chunk), footer, 0, {}, {}, {}, false, {}, {}};
            // Each translation's reference and credit under its own passage.
            slide.elements = sideBySideElements(style, slideText(chunk), leftReference, creditFor(t, firstSlide),
                                                secondText(chunk), rightReference, creditFor(*second, firstSlide));
            view.slides.push_back(std::move(slide));
            m_slideVerses.push_back(held);
            continue;
        }
        const QString lineCredit = credit(firstSlide);
        const QString footer = lineCredit.isEmpty() ? QStringLiteral("%1 (%2)").arg(reference, t.abbreviation)
                                                    : QStringLiteral("%1 (%2) · %3").arg(reference, t.abbreviation, lineCredit);
        const QStringList parts = core::show::splitToFit(slideText(chunk), style, true);
        for (qsizetype p = 0; p < parts.size(); ++p) {
            const QString group = parts.size() > 1
                                      ? QStringLiteral("%1 (%2/%3)").arg(reference).arg(p + 1).arg(parts.size())
                                      : reference;
            // Hidden: the credit on the passage's very first slide only.
            const QString partFooter = p == 0 || m_showCopyright ? footer : QStringLiteral("%1 (%2)").arg(reference, t.abbreviation);
            view.slides.push_back({{}, group, scriptureColour, parts[p], partFooter, 0, {}, {}, {}, false, {}, {}});
            m_slideVerses.push_back({held.first, held.last, int(p)});
        }
    }
    if (sideBySide) {
        view.title = QStringLiteral("%1 (%2 + %3)").arg(m_passage->label, t.abbreviation, second->abbreviation);
        view.detail = t.copyright + QStringLiteral(" · ") + second->copyright;
    }
    applyTheme(view, style, theme.background);
    // Emphasis given before to the same words.
    for (SlideView &slide : view.slides) {
        if (slide.elements.isEmpty())
            slide.emphasis = m_emphasis.value(slide.text);
    }
    m_page = qBound(0, m_page, qMax(0, int(view.slides.size()) - 1));
    emit slidesChanged();
}

namespace {
// "v17–18" from a slide's group "John 3:17–18"; with the chapter if the
// passage has more than one; a split verse keeps its "(1/2)".
QString rowLabel(const QString &group, bool manyChapters)
{
    static const QRegularExpression tail(QStringLiteral(R"((\d+):(\d+(?:\D(?:\d+:)?\d+)??)( \(\d+/\d+\))?$)"));
    const auto m = tail.match(group);
    if (!m.hasMatch())
        return group;
    const QString verses = manyChapters ? m.captured(1) + u':' + m.captured(2) : u'v' + m.captured(2);
    return verses + m.captured(3);
}
} // namespace

QVariantList ScriptureController::slideRows() const
{
    QVariantList rows;
    if (!m_passage)
        return rows;
    const bool manyChapters = m_passage->reference.endChapter != m_passage->reference.chapter;
    for (const SlideView &slide : m_item.slides)
        rows << QVariantMap{{"label", rowLabel(slide.group, manyChapters)}, {"text", slide.text}};
    return rows;
}

int ScriptureController::nextSlide() const
{
    if (m_item.slides.empty())
        return -1;
    if (m_op.isShown(m_item))
        return m_op.previewSlide();
    const int live = liveSlide();
    return live >= 0 && live + 1 < int(m_item.slides.size()) ? live + 1 : -1;
}

QString ScriptureController::status() const
{
    if (!m_passage || m_item.slides.empty())
        return {};
    const int count = int(m_item.slides.size());
    const QString slides = count == 1 ? tr("1 slide") : tr("%1 slides").arg(count);
    const int live = liveSlide();
    const QString where =
        live >= 0 ? tr("Live: slide %1 (%2)")
                        .arg(live + 1)
                        .arg(rowLabel(m_item.slides[std::size_t(live)].group,
                                      m_passage->reference.endChapter != m_passage->reference.chapter))
        : m_op.isShown(m_item) ? tr("in Preview")
                               : tr("not live");
    return QStringLiteral("%1 · %2 · %3").arg(m_passage->label, slides, where);
}

// What is on air or in Preview changed: the preview follows the live slide.
void ScriptureController::followLive()
{
    const int live = liveSlide();
    if (live != m_lastLive) {
        m_lastLive = live;
        if (live >= 0 && live != m_page) {
            m_page = live;
            emit changed();
            return;
        }
    }
    emit liveChanged();
}

void ScriptureController::selectSlide(int index)
{
    if (index < 0 || index >= int(m_item.slides.size()))
        return;
    m_page = index;
    if (liveSlide() >= 0 && !m_op.isShown(m_item))
        m_op.showItem(m_item);
    if (m_op.isShown(m_item))
        m_op.previewSlideAt(index);
    emit changed();
}

bool ScriptureController::showSlide(int index)
{
    if (!m_passage || index < 0 || index >= int(m_item.slides.size()))
        return false;
    m_page = index;
    return showNow();
}

bool ScriptureController::goNext()
{
    if (liveSlide() < 0 || (!m_op.isShown(m_item) && !m_op.showItem(m_item)))
        return false;
    return m_op.next();
}

bool ScriptureController::goPrevious()
{
    if (liveSlide() <= 0 || (!m_op.isShown(m_item) && !m_op.showItem(m_item)))
        return false;
    return m_op.previous();
}

void ScriptureController::setKeepReading(bool on)
{
    if (on == m_keepReading)
        return;
    m_keepReading = on;
    QSettings().setValue(QStringLiteral("scripture/keepReading"), on);
    emit changed();
}

bool ScriptureController::continueReading(const ItemView &live)
{
    if (!m_keepReading || !m_sent || live.presentationId != m_sent->id)
        return false;
    // The verses of one more slide: one verse, or two with two per slide.
    const auto following = [this](const Passage &from) -> std::optional<Passage> {
        auto more = neighbour(from, 1);
        if (more && m_versesPerSlide == 2) {
            if (auto another = neighbour(*more, 1); another && another->reference.chapter == more->reference.chapter) {
                more->verses.insert(more->verses.end(), another->verses.begin(), another->verses.end());
                more->reference.endVerse = another->reference.endVerse;
            }
        }
        return more;
    };
    const auto added = following(m_sent->passage);
    if (!added)
        return false;
    std::optional<Passage> addedSecond;
    if (m_sent->second)
        addedSecond = following(*m_sent->second);

    // Their slides, made as the window makes them; then the window as it was.
    const bool shownHere = m_item.presentationId == live.presentationId;
    const auto passage = m_passage;
    const auto second = m_secondPassage;
    const ItemView item = m_item;
    std::vector<SlideVerses> slideVerses = m_slideVerses;
    const int firstSlideVerses = m_firstSlideVerses;
    const int page = m_page;
    m_passage = added;
    m_secondPassage = addedSecond;
    m_page = 0;
    rebuild();
    ItemView longer = live;
    longer.slides.insert(longer.slides.end(), m_item.slides.begin(), m_item.slides.end());
    const std::vector<SlideVerses> addedVerses = m_slideVerses;
    m_slideVerses = slideVerses;
    slideVerses.insert(slideVerses.end(), addedVerses.begin(), addedVerses.end());
    m_passage = passage;
    m_secondPassage = second;
    m_item = item;
    m_firstSlideVerses = firstSlideVerses;
    m_page = page;

    const auto extend = [](Passage &all, const Passage &more) {
        all.verses.insert(all.verses.end(), more.verses.begin(), more.verses.end());
        all.reference.endChapter = more.reference.endChapter;
        all.reference.endVerse = more.reference.endVerse;
        all.label = formatReference(all.reference, all.bookName);
    };
    Sent sent = *m_sent;
    extend(sent.passage, *added);
    if (sent.second && addedSecond)
        extend(*sent.second, *addedSecond);
    longer.title = sent.passage.label;
    if (shownHere) {
        m_passage = sent.passage;
        m_secondPassage = sent.second;
        m_item = longer;
        m_slideVerses = slideVerses;
        const Reference &r = sent.passage.reference;
        const QString verse = r.endChapter != r.chapter
                                  ? QStringLiteral("%1-%2:%3").arg(r.verse).arg(r.endChapter).arg(r.endVerse)
                                  : QStringLiteral("%1-%2").arg(r.verse).arg(r.endVerse);
        m_query = QStringLiteral("%1 %2:%3").arg(sent.passage.bookName).arg(r.chapter).arg(verse);
        m_continued = true;
        emit continued({{"book", sent.passage.bookName}, {"chapter", r.chapter}, {"verse", verse}});
    }
    emit slidesChanged();
    m_sent = sent;
    const bool moved = m_op.showItem(longer) && m_op.goLive(int(live.slides.size()));
    emit changed();
    return moved;
}

QString ScriptureController::previewText() const
{
    return m_item.slides.empty() ? QString() : m_item.slides[std::size_t(m_page)].text;
}

QString ScriptureController::previewReference() const
{
    return m_item.slides.empty() ? QString() : m_item.slides[std::size_t(m_page)].footer.section(QStringLiteral(" · "), 0, 0);
}

bool ScriptureController::showNow()
{
    if (!m_passage)
        return false;
    const bool wasLive = liveSlide() >= 0;
    const int page = m_page;
    if (!m_op.showItem(m_item) || !m_op.goLive(page))
        return false;
    m_sent = Sent{m_item.presentationId, *m_passage, m_secondPassage};
    m_followLive = true;
    if (!wasLive)
        remember();
    return true;
}

bool ScriptureController::preview()
{
    const int page = m_page;
    if (!m_passage || !m_op.showItem(m_item))
        return false;
    // Another slide than the one Preview would have: the one looked at.
    const int live = liveSlide();
    if (page != qMax(live, 0))
        m_op.previewSlideAt(page);
    m_sent = Sent{m_item.presentationId, *m_passage, m_secondPassage};
    m_followLive = false;
    remember();
    return true;
}

QVariantMap ScriptureController::partsOf(const Passage &passage) const
{
    const Reference &r = passage.reference;
    QString verse;
    if (r.verse > 0) {
        verse = QString::number(r.verse);
        if (r.endChapter == r.chapter && r.endVerse > r.verse)
            verse += QStringLiteral("-%1").arg(r.endVerse);
    }
    return {{"label", passage.label}, {"book", passage.bookName}, {"chapter", r.chapter}, {"verse", verse}};
}

void ScriptureController::remember()
{
    if (!m_passage)
        return;
    const QVariantMap parts = partsOf(*m_passage);
    m_recent.removeIf([&](const QVariant &v) { return v.toMap().value("label") == parts.value("label"); });
    m_recent.prepend(parts);
    while (m_recent.size() > kMaxRecent)
        m_recent.removeLast();
    QSettings().setValue(QStringLiteral("scripture/recent"), m_recent);
    // How often each translation is used (shown, previewed or added): the
    // Scripture window puts the most used first.
    for (const auto *passage : {&*m_passage, m_secondPassage ? &*m_secondPassage : nullptr})
        if (passage)
            m_uses.insert(passage->translation.id, m_uses.value(passage->translation.id).toInt() + 1);
    QSettings().setValue(QStringLiteral("scripture/translationUses"), m_uses);
    emit changed();
}

bool ScriptureController::bookmarked() const
{
    if (!m_passage)
        return false;
    return std::any_of(m_bookmarks.begin(), m_bookmarks.end(),
                       [&](const QVariant &v) { return v.toMap().value("label").toString() == m_passage->label; });
}

void ScriptureController::toggleBookmark()
{
    if (!m_passage)
        return;
    if (bookmarked())
        m_bookmarks.removeIf([&](const QVariant &v) { return v.toMap().value("label").toString() == m_passage->label; });
    else
        m_bookmarks.append(partsOf(*m_passage));
    QSettings().setValue(QStringLiteral("scripture/bookmarks"), m_bookmarks);
    emit changed();
}

void ScriptureController::removeBookmark(int index)
{
    if (index < 0 || index >= m_bookmarks.size())
        return;
    m_bookmarks.removeAt(index);
    QSettings().setValue(QStringLiteral("scripture/bookmarks"), m_bookmarks);
    emit changed();
}

std::optional<Passage> ScriptureController::neighbour(const Passage &from, int direction) const
{
    if (direction == 0)
        return std::nullopt;
    // In the translation chosen (Keep reading: the passage's own).
    const Source *found = nullptr;
    for (const Source &candidate : m_sources)
        if (candidate.translation.id == from.translation.id)
            found = &candidate;
    if (!found)
        return std::nullopt;
    const Source &source = *found;
    const Reference &r = from.reference;
    const auto single = [&](int chapter, int verse) -> std::optional<Passage> {
        if (chapter < 1 || verse < 1)
            return std::nullopt;
        Reference one{r.book, chapter, verse, chapter, verse};
        auto passage = source.store->passage(source.translation.id, one);
        if (!passage.ok() || passage.value().verses.empty() || passage.value().reference.verse != verse
            || passage.value().reference.chapter != chapter)
            return std::nullopt;
        return std::move(passage).value();
    };
    std::optional<Passage> next;
    if (direction > 0) {
        const int chapter = r.endChapter > 0 ? r.endChapter : r.chapter;
        const int verse = r.verse == 0 ? 1 : (r.endVerse > 0 ? r.endVerse : r.verse) + 1;
        next = r.verse == 0 ? single(chapter + 1, 1) : single(chapter, verse);
        if (!next)
            next = single(chapter + 1, 1);
    } else {
        next = r.verse > 1 ? single(r.chapter, r.verse - 1) : std::nullopt;
        if (!next && r.chapter > 1) {
            // The last verse of the chapter before.
            Reference whole{r.book, r.chapter - 1, 0, r.chapter - 1, 0};
            if (auto chapter = source.store->passage(source.translation.id, whole); chapter.ok() && !chapter.value().verses.empty())
                next = single(r.chapter - 1, chapter.value().verses.back().verse);
        }
    }
    return next;
}

QVariantMap ScriptureController::peek(int direction) const
{
    if (!m_passage)
        return {};
    const auto next = neighbour(*m_passage, direction);
    return next ? partsOf(*next) : QVariantMap();
}

QVariantMap ScriptureController::step(int direction)
{
    const QVariantMap parts = peek(direction);
    if (parts.isEmpty())
        return {};
    const bool follow = m_followLive;
    lookup(QStringLiteral("%1 %2:%3").arg(parts.value("book").toString()).arg(parts.value("chapter").toInt()).arg(parts.value("verse").toString()));
    if (follow)
        showNow();
    return parts;
}

bool ScriptureController::addToPlan()
{
    using namespace core::data;
    Database *db = m_op.database();
    if (!m_passage || !db)
        return false;
    const ItemView &view = m_item;
    const Translation &t = m_passage->translation;

    QJsonObject metadata{{"subtitle", t.title},           {"copyright", credit()},
                         {"creditFirstSlideOnly", !m_showCopyright},
                         {"abbreviation", t.abbreviation}, {"translation", t.id},
                         {"reference", m_passage->label},  {"referencePosition", m_referencePosition}};
    if (m_secondPassage) {
        const Translation &second = m_secondPassage->translation;
        metadata.insert("secondTranslation", second.id);
        metadata.insert("secondAbbreviation", second.abbreviation);
        metadata.insert("secondCopyright", second.copyright);
    }

    QString presentationId;
    QJsonObject emphasis; // stored slide id -> spans
    const Status stored = db->inTransaction([&]() -> Status {
        auto libraries = Repository<Library>(*db).list();
        if (!libraries.ok())
            return libraries.error();
        QString libraryId;
        if (!libraries.value().empty()) {
            libraryId = libraries.value().front().id;
        } else {
            auto created = Repository<Library>(*db).create({.name = "Main library"});
            if (!created.ok())
                return created.error();
            libraryId = created.value().id;
        }
        auto presentation = Repository<Presentation>(*db).create(
            {.libraryId = libraryId,
             .kind = PresentationKind::Scripture,
             .title = m_secondPassage ? view.title : QStringLiteral("%1 (%2)").arg(m_passage->label, t.abbreviation),
             .metadata = metadata});
        if (!presentation.ok())
            return presentation.error();
        presentationId = presentation.value().id;
        int position = 0;
        for (const SlideView &slide : view.slides) {
            auto group = Repository<Group>(*db).create({.presentationId = presentationId,
                                                        .position = position++,
                                                        .label = slide.group,
                                                        .colour = scriptureColour.name()});
            if (!group.ok())
                return group.error();
            auto stored = Repository<Slide>(*db).create({.groupId = group.value().id});
            if (!stored.ok())
                return stored.error();
            if (!slide.elements.isEmpty()) {
                // Side by side: the columns and footer as placed.
                int z = 0;
                for (const QJsonValue &value : slide.elements) {
                    const QJsonObject e = value.toObject();
                    const QJsonArray f = e.value("frame").toArray();
                    auto element = Repository<Element>(*db).create(
                        {.slideId = stored.value().id,
                         .type = ElementType::Text,
                         .frame = QRectF(f.at(0).toDouble(), f.at(1).toDouble(), f.at(2).toDouble(), f.at(3).toDouble()),
                         .style = e.value("style").toObject(),
                         .zOrder = z++,
                         .content = e.value("text").toString()});
                    if (!element.ok())
                        return element.error();
                }
                continue;
            }
            auto element = Repository<Element>(*db).create({.slideId = stored.value().id,
                                                            .type = ElementType::Text,
                                                            .frame = QRectF(96, 96, 1728, 888),
                                                            .content = slide.text});
            if (!element.ok())
                return element.error();
            if (!slide.emphasis.isEmpty())
                emphasis.insert(stored.value().id, slide.emphasis);
        }
        // Emphasis given in the window goes with it.
        if (!emphasis.isEmpty()) {
            auto p = Repository<Presentation>(*db).get(presentationId);
            if (!p.ok())
                return p.error();
            p.value().metadata.insert(QStringLiteral("emphasis"), emphasis);
            if (auto updated = Repository<Presentation>(*db).update(p.value()); !updated.ok())
                return updated.error();
        }
        return success();
    });
    if (!stored.ok()) {
        qWarning("Scripture not added to the plan: %s", qPrintable(stored.error().message));
        return false;
    }
    if (!m_op.addPresentationToPlan(presentationId))
        return false;
    remember();
    return true;
}

QString ScriptureController::addBible(const QUrl &location)
{
    const QString path = location.isLocalFile() ? location.toLocalFile() : location.toString();
    if (!m_user) {
        m_addSummary = tr("Bibles cannot be added: the user Bible file is not open.");
        emit changed();
        return m_addSummary;
    }
    auto books = readBibleFiles(path);
    if (!books.ok()) {
        m_addSummary = books.error().message;
        emit changed();
        return m_addSummary;
    }

    const QFileInfo info(path);
    // OpenLP CSV (books.csv, verses.csv): named after its folder.
    const bool csv = info.suffix().compare(QLatin1String("csv"), Qt::CaseInsensitive) == 0;
    const QString name = info.isDir() ? info.fileName() : csv ? info.dir().dirName() : info.completeBaseName();
    QString id = name.toLower();
    id.replace(QRegularExpression(QStringLiteral("[^a-z0-9_-]")), QStringLiteral("_"));
    // A copyright page beside the files, if the package has one.
    QString notice;
    QFile page(QDir(info.isDir() ? path : info.path()).filePath(QStringLiteral("copr.htm")));
    if (page.open(QIODevice::ReadOnly)) {
        notice = QString::fromUtf8(page.readAll());
        notice.replace(QRegularExpression(QStringLiteral("<[^>]+>")), QStringLiteral(" "));
        notice = notice.simplified();
    }
    const Translation translation{QStringLiteral("user-") + id,
                                  name.left(12),
                                  name,
                                  QString(),
                                  tr("Added from a file"),
                                  // On the slides: the file's own notice, else nothing.
                                  notice.left(160),
                                  path,
                                  notice};
    if (auto added = m_user->add(translation, books.value()); !added.ok()) {
        m_addSummary = added.error().message;
        emit changed();
        return m_addSummary;
    }
    m_addSummary = tr("Added %1 (%2 books)").arg(name).arg(books.value().size());
    reload();
    return m_addSummary;
}

const SlideView *ScriptureController::emphasisSlide(QString *where) const
{
    int index = -1;
    if (const ItemView *live = m_op.liveScripture(&index)) {
        if (where)
            *where = QStringLiteral("live");
        return &live->slides[std::size_t(index)];
    }
    if (!m_item.slides.empty()) {
        if (where)
            *where = QStringLiteral("preview");
        return &m_item.slides[std::size_t(m_page)];
    }
    return nullptr;
}

QString ScriptureController::emphasisWhere() const
{
    QString where;
    const SlideView *slide = emphasisSlide(&where);
    // Side by side slides are laid out by position: no emphasis.
    return slide && slide->elements.isEmpty() && !slide->text.isEmpty() ? where : QString();
}

QString ScriptureController::emphasisText() const
{
    return emphasisWhere().isEmpty() ? QString() : emphasisSlide()->text;
}

QVariantList ScriptureController::emphasisSpans() const
{
    return emphasisWhere().isEmpty() ? QVariantList() : emphasisSlide()->emphasis.toVariantList();
}

QString ScriptureController::emphasisLabel() const
{
    QString where;
    const SlideView *slide = emphasisSlide(&where);
    if (!slide)
        return tr("Find a passage to emphasise its words.");
    if (!slide->elements.isEmpty())
        return tr("Side by side slides cannot be emphasised.");
    if (where == QLatin1String("live")) {
        int index = -1;
        const ItemView *live = m_op.liveScripture(&index);
        return tr("On the screen: %1, slide %2 of %3").arg(live->title).arg(index + 1).arg(live->slides.size());
    }
    return m_page == 0 ? tr("First slide, before it is shown") : tr("Slide %1, before it is shown").arg(m_page + 1);
}

bool ScriptureController::emphasise(int start, int length, const QString &how, const QString &colour)
{
    QString where;
    const SlideView *slide = emphasisSlide(&where);
    if (!slide || !slide->elements.isEmpty() || slide->text.isEmpty())
        return false;
    const QString text = slide->text;
    const QColor wanted = QColor::fromString(colour);
    if (how == QLatin1String("colour") && !wanted.isValid())
        return false;
    const QJsonArray spans = core::show::applyEmphasis(slide->emphasis, int(text.size()), start, length, how, wanted);

    if (where == QLatin1String("live")) {
        int index = -1;
        const ItemView *live = m_op.liveScripture(&index);
        const QString presentationId = live->presentationId;
        if (!m_op.setSlideEmphasis(presentationId, index, spans))
            return false;
        // The same passage in this window keeps it for showing again.
        if (presentationId == m_item.presentationId && index < int(m_item.slides.size())
            && m_item.slides[std::size_t(index)].text == text)
            m_item.slides[std::size_t(index)].emphasis = spans;
    } else {
        m_item.slides[std::size_t(m_page)].emphasis = spans;
        // Already in the slide grid (Preview): there too.
        m_op.setSlideEmphasis(m_item.presentationId, m_page, spans);
    }
    if (spans.isEmpty())
        m_emphasis.remove(text);
    else
        m_emphasis.insert(text, spans);
    emit changed();
    return true;
}

} // namespace lumen::app
