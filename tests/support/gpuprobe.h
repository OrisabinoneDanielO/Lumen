#pragma once

// Whether Qt Quick can draw with a GPU renderer here (OpenGL, Direct3D,
// Metal or Vulkan through Qt RHI, including software rasterisers such as
// llvmpipe or WARP). Glass needs one; machines without (or tests run with
// QT_QUICK_BACKEND=software) skip the glass checks that draw.
//
// A throwaway window is shown and must present a frame; its sceneGraphError
// is connected, so a failing graphics backend is reported here instead of
// ending the program (Qt aborts when nobody listens to that signal).

#include <QDeadlineTimer>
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
    }
    *why = knownWhy;
    return known == 1;
}

} // namespace lumen::test
