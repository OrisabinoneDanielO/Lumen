#include "screensetup.h"

#include <QGuiApplication>
#include <QJsonDocument>
#include <QRect>
#include <QScreen>
#include <QSettings>

#include <algorithm>
#include <cmath>

namespace lumen::app {

namespace {

constexpr auto setupsKey = "screens/setups";
constexpr auto overscanKey = "screens/overscan";
constexpr auto setsKey = "screens/sets";

QJsonObject savedSets()
{
    return QJsonDocument::fromJson(QSettings().value(QLatin1String(setsKey)).toByteArray()).object();
}

QJsonObject savedOverscan()
{
    return QJsonDocument::fromJson(QSettings().value(QLatin1String(overscanKey)).toByteArray()).object();
}

QString screenName(const QScreen *screen)
{
    const QString made = (screen->manufacturer() + QLatin1Char(' ') + screen->model()).trimmed();
    return made.isEmpty() ? screen->name() : made;
}

QString roleText(const QString &role)
{
    if (role == QLatin1String("operator"))
        return QObject::tr("This screen: the operator window");
    if (role == QLatin1String("main"))
        return QObject::tr("Main output");
    if (role == QLatin1String("stage"))
        return QObject::tr("Stage display");
    return QObject::tr("Not used");
}

} // namespace

ScreenSetup::ScreenSetup(QObject *parent) : QObject(parent)
{
    m_viaXWayland = onWayland() && QSettings().value(QStringLiteral("output/xwayland"), false).toBool();
    refresh();
}

QString ScreenSetup::screenKey(const QScreen *screen)
{
    // The connector name, the monitor and its size: the same monitor on the
    // same connector is the same screen next time.
    return QStringLiteral("%1|%2|%3|%4x%5")
        .arg(screen->name(), screenName(screen), screen->serialNumber())
        .arg(screen->size().width())
        .arg(screen->size().height());
}

QString ScreenSetup::setKey(const QStringList &screenKeys)
{
    QStringList sorted = screenKeys;
    std::sort(sorted.begin(), sorted.end());
    return sorted.join(QLatin1String(" + "));
}

void ScreenSetup::refresh()
{
    const int mainBefore = mainScreen();
    const int stageBefore = stageScreen();
    m_screens = QGuiApplication::screens();
    m_keys.clear();
    for (const QScreen *screen : m_screens)
        m_keys << screenKey(screen);
    defaultRoles();
    restore();
    publish();
    if (mainScreen() != mainBefore || stageScreen() != stageBefore)
        emit rolesChanged();
}

int ScreenSetup::operatorIndex() const
{
    const int primary = int(m_screens.indexOf(QGuiApplication::primaryScreen()));
    return primary >= 0 ? primary : 0;
}

void ScreenSetup::defaultRoles()
{
    // As before there was a setup: the output on the first screen that is not
    // the operator's, nothing on the others.
    m_roles.clear();
    const int op = operatorIndex();
    bool mainGiven = false;
    for (int i = 0; i < m_screens.size(); ++i) {
        if (i == op) {
            m_roles << QStringLiteral("operator");
        } else if (!mainGiven) {
            m_roles << QStringLiteral("main");
            mainGiven = true;
        } else {
            m_roles << QStringLiteral("none");
        }
    }
}

void ScreenSetup::restore()
{
    const QJsonObject setups = QJsonDocument::fromJson(QSettings().value(QLatin1String(setupsKey)).toByteArray()).object();
    const QJsonObject saved = setups.value(setKey(m_keys)).toObject();
    if (saved.isEmpty())
        return;
    for (int i = 0; i < m_screens.size(); ++i) {
        if (m_roles.at(i) == QLatin1String("operator"))
            continue;
        const QString role = saved.value(m_keys.at(i)).toString();
        if (role == QLatin1String("main") || role == QLatin1String("stage") || role == QLatin1String("none"))
            m_roles[i] = role;
    }
}

void ScreenSetup::save() const
{
    QSettings settings;
    QJsonObject setups = QJsonDocument::fromJson(settings.value(QLatin1String(setupsKey)).toByteArray()).object();
    QJsonObject roles;
    for (int i = 0; i < m_screens.size(); ++i)
        roles.insert(m_keys.at(i), m_roles.at(i));
    setups.insert(setKey(m_keys), roles);
    settings.setValue(QLatin1String(setupsKey), QJsonDocument(setups).toJson(QJsonDocument::Compact));
}

bool ScreenSetup::needsSetup() const
{
    if (m_screens.size() < 2)
        return false;
    const QJsonObject setups = QJsonDocument::fromJson(QSettings().value(QLatin1String(setupsKey)).toByteArray()).object();
    return !setups.contains(setKey(m_keys));
}

QString ScreenSetup::role(int index) const
{
    return index >= 0 && index < m_roles.size() ? m_roles.at(index) : QString();
}

int ScreenSetup::indexOf(const QString &role) const
{
    return int(m_roles.indexOf(role));
}

void ScreenSetup::setRole(int index, const QString &role)
{
    if (index < 0 || index >= m_roles.size() || m_roles.at(index) == QLatin1String("operator"))
        return;
    if (role != QLatin1String("main") && role != QLatin1String("stage") && role != QLatin1String("none"))
        return;
    if (m_roles.at(index) == role)
        return;
    if (role != QLatin1String("none")) {
        const int had = indexOf(role);
        if (had >= 0)
            m_roles[had] = QStringLiteral("none");
    }
    m_roles[index] = role;
    publish();
    emit rolesChanged();
}

double ScreenSetup::overscan(int index) const
{
    if (index < 0 || index >= m_keys.size())
        return 0;
    return std::clamp(savedOverscan().value(m_keys.at(index)).toDouble(0), 0.0, 5.0);
}

void ScreenSetup::setOverscan(int index, double percent)
{
    if (index < 0 || index >= m_keys.size())
        return;
    percent = std::clamp(std::round(percent * 2) / 2, 0.0, 5.0);
    if (percent == overscan(index))
        return;
    QJsonObject all = savedOverscan();
    if (percent > 0)
        all.insert(m_keys.at(index), percent);
    else
        all.remove(m_keys.at(index));
    QSettings().setValue(QLatin1String(overscanKey), QJsonDocument(all).toJson(QJsonDocument::Compact));
    publish();
    emit overscanChanged(index);
}

QStringList ScreenSetup::setNames() const
{
    QStringList names = savedSets().keys();
    names.sort(Qt::CaseInsensitive);
    return names;
}

bool ScreenSetup::saveSet(const QString &rawName)
{
    const QString name = rawName.simplified();
    if (name.isEmpty())
        return false;
    QJsonObject set;
    for (const QString &role : {QStringLiteral("main"), QStringLiteral("stage")}) {
        const int i = indexOf(role);
        if (i >= 0)
            set.insert(role, QJsonObject{{"key", m_keys.at(i)}, {"name", screenName(m_screens.at(i))}});
    }
    QJsonObject all = savedSets();
    all.insert(name, set);
    QSettings().setValue(QLatin1String(setsKey), QJsonDocument(all).toJson(QJsonDocument::Compact));
    m_setMessage.clear();
    emit setsChanged();
    return true;
}

bool ScreenSetup::recallSet(const QString &name)
{
    const QJsonObject all = savedSets();
    if (!all.contains(name))
        return false;
    const QJsonObject set = all.value(name).toObject();
    QStringList missing;
    // Screens first, so an output that swaps screens with the other ends up
    // on the right one whatever the order.
    for (const QString &role : {QStringLiteral("main"), QStringLiteral("stage")}) {
        if (!set.contains(role)) {
            const int had = indexOf(role);
            if (had >= 0)
                setRole(had, QStringLiteral("none")); // the set has no such output
            continue;
        }
        const QJsonObject want = set.value(role).toObject();
        const int i = int(m_keys.indexOf(want.value("key").toString()));
        if (i < 0 || m_roles.at(i) == QLatin1String("operator"))
            missing << want.value("name").toString();
        else
            setRole(i, role);
    }
    m_setMessage = missing.isEmpty() ? QString()
                                     : tr("Not connected: %1. That output stays where it was.").arg(missing.join(QStringLiteral(", ")));
    save();
    emit setsChanged();
    return true;
}

void ScreenSetup::deleteSet(const QString &name)
{
    QJsonObject all = savedSets();
    if (!all.contains(name))
        return;
    all.remove(name);
    QSettings().setValue(QLatin1String(setsKey), QJsonDocument(all).toJson(QJsonDocument::Compact));
    emit setsChanged();
}

void ScreenSetup::openSetup()
{
    if (m_open)
        return;
    m_open = true;
    publish();
    emit openChanged();
}

void ScreenSetup::close()
{
    save();
    if (!m_open)
        return;
    m_open = false;
    publish();
    emit openChanged();
}

void ScreenSetup::setActualScreens(const QString &mainScreen, const QString &stageScreen)
{
    if (mainScreen == m_actualMain && stageScreen == m_actualStage)
        return;
    m_actualMain = mainScreen;
    m_actualStage = stageScreen;
    emit changed();
}

void ScreenSetup::setLostScreens(bool mainLost, bool stageLost)
{
    if (mainLost == m_lostMain && stageLost == m_lostStage)
        return;
    m_lostMain = mainLost;
    m_lostStage = stageLost;
    emit changed();
}

QString ScreenSetup::placementWarning() const
{
    if (m_lostMain || m_lostStage)
        return m_lostMain ? tr("Projector disconnected \u2014 will return when plugged in")
                          : tr("Stage display disconnected \u2014 will return when plugged in");
    const auto check = [this](const QString &role, const QString &actual, const QString &what) -> QString {
        const int index = indexOf(role);
        if (index < 0 || actual.isEmpty() || m_screens.at(index)->name() == actual)
            return {};
        int actualIndex = -1;
        for (int i = 0; i < m_screens.size(); ++i)
            actualIndex = m_screens.at(i)->name() == actual ? i : actualIndex;
        const QString where = actualIndex >= 0 ? tr("screen %1").arg(actualIndex + 1) : actual;
        return tr("The %1 is on %2, not on screen %3: this desktop chose where it goes.").arg(what, where).arg(index + 1);
    };
    QString warning = check(QStringLiteral("main"), m_actualMain, tr("main output"));
    if (warning.isEmpty())
        warning = check(QStringLiteral("stage"), m_actualStage, tr("stage display"));
    return warning;
}

bool ScreenSetup::onWayland() const
{
    return QGuiApplication::platformName().startsWith(QLatin1String("wayland"))
           && !qEnvironmentVariableIsEmpty("DISPLAY"); // XWayland is there
}

void ScreenSetup::setViaXWayland(bool on)
{
    on = on && onWayland();
    if (on == m_viaXWayland)
        return;
    m_viaXWayland = on;
    QSettings().setValue(QStringLiteral("output/xwayland"), on);
    m_actualMain.clear();
    m_actualStage.clear();
    emit changed();
    emit placementModeChanged();
}

QStringList ScreenSetup::rendererArguments() const
{
    return m_viaXWayland ? QStringList{QStringLiteral("-platform"), QStringLiteral("xcb")} : QStringList{};
}

void ScreenSetup::setRunning(bool mainRunning, bool stageRunning)
{
    if (mainRunning == m_mainRunning && stageRunning == m_stageRunning)
        return;
    m_mainRunning = mainRunning;
    m_stageRunning = stageRunning;
    publish();
}

QJsonObject ScreenSetup::label(int index) const
{
    if (index < 0 || index >= m_screens.size())
        return {};
    return {{QStringLiteral("number"), index + 1},
            {QStringLiteral("name"), screenName(m_screens.at(index))},
            {QStringLiteral("role"), roleText(m_roles.at(index))}};
}

void ScreenSetup::publish()
{
    // The arrangement, scaled so the whole fits in 0..1.
    QRect all;
    for (const QScreen *screen : m_screens)
        all = all.united(screen->geometry());
    const double scale = std::max(1, std::max(all.width(), all.height()));
    m_spanX = all.width() / scale;
    m_spanY = all.height() / scale;

    QList<QVariantMap> rows;
    for (int i = 0; i < m_screens.size(); ++i) {
        const QScreen *screen = m_screens.at(i);
        const QRect g = screen->geometry();
        const QString role = m_roles.at(i);
        // A renderer draws the label on its own screen; the operator window
        // draws it everywhere else (except on its own screen, where the
        // setup itself says which screen this is).
        const bool rendered = (role == QLatin1String("main") && m_mainRunning)
                              || (role == QLatin1String("stage") && m_stageRunning);
        rows << QVariantMap{{"index", i},
                            {"number", i + 1},
                            {"name", screenName(screen)},
                            {"size", QStringLiteral("%1 × %2").arg(screen->size().width()).arg(screen->size().height())},
                            {"role", role},
                            {"overscan", overscan(i)},
                            {"operator", role == QLatin1String("operator")},
                            {"labelHere", m_open && !rendered && role != QLatin1String("operator")},
                            {"areaX", (g.x() - all.x()) / scale},
                            {"areaY", (g.y() - all.y()) / scale},
                            {"areaW", g.width() / scale},
                            {"areaH", g.height() / scale}};
    }
    m_rows.updateRows(rows);
    emit changed();
}

} // namespace lumen::app
