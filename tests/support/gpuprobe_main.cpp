// lumen_gpu_probe: can Qt Quick draw the glass look here? Run by the glass
// tests in a child process (tests/support/gpuprobe.h), so that a graphics
// backend that crashes (macOS's offscreen platform asked for Qt RHI did,
// 2026-12-02) or aborts only ends this probe, and the tests skip with its
// reason instead of dying.
//
// It shows a small window drawing what the glass look uses (a MultiEffect
// blur, a ShaderEffectSource cached with live: false, a ShaderEffect showing
// it) and waits for three frames. Exit codes: 0 a GPU renderer drew them;
// 2 Qt Quick drew with its software renderer; 3 a scene graph error; 4 no
// frame in time; 5 the QML did not load; 6 frames were drawn but could not
// be shown (no swapchain: Windows CI runners have no display for D3D11,
// 2026-12-02). The reason is printed either way.

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTimer>

#include <cstdio>

namespace {
// Qt reports a window it cannot show only as warnings ("Failed to create
// D3D11 swapchain", "Failed to present"); frames still count as swapped.
QString g_unshown;
QtMessageHandler g_previous = nullptr;
void watch(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (g_unshown.isEmpty()
        && (message.contains(QLatin1String("swapchain"), Qt::CaseInsensitive)
            || message.contains(QLatin1String("Failed to present"))))
        g_unshown = message;
    if (g_previous)
        g_previous(type, context, message);
}
} // namespace

int main(int argc, char *argv[])
{
    g_previous = qInstallMessageHandler(watch);
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;
    engine.loadData(R"(
import QtQuick
import QtQuick.Effects
Window {
    width: 160; height: 120; visible: true
    Rectangle {
        id: scene
        anchors.fill: parent
        color: "#1E1A17"
        Rectangle { x: 20; y: 20; width: 60; height: 60; radius: 30; color: "#8C8A5A" }
    }
    MultiEffect {
        id: blurred
        source: scene
        anchors.fill: parent
        autoPaddingEnabled: false
        blurEnabled: true
        blur: 1.0
        blurMax: 32
    }
    ShaderEffectSource { id: cache; sourceItem: blurred; hideSource: true; live: false; visible: false }
    ShaderEffect { anchors.fill: parent; property variant source: cache }
}
)");
    if (engine.rootObjects().isEmpty()) {
        std::printf("the probe's QML did not load (QtQuick.Effects missing?)\n");
        return 5;
    }
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!window) {
        std::printf("no window\n");
        return 5;
    }
    int code = 4;
    int frames = 0;
    QObject::connect(window, &QQuickWindow::sceneGraphError, window,
                     [&](QQuickWindow::SceneGraphError, const QString &message) {
                         std::printf("scene graph error: %s\n", qPrintable(message));
                         code = 3;
                         app.quit();
                     });
    QObject::connect(window, &QQuickWindow::frameSwapped, window, [&] {
        if (++frames < 3) {
            window->update();
            return;
        }
        const QSGRendererInterface *renderer = window->rendererInterface();
        if (!g_unshown.isEmpty()) {
            std::printf("frames could not be shown: %s\n", qPrintable(g_unshown));
            code = 6;
        } else if (renderer && renderer->graphicsApi() != QSGRendererInterface::Software) {
            std::printf("GPU renderer (graphics API %d)\n", int(renderer->graphicsApi()));
            code = 0;
        } else {
            std::printf("Qt Quick fell back to the software renderer\n");
            code = 2;
        }
        app.quit();
    });
    QTimer::singleShot(15000, &app, [&] {
        std::printf("no frame was drawn in 15 s\n");
        app.quit();
    });
    app.exec();
    std::fflush(stdout);
    return code;
}
