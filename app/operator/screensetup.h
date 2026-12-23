#pragma once

#include "rowmodel.h"

#include <QJsonObject>
#include <QObject>
#include <QStringList>

class QScreen;

namespace lumen::app {

// The screen setup: which connected screen shows the audience output (the
// "main" role), which the stage display ("stage"), and which nothing
// ("none"). The operator's screen (the primary) keeps the operator window.
//
// While the setup is open every screen shows a large label with its number,
// name and role (drawn by the renderer on its screens and by the operator
// window on the others), so the operator can tell them apart.
//
// Each screen also has an overscan margin (0 to 5 per cent of each side,
// QSettings "screens/overscan", by screen): the output on it is inset by that
// much, for TVs that crop the edges of their HDMI picture.
//
// Each set of screens remembers its roles (QSettings "screens/setups"), so the
// outputs go back to the right screens at the next start. A set of screens
// seen for the first time needs setting up: the setup opens by itself.
class ScreenSetup : public QObject
{
    Q_OBJECT
    // Rows: number, name, size, role, overscan (per cent), operator (bool), labelHere (bool: the
    // operator window draws this screen's label), and areaX, areaY, areaW,
    // areaH: where the screen is in the arrangement, as fractions of the whole.
    Q_PROPERTY(QObject *screens READ screens CONSTANT)
    Q_PROPERTY(bool open READ isOpen NOTIFY openChanged)
    Q_PROPERTY(int count READ count NOTIFY changed)
    // An output is not on the screen it was given (some desktops, such as
    // Linux on Wayland, decide where windows go): what is wrong, or empty.
    Q_PROPERTY(QString placementWarning READ placementWarning NOTIFY changed)
    // Linux on Wayland: outputs can run through XWayland instead, where a
    // window can be placed on a chosen screen (remembered).
    Q_PROPERTY(bool onWayland READ onWayland CONSTANT)
    Q_PROPERTY(bool viaXWayland READ viaXWayland WRITE setViaXWayland NOTIFY changed)
    // The whole arrangement's width and height, in the rows' fractions.
    Q_PROPERTY(double spanX READ spanX NOTIFY changed)
    Q_PROPERTY(double spanY READ spanY NOTIFY changed)
    // Screen sets (0.4): named assignments of the outputs to screens
    // ("Sunday", "Midweek"), and what the last recall could not do.
    Q_PROPERTY(QStringList setNames READ setNames NOTIFY setsChanged)
    Q_PROPERTY(QString setMessage READ setMessage NOTIFY setsChanged)

public:
    explicit ScreenSetup(QObject *parent = nullptr);

    QObject *screens() { return &m_rows; }
    bool isOpen() const { return m_open; }
    int count() const { return int(m_screens.size()); }
    double spanX() const { return m_spanX; }
    double spanY() const { return m_spanY; }

    // Indexes into QGuiApplication::screens(), or -1 when no screen has the role.
    int mainScreen() const { return indexOf(QStringLiteral("main")); }
    int stageScreen() const { return indexOf(QStringLiteral("stage")); }
    QString role(int index) const;
    // The operator's own screen (its index), or -1.
    int operatorScreen() const { return operatorIndex(); }

    // More than one screen, and this set of screens has not been set up.
    bool needsSetup() const;

    // Gives screen `index` a role ("main", "stage" or "none"). A screen has
    // one role and a role one screen: the screen that had it is left unused.
    Q_INVOKABLE void setRole(int index, const QString &role);
    Q_INVOKABLE void openSetup();
    // The overscan margin of screen `index`, in per cent (0 to 5, in steps
    // of 0.5); remembered for that screen.
    Q_INVOKABLE void setOverscan(int index, double percent);
    double overscan(int index) const;
    // Screen sets, kept in the settings ("screens/sets"): the screen each of
    // the main and stage outputs is on, by screen key. saveSet takes the
    // present assignment under a name (an existing name is replaced).
    // recallSet moves the outputs to the screens saved; an output whose
    // screen is not connected stays where it is and setMessage says which, so
    // a missing screen never blanks the other output. Returns false for an
    // unknown set. The stream output has no screen of its own.
    QStringList setNames() const;
    QString setMessage() const { return m_setMessage; }
    Q_INVOKABLE bool saveSet(const QString &name);
    Q_INVOKABLE bool recallSet(const QString &name);
    Q_INVOKABLE void deleteSet(const QString &name);
    // Closes the setup and remembers the roles for this set of screens.
    Q_INVOKABLE void close();

    // The label for screen `index`: {number, name, role}.
    QJsonObject label(int index) const;

    // Where the outputs really are (screen names, from their status; empty:
    // not running or not known).
    void setActualScreens(const QString &mainScreen, const QString &stageScreen);
    // An output whose screen was unplugged waits for it (it comes back by
    // itself); placementWarning says so.
    void setLostScreens(bool mainLost, bool stageLost);
    QString placementWarning() const;
    bool onWayland() const;
    bool viaXWayland() const { return m_viaXWayland; }
    void setViaXWayland(bool on);
    // Extra arguments for the renderers: "-platform xcb" through XWayland.
    QStringList rendererArguments() const;

    // Which outputs are running, so the operator window draws the labels
    // of the screens no renderer is on.
    void setRunning(bool mainRunning, bool stageRunning);

    // Reads the connected screens again (one was added or removed).
    void refresh();

    // Stable names for a screen and a set of screens, for the settings.
    static QString screenKey(const QScreen *screen);
    static QString setKey(const QStringList &screenKeys);

signals:
    void changed();
    // Through XWayland or not: the outputs restart to take it.
    void placementModeChanged();
    void openChanged();
    void setsChanged();
    // Main or stage moved to another screen (or to none).
    void rolesChanged();
    // Screen `index` has a new overscan margin.
    void overscanChanged(int index);

private:
    int indexOf(const QString &role) const;
    int operatorIndex() const;
    void defaultRoles();
    void restore();
    void save() const;
    void publish();

    QList<QScreen *> m_screens;
    QStringList m_keys;
    QStringList m_roles;
    bool m_open = false;
    bool m_mainRunning = false;
    bool m_stageRunning = false;
    bool m_viaXWayland = false;
    QString m_setMessage;
    QString m_actualMain;
    QString m_actualStage;
    bool m_lostMain = false;
    bool m_lostStage = false;
    double m_spanX = 1;
    double m_spanY = 1;
    RowModel m_rows{{"index", "number", "name", "size", "role", "overscan", "operator", "labelHere", "areaX", "areaY", "areaW", "areaH"}};
};

} // namespace lumen::app
