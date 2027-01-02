#include "themecontroller.h"

#include "rowmodel.h"
#include "servicedata.h"

#include "lumen/core/data/repository.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QFontDatabase>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace lumen::app {

using namespace core;
using core::data::ThemeTarget;
using core::show::TextStyle;

namespace {

QString targetName(ThemeTarget target)
{
    switch (target) {
    case ThemeTarget::Song: return QStringLiteral("song");
    case ThemeTarget::Scripture: return QStringLiteral("scripture");
    case ThemeTarget::LowerThird: return QStringLiteral("lower_third");
    case ThemeTarget::Slides: return QStringLiteral("slides");
    case ThemeTarget::Media: return QStringLiteral("media");
    case ThemeTarget::Any: break;
    }
    return QStringLiteral("any");
}

std::optional<ThemeTarget> targetOf(const QString &name)
{
    if (name == QLatin1String("song"))
        return ThemeTarget::Song;
    if (name == QLatin1String("scripture"))
        return ThemeTarget::Scripture;
    if (name == QLatin1String("lower_third"))
        return ThemeTarget::LowerThird;
    return std::nullopt;
}

QString kindOf(const QJsonObject &background)
{
    if (!background.value(QStringLiteral("video")).toString().isEmpty())
        return QStringLiteral("video");
    if (!background.value(QStringLiteral("image")).toString().isEmpty())
        return QStringLiteral("image");
    if (QColor::fromString(background.value(QStringLiteral("colour")).toString()).isValid())
        return QStringLiteral("colour");
    return QStringLiteral("none");
}

// Sample text the preview shows for each kind of theme (operator only, never
// on the output): a public-domain hymn and verse, and a speaker's name.
struct BuiltInSample
{
    QString text;
    QString footer;
};

BuiltInSample sampleFor(ThemeTarget target)
{
    switch (target) {
    case ThemeTarget::Scripture:
        return {QStringLiteral("We know that all things work together for good for those who love God, for those "
                               "who are called according to his purpose."),
                QStringLiteral("Romans 8:28 (WEB) · World English Bible. Public domain.")};
    case ThemeTarget::LowerThird:
        return {QCoreApplication::translate("lumen::app::ThemeController", "Speaker's name\nTitle or role"), QString()};
    default:
        return {QStringLiteral("Amazing grace! How sweet the sound\nThat saved a wretch like me!"),
                QStringLiteral("Amazing Grace · John Newton · Public domain")};
    }
}

// Verses to try a theme with (World English Bible: public domain), a short
// one and a longer one.
BuiltInSample shortVerse()
{
    return {QStringLiteral("For God so loved the world, that he gave his only born Son, that whoever believes in "
                           "him should not perish, but have eternal life."),
            QStringLiteral("John 3:16 (WEB) · World English Bible. Public domain.")};
}

BuiltInSample longVerse()
{
    return {QStringLiteral("Yahweh is my shepherd; I shall lack nothing. He makes me lie down in green pastures. He "
                           "leads me beside still waters. He restores my soul. He guides me in the paths of "
                           "righteousness for his name's sake."),
            QStringLiteral("Psalm 23:1-3 (WEB) · World English Bible. Public domain.")};
}

} // namespace

ThemeController::ThemeController(OperatorController &op, QObject *parent) : QObject(parent), m_op(op)
{
    // A deleted theme put back: list it again, and choose it unless there are
    // unsaved changes to another.
    connect(&op, &OperatorController::removalUndone, this, [this] {
        if (!m_db)
            return;
        QString back;
        for (const QString &id : std::as_const(m_restorable)) {
            if (core::data::Repository<core::data::Theme>(*m_db).get(id).ok())
                back = id;
        }
        if (back.isEmpty())
            return;
        m_restorable.removeAll(back);
        if (!m_dirty) {
            reload(back);
            return;
        }
        const QString editing = m_edit.id;
        if (auto list = listThemes(*m_db); list.ok())
            m_themes = list.value();
        for (std::size_t i = 0; i < m_themes.size(); ++i) {
            if (m_themes[i].id == editing)
                m_current = int(i);
        }
        emit changed();
    });

    if (auto *media = qobject_cast<RowModel *>(m_op.media())) {
        connect(media, &QAbstractItemModel::modelReset, this, &ThemeController::mediaChanged);
        connect(media, &RowModel::countChanged, this, &ThemeController::mediaChanged);
        connect(media, &QAbstractItemModel::dataChanged, this, &ThemeController::mediaChanged);
    }
}

void ThemeController::attach(data::Database &db)
{
    m_db = &db;
    reload();
}

void ThemeController::reload(const QString &selectId)
{
    m_themes.clear();
    if (m_db) {
        if (auto list = listThemes(*m_db); list.ok())
            m_themes = list.value();
    }
    int index = m_themes.empty() ? -1 : 0;
    for (std::size_t i = 0; i < m_themes.size(); ++i) {
        if (m_themes[i].id == selectId)
            index = int(i);
    }
    m_current = -1;
    select(index);
    emit changed();
}

void ThemeController::refresh()
{
    if (m_dirty)
        return;
    reload(m_current >= 0 ? m_edit.id : QString());
}

QVariantList ThemeController::themes() const
{
    QVariantList list;
    for (const ThemeView &theme : m_themes) {
        list << QVariantMap{{"id", theme.id},
                            {"name", theme.name},
                            {"appliesTo", targetName(theme.appliesTo)},
                            {"isDefault", theme.isDefault},
                            {"backgroundKind", kindOf(theme.background)}};
    }
    return list;
}

void ThemeController::select(int index)
{
    if (index < 0 || index >= int(m_themes.size())) {
        m_current = -1;
        m_edit = {};
    } else {
        m_current = index;
        m_edit = m_themes[std::size_t(index)];
    }
    m_dirty = false;
    emit changed();
}

void ThemeController::setName(const QString &name)
{
    if (m_current < 0 || name == m_edit.name || name.trimmed().isEmpty())
        return;
    m_edit.name = name.trimmed();
    m_dirty = true;
    emit changed();
}

QString ThemeController::appliesTo() const
{
    return targetName(m_edit.appliesTo);
}

void ThemeController::setStyleValue(const QString &key, const QVariant &value)
{
    if (m_current < 0)
        return;
    QJsonObject json = m_edit.style.toJson();
    if (key == QLatin1String("bold")) {
        json.insert(QStringLiteral("weight"), value.toBool() ? 700 : 400);
    } else if (key == QLatin1String("margin")) {
        const double inset = qBound(0.02, value.toDouble(), 0.15);
        const QRectF current = m_edit.style.safeArea;
        // Keep a lower third's vertical band; inset everything else evenly.
        QRectF area = m_edit.appliesTo == ThemeTarget::LowerThird
                          ? QRectF(inset, current.y(), 1 - 2 * inset, current.height())
                          : QRectF(inset, inset, 1 - 2 * inset, 1 - 2 * inset);
        json.insert(QStringLiteral("safeArea"), QJsonObject{{"x", area.x()}, {"y", area.y()},
                                                            {"w", area.width()}, {"h", area.height()}});
    } else if (key == QLatin1String("secondLineHeight")) {
        // The second language line's own spacing; 0 puts it back to "same as the words".
        const double h = value.toDouble();
        json.insert(key, h <= 0 ? 0.0 : std::round(qBound(0.8, h, 2.0) * 20) / 20);
    } else if (key == QLatin1String("lineHeight")) {
        // 0.8 to 2.0 times the size, in steps of 0.05.
        json.insert(key, std::round(qBound(0.8, value.toDouble(), 2.0) * 20) / 20);
    } else if (key == QLatin1String("shadowOpacity") || key == QLatin1String("outlineOpacity")
               || key == QLatin1String("lineBoxOpacity") || key == QLatin1String("backdropDim")) {
        json.insert(key, std::round(qMax(0.0, value.toDouble()) * 100) / 100);
    } else if (key == QLatin1String("maxSize") || key == QLatin1String("minSize")
               || key == QLatin1String("footerSize")) {
        json.insert(key, qBound(12, value.toInt(), 200));
    } else if (value.typeId() == QMetaType::QColor) {
        json.insert(key, value.value<QColor>().name(QColor::HexArgb));
    } else {
        json.insert(key, QJsonValue::fromVariant(value));
    }
    const TextStyle updated = TextStyle::fromJson(json);
    if (updated == m_edit.style)
        return;
    m_edit.style = updated;
    m_dirty = true;
    emit changed();
}

void ThemeController::applyLook(const QString &look)
{
    if (m_current < 0)
        return;
    TextStyle updated = m_edit.style;
    if (!lumen::app::applyLook(updated, look) || updated == m_edit.style)
        return;
    m_edit.style = updated;
    m_dirty = true;
    emit changed();
}

bool ThemeController::useLookForAll()
{
    if (!m_db || m_current < 0)
        return false;
    const TextStyle look = m_edit.style;
    const auto saved = m_db->inTransaction([&]() -> core::Status {
        for (ThemeView theme : m_themes) {
            const TextStyle before = theme.style;
            copyLook(look, theme.style);
            if (theme.style == before)
                continue;
            if (auto result = saveTheme(*m_db, theme); !result.ok())
                return result.error();
        }
        return core::success();
    });
    if (!saved.ok()) {
        qWarning("Themes not saved: %s", qPrintable(saved.error().message));
        return false;
    }
    m_op.refreshThemes();
    if (m_dirty) {
        // Keep the unsaved changes; only the stored themes are read again.
        if (auto list = listThemes(*m_db); list.ok())
            m_themes = list.value();
        emit changed();
    } else {
        reload(m_edit.id);
    }
    return true;
}

QString ThemeController::backgroundKind() const
{
    return kindOf(m_edit.background);
}

QColor ThemeController::background() const
{
    if (backgroundKind() != QLatin1String("colour"))
        return {};
    return QColor::fromString(m_edit.background.value(QStringLiteral("colour")).toString());
}

QString ThemeController::backgroundPath() const
{
    const QString kind = backgroundKind();
    if (kind != QLatin1String("image") && kind != QLatin1String("video"))
        return {};
    return m_edit.background.value(kind).toString();
}

QUrl ThemeController::backgroundPicture() const
{
    const QString kind = backgroundKind();
    if (kind == QLatin1String("image"))
        return QUrl::fromLocalFile(backgroundPath());
    if (kind == QLatin1String("video")) {
        const QString poster = m_edit.background.value(QStringLiteral("poster")).toString();
        if (!poster.isEmpty())
            return QUrl::fromLocalFile(poster);
    }
    return {};
}

QString ThemeController::backgroundName() const
{
    const QString path = backgroundPath();
    if (path.isEmpty())
        return {};
    // The media library's title for it, if it is there.
    if (auto *media = qobject_cast<RowModel *>(m_op.media())) {
        for (int row = 0; row < media->count(); ++row) {
            const QVariantMap item = media->get(row);
            if (item.value(QStringLiteral("path")).toString() == path)
                return item.value(QStringLiteral("title")).toString();
        }
    }
    return QFileInfo(path).completeBaseName();
}

QVariantList ThemeController::mediaChoices() const
{
    QVariantList list;
    if (auto *media = qobject_cast<RowModel *>(m_op.media())) {
        for (int row = 0; row < media->count(); ++row) {
            const QVariantMap item = media->get(row);
            const QString kind = item.value(QStringLiteral("kind")).toString();
            if ((kind != QLatin1String("image") && kind != QLatin1String("video"))
                || item.value(QStringLiteral("missing")).toBool())
                continue;
            list << QVariantMap{{"row", row},
                                {"title", item.value(QStringLiteral("title"))},
                                {"kind", kind},
                                {"path", item.value(QStringLiteral("path"))},
                                {"thumbnail", item.value(QStringLiteral("thumbnail"))}};
        }
    }
    return list;
}

void ThemeController::setBackgroundJson(const QJsonObject &background)
{
    if (m_current < 0 || background == m_edit.background)
        return;
    m_edit.background = background;
    m_dirty = true;
    emit changed();
}

void ThemeController::setBackgroundColour(const QColor &colour)
{
    // Invalid or fully transparent: no background (the layers below show).
    const bool none = !colour.isValid() || colour.alpha() == 0;
    setBackgroundJson(none ? QJsonObject{} : QJsonObject{{"colour", colour.name()}});
}

bool ThemeController::setBackgroundMedia(int mediaRow)
{
    auto *media = qobject_cast<RowModel *>(m_op.media());
    if (m_current < 0 || !media || mediaRow < 0 || mediaRow >= media->count())
        return false;
    const QJsonObject background = backgroundOfMedia(media->get(mediaRow));
    if (background.isEmpty())
        return false;
    setBackgroundJson(background);
    return true;
}

bool ThemeController::setBackgroundFile(const QUrl &file)
{
    auto *media = qobject_cast<RowModel *>(m_op.media());
    if (m_current < 0 || !media || !file.isValid())
        return false;
    QSet<QString> before;
    for (int row = 0; row < media->count(); ++row)
        before.insert(media->get(row).value(QStringLiteral("path")).toString());
    m_op.importMedia({file});
    // The new row (Lumen keeps its own copy, so its path differs), else one
    // already in the library with that name.
    const QString name = QFileInfo(file.toLocalFile()).completeBaseName();
    int found = -1;
    for (int row = 0; row < media->count(); ++row) {
        const QVariantMap item = media->get(row);
        if (item.value(QStringLiteral("title")).toString() != name)
            continue;
        if (found < 0 || !before.contains(item.value(QStringLiteral("path")).toString()))
            found = row;
    }
    return found >= 0 && setBackgroundMedia(found);
}

void ThemeController::clearBackground()
{
    setBackgroundJson({});
}

void ThemeController::makeDefault()
{
    if (m_current < 0 || m_edit.isDefault)
        return;
    m_edit.isDefault = true;
    m_dirty = true;
    emit changed();
}

bool ThemeController::save()
{
    if (!m_db || m_current < 0)
        return false;
    auto saved = saveTheme(*m_db, m_edit);
    if (!saved.ok()) {
        qWarning("Theme not saved: %s", qPrintable(saved.error().message));
        return false;
    }
    m_op.refreshThemes();
    reload(saved.value().id);
    return true;
}

void ThemeController::revert()
{
    select(m_current);
}

bool ThemeController::duplicate()
{
    if (!m_db || m_current < 0)
        return false;
    ThemeView copy = m_edit;
    copy.id.clear();
    copy.name = m_edit.name + tr(" (copy)");
    copy.isDefault = false;
    auto saved = saveTheme(*m_db, copy);
    if (!saved.ok())
        return false;
    reload(saved.value().id);
    return true;
}

bool ThemeController::canDelete() const
{
    return m_db && m_current >= 0 && canDeleteTheme(*m_db, m_edit.id);
}

void ThemeController::setAppliesTo(const QString &name)
{
    const auto target = targetOf(name);
    if (m_current < 0 || !target || *target == m_edit.appliesTo || m_edit.isDefault)
        return;
    // Still in the built-in look of its old kind: it takes the new kind's.
    if (m_edit.style == builtInTheme(m_edit.appliesTo).style)
        m_edit.style = builtInTheme(*target).style;
    else if (m_edit.style == newLibraryTheme(m_edit.appliesTo).style)
        m_edit.style = newLibraryTheme(*target).style;
    m_edit.appliesTo = *target;
    m_dirty = true;
    emit changed();
}

bool ThemeController::newTheme(const QString &name)
{
    if (!m_db)
        return false;
    ThemeTarget target = ThemeTarget::Song;
    if (const auto chosen = targetOf(name))
        target = *chosen;
    else if (m_current >= 0 && targetOf(targetName(m_edit.appliesTo)))
        target = m_edit.appliesTo;
    ThemeView theme = builtInTheme(target);
    const QString base = target == ThemeTarget::Scripture    ? tr("New scripture theme")
                         : target == ThemeTarget::LowerThird ? tr("New lower third theme")
                                                             : tr("New song theme");
    QSet<QString> taken;
    for (const ThemeView &t : m_themes)
        taken.insert(t.name);
    theme.name = base;
    for (int n = 2; taken.contains(theme.name); ++n)
        theme.name = QStringLiteral("%1 %2").arg(base).arg(n);
    theme.isDefault = false;
    auto saved = saveTheme(*m_db, theme);
    if (!saved.ok())
        return false;
    reload(saved.value().id);
    return true;
}

bool ThemeController::deleteTheme()
{
    if (!canDelete())
        return false;
    const ThemeTarget target = m_edit.appliesTo;
    const QString name = m_edit.name;
    auto kept = core::data::captureTheme(*m_db, m_edit.id);
    if (auto deleted = lumen::app::deleteTheme(*m_db, m_edit.id); !deleted.ok()) {
        qWarning("Theme not deleted: %s", qPrintable(deleted.error().message));
        return false;
    }
    m_dirty = false;
    m_op.refreshThemes();
    if (kept.ok()) {
        m_restorable << m_edit.id;
        m_op.addRemoval(std::move(kept).value(), tr("Removed the theme \"%1\"").arg(name), tr("remove theme %1").arg(name));
    }
    // The default of the same kind is chosen next.
    QString next;
    if (const auto def = defaultTheme(*m_db, target))
        next = def->id;
    reload(next);
    return true;
}

std::vector<ThemeController::Sample> ThemeController::samples() const
{
    std::vector<Sample> list;
    const BuiltInSample own = sampleFor(m_edit.appliesTo);
    list.push_back({tr("Sample"), own.text, own.footer});
    // Songs in the plan: their first slide with words.
    int songs = 0;
    for (int i = 0; i < m_op.planCount() && songs < 4; ++i) {
        const ItemView *item = m_op.planItemView(i);
        if (!item || item->kind != QLatin1String("SONG"))
            continue;
        for (const SlideView &slide : item->slides) {
            if (slide.text.trimmed().isEmpty() || !slide.elements.isEmpty())
                continue;
            list.push_back({item->title, slide.text, slide.footer});
            ++songs;
            break;
        }
    }
    const BuiltInSample shortOne = shortVerse();
    const BuiltInSample longOne = longVerse();
    list.push_back({QStringLiteral("John 3:16"), shortOne.text, shortOne.footer});
    list.push_back({QStringLiteral("Psalm 23:1-3"), longOne.text, longOne.footer});
    return list;
}

ThemeController::Sample ThemeController::currentSample() const
{
    const std::vector<Sample> list = samples();
    return list[std::size_t(qBound(0, m_sample, int(list.size()) - 1))];
}

QVariantList ThemeController::sampleChoices() const
{
    QVariantList list;
    for (const Sample &sample : samples())
        list << sample.name;
    return list;
}

void ThemeController::setSample(int index)
{
    if (index == m_sample || index < 0 || index >= int(samples().size()))
        return;
    m_sample = index;
    emit changed();
}

QVariantMap ThemeController::previewStyle() const
{
    if (m_current < 0)
        return {};
    const Sample sample = currentSample();
    // Scripture always has the reference just under the verse
    // (scriptureStyle), as on the output.
    const TextStyle style = m_edit.appliesTo == ThemeTarget::Scripture ? scriptureStyle(m_edit.style, QString())
                                                                        : m_edit.style;
    const int size = show::fitText(sample.text, style, !sample.footer.isEmpty()).pixelSize;
    return styleWithSize(style, size).toVariantMap();
}

QString ThemeController::previewText() const
{
    return currentSample().text;
}

QString ThemeController::previewFooter() const
{
    return currentSample().footer;
}

namespace {

const QStringList &bundledFonts()
{
    static const QStringList list{QStringLiteral("Noto Sans"), QStringLiteral("Noto Serif")};
    return list;
}

const QStringList &systemFonts()
{
    static const QStringList list = [] {
        QStringList out;
        QSet<QString> seen;
        for (const QString &family : bundledFonts())
            seen.insert(family.toCaseFolded());
        for (const QString &family : QFontDatabase::families()) {
            if (family.isEmpty() || family.startsWith(u'.') || seen.contains(family.toCaseFolded()))
                continue;
            const auto systems = QFontDatabase::writingSystems(family);
            if (systems.size() == 1 && systems.constFirst() == QFontDatabase::Symbol)
                continue;
            seen.insert(family.toCaseFolded());
            out << family;
        }
        std::sort(out.begin(), out.end(), [](const QString &a, const QString &b) { return a.localeAwareCompare(b) < 0; });
        return out;
    }();
    return list;
}

} // namespace

QStringList ThemeController::fonts() const
{
    return bundledFonts() + systemFonts();
}

QVariantList ThemeController::fontList() const
{
    QVariantList rows;
    for (const QString &family : bundledFonts())
        rows << QVariantMap{{"name", family}, {"group", QStringLiteral("bundled")}};
    for (const QString &family : systemFonts())
        rows << QVariantMap{{"name", family}, {"group", QStringLiteral("system")}};
    return rows;
}

bool ThemeController::fontMissing() const
{
    const QString font = m_edit.style.font;
    if (font.isEmpty())
        return false;
    return !fonts().contains(font, Qt::CaseInsensitive) && !QFontDatabase::families().contains(font, Qt::CaseInsensitive);
}

} // namespace lumen::app
