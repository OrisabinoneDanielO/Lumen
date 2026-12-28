#include "themes.h"

#include "lumen/core/data/repository.h"

#include <QSettings>
#include <QUrl>
#include <algorithm>

namespace lumen::app {

using namespace core;
using namespace core::data;
using core::show::TextStyle;

namespace {

const QString bodyTemplate = QStringLiteral("{body}");

// The theme's body-text template element, if it has one.
std::optional<Element> bodyElement(Database &db, const QString &themeId)
{
    auto elements = Repository<Element>(db).listChildren(themeId);
    if (!elements.ok())
        return std::nullopt;
    for (const Element &element : elements.value()) {
        if (element.type == ElementType::Text && element.content == bodyTemplate)
            return element;
    }
    return std::nullopt;
}

ThemeView viewOf(Database &db, const Theme &theme)
{
    ThemeView view{theme.id, theme.name, theme.appliesTo, theme.isDefault, theme.background, {}};
    if (const auto body = bodyElement(db, theme.id))
        view.style = TextStyle::fromJson(body->style);
    else
        view.style = builtInTheme(theme.appliesTo).style;
    if (theme.safeArea.width() > 0.1 && theme.safeArea.height() > 0.1)
        view.style.safeArea = theme.safeArea;
    return view;
}

ThemeTarget targetFor(PresentationKind kind)
{
    switch (kind) {
    case PresentationKind::Scripture: return ThemeTarget::Scripture;
    case PresentationKind::Song:
    case PresentationKind::Slides:
    case PresentationKind::Media: break;
    }
    return ThemeTarget::Song;
}

} // namespace

ThemeView builtInTheme(ThemeTarget target)
{
    ThemeView view;
    view.appliesTo = target;
    TextStyle &s = view.style;
    switch (target) {
    case ThemeTarget::Scripture:
        view.name = QStringLiteral("Scripture");
        view.background = {}; // none: black, or the background already on screen
        // As the mockups draw it: semibold sans, centred, the reference in a
        // quiet light grey under the words (the default font and weight).
        s.maxSize = 64;
        s.minSize = 36;
        s.lineHeight = 1.3;
        s.footerSize = 30;
        s.footerColour = QColor(0xC9, 0xCE, 0xD6);
        s.footerFollowsText = true; // the reference just under the words
        break;
    case ThemeTarget::LowerThird:
        view.name = QStringLiteral("Lower third");
        view.background = {};
        s.maxSize = 48;
        s.minSize = 28;
        s.align = QStringLiteral("left");
        s.valign = QStringLiteral("bottom");
        s.outline = 2;
        s.safeArea = QRectF(0.05, 0.68, 0.9, 0.27);
        s.footerPosition = QStringLiteral("none");
        break;
    default:
        view.name = QStringLiteral("Lyrics, centred");
        view.background = {}; // none: black, or the background already on screen
        s.footerSize = 24;
        s.footerColour = QColor(0xC9, 0xCE, 0xD6);
        break;
    }
    return view;
}

bool applyLook(TextStyle &style, const QString &look)
{
    TextStyle s = style;
    const TextStyle defaults;
    s.outline = 0;
    s.outlineColour = defaults.outlineColour;
    s.outlineOpacity = defaults.outlineOpacity;
    s.shadow = true;
    s.shadowDistance = defaults.shadowDistance;
    s.shadowBlur = defaults.shadowBlur;
    s.shadowOpacity = defaults.shadowOpacity;
    s.shadowAngle = defaults.shadowAngle;
    s.readable = defaults.readable;
    s.lineBox = false;
    s.lineBoxColour = defaults.lineBoxColour;
    s.lineBoxOpacity = defaults.lineBoxOpacity;
    s.backdropDim = 0.0;
    s.backdropBlur = false;
    const auto softShadow = [&s] {
        s.shadowDistance = 0.0;
        s.shadowBlur = 20.0;
        s.shadowOpacity = 0.35;
    };
    if (look == QLatin1String("easyworship")) {
        s.outline = 4;
        s.shadowBlur = 2.0;
        s.shadowOpacity = 0.8;
    } else if (look == QLatin1String("softShadow")) {
        softShadow();
        s.readable = QStringLiteral("off"); // a shadow only: Help would add an outline
    } else if (look == QLatin1String("box")) {
        s.lineBox = true;
        s.shadow = false;
    } else if (look == QLatin1String("dim")) {
        s.backdropDim = 0.45;
        s.outline = 2;
        softShadow();
    } else if (look == QLatin1String("blur")) {
        s.backdropBlur = true;
        s.backdropDim = 0.25;
        s.outline = 2;
        softShadow();
    } else if (look == QLatin1String("off")) {
        s.shadow = false;
        s.readable = QStringLiteral("off");
    } else {
        return false;
    }
    style = s;
    return true;
}

void copyLook(const TextStyle &from, TextStyle &to)
{
    to.outline = from.outline;
    to.outlineColour = from.outlineColour;
    to.outlineOpacity = from.outlineOpacity;
    to.shadow = from.shadow;
    to.shadowDistance = from.shadowDistance;
    to.shadowBlur = from.shadowBlur;
    to.shadowOpacity = from.shadowOpacity;
    to.shadowAngle = from.shadowAngle;
    to.readable = from.readable;
    to.lineBox = from.lineBox;
    to.lineBoxColour = from.lineBoxColour;
    to.lineBoxOpacity = from.lineBoxOpacity;
    to.backdropDim = from.backdropDim;
    to.backdropBlur = from.backdropBlur;
}

QString lookOf(const TextStyle &style)
{
    for (const char *name : {"easyworship", "softShadow", "box", "dim", "blur", "off"}) {
        TextStyle s = style;
        if (applyLook(s, QLatin1String(name)) && s == style)
            return QLatin1String(name);
    }
    return {};
}

ThemeView newLibraryTheme(ThemeTarget target)
{
    ThemeView view = builtInTheme(target);
    if (target == ThemeTarget::Song || target == ThemeTarget::Scripture)
        applyLook(view.style, QStringLiteral("easyworship"));
    return view;
}

Status ensureDefaultThemes(Database &db)
{
    return db.inTransaction([&]() -> Status {
        auto themes = Repository<Theme>(db).list();
        if (!themes.ok())
            return themes.error();
        // Once: the built-in themes used to sit on navy (songs) or slate
        // (scripture); their default is now no background (black).
        QSettings settings;
        if (!settings.value(QStringLiteral("themes/noDefaultBackground")).toBool()) {
            for (Theme theme : themes.value()) {
                const QString colour = theme.background.value(QStringLiteral("colour")).toString().toUpper();
                const bool oldDefault = (theme.appliesTo == ThemeTarget::Song && colour == QLatin1String("#14213D"))
                                        || (theme.appliesTo == ThemeTarget::Scripture && colour == QLatin1String("#1B1F2B"));
                if (!oldDefault || theme.background.size() != 1)
                    continue;
                theme.background = {};
                if (auto updated = Repository<Theme>(db).update(theme); !updated.ok())
                    return updated;
            }
            settings.setValue(QStringLiteral("themes/noDefaultBackground"), true);
            themes = Repository<Theme>(db).list();
            if (!themes.ok())
                return themes.error();
        }
        // Once: a scripture theme still in the old built-in look (serif, left,
        // gold reference) takes the new one; any theme someone changed stays.
        // (Version 2: the reference now follows the words; a theme already in
        // the first sans look moves on too.)
        if (!settings.value(QStringLiteral("themes/scriptureSans2")).toBool()) {
            TextStyle sans = builtInTheme(ThemeTarget::Scripture).style;
            sans.footerFollowsText = false;
            TextStyle old = sans;
            old.font = QStringLiteral("Noto Serif");
            old.weight = 400;
            old.align = QStringLiteral("left");
            old.footerColour = QColor(0xF2, 0xC3, 0x8B);
            for (const Theme &theme : themes.value()) {
                if (theme.appliesTo != ThemeTarget::Scripture)
                    continue;
                auto body = bodyElement(db, theme.id);
                if (!body)
                    continue;
                const TextStyle current = TextStyle::fromJson(body->style);
                if (current != old && current != sans)
                    continue;
                ThemeView view = viewOf(db, theme);
                view.style = builtInTheme(ThemeTarget::Scripture).style;
                if (auto saved = saveTheme(db, view); !saved.ok())
                    return saved.error();
            }
            settings.setValue(QStringLiteral("themes/scriptureSans2"), true);
            themes = Repository<Theme>(db).list();
            if (!themes.ok())
                return themes.error();
        }
        for (const ThemeTarget target : {ThemeTarget::Song, ThemeTarget::Scripture, ThemeTarget::LowerThird}) {
            const auto &list = themes.value();
            auto chosen = std::find_if(list.begin(), list.end(), [&](const Theme &t) {
                return t.appliesTo == target && t.isDefault;
            });
            if (chosen == list.end()) {
                chosen = std::find_if(list.begin(), list.end(),
                                      [&](const Theme &t) { return t.appliesTo == target; });
            }
            // No theme of this kind yet (a new library): the newer look. An
            // existing theme keeps its own.
            ThemeView view = chosen == list.end() ? newLibraryTheme(target) : builtInTheme(target);
            view.isDefault = true;
            if (chosen != list.end()) {
                // Adopt the existing theme; give it what it lacks.
                if (chosen->isDefault && bodyElement(db, chosen->id))
                    continue;
                view.id = chosen->id;
                view.name = chosen->name;
                if (!chosen->background.isEmpty())
                    view.background = chosen->background;
                if (const auto body = bodyElement(db, chosen->id))
                    view.style = TextStyle::fromJson(body->style);
            }
            if (auto saved = saveTheme(db, view); !saved.ok())
                return saved.error();
        }
        return success();
    });
}

Status ensureStreamTheme(Database &db)
{
    auto themes = Repository<Theme>(db).list();
    if (!themes.ok())
        return themes.error();
    for (const Theme &theme : themes.value()) {
        if (theme.appliesTo == ThemeTarget::LowerThird && theme.name == streamThemeName)
            return success();
    }
    ThemeView view = builtInTheme(ThemeTarget::LowerThird);
    view.name = streamThemeName;
    view.isDefault = false;
    view.style.align = QStringLiteral("center");
    view.style.valign = QStringLiteral("middle");
    view.style.maxSize = 44;
    view.style.minSize = 28;
    view.style.lineHeight = 1.2;
    view.style.safeArea = QRectF(0.05, 0.75, 0.9, 0.2);
    if (auto saved = saveTheme(db, view); !saved.ok())
        return saved.error();
    return success();
}

Result<int> addSampleThemes(Database &db)
{
    auto themes = Repository<Theme>(db).list();
    if (!themes.ok())
        return themes.error();
    const auto has = [&](const QString &name) {
        return std::any_of(themes.value().begin(), themes.value().end(),
                           [&](const Theme &t) { return t.name == name; });
    };
    int added = 0;
    const auto add = [&](const QString &name, auto change) -> Status {
        if (has(name))
            return success();
        ThemeView view = builtInTheme(ThemeTarget::Song);
        view.name = name;
        view.isDefault = false;
        change(view.style);
        if (auto saved = saveTheme(db, view); !saved.ok())
            return saved.error();
        ++added;
        return success();
    };
    if (auto s = add(QStringLiteral("Large print"), [](TextStyle &st) { st.maxSize = 96; st.weight = 700; }); !s.ok())
        return s.error();
    if (auto s = add(QStringLiteral("Serif song"), [](TextStyle &st) { st.font = QStringLiteral("Noto Serif"); st.weight = 400; });
        !s.ok())
        return s.error();
    if (auto s = add(QStringLiteral("Two languages"), [](TextStyle &st) {
            st.secondUppercase = true;
            st.secondLineHeight = 1.1;
        });
        !s.ok())
        return s.error();
    return added;
}

Result<std::vector<ThemeView>> listThemes(Database &db)
{
    auto themes = Repository<Theme>(db).list();
    if (!themes.ok())
        return themes.error();
    std::vector<ThemeView> views;
    for (const Theme &theme : themes.value())
        views.push_back(viewOf(db, theme));
    return views;
}

Result<ThemeView> loadTheme(Database &db, const QString &id)
{
    auto theme = Repository<Theme>(db).get(id);
    if (!theme.ok())
        return theme.error();
    return viewOf(db, theme.value());
}

std::optional<ThemeView> defaultTheme(Database &db, ThemeTarget target)
{
    auto themes = Repository<Theme>(db).list();
    if (!themes.ok())
        return std::nullopt;
    for (const Theme &theme : themes.value()) {
        if (theme.appliesTo == target && theme.isDefault)
            return viewOf(db, theme);
    }
    return std::nullopt;
}

std::optional<ThemeView> themeFor(Database &db, const Presentation &presentation)
{
    if (!presentation.themeId.isEmpty()) {
        if (auto own = loadTheme(db, presentation.themeId); own.ok())
            return own.value();
    }
    return defaultTheme(db, targetFor(presentation.kind));
}

Result<ThemeView> saveTheme(Database &db, ThemeView view)
{
    Status status = db.inTransaction([&]() -> Status {
        Repository<Theme> themes(db);
        if (view.isDefault) {
            // Only one default per kind.
            auto all = themes.list();
            if (!all.ok())
                return all.error();
            for (Theme other : all.value()) {
                if (other.id != view.id && other.appliesTo == view.appliesTo && other.isDefault) {
                    other.isDefault = false;
                    if (auto s = themes.update(other); !s.ok())
                        return s;
                }
            }
        }
        const Theme theme{view.id, view.name, view.appliesTo, view.background, view.style.safeArea, view.isDefault};
        if (view.id.isEmpty()) {
            auto created = themes.create(theme);
            if (!created.ok())
                return created.error();
            view.id = created.value().id;
        } else if (auto s = themes.update(theme); !s.ok()) {
            return s;
        }

        Repository<Element> elements(db);
        auto body = bodyElement(db, view.id);
        if (body) {
            body->style = view.style.toJson();
            return elements.update(*body);
        }
        auto created = elements.create({.themeId = view.id,
                                        .type = ElementType::Text,
                                        .frame = QRectF(0, 0, 1920, 1080),
                                        .style = view.style.toJson(),
                                        .content = bodyTemplate});
        if (!created.ok())
            return created.error();
        return success();
    });
    if (!status.ok())
        return status.error();
    return view;
}

namespace {

bool hasDefault(ThemeTarget target)
{
    return target == ThemeTarget::Song || target == ThemeTarget::Scripture || target == ThemeTarget::LowerThird;
}

} // namespace

bool canDeleteTheme(Database &db, const QString &id)
{
    auto theme = Repository<Theme>(db).get(id);
    if (!theme.ok())
        return false;
    if (!hasDefault(theme.value().appliesTo))
        return true;
    auto all = Repository<Theme>(db).list();
    if (!all.ok())
        return false;
    return std::any_of(all.value().begin(), all.value().end(), [&](const Theme &other) {
        return other.id != id && other.appliesTo == theme.value().appliesTo;
    });
}

Status deleteTheme(Database &db, const QString &id)
{
    return db.inTransaction([&]() -> Status {
        Repository<Theme> themes(db);
        auto theme = themes.get(id);
        if (!theme.ok())
            return theme.error();
        if (!canDeleteTheme(db, id))
            return Error{Error::Code::Invalid, QStringLiteral("The only theme for its kind cannot be deleted.")};
        if (theme.value().isDefault) {
            // Another theme of the same kind becomes the default first.
            auto all = themes.list();
            if (!all.ok())
                return all.error();
            Theme next;
            for (const Theme &other : all.value()) {
                if (other.id != id && other.appliesTo == theme.value().appliesTo) {
                    next = other;
                    break;
                }
            }
            Theme old = theme.value();
            old.isDefault = false;
            if (auto s = themes.update(old); !s.ok())
                return s;
            if (!next.id.isEmpty()) {
                next.isDefault = true;
                if (auto s = themes.update(next); !s.ok())
                    return s;
            }
        }
        // Its template elements go with it; presentations lose the link
        // (ON DELETE CASCADE / SET NULL).
        return themes.remove(id);
    });
}

QJsonObject backgroundOfMedia(const QVariantMap &media)
{
    const QString kind = media.value(QStringLiteral("kind")).toString();
    if (media.isEmpty() || (kind != QLatin1String("video") && kind != QLatin1String("image")))
        return {};
    QJsonObject background{{kind, media.value(QStringLiteral("path")).toString()}};
    if (kind == QLatin1String("video"))
        background.insert(QStringLiteral("poster"), media.value(QStringLiteral("thumbnail")).toUrl().toLocalFile());
    return background;
}

std::optional<show::Content> backgroundContent(const QJsonObject &background)
{
    const QColor colour = QColor::fromString(background.value("colour").toString());
    if (colour.isValid())
        return show::Content::fill(colour);
    const QString image = background.value("image").toString();
    if (!image.isEmpty())
        return show::Content::image(image);
    // A song's own motion background: looping, silent.
    const QString video = background.value("video").toString();
    if (!video.isEmpty())
        return show::Content::video(video, true, 0.0, background.value("poster").toString());
    return std::nullopt;
}

QJsonObject styleWithSize(const TextStyle &style, int pixelSize)
{
    QJsonObject json = style.toJson();
    json.insert(QStringLiteral("size"), pixelSize);
    return json;
}

} // namespace lumen::app
