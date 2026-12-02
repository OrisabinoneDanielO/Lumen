#include "appearance.h"

#include <QSettings>

namespace lumen::app {

Appearance::Appearance(QObject *parent)
    : QObject(parent)
    , m_mode(normalised(QSettings().value(QLatin1String(settingsKey)).toString()))
{
}

QString Appearance::normalised(const QString &mode)
{
    const QString m = mode.trimmed().toLower();
    if (m == QLatin1String("light") || m == QLatin1String("dark"))
        return m;
    return QStringLiteral("system");
}

void Appearance::setMode(const QString &mode)
{
    const QString m = mode.trimmed().toLower();
    if (m != QLatin1String("system") && m != QLatin1String("light") && m != QLatin1String("dark"))
        return;
    if (m == m_mode)
        return;
    m_mode = m;
    QSettings().setValue(QLatin1String(settingsKey), m_mode);
    emit modeChanged();
}

} // namespace lumen::app
