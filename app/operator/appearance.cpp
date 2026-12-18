#include "appearance.h"

#include "framemonitor.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>
#include <QtGlobal>

#include <optional>

#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
#include <QAccessibilityHints>
#endif

#ifdef Q_OS_MACOS
#include <CoreFoundation/CoreFoundation.h>
#endif

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef SPI_GETCLIENTAREAANIMATION
#define SPI_GETCLIENTAREAANIMATION 0x1042
#endif
#endif

namespace lumen::app {

namespace {

QString normalisedChoice(const QString &choice)
{
    const QString c = choice.trimmed().toLower();
    if (c == QLatin1String("on") || c == QLatin1String("off"))
        return c;
    return QStringLiteral("system");
}

bool validChoice(const QString &choice)
{
    const QString c = choice.trimmed().toLower();
    return c == QLatin1String("system") || c == QLatin1String("on") || c == QLatin1String("off");
}

// "1"/"0" in an environment variable, or nothing.
std::optional<bool> forced(const char *name)
{
    const QByteArray value = qgetenv(name);
    if (value.isEmpty())
        return std::nullopt;
    return value != "0";
}

#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
bool onGnome()
{
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    return desktop.contains(QLatin1String("GNOME"), Qt::CaseInsensitive)
           || desktop.contains(QLatin1String("Unity"), Qt::CaseInsensitive);
}
#endif

} // namespace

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
    , m_reduceMotionChoice(normalisedChoice(QSettings().value(QLatin1String(reduceMotionKey)).toString()))
    , m_systemReduceMotion(systemReducesMotion())
    , m_highContrastChoice(normalisedChoice(QSettings().value(QLatin1String(highContrastKey)).toString()))
    , m_systemHighContrast(systemAsksHighContrast())
    , m_frames(new FrameMonitor(this))
{
    connect(m_frames, &FrameMonitor::slowChanged, this, &Appearance::slowFramesChanged);
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    // Qt tells us when the computer's contrast setting changes.
    if (QGuiApplication::instance()) {
        if (const QAccessibilityHints *hints = QGuiApplication::styleHints()->accessibility())
            connect(hints, &QAccessibilityHints::contrastPreferenceChanged, this,
                    [this] { setSystemHighContrast(systemAsksHighContrast()); });
    }
#endif
    readGnomeAnimations();
    // The preference can change while Lumen runs: look again when Lumen comes
    // back to the front (one registry or preferences read, no polling).
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        connect(app, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive)
                refresh();
        });
    }
}

Appearance::~Appearance()
{
    // A gsettings query still running: stopped, not left behind.
    if (m_gnomeQuery) {
        m_gnomeQuery->disconnect(this);
        m_gnomeQuery->kill();
        m_gnomeQuery->waitForFinished(200);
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

double Appearance::panelShare(const QString &name, double fallback) const
{
    bool ok = false;
    const double share = QSettings().value(QLatin1String(panelsGroup) + u'/' + name).toDouble(&ok);
    return ok && share > 0 && share < 1 ? share : fallback;
}

void Appearance::setPanelShare(const QString &name, double share)
{
    QSettings().setValue(QLatin1String(panelsGroup) + u'/' + name, share);
}

bool Appearance::hasLayoutChoice() const
{
    QSettings settings;
    for (const char *group : {layoutGroup, panelsGroup}) {
        settings.beginGroup(QLatin1String(group));
        const bool any = !settings.childKeys().isEmpty();
        settings.endGroup();
        if (any)
            return true;
    }
    return false;
}

bool Appearance::layoutFlag(const QString &name, bool fallback) const
{
    const QVariant v = QSettings().value(QLatin1String(layoutGroup) + u'/' + name);
    return v.isValid() ? v.toBool() : fallback;
}

void Appearance::setLayoutFlag(const QString &name, bool on)
{
    QSettings().setValue(QLatin1String(layoutGroup) + u'/' + name, on);
}

QString Appearance::layoutName(const QString &name)
{
    QString clean = name;
    clean.remove(u'/').remove(u'\\');
    return clean.simplified();
}

QStringList Appearance::savedLayouts() const
{
    QSettings settings;
    settings.beginGroup(QLatin1String(layoutsGroup));
    QStringList names = settings.childGroups();
    names.sort(Qt::CaseInsensitive);
    return names;
}

QVariantMap Appearance::savedLayout(const QString &name) const
{
    QSettings settings;
    settings.beginGroup(QLatin1String(layoutsGroup) + u'/' + layoutName(name));
    QVariantMap out;
    for (const QString &key : settings.childKeys())
        out.insert(key, settings.value(key));
    return out;
}

bool Appearance::saveLayout(const QString &name, const QVariantMap &layout)
{
    const QString clean = layoutName(name);
    if (clean.isEmpty())
        return false;
    QSettings settings;
    settings.beginGroup(QLatin1String(layoutsGroup) + u'/' + clean);
    settings.remove(QString());
    for (auto it = layout.cbegin(); it != layout.cend(); ++it)
        settings.setValue(it.key(), it.value());
    return true;
}

void Appearance::deleteLayout(const QString &name)
{
    const QString clean = layoutName(name);
    if (!clean.isEmpty())
        QSettings().remove(QLatin1String(layoutsGroup) + u'/' + clean);
}

void Appearance::resetLayout()
{
    QSettings().remove(QLatin1String(layoutGroup));
    QSettings().remove(QLatin1String(panelsGroup));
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
    setSystemReduceMotion(systemReducesMotion() || m_gnomeReduceMotion);
    setSystemHighContrast(systemAsksHighContrast());
    readGnomeAnimations();
}

// GNOME keeps "animations" in dconf, read with gsettings: in the background
// (never blocking the window), and only where GNOME runs.
void Appearance::readGnomeAnimations()
{
#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
    if (forced("LUMEN_REDUCE_MOTION") || !onGnome() || m_gnomeQuery)
        return;
    const QString gsettings = QStandardPaths::findExecutable(QStringLiteral("gsettings"));
    if (gsettings.isEmpty())
        return;
    m_gnomeQuery = new QProcess(this);
    connect(m_gnomeQuery, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QByteArray out = m_gnomeQuery->readAllStandardOutput().trimmed();
        m_gnomeQuery->deleteLater();
        m_gnomeQuery = nullptr;
        if (status == QProcess::NormalExit && code == 0 && (out == "false" || out == "true")) {
            m_gnomeReduceMotion = out == "false";
            setSystemReduceMotion(systemReducesMotion() || m_gnomeReduceMotion);
        }
    });
    connect(m_gnomeQuery, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (m_gnomeQuery && m_gnomeQuery->state() == QProcess::NotRunning) {
            m_gnomeQuery->deleteLater();
            m_gnomeQuery = nullptr;
        }
    });
    m_gnomeQuery->start(gsettings, {QStringLiteral("get"), QStringLiteral("org.gnome.desktop.interface"),
                                    QStringLiteral("enable-animations")});
#endif
}

void Appearance::setReduceMotionChoice(const QString &choice)
{
    if (!validChoice(choice))
        return;
    const QString c = normalisedChoice(choice);
    if (c == m_reduceMotionChoice)
        return;
    m_reduceMotionChoice = c;
    QSettings().setValue(QLatin1String(reduceMotionKey), c);
    emit reduceMotionChanged();
}

bool Appearance::reduceMotion() const
{
    if (m_reduceMotionChoice == QLatin1String("on"))
        return true;
    if (m_reduceMotionChoice == QLatin1String("off"))
        return false;
    return m_systemReduceMotion;
}

void Appearance::setSystemReduceMotion(bool reduce)
{
    if (reduce == m_systemReduceMotion)
        return;
    m_systemReduceMotion = reduce;
    emit reduceMotionChanged();
}

void Appearance::setHighContrastChoice(const QString &choice)
{
    if (!validChoice(choice))
        return;
    const QString c = normalisedChoice(choice);
    if (c == m_highContrastChoice)
        return;
    m_highContrastChoice = c;
    QSettings().setValue(QLatin1String(highContrastKey), c);
    emit highContrastChanged();
}

bool Appearance::highContrast() const
{
    if (m_highContrastChoice == QLatin1String("on"))
        return true;
    if (m_highContrastChoice == QLatin1String("off"))
        return false;
    return m_systemHighContrast;
}

void Appearance::setSystemHighContrast(bool high)
{
    if (high == m_systemHighContrast)
        return;
    m_systemHighContrast = high;
    emit highContrastChanged();
}

void Appearance::setGlassDrawn(bool drawn)
{
    if (drawn == m_glassDrawn)
        return;
    m_glassDrawn = drawn;
    m_frames->setArmed(drawn);
    emit glassDrawnChanged();
}

bool Appearance::slowFrames() const
{
    return m_frames->slow();
}

void Appearance::watchFrames(QQuickWindow *window)
{
    m_frames->watch(window);
}

bool Appearance::systemReducesMotion()
{
    if (const auto f = forced("LUMEN_REDUCE_MOTION"))
        return *f;
#if defined(Q_OS_WIN)
    // Settings → Accessibility → Visual effects → Animation effects.
    BOOL animate = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0))
        return !animate;
    return false;
#elif defined(Q_OS_MACOS)
    // System Settings → Accessibility → Display → Reduce motion
    // (accessibilityDisplayShouldReduceMotion).
    Boolean valid = false;
    const Boolean reduce = CFPreferencesGetAppBooleanValue(CFSTR("reduceMotion"), CFSTR("com.apple.universalaccess"),
                                                          &valid);
    return valid && reduce;
#else
    // KDE: System Settings → Animation speed at "Instant".
    const QString kdeglobals = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
                                   .filePath(QStringLiteral("kdeglobals"));
    if (QFile::exists(kdeglobals)) {
        const QSettings kde(kdeglobals, QSettings::IniFormat);
        const QVariant factor = kde.value(QStringLiteral("KDE/AnimationDurationFactor"));
        if (factor.isValid() && factor.toDouble() == 0.0)
            return true;
    }
    return false; // GNOME: read in the background (readGnomeAnimations)
#endif
}

bool Appearance::systemAsksHighContrast()
{
    if (const auto f = forced("LUMEN_HIGH_CONTRAST"))
        return *f;
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    if (QGuiApplication::instance()) {
        if (const QAccessibilityHints *hints = QGuiApplication::styleHints()->accessibility();
            hints && hints->contrastPreference() == Qt::ContrastPreference::HighContrast)
            return true;
    }
#endif
#if defined(Q_OS_WIN)
    // Settings → Accessibility → Contrast themes.
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0))
        return (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
    return false;
#elif defined(Q_OS_MACOS)
    // System Settings → Accessibility → Display → Increase contrast.
    Boolean valid = false;
    const Boolean increase = CFPreferencesGetAppBooleanValue(CFSTR("increaseContrast"),
                                                            CFSTR("com.apple.universalaccess"), &valid);
    return valid && increase;
#else
    return false;
#endif
}

bool Appearance::systemReducesTransparency()
{
    if (const auto f = forced("LUMEN_REDUCE_TRANSPARENCY"))
        return *f;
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
