#include "framemonitor.h"

#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QQuickWindow>
#include <QScreen>

#include <algorithm>
#include <memory>

namespace lumen::app {

namespace {

// One steady clock for the whole process (milliseconds).
qint64 steadyNow()
{
    static QElapsedTimer clock = [] {
        QElapsedTimer t;
        t.start();
        return t;
    }();
    return clock.elapsed();
}

} // namespace

FrameMonitor::FrameMonitor(QObject *parent)
    : QObject(parent)
{
}

void FrameMonitor::setRefreshRate(double hz)
{
    m_limitMs = hz > 1.0 ? std::max(baseLimitMs, 1.5 * 1000.0 / hz) : baseLimitMs;
}

void FrameMonitor::watch(QQuickWindow *window)
{
    for (const auto &c : std::as_const(m_connections))
        disconnect(c);
    m_connections.clear();
    m_window = window;
    if (!window)
        return;
    if (window->screen())
        setRefreshRate(window->screen()->refreshRate());
    // The frame is timed on the render thread (direct connections), then
    // handed to this object's thread.
    auto started = std::make_shared<QElapsedTimer>();
    m_connections << connect(window, &QQuickWindow::beforeFrameBegin, window, [started] { started->start(); },
                             Qt::DirectConnection);
    m_connections << connect(window, &QQuickWindow::afterFrameEnd, window, [this, started] {
        if (!started->isValid())
            return;
        const double ms = double(started->nsecsElapsed()) / 1e6;
        const qint64 now = steadyNow();
        QMetaObject::invokeMethod(this, [this, ms, now] { recordFrame(ms, now); }, Qt::QueuedConnection);
    }, Qt::DirectConnection);
    m_connections << connect(window, &QWindow::screenChanged, this, [this](QScreen *screen) {
        if (screen)
            setRefreshRate(screen->refreshRate());
    });
}

void FrameMonitor::setArmed(bool armed)
{
    if (armed == m_armed)
        return;
    m_armed = armed;
    m_samples.clear();
    m_armedAt = -1; // set by the first frame after arming
}

void FrameMonitor::recordFrame(double durationMs, qint64 nowMs)
{
    if (!m_armed || m_slow)
        return;
    if (m_armedAt < 0)
        m_armedAt = nowMs;
    if (nowMs - m_armedAt < warmUpMs)
        return;
    m_samples.append({nowMs, durationMs});
    while (!m_samples.isEmpty() && nowMs - m_samples.constFirst().at > spanMs)
        m_samples.removeFirst();
    // A full window's worth of frames: most of the last three seconds was
    // spent drawing (idle windows draw nothing and are never judged).
    if (m_samples.size() < minFrames || nowMs - m_samples.constFirst().at < spanMs * 2 / 3)
        return;
    QList<double> times;
    times.reserve(m_samples.size());
    for (const Sample &s : std::as_const(m_samples))
        times.append(s.ms);
    const auto middle = times.begin() + times.size() / 2;
    std::nth_element(times.begin(), middle, times.end());
    m_lastMedian = *middle;
    if (m_lastMedian > m_limitMs) {
        m_slow = true;
        m_samples.clear();
        qInfo("Glass turned off for this session: frames took %.1f ms (median of the last %lld s; limit %.1f ms)",
              m_lastMedian, spanMs / 1000, m_limitMs);
        emit slowChanged();
    }
}

} // namespace lumen::app
