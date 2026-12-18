#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class QProcess;
class QQuickWindow;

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
class FrameMonitor;

// Motion and contrast (Phase 4 and "Motion and detail"): "reduce motion" and
// "high contrast" each follow the computer ("system", the default) or are
// set "on" or "off" in Plan ▾ → Appearance; saved as "ui/reduceMotion" and
// "ui/highContrast". Reduce motion turns every animation off; high contrast
// draws solid surfaces with stronger borders (and no glass).
//
// Glass also goes off for the session when frames get slow (FrameMonitor):
// slowFrames, and the menu says "Off: this computer is slow to draw it".
class Appearance : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(bool glass READ glass WRITE setGlass NOTIFY glassChanged)
    Q_PROPERTY(bool reduceTransparency READ reduceTransparency NOTIFY reduceTransparencyChanged)
    Q_PROPERTY(bool softwareRenderer READ softwareRenderer CONSTANT)
    Q_PROPERTY(QString reduceMotionChoice READ reduceMotionChoice WRITE setReduceMotionChoice NOTIFY reduceMotionChanged)
    Q_PROPERTY(bool reduceMotion READ reduceMotion NOTIFY reduceMotionChanged)
    Q_PROPERTY(bool systemReduceMotion READ systemReduceMotion NOTIFY reduceMotionChanged)
    Q_PROPERTY(QString highContrastChoice READ highContrastChoice WRITE setHighContrastChoice NOTIFY highContrastChanged)
    Q_PROPERTY(bool highContrast READ highContrast NOTIFY highContrastChanged)
    Q_PROPERTY(bool systemHighContrast READ systemHighContrast NOTIFY highContrastChanged)
    // Whether the window draws glass now (set by Main.qml): frames are timed
    // only then.
    Q_PROPERTY(bool glassDrawn READ glassDrawn WRITE setGlassDrawn NOTIFY glassDrawnChanged)
    Q_PROPERTY(bool slowFrames READ slowFrames NOTIFY slowFramesChanged)

public:
    explicit Appearance(QObject *parent = nullptr);
    ~Appearance() override;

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

    // "system", "on" or "off" (anything else is ignored).
    QString reduceMotionChoice() const { return m_reduceMotionChoice; }
    void setReduceMotionChoice(const QString &choice);
    bool reduceMotion() const;
    bool systemReduceMotion() const { return m_systemReduceMotion; }
    void setSystemReduceMotion(bool reduce); // tests; refresh() reads the system

    QString highContrastChoice() const { return m_highContrastChoice; }
    void setHighContrastChoice(const QString &choice);
    bool highContrast() const;
    bool systemHighContrast() const { return m_systemHighContrast; }
    void setSystemHighContrast(bool high); // tests; refresh() reads the system

    bool glassDrawn() const { return m_glassDrawn; }
    void setGlassDrawn(bool drawn);
    bool slowFrames() const;
    // Times this window's frames (Main.qml calls it once it is up).
    Q_INVOKABLE void watchFrames(QQuickWindow *window);
    FrameMonitor *frameMonitor() const { return m_frames; }

    // "system", "light" or "dark"; anything else is "system".
    static QString normalised(const QString &mode);
    // What the operating system says (false where it has no such setting).
    // LUMEN_REDUCE_TRANSPARENCY=1 or 0 overrides it.
    static bool systemReducesTransparency();
    // Windows "Show animations" off, macOS "Reduce motion", KDE animation
    // speed "instant", GNOME animations off. LUMEN_REDUCE_MOTION=1/0 overrides.
    static bool systemReducesMotion();
    // Windows high contrast, macOS "Increase contrast", or Qt's own reading
    // (Qt 6.10+). LUMEN_HIGH_CONTRAST=1/0 overrides.
    static bool systemAsksHighContrast();
    static constexpr auto settingsKey = "ui/appearance";
    static constexpr auto glassKey = "ui/glass";
    static constexpr auto reduceMotionKey = "ui/reduceMotion";
    static constexpr auto highContrastKey = "ui/highContrast";

    // The share of the window each resizable panel was given by dragging its
    // border ("plan", "preview", "library"), kept in "ui/panels/<name>" for
    // the next start. Main.qml clamps it, so a share saved on a big window
    // never cuts content on a smaller one. `fallback` when none is saved.
    Q_INVOKABLE double panelShare(const QString &name, double fallback) const;
    Q_INVOKABLE void setPanelShare(const QString &name, double share);
    static constexpr auto panelsGroup = "ui/panels";

    // Which panels are shown (the operator layout): "plan", "preview",
    // "library", "mini" (the small live tile), kept in "ui/layout/<name>".
    // True once the operator has changed the layout (any saved flag or share);
    // until then the window opens in Classic.
    Q_INVOKABLE bool hasLayoutChoice() const;
    Q_INVOKABLE bool layoutFlag(const QString &name, bool fallback) const;
    Q_INVOKABLE void setLayoutFlag(const QString &name, bool on);
    // Saved layouts, kept in "ui/layouts/<layout name>/<key>": the four flags
    // above and the shares "planShare", "previewShare", "libraryShare".
    Q_INVOKABLE QStringList savedLayouts() const;
    Q_INVOKABLE QVariantMap savedLayout(const QString &name) const;
    // False when the name is empty (after trimming, and without slashes).
    Q_INVOKABLE bool saveLayout(const QString &name, const QVariantMap &layout);
    Q_INVOKABLE void deleteLayout(const QString &name);
    // Forgets the current layout's flags and shares (back to Standard).
    Q_INVOKABLE void resetLayout();
    static QString layoutName(const QString &name);
    static constexpr auto layoutGroup = "ui/layout";
    static constexpr auto layoutsGroup = "ui/layouts";

signals:
    void modeChanged();
    void glassChanged();
    void reduceTransparencyChanged();
    void reduceMotionChanged();
    void highContrastChanged();
    void glassDrawnChanged();
    void slowFramesChanged();

private:
    QString m_mode;
    bool m_glass = false;
    bool m_reduceTransparency = false;
    bool m_softwareRenderer = false;
    QString m_reduceMotionChoice;
    bool m_systemReduceMotion = false;
    QString m_highContrastChoice;
    bool m_systemHighContrast = false;
    bool m_glassDrawn = false;
    FrameMonitor *m_frames = nullptr;
    QProcess *m_gnomeQuery = nullptr;
    bool m_gnomeReduceMotion = false;
    void readGnomeAnimations();
};

} // namespace lumen::app
