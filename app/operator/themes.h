#pragma once

// Themes as the operator UI uses them. A theme (data model) is a background,
// a safe area and element templates; its body-text template holds the
// TextStyle. Each kind of item has a default theme.

#include "lumen/core/data/database.h"
#include "lumen/core/data/entities.h"
#include "lumen/core/result.h"
#include "lumen/core/show/scene.h"
#include "lumen/core/show/textstyle.h"

#include <QJsonObject>
#include <QVariantMap>

#include <optional>
#include <vector>

namespace lumen::app {

struct ThemeView
{
    QString id;
    QString name;
    core::data::ThemeTarget appliesTo = core::data::ThemeTarget::Song;
    bool isDefault = false;
    QJsonObject background; // {"colour": "#RRGGBB"}, {"image": path} or {} (none)
    core::show::TextStyle style;
};

// The built-in look for each kind: songs centred with no background (black), scripture left
// aligned in a serif face with a gold reference footer, lower thirds at the
// bottom over the picture.
ThemeView builtInTheme(core::data::ThemeTarget target);

// Ready-made looks for words over pictures and video (the theme editor's
// buttons): "easyworship", "softShadow", "box", "dim", "blur" or "off". Each
// sets every outline, shadow, box, dim and blur setting, and nothing else.
// False for any other name.
bool applyLook(core::show::TextStyle &style, const QString &look);
// Copies those settings (all of them, and nothing else) from one style to
// another.
void copyLook(const core::show::TextStyle &from, core::show::TextStyle &to);
// The look a style has exactly, or empty.
QString lookOf(const core::show::TextStyle &style);
// The default theme a new library starts with: the built-in one, with the
// "easyworship" look for songs and scripture.
ThemeView newLibraryTheme(core::data::ThemeTarget target);

// Makes sure songs, scripture and lower thirds each have a default theme,
// adopting an existing theme of that kind if there is one.
core::Status ensureDefaultThemes(core::data::Database &db);

// The stream's lyrics lower third look (2026-12-14): a lower third theme named
// "Stream lower third" (smaller, centred words with an outline), made once if
// the library has none by that name. Not a default; the Stream popover picks it.
inline const QString streamThemeName = QStringLiteral("Stream lower third");
core::Status ensureStreamTheme(core::data::Database &db);

// The sample themes offered on the first-start Extras page: a few extra looks
// (large print, a serif song, a two-language song) made once, by name; none is a
// default. Returns how many were added (0 when they are already there).
core::Result<int> addSampleThemes(core::data::Database &db);

core::Result<std::vector<ThemeView>> listThemes(core::data::Database &db);
core::Result<ThemeView> loadTheme(core::data::Database &db, const QString &id);

// The presentation's own theme, else the default for its kind (slides and
// media use the song default). Nothing if no theme applies.
std::optional<ThemeView> themeFor(core::data::Database &db, const core::data::Presentation &presentation);
std::optional<ThemeView> defaultTheme(core::data::Database &db, core::data::ThemeTarget target);

// Saves name, background, safe area and style; creates the theme if it has no
// id yet. Making it the default unsets the previous default for its kind.
core::Result<ThemeView> saveTheme(core::data::Database &db, ThemeView theme);

// Deletes a theme. The default theme of a kind passes its place to another
// theme of that kind; the only theme of a kind with a default (songs,
// scripture, lower thirds) cannot be deleted. Songs and items that used the
// theme fall back to their kind's default (the database clears their link).
core::Status deleteTheme(core::data::Database &db, const QString &id);
bool canDeleteTheme(core::data::Database &db, const QString &id);

// A theme or item background from a media library row (a picture or a
// video, with its poster); empty for anything else.
QJsonObject backgroundOfMedia(const QVariantMap &media);

// The Background layer content for a theme background (empty: no change).
std::optional<core::show::Content> backgroundContent(const QJsonObject &background);

// A theme's style as sent with text: the style plus the fitted size.
QJsonObject styleWithSize(const core::show::TextStyle &style, int pixelSize);

} // namespace lumen::app
