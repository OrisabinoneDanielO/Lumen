#pragma once

#include <QList>
#include <QObject>
#include <QPointer>

class QQuickWindow;

namespace lumen::app {

// Watches how long the operator window takes to draw a frame while glass is
// drawn (docs/plans/appearance-liquid-glass.md, Phase 3: "off when frames
// get slow"). A frame is timed from QQuickWindow::beforeFrameBegin to
// afterFrameEnd (on the render thread; it includes waiting for the display,
// so a smooth 60 Hz window measures about 16 ms and idle time is never
// counted). When the median of the last 3 seconds' frames (at least 20 of
// them) is over the limit, slow() becomes true and stays true for the rest
// of the session: glass is then turned off and never flips back and forth.
//
// The limit is 25 ms, or 1.5 frames of the screen's own rate where that is
// slower (a 30 Hz screen is not "slow"). The first second after arming is
// not counted (shaders are compiled then).
class FrameMonitor : public QObject
{
    Q_OBJECT

public:
    explicit FrameMonitor(QObject *parent = nullptr);

    // Times this window's frames from now on (one window at a time).
    void watch(QQuickWindow *window);

    // Frames count only while armed (glass drawn); arming starts afresh.
    void setArmed(bool armed);
    bool armed() const { return m_armed; }

    // One frame that took `durationMs`, finished at `nowMs` on a steady
    // clock. The window's frames come in here; tests feed their own.
    void recordFrame(double durationMs, qint64 nowMs);

    bool slow() const { return m_slow; }
    double limitMs() const { return m_limitMs; }
    void setRefreshRate(double hz);
    // The median of the frames in the last window, for the log and tests.
    double lastMedian() const { return m_lastMedian; }

    static constexpr qint64 spanMs = 3000;
    static constexpr qint64 warmUpMs = 1000;
    static constexpr int minFrames = 20;
    static constexpr double baseLimitMs = 25.0;

signals:
    void slowChanged();

private:
    struct Sample
    {
        qint64 at;
        double ms;
    };
    QList<Sample> m_samples;
    QPointer<QQuickWindow> m_window;
    QList<QMetaObject::Connection> m_connections;
    bool m_armed = false;
    bool m_slow = false;
    qint64 m_armedAt = -1;
    double m_limitMs = baseLimitMs;
    double m_lastMedian = 0;
};

} // namespace lumen::app
