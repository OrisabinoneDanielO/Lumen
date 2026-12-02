#pragma once

#include <QObject>
#include <QString>

namespace lumen::app {

// The operator window's appearance (Plan ▾ → Appearance): "system" (follow
// the computer's light/dark setting, the default), "light" or "dark"; and
// Glass on or off (off by default). Remembered in QSettings "ui/appearance"
// and "ui/glass"; the Theme singleton (app/ui) does the colours.
//
// Glass is only drawn where it can be: not with Qt Quick's software renderer
// (no blur there, and it is what slow or broken graphics fall back to), and
// not when the computer asks for less transparency (Windows: Personalization
// → Colors → Transparency effects off; macOS: Accessibility → Display →
// Reduce transparency). The switch keeps the operator's wish either way.
class Appearance : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(bool glass READ glass WRITE setGlass NOTIFY glassChanged)
    Q_PROPERTY(bool reduceTransparency READ reduceTransparency NOTIFY reduceTransparencyChanged)
    Q_PROPERTY(bool softwareRenderer READ softwareRenderer CONSTANT)

public:
    explicit Appearance(QObject *parent = nullptr);

    QString mode() const { return m_mode; }
    // Unknown values are ignored (the choice stays as it was).
    void setMode(const QString &mode);

    bool glass() const { return m_glass; }
    void setGlass(bool on);

    // The computer's "reduce transparency" preference, read at start and
    // again whenever Lumen becomes the active program.
    bool reduceTransparency() const { return m_reduceTransparency; }
    void setReduceTransparency(bool reduce); // tests; refresh() reads the system
    Q_INVOKABLE void refresh();

    // Qt Quick draws with its software renderer (QT_QUICK_BACKEND=software,
    // or QQuickWindow::setGraphicsApi(Software) before the window is made).
    bool softwareRenderer() const { return m_softwareRenderer; }

    // "system", "light" or "dark"; anything else is "system".
    static QString normalised(const QString &mode);
    // What the operating system says (false where it has no such setting).
    // LUMEN_REDUCE_TRANSPARENCY=1 or 0 overrides it.
    static bool systemReducesTransparency();
    static constexpr auto settingsKey = "ui/appearance";
    static constexpr auto glassKey = "ui/glass";

signals:
    void modeChanged();
    void glassChanged();
    void reduceTransparencyChanged();

private:
    QString m_mode;
    bool m_glass = false;
    bool m_reduceTransparency = false;
    bool m_softwareRenderer = false;
};

} // namespace lumen::app
