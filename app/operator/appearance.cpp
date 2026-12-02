#include "appearance.h"

#include <QGuiApplication>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QSettings>

#ifdef Q_OS_MACOS
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace lumen::app {

Appearance::Appearance(QObject *parent)
    : QObject(parent)
    , m_mode(normalised(QSettings().value(QLatin1String(settingsKey)).toString()))
    , m_glass(QSettings().value(QLatin1String(glassKey), false).toBool())
    , m_reduceTransparency(systemReducesTransparency())
    // The software renderer: asked for (QT_QUICK_BACKEND=software, which
    // sceneGraphBackend() reports) or set as the graphics API. Where Qt picks
    // it by itself (a platform without GPU drawing), Main.qml sees it too
    // (GraphicsInfo.api).
    , m_softwareRenderer(QQuickWindow::graphicsApi() == QSGRendererInterface::Software
                         || QQuickWindow::sceneGraphBackend() == QLatin1String("software")
                         || qEnvironmentVariable("QT_QUICK_BACKEND") == QLatin1String("software")
                         || qEnvironmentVariable("QMLSCENE_DEVICE") == QLatin1String("softwarecontext"))
{
    // The preference can change while Lumen runs: look again when Lumen comes
    // back to the front (one registry or preferences read, no polling).
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        connect(app, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive)
                refresh();
        });
    }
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

void Appearance::setGlass(bool on)
{
    if (on == m_glass)
        return;
    m_glass = on;
    QSettings().setValue(QLatin1String(glassKey), m_glass);
    emit glassChanged();
}

void Appearance::setReduceTransparency(bool reduce)
{
    if (reduce == m_reduceTransparency)
        return;
    m_reduceTransparency = reduce;
    emit reduceTransparencyChanged();
}

void Appearance::refresh()
{
    setReduceTransparency(systemReducesTransparency());
}

bool Appearance::systemReducesTransparency()
{
    const QByteArray forced = qgetenv("LUMEN_REDUCE_TRANSPARENCY");
    if (!forced.isEmpty())
        return forced != "0";
#if defined(Q_OS_WIN)
    // Settings → Personalization → Colors → Transparency effects.
    const QSettings personalize(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
        QSettings::NativeFormat);
    const QVariant enabled = personalize.value(QStringLiteral("EnableTransparency"));
    return enabled.isValid() && enabled.toInt() == 0;
#elif defined(Q_OS_MACOS)
    // System Settings → Accessibility → Display → Reduce transparency (what
    // NSWorkspace.accessibilityDisplayShouldReduceTransparency reads).
    Boolean valid = false;
    const Boolean reduce = CFPreferencesGetAppBooleanValue(CFSTR("reduceTransparency"),
                                                          CFSTR("com.apple.universalaccess"), &valid);
    return valid && reduce;
#else
    return false;
#endif
}

} // namespace lumen::app
