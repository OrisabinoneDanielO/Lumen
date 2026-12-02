#pragma once

// Whether Qt Quick can draw with a GPU renderer here (OpenGL, Direct3D,
// Metal or Vulkan through Qt RHI, including software rasterisers such as
// llvmpipe or WARP). Glass needs one; machines without (or tests run with
// QT_QUICK_BACKEND=software) skip the glass checks that draw.
//
// The probe runs in a child process (lumen_gpu_probe, tests/support/
// gpuprobe_main.cpp, built next to the tests and named by LUMEN_GPU_PROBE):
// it draws what glass uses (a blur, a cached texture, a shader effect) and
// must present frames. A backend that crashes or aborts there (macOS's
// offscreen platform with Qt RHI crashed in-process on CI, 2026-12-02) only
// ends the probe; the test then skips and says why. Without LUMEN_GPU_PROBE
// a throwaway window in this process is used, its sceneGraphError connected
// (Qt aborts when nobody listens to that signal).

#include <QDeadlineTimer>
#include <QProcess>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTest>

namespace lumen::test {

inline bool gpuRendererAvailable(QString *why)
{
    if (QQuickWindow::graphicsApi() == QSGRendererInterface::Software
        || qEnvironmentVariable("QT_QUICK_BACKEND") == QLatin1String("software")) {
        *why = QStringLiteral("Qt Quick uses the software renderer");
        return false;
    }
    static int known = -1; // the answer does not change within a run
    static QString knownWhy;
    if (known < 0) {
#ifdef LUMEN_GPU_PROBE
        QProcess probe;
        probe.setProcessChannelMode(QProcess::MergedChannels);
        probe.start(QStringLiteral(LUMEN_GPU_PROBE), {});
        if (!probe.waitForStarted(10000)) {
            known = 0;
            knownWhy = QStringLiteral("the GPU probe did not start: ") + probe.errorString();
        } else {
            if (!probe.waitForFinished(30000)) {
                probe.kill();
                probe.waitForFinished(2000);
            }
            const QString said = QString::fromLocal8Bit(probe.readAll()).trimmed();
            if (probe.exitStatus() == QProcess::CrashExit) {
                known = 0;
                knownWhy = QStringLiteral("the GPU probe crashed (%1)").arg(said.isEmpty() ? probe.errorString() : said);
            } else {
                known = probe.exitCode() == 0 ? 1 : 0;
                knownWhy = known ? QString()
                                 : QStringLiteral("the GPU probe exited with %1: %2").arg(probe.exitCode()).arg(said);
            }
        }
#else
        QQuickWindow probe;
        probe.resize(64, 64);
        bool failed = false;
        bool swapped = false;
        QObject::connect(&probe, &QQuickWindow::sceneGraphError, &probe,
                         [&](QQuickWindow::SceneGraphError, const QString &message) {
                             failed = true;
                             knownWhy = message;
                         });
        QObject::connect(&probe, &QQuickWindow::frameSwapped, &probe, [&] { swapped = true; });
        probe.show();
        QDeadlineTimer deadline(5000);
        while (!failed && !swapped && !deadline.hasExpired())
            QTest::qWait(20);
        if (!failed && !swapped)
            knownWhy = QStringLiteral("no frame was drawn");
        known = (!failed && swapped && probe.rendererInterface()
                 && probe.rendererInterface()->graphicsApi() != QSGRendererInterface::Software)
                    ? 1 : 0;
        if (!known && knownWhy.isEmpty())
            knownWhy = QStringLiteral("Qt Quick fell back to the software renderer");
        probe.hide();
#endif
    }
    *why = knownWhy;
    return known == 1;
}

// A graphics failure in a test's own window: reported as a warning (and so
// in the test's output) instead of Qt aborting the program unannounced.
inline void reportSceneGraphErrors(QQuickWindow *window)
{
    if (!window)
        return;
    QObject::connect(window, &QQuickWindow::sceneGraphError, window,
                     [](QQuickWindow::SceneGraphError error, const QString &message) {
                         qWarning("scene graph error %d: %s", int(error), qPrintable(message));
                     });
}

} // namespace lumen::test
