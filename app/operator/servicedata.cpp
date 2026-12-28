#include "servicedata.h"
#include "medialibrary.h"

#include <cmath>

#include <QUrl>

#include "themes.h"

#include "lumen/core/data/repository.h"
#include "lumen/core/show/emphasis.h"
#include "lumen/core/show/layouts.h"

#include <QRegularExpression>

#include <algorithm>

namespace lumen::app {

using namespace core;
using namespace core::data;

namespace {

QColor blend(const QColor &a, const QColor &b, double amountOfB)
{
    auto lerp = [amountOfB](int x, int y) { return int(x + (y - x) * amountOfB + 0.5); };
    return QColor(lerp(a.red(), b.red()), lerp(a.green(), b.green()), lerp(a.blue(), b.blue()));
}

QString kindLabel(const Presentation &presentation, bool hasTimer)
{
    switch (presentation.kind) {
    case PresentationKind::Song: return QStringLiteral("SONG");
    case PresentationKind::Scripture: return QStringLiteral("BIBLE");
    case PresentationKind::Media: return QStringLiteral("MEDIA");
    case PresentationKind::Slides: break;
    }
    return hasTimer ? QStringLiteral("TIMER") : QStringLiteral("SLIDES");
}

// Group ids in play order: the plan item's arrangement, else the default
// arrangement, else every group in position order.
Result<QStringList> playOrder(Database &db, const QString &presentationId,
                              const QString &arrangementId, const std::vector<Group> &groups)
{
    Repository<Arrangement> arrangements(db);
    if (!arrangementId.isEmpty()) {
        auto chosen = arrangements.get(arrangementId);
        if (chosen.ok())
            return chosen.value().groupIds;
    }
    auto all = arrangements.listChildren(presentationId);
    if (!all.ok())
        return all.error();
    const auto &list = all.value();
    const auto preferred = std::find_if(list.begin(), list.end(),
                                        [](const Arrangement &a) { return a.isDefault; });
    if (preferred != list.end())
        return preferred->groupIds;
    if (!list.empty())
        return list.front().groupIds;

    QStringList order;
    for (const Group &group : groups)
        order << group.id;
    return order;
}

Result<ItemView> loadItem(Database &db, const PlanItem &item)
{
    if (item.presentationId.isEmpty()) {
        ItemView header;
        header.planItemId = item.id;
        header.title = item.headerText;
        header.notes = item.notes;
        header.durationSeconds = item.durationSeconds;
        return header;
    }
    auto view = loadPresentationView(db, item.presentationId, item.arrangementId);
    if (view.ok()) {
        view.value().planItemId = item.id;
        view.value().notes = item.notes;
        view.value().durationSeconds = item.durationSeconds;
    }
    return view;
}

} // namespace

Result<ItemView> loadPresentationView(Database &db, const QString &presentationId,
                                      const QString &arrangementId)
{
    ItemView view;
    view.presentationId = presentationId;
    auto presentation = Repository<Presentation>(db).get(presentationId);
    if (!presentation.ok())
        return presentation.error();
    const Presentation &p = presentation.value();
    const QJsonObject &meta = p.metadata;

    view.title = p.title;
    const QString author = meta.value(QStringLiteral("author")).toString();
    const QString subtitle = meta.value(QStringLiteral("subtitle")).toString();
    view.subtitle = subtitle.isEmpty() ? author : subtitle;
    view.key = meta.value(QStringLiteral("key")).toString();
    view.transpose = meta.value(QStringLiteral("transpose")).toInt();
    view.capo = std::clamp(meta.value(QStringLiteral("capo")).toInt(), 0, 9);
    view.autoAdvance = meta.value(QStringLiteral("autoAdvance")).toInt();
    view.loopStopAt = meta.value(QStringLiteral("loopStopAt")).toString();
    view.loopEnd = meta.value(QStringLiteral("loopEnd")).toString();

    QStringList detail;
    if (!author.isEmpty())
        detail << author;
    if (const QString copyright = meta.value(QStringLiteral("copyright")).toString(); !copyright.isEmpty())
        detail << copyright;
    if (!p.themeId.isEmpty()) {
        if (auto theme = Repository<Theme>(db).get(p.themeId); theme.ok())
            detail << QStringLiteral("Theme: ") + theme.value().name;
    }
    view.detail = detail.join(QStringLiteral(" · "));

    auto groups = Repository<Group>(db).listChildren(p.id);
    if (!groups.ok())
        return groups.error();
    auto order = playOrder(db, p.id, arrangementId, groups.value());
    if (!order.ok())
        return order.error();

    bool hasTimer = false;
    Repository<Slide> slides(db);
    Repository<Element> elements(db);
    for (const QString &groupId : order.value()) {
        const auto group = std::find_if(groups.value().begin(), groups.value().end(),
                                        [&](const Group &g) { return g.id == groupId; });
        if (group == groups.value().end())
            continue;
        const QColor colour = QColor::fromString(group->colour).isValid()
                                  ? QColor::fromString(group->colour)
                                  : defaultGroupColour(group->label);
        view.chips.push_back({groupAbbreviation(group->label), blend(colour, QColor(0x17, 0x1A, 0x20), 0.72),
                              blend(colour, Qt::white, 0.6)});

        auto groupSlides = slides.listChildren(group->id);
        if (!groupSlides.ok())
            return groupSlides.error();
        for (const Slide &slide : groupSlides.value()) {
            auto slideElements = elements.listChildren(slide.id);
            if (!slideElements.ok())
                return slideElements.error();
            QStringList lines;
            SlideView media;
            bool slideTimer = false;
            QString timerName;
            for (const Element &element : slideElements.value()) {
                if (element.type == ElementType::Text && !element.content.isEmpty())
                    lines << element.content;
                if (element.type == ElementType::Timer) {
                    slideTimer = true;
                    timerName = element.content;
                }
                if ((element.type == ElementType::Video || element.type == ElementType::Image)
                    && !element.mediaAssetId.isEmpty() && media.mediaKind.isEmpty()) {
                    if (auto asset = Repository<MediaAsset>(db).get(element.mediaAssetId); asset.ok()) {
                        media.mediaKind = element.type != ElementType::Video          ? QStringLiteral("image")
                                          : MediaLibrary::isAudio(asset.value().filePath) ? QStringLiteral("audio")
                                                                                          : QStringLiteral("video");
                        media.mediaPath = asset.value().filePath;
                        media.thumbnail = asset.value().thumbnailPath;
                    }
                }
            }
            SlideView made{slide.id, group->label, colour, lines.join(u'\n'), {}, 0,
                           media.mediaKind, media.mediaPath, media.thumbnail, slideTimer, timerName, {}};
            // The operator's choice for this video (Play once by default).
            made.notes = slide.notes;
            made.transition = slide.transition;
            made.mediaLoop = p.metadata.value(QStringLiteral("videoLoop")).toBool();
            made.mediaFit = p.metadata.value(QStringLiteral("mediaFit")).toString();
            if (made.mediaKind == QLatin1String("audio") && made.text.isEmpty())
                made.text = QObject::tr("Audio: %1").arg(p.title); // what its card says
            // Chords as written inline (older imports kept only the names).
            if (slide.chords.contains(u'['))
                made.chords = slide.chords;
            made.trimInMs = p.metadata.value(QStringLiteral("trimInMs")).toInteger();
            made.trimOutMs = p.metadata.value(QStringLiteral("trimOutMs")).toInteger();
            made.emphasis = core::show::normalisedEmphasis(
                meta.value(QStringLiteral("emphasis")).toObject().value(slide.id).toArray(), int(made.text.size()));
            // Slides made in the editor; scripture with a second translation
            // side by side.
            if ((p.kind == PresentationKind::Slides || p.kind == PresentationKind::Scripture)
                && isComposed(slideElements.value())) {
                // Drawn from its elements, not as text, picture or countdown.
                made.elements = composedElements(db, slideElements.value());
                made.mediaKind.clear();
                made.mediaPath.clear();
                made.hasTimer = false;
            }
            // A countdown slide (not one made in the editor) makes the item
            // a TIMER in the plan.
            hasTimer = hasTimer || made.hasTimer;
            view.slides.push_back(std::move(made));
        }
    }
    view.kind = kindLabel(p, hasTimer);

    // Footers: songs credit the song; scripture names the passage and the
    // translation's copyright line.
    if (p.kind == PresentationKind::Song) {
        const QString credit = songCredit(p.title, meta);
        // "firstLast" (songs typed in the song words dialog): on the first
        // and last slide as played only.
        const bool firstLast = meta.value(QStringLiteral("creditSlides")).toString() == QLatin1String("firstLast");
        for (std::size_t i = 0; i < view.slides.size(); ++i)
            if (!firstLast || i == 0 || i + 1 == view.slides.size())
                view.slides[i].footer = credit;
    } else if (p.kind == PresentationKind::Scripture) {
        static const QRegularExpression part(QStringLiteral(R"(\s*\(\d+/\d+\)$)"));
        const QString abbreviation = meta.value(QStringLiteral("abbreviation")).toString();
        const QString copyright = meta.value(QStringLiteral("copyright")).toString();
        // Copyright line hidden when it was added: the required credit on
        // the first slide only.
        const bool firstOnly = meta.value(QStringLiteral("creditFirstSlideOnly")).toBool();
        for (SlideView &slide : view.slides) {
            QString reference = slide.group;
            reference.remove(part);
            slide.footer = abbreviation.isEmpty() ? reference : QStringLiteral("%1 (%2)").arg(reference, abbreviation);
            if (!copyright.isEmpty() && (!firstOnly || &slide == &view.slides.front()))
                slide.footer += QStringLiteral(" · ") + copyright;
        }
    }

    // A song paired with the same song in another language: each slide
    // shows both (the matching section's slide, by label, else by place).
    const QString pairId = meta.value(QStringLiteral("secondLanguage")).toString();
    std::vector<std::pair<QString, QStringList>> pairGroups; // label -> slide texts
    if (p.kind == PresentationKind::Song && !pairId.isEmpty() && pairId != presentationId) {
        if (auto groups = Repository<Group>(db).listChildren(pairId); groups.ok()) {
            for (const Group &g : groups.value()) {
                QStringList texts;
                if (auto slides = Repository<Slide>(db).listChildren(g.id); slides.ok())
                    for (const Slide &s : slides.value())
                        if (auto elements = Repository<Element>(db).listChildren(s.id); elements.ok()) {
                            QStringList lines;
                            for (const Element &e : elements.value())
                                if (e.type == ElementType::Text)
                                    lines << e.content;
                            texts << lines.join(u'\n');
                        }
                pairGroups.push_back({g.label, texts});
            }
        }
    }

    if (const auto theme = themeFor(db, p)) {
        // Scripture keeps the reference where it was put.
        const QString position = meta.value(QStringLiteral("referencePosition")).toString();
        const core::show::TextStyle style =
            p.kind == PresentationKind::Scripture ? scriptureStyle(theme->style, position)
            : p.kind == PresentationKind::Song    ? withOwnStyle(theme->style, meta.value(QStringLiteral("style")).toObject())
                                                  : theme->style;
        applyTheme(view, style, theme->background);
        if (!pairGroups.empty()) {
            // Group order of this song, for matching by place.
            QStringList ownOrder;
            if (auto groups = Repository<Group>(db).listChildren(presentationId); groups.ok())
                for (const Group &g : groups.value())
                    ownOrder << g.label;
            QString lastGroup;
            int index = 0;
            for (SlideView &slide : view.slides) {
                index = slide.group == lastGroup ? index + 1 : 0;
                lastGroup = slide.group;
                const QStringList *texts = nullptr;
                for (const auto &[label, list] : pairGroups)
                    if (label.compare(slide.group, Qt::CaseInsensitive) == 0)
                        texts = &list;
                if (!texts) {
                    const qsizetype place = ownOrder.indexOf(slide.group);
                    if (place >= 0 && place < qsizetype(pairGroups.size()))
                        texts = &pairGroups[std::size_t(place)].second;
                }
                const QString second = texts && index < texts->size() ? texts->at(index) : QString();
                if (!slide.mediaKind.isEmpty() || !slide.elements.isEmpty())
                    continue;
                slide.elements = twoLanguageElements(style, slide.text, second, slide.footer);
                slide.secondLanguage = second;
            }
        }
        // Side by side scripture, in the current layout (also when stored
        // in an older one) and this theme.
        if (p.kind == PresentationKind::Scripture) {
            for (SlideView &slide : view.slides) {
                if (!slide.elements.isEmpty())
                    relayoutSideBySide(slide, style, meta);
            }
        }
    }
    // Text made bigger or smaller for this item (per cent): smaller scales
    // the fitted size down; bigger lets it grow, still fitting the screen.
    view.textScale = std::clamp(meta.value(QStringLiteral("textScale")).toInt(100), 50, 200);
    view.music = meta.value(QStringLiteral("music")).toString();
    if (view.textScale != 100 && view.style) {
        core::show::TextStyle bigger = *view.style;
        bigger.maxSize = std::max(8, view.style->maxSize * view.textScale / 100);
        bigger.minSize = std::min(bigger.maxSize, std::max(8, view.style->minSize * view.textScale / 100));
        for (SlideView &slide : view.slides) {
            if (!slide.elements.isEmpty() || slide.fontSize <= 0)
                continue;
            slide.fontSize = view.textScale < 100 ? std::max(8, slide.fontSize * view.textScale / 100)
                                                  : core::show::fitText(slide.text, bigger, !slide.footer.isEmpty()).pixelSize;
        }
    }
    // Its own background (a picture or video dragged onto it), over the theme's.
    if (const QJsonObject own = meta.value(QStringLiteral("background")).toObject(); !own.isEmpty()) {
        view.background = own;
        view.ownBackground = true;
    }
    return view;
}

core::show::TextStyle withOwnStyle(core::show::TextStyle style, const QJsonObject &own)
{
    if (own.isEmpty())
        return style;
    if (own.contains(QStringLiteral("font")))
        style.font = own.value(QStringLiteral("font")).toString(style.font);
    if (own.contains(QStringLiteral("weight")))
        style.weight = std::clamp(own.value(QStringLiteral("weight")).toInt(style.weight), 100, 900);
    if (own.contains(QStringLiteral("italic")))
        style.italic = own.value(QStringLiteral("italic")).toBool();
    if (own.contains(QStringLiteral("align")))
        style.align = own.value(QStringLiteral("align")).toString(style.align);
    if (own.contains(QStringLiteral("maxSize"))) {
        style.maxSize = std::clamp(own.value(QStringLiteral("maxSize")).toInt(style.maxSize), 24, 200);
        style.minSize = std::min(style.minSize, style.maxSize);
    }
    return style;
}

QString songCredit(const QString &title, const QJsonObject &metadata)
{
    QStringList credit{title};
    for (const char *field : {"author", "copyright"}) {
        const QString value = metadata.value(QLatin1String(field)).toString();
        if (!value.isEmpty())
            credit << value;
    }
    return credit.join(QStringLiteral(" · "));
}

void applyTheme(ItemView &item, const core::show::TextStyle &style, const QJsonObject &background)
{
    item.style = style;
    item.background = background;
    for (SlideView &slide : item.slides)
        slide.fontSize = core::show::fitText(slide.text, style, !slide.footer.isEmpty()).pixelSize;
}

core::show::TextStyle scriptureStyle(core::show::TextStyle style, const QString &position)
{
    // Long reading text: never tiny (longer passages take more slides).
    style.scripture = true;
    style.minSize = qMin(qMax(style.minSize, 40), style.maxSize);
    // The reference readable from the back too: at least 36 px (1080p), less
    // only for a theme whose words are small.
    style.footerSize = qMax(style.footerSize, qMin(36, style.maxSize * 3 / 4));
    if (position == QLatin1String("above")) {
        style.footerPosition = QStringLiteral("above");
    } else if (position == QLatin1String("lowerThird")) {
        style.footerPosition = QStringLiteral("below");
        style.safeArea = QRectF(0.05, 0.62, 0.9, 0.33);
        style.valign = QStringLiteral("bottom");
        style.maxSize = qMin(style.maxSize, 52);
        style.minSize = qMin(style.minSize, 32);
        style.footerSize = qMin(style.footerSize, 30);
    } else if (position == QLatin1String("below")) {
        style.footerPosition = QStringLiteral("below");
    }
    // The reference sits directly under (or over) the verse, never down at
    // the bottom of the screen, whatever the theme (the user's request).
    style.footerFollowsText = true;
    return style;
}

QJsonArray sideBySideElements(const core::show::TextStyle &style, const QString &left, const QString &leftReference,
                              const QString &leftCredit, const QString &right, const QString &rightReference,
                              const QString &rightCredit)
{
    // Laid out by core (layouts.h), so the render process can lay it out
    // again for an output that is not 16:9.
    return core::show::sideBySideLayout(style, left, leftReference, leftCredit, right, rightReference, rightCredit);
}

QJsonArray twoLanguageElements(const core::show::TextStyle &style, const QString &first, const QString &second,
                               const QString &footer)
{
    return core::show::twoLanguageLayout(style, first, second, footer);
}

bool relayoutSideBySide(SlideView &slide, const core::show::TextStyle &style, const QJsonObject &metadata)
{
    const QJsonArray &e = slide.elements;
    if (e.size() < 3 || metadata.value(QStringLiteral("secondTranslation")).toString().isEmpty())
        return false;
    for (const QJsonValue &v : e) {
        if (v.toObject().value("type").toString() != QLatin1String("text"))
            return false;
    }
    const auto text = [&](int i) { return e.at(i).toObject().value("text").toString(); };
    QString leftReference, rightReference, leftCredit, rightCredit;
    QStringList credits;
    if (e.size() == 3) {
        // The first layout: one footer, "John 3:16 (KJV · Yorùbá) · credit · credit".
        static const QRegularExpression footer(QStringLiteral(R"(^(.*) \((.+) · (.+?)\)(?: · (.*))?$)"));
        const auto m = footer.match(text(2));
        if (!m.hasMatch())
            return false;
        leftReference = QStringLiteral("%1 (%2)").arg(m.captured(1), m.captured(2));
        rightReference = QStringLiteral("%1 (%2)").arg(m.captured(1), m.captured(3));
        credits = m.captured(4).split(QStringLiteral(" · "), Qt::SkipEmptyParts);
    } else {
        leftReference = text(2);
        rightReference = text(3);
        for (int i = 4; i < e.size(); ++i) {
            const QJsonObject element = e.at(i).toObject();
            if (element.contains("column")) { // this layout: a credit per column
                (element.value("column").toInt() == 0 ? leftCredit : rightCredit) = element.value("text").toString();
            } else {
                credits << element.value("text").toString().split(QStringLiteral(" · "), Qt::SkipEmptyParts);
            }
        }
    }
    // One shared credit line: each part to the translation it names.
    const QString second = metadata.value(QStringLiteral("secondAbbreviation")).toString();
    const QString secondCopyright = metadata.value(QStringLiteral("secondCopyright")).toString();
    for (const QString &credit : credits) {
        const bool right = credits.size() == 2 ? &credit == &credits.back()
                                               : (!second.isEmpty() && credit.contains(second)) || credit == secondCopyright
                                                     || secondCopyright.startsWith(credit.section(u'.', 0, 0));
        (right ? rightCredit : leftCredit) = credit;
    }
    slide.elements = sideBySideElements(style, text(0), leftReference, leftCredit, text(1), rightReference, rightCredit);
    return true;
}

QColor defaultGroupColour(const QString &label)
{
    const QString l = label.toLower();
    if (l.startsWith(QLatin1String("verse")))
        return QColor(0x5B, 0x8D, 0xEF);
    if (l.startsWith(QLatin1String("pre")))
        return QColor(0xE8, 0x83, 0x3A);
    if (l.startsWith(QLatin1String("chorus")))
        return QColor(0xE5, 0x48, 0x4D);
    if (l.startsWith(QLatin1String("bridge")))
        return QColor(0xA7, 0x79, 0xE9);
    if (l.startsWith(QLatin1String("tag")) || l.startsWith(QLatin1String("ending")))
        return QColor(0xC9, 0xCE, 0xD6);
    return QColor(0x8A, 0x93, 0xA3);
}

QString groupAbbreviation(const QString &label)
{
    const QString l = label.trimmed();
    const QString lower = l.toLower();
    const QString number = l.section(u' ', -1);
    const bool numbered = l.contains(u' ') && !number.isEmpty() && number.at(0).isDigit();
    if (lower.startsWith(QLatin1String("verse")))
        return QStringLiteral("V") + (numbered ? number : QString());
    if (lower.startsWith(QLatin1String("pre")))
        return QStringLiteral("PC");
    if (lower.startsWith(QLatin1String("chorus")))
        return QStringLiteral("C") + (numbered ? number : QString());
    if (lower.startsWith(QLatin1String("bridge")))
        return QStringLiteral("B");
    if (lower.startsWith(QLatin1String("ending")))
        return QStringLiteral("E");
    return l;
}

QString elementTypeName(ElementType type)
{
    switch (type) {
    case ElementType::Text: return QStringLiteral("text");
    case ElementType::Image: return QStringLiteral("image");
    case ElementType::Video: return QStringLiteral("video");
    case ElementType::Shape: return QStringLiteral("shape");
    case ElementType::Timer: return QStringLiteral("timer");
    case ElementType::Clock: return QStringLiteral("clock");
    }
    return {};
}

bool isComposed(const std::vector<Element> &elements)
{
    return std::any_of(elements.begin(), elements.end(), [](const Element &e) { return !e.style.isEmpty(); });
}

QJsonArray composedElements(Database &db, const std::vector<Element> &elements)
{
    std::vector<Element> ordered = elements;
    std::stable_sort(ordered.begin(), ordered.end(), [](const Element &a, const Element &b) { return a.zOrder < b.zOrder; });
    QJsonArray out;
    for (const Element &e : ordered) {
        QJsonObject json{{"type", elementTypeName(e.type)},
                         {"frame", QJsonArray{e.frame.x(), e.frame.y(), e.frame.width(), e.frame.height()}},
                         {"style", e.style}};
        if (e.type == ElementType::Text)
            json.insert("text", e.content);
        if (e.type == ElementType::Timer)
            json.insert("timerName", e.content);
        if ((e.type == ElementType::Image || e.type == ElementType::Video) && !e.mediaAssetId.isEmpty()) {
            if (auto asset = Repository<MediaAsset>(db).get(e.mediaAssetId); asset.ok())
                json.insert(e.type == ElementType::Image ? "image" : "video", QUrl::fromLocalFile(asset.value().filePath).toString());
        }
        out.append(json);
    }
    return out;
}

Result<PlanView> loadPlan(Database &db, const QString &planId)
{
    auto plan = Repository<Plan>(db).get(planId);
    if (!plan.ok())
        return plan.error();
    auto items = Repository<PlanItem>(db).listChildren(planId);
    if (!items.ok())
        return items.error();

    PlanView view{plan.value().id, plan.value().name, plan.value().date, {}};
    for (const PlanItem &item : items.value()) {
        auto loaded = loadItem(db, item);
        if (!loaded.ok())
            return loaded.error();
        view.items.push_back(std::move(loaded).value());
    }
    return view;
}

Result<std::optional<PlanView>> loadLatestPlan(Database &db)
{
    auto plans = Repository<Plan>(db).list(); // by date, then name
    if (!plans.ok())
        return plans.error();
    if (plans.value().empty())
        return std::optional<PlanView>();
    auto plan = loadPlan(db, plans.value().back().id);
    if (!plan.ok())
        return plan.error();
    return std::optional<PlanView>(std::move(plan).value());
}

Result<std::vector<SongRow>> loadSongs(Database &db)
{
    auto presentations = Repository<Presentation>(db).list(); // by title
    if (!presentations.ok())
        return presentations.error();
    std::vector<SongRow> rows;
    for (const Presentation &p : presentations.value()) {
        if (p.kind != PresentationKind::Song)
            continue;
        rows.push_back({p.title, p.metadata.value(QStringLiteral("author")).toString(),
                        p.metadata.value(QStringLiteral("copyright")).toString(),
                        p.metadata.value(QStringLiteral("key")).toString(), p.id});
    }
    return rows;
}

} // namespace lumen::app
