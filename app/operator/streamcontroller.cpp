#include "streamcontroller.h"

#include <QColor>

namespace lumen::app {

StreamController::StreamController(bool ndiAvailable, QObject *parent) : QObject(parent), m_ndiAvailable(ndiAvailable) {}

void StreamController::setKeyFill(bool on)
{
    if (on == m_keyFill)
        return;
    m_keyFill = on;
    choiceChanged();
}

void StreamController::setNdi(bool on)
{
    if (on == m_ndi)
        return;
    m_ndi = on;
    choiceChanged();
}

void StreamController::setNdiName(const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || trimmed == m_ndiName)
        return;
    m_ndiName = trimmed;
    choiceChanged();
}

#define LUMEN_STREAM_SETTER(name, member, value) \
    if ((value) == member) \
        return; \
    member = (value); \
    emit lyricsChanged();

void StreamController::setLyricsLowerThird(bool on) { LUMEN_STREAM_SETTER(, m_lyrics, on) }
void StreamController::setThemeId(const QString &id) { LUMEN_STREAM_SETTER(, m_themeId, id) }
void StreamController::setShowReference(bool on) { LUMEN_STREAM_SETTER(, m_showReference, on) }
void StreamController::setPosition(const QString &position)
{
    const QString chosen = position == QLatin1String("top") ? position : QStringLiteral("bottom");
    LUMEN_STREAM_SETTER(, m_position, chosen)
}
void StreamController::setBandOpacity(int percent)
{
    const int chosen = qBound(0, percent, 100);
    LUMEN_STREAM_SETTER(, m_bandOpacity, chosen)
}
void StreamController::setTextSize(int size)
{
    const int chosen = qBound(24, size, 96);
    LUMEN_STREAM_SETTER(, m_textSize, chosen)
}
void StreamController::setBandColour(const QString &colour)
{
    const QColor parsed = QColor::fromString(colour);
    if (!parsed.isValid())
        return;
    const QString chosen = parsed.name();
    LUMEN_STREAM_SETTER(, m_bandColour, chosen)
}
#undef LUMEN_STREAM_SETTER

void StreamController::setThemes(const QVariantList &themes)
{
    m_themes = themes;
    emit lyricsChanged();
}

QString StreamController::themeName() const
{
    for (const QVariant &theme : m_themes) {
        if (theme.toMap().value(QStringLiteral("id")).toString() == m_themeId)
            return theme.toMap().value(QStringLiteral("name")).toString();
    }
    return m_themes.isEmpty() ? QString() : m_themes.first().toMap().value(QStringLiteral("name")).toString();
}

void StreamController::nextTheme()
{
    if (m_themes.isEmpty())
        return;
    int at = -1;
    for (int i = 0; i < m_themes.size(); ++i) {
        if (m_themes.at(i).toMap().value(QStringLiteral("id")).toString() == m_themeId)
            at = i;
    }
    setThemeId(m_themes.at((at + 1) % m_themes.size()).toMap().value(QStringLiteral("id")).toString());
}

QJsonObject StreamController::lyricsOptions(const QJsonObject &themeStyle) const
{
    return {{QStringLiteral("on"), m_lyrics},
            {QStringLiteral("bandColour"), m_bandColour},
            {QStringLiteral("bandOpacity"), m_bandOpacity / 100.0},
            {QStringLiteral("size"), m_textSize},
            {QStringLiteral("position"), m_position},
            {QStringLiteral("showFooter"), m_showReference},
            {QStringLiteral("style"), themeStyle}};
}

void StreamController::choiceChanged()
{
    emit changed();
    if (m_connected)
        emit restartRequested();
}

void StreamController::setConnected(bool connected, const QString &status)
{
    m_connected = connected;
    m_status = status;
    emit changed();
}

QStringList StreamController::renderArguments() const
{
    QStringList arguments{QStringLiteral("--stream")};
    if (m_keyFill)
        arguments << QStringLiteral("--key-fill");
    if (ndi())
        arguments << QStringLiteral("--ndi=") + m_ndiName;
    return arguments;
}

} // namespace lumen::app
