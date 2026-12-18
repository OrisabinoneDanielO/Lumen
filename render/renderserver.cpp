#include "renderserver.h"

#include "outputwindow.h"

#include "lumen/core/render/protocol.h"
#include "lumen/core/show/scene.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QLocalSocket>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>

namespace lumen::render {

using namespace lumen::core::render;

RenderServer::RenderServer(OutputWindow &output, bool testMode, QObject *parent)
    : QObject(parent), m_output(output), m_testMode(testMode)
{
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, &RenderServer::onNewConnection);
}

RenderServer::~RenderServer()
{
    // Client sockets are children of m_server and emit disconnected() while it
    // is destroyed, after m_buffers is gone. Detach them first.
    for (auto it = m_buffers.keyBegin(); it != m_buffers.keyEnd(); ++it)
        disconnect(*it, nullptr, this, nullptr);
    m_buffers.clear();
    m_server.close();
}

bool RenderServer::listen(const QString &name, QString *error)
{
    // A live renderer already answering on this name wins; a stale socket
    // file left by a killed renderer is removed.
    QLocalSocket probe;
    probe.connectToServer(name);
    if (probe.waitForConnected(300)) {
        probe.abort();
        if (error)
            *error = QStringLiteral("Another renderer is already running as %1").arg(name);
        return false;
    }
    QLocalServer::removeServer(name);
    if (!m_server.listen(name)) {
        if (error)
            *error = m_server.errorString();
        return false;
    }
    return true;
}

void RenderServer::onNewConnection()
{
    while (QLocalSocket *socket = m_server.nextPendingConnection()) {
        m_buffers.insert(socket, {});
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] { onReadyRead(socket); });
        connect(socket, &QLocalSocket::disconnected, this, [this, socket] {
            // Nothing on screen changes when a client goes away.
            m_buffers.remove(socket);
            socket->deleteLater();
        });
    }
}

void RenderServer::onReadyRead(QLocalSocket *socket)
{
    QByteArray &buffer = m_buffers[socket];
    buffer += socket->readAll();
    if (buffer.size() > maxLineBytes && !buffer.contains('\n')) {
        socket->abort();
        return;
    }

    qsizetype end;
    while ((end = buffer.indexOf('\n')) >= 0) {
        const QByteArray line = buffer.left(end);
        buffer.remove(0, end + 1);
        if (line.trimmed().isEmpty())
            continue;

        const auto request = decode(line);
        QJsonObject reply = request ? handle(*request)
                                    : errorReply(QStringLiteral("Request is not a JSON object"));
        if (request && request->contains(QStringLiteral("id")))
            reply.insert(QStringLiteral("id"), request->value(QStringLiteral("id")));
        socket->write(encode(reply));
        socket->flush();

        if (request && reply.value(QStringLiteral("ok")).toBool()
            && request->value(QStringLiteral("cmd")).toString() == QLatin1String("quit")) {
            socket->waitForBytesWritten(1000);
            QTimer::singleShot(0, this, &RenderServer::quitRequested);
            return;
        }
    }
}

QJsonObject RenderServer::handle(const QJsonObject &request)
{
    // "quit" works from any version, so a newer Lumen can replace this one.
    if (request.value(QStringLiteral("cmd")).toString() == QLatin1String("quit"))
        return okReply();
    const int version = request.value(QStringLiteral("v")).toInt();
    if (version != protocolVersion) {
        return errorReply(QStringLiteral("Unsupported protocol version %1 (renderer speaks %2)")
                              .arg(version)
                              .arg(protocolVersion));
    }

    const QString command = request.value(QStringLiteral("cmd")).toString();

    if (command == QLatin1String("scene")) {
        const auto scene = core::show::sceneFromJson(request.value(QStringLiteral("scene")).toObject());
        if (!scene)
            return errorReply(QStringLiteral("\"scene\" is missing or malformed"));
        if (scene->sequence < m_output.scene().sequence) {
            return errorReply(QStringLiteral("Stale scene %1: %2 is already on air")
                                  .arg(scene->sequence)
                                  .arg(m_output.scene().sequence));
        }
        m_output.setScene(*scene);
        return okReply();
    }

    if (command == QLatin1String("video")) {
        const QString action = request.value(QStringLiteral("action")).toString();
        if (action != QLatin1String("pause") && action != QLatin1String("play") && action != QLatin1String("seek"))
            return errorReply(QStringLiteral("\"video\" needs \"action\": pause, play or seek"));
        m_output.videoControl(action, qMax<qint64>(0, request.value(QStringLiteral("positionMs")).toInteger()));
        return okReply();
    }

    if (command == QLatin1String("identify")) {
        m_output.setIdentify(request.value(QStringLiteral("identify")).toObject());
        return okReply();
    }

    // Moves the window to screen "index" (fullscreen), or to a window on the
    // operator's screen with "windowed": true. The scene stays as it is.
    if (command == QLatin1String("screen")) {
        if (m_output.kind() == OutputWindow::Kind::Stream)
            return errorReply(QStringLiteral("a stream output has no screen"));
        const QList<QScreen *> screens = QGuiApplication::screens();
        if (request.value(QStringLiteral("windowed")).toBool()) {
            m_output.place(QGuiApplication::primaryScreen(), false);
            return okReply();
        }
        const int index = request.value(QStringLiteral("index")).toInt(-1);
        if (index < 0 || index >= screens.size())
            return errorReply(QStringLiteral("There is no screen %1").arg(index));
        // Already there: nothing to do, so the picture does not flicker.
        if (QQuickWindow *window = m_output.window();
            window && window->screen() == screens.at(index) && window->visibility() == QWindow::FullScreen)
            return okReply();
        m_output.place(screens.at(index), true);
        return okReply();
    }

    if (command == QLatin1String("overscan")) {
        if (m_output.kind() == OutputWindow::Kind::Stream)
            return errorReply(QStringLiteral("a stream output has no screen to inset"));
        const QJsonValue percent = request.value(QStringLiteral("percent"));
        if (!percent.isDouble() || percent.toDouble() < 0 || percent.toDouble() > 5)
            return errorReply(QStringLiteral("\"overscan\" needs \"percent\" from 0 to 5"));
        m_output.setOverscan(percent.toDouble());
        return okReply();
    }

    if (command == QLatin1String("stage")) {
        if (m_output.kind() != OutputWindow::Kind::Stage)
            return errorReply(QStringLiteral("\"stage\" is for stage displays (lumen-render --stage)"));
        m_output.setStage(request.value(QStringLiteral("stage")).toObject());
        return okReply();
    }

    // Stream outputs: lyrics and scripture as a lower third (off: as before).
    if (command == QLatin1String("lyrics")) {
        if (m_output.kind() != OutputWindow::Kind::Stream)
            return errorReply(QStringLiteral("\"lyrics\" is for stream outputs (lumen-render --stream)"));
        m_output.setLyrics(request.value(QStringLiteral("lyrics")).toObject());
        return okReply();
    }

    if (command == QLatin1String("texts")) {
        if (!m_testMode)
            return errorReply(QStringLiteral("\"texts\" is only available with --test-mode"));
        return okReply({{QStringLiteral("texts"),
                         QJsonObject::fromVariantMap(m_output.visibleTexts(request.value(QStringLiteral("prefix")).toString()))}});
    }

    if (command == QLatin1String("preload")) {
        const QString path = request.value(QStringLiteral("video")).toString();
        if (path.isEmpty())
            return errorReply(QStringLiteral("\"preload\" needs a \"video\""));
        m_output.preload(path);
        return okReply();
    }

    if (command == QLatin1String("getScene"))
        return okReply({{QStringLiteral("scene"), core::show::toJson(m_output.scene())}});

    if (command == QLatin1String("clock")) {
        if (!m_testMode)
            return errorReply(QStringLiteral("\"clock\" is only available with --test-mode"));
        const QString mode = request.value(QStringLiteral("mode")).toString();
        if (mode == QLatin1String("manual") || mode == QLatin1String("real")) {
            m_output.setManualClock(mode == QLatin1String("manual"));
            return okReply();
        }
        if (request.contains(QStringLiteral("advanceMs"))) {
            if (!m_output.advanceClock(request.value(QStringLiteral("advanceMs")).toInteger()))
                return errorReply(QStringLiteral("The clock is not manual"));
            return okReply();
        }
        if (request.contains(QStringLiteral("wallMs"))) {
            m_output.setWallClock(request.value(QStringLiteral("wallMs")).toInteger());
            return okReply();
        }
        return errorReply(QStringLiteral("\"clock\" needs \"mode\", \"advanceMs\" or \"wallMs\""));
    }

    if (command == QLatin1String("status")) {
        const VideoStats video = m_output.videoStats();
        const QJsonObject videoJson{{"frames", qint64(video.frames)},
                                    {"dropped", qint64(video.dropped)},
                                    {"loops", qint64(video.loops)},
                                    {"stalls", qint64(video.stalls)},
                                    {"gpuFrames", qint64(video.gpuFrames)},
                                    {"gaps", qint64(video.gaps)},
                                    {"lateFrames", qint64(video.lateFrames)},
                                    {"maxGapMs", video.maxGapMs},
                                    {"startMs", video.startMs},
                                    {"starts", qint64(video.starts)},
                                    {"playing", m_output.videosPlaying()}};
        const QJsonObject timeline = m_output.timelineStatus();
        const OutputWindow::Timing timing = m_output.timing();
        const QJsonObject timingJson{{"tickMaxGapMs", timing.tickMaxGapMs},
                                     {"tickStalls", qint64(timing.tickStalls)},
                                     {"swapMaxGapMs", timing.swapMaxGapMs},
                                     {"swapStalls", qint64(timing.swapStalls)}};
        return okReply({{QStringLiteral("frames"), qint64(m_output.framesPresented())},
                        {QStringLiteral("video"), videoJson},
                        {QStringLiteral("timing"), timingJson},
                        {QStringLiteral("presentedSequence"), qint64(m_output.presentedSequence())},
                        {QStringLiteral("pid"), QCoreApplication::applicationPid()},
                        {QStringLiteral("kind"), m_output.kind() == OutputWindow::Kind::Stage    ? QStringLiteral("stage")
                                                 : m_output.kind() == OutputWindow::Kind::Stream ? QStringLiteral("stream")
                                                                                                 : QStringLiteral("audience")},
                        {QStringLiteral("stream"), m_output.streamStatus()},
                        {QStringLiteral("timeline"), timeline},
                        {QStringLiteral("screen"), m_output.screenName()},
                        {QStringLiteral("screenLost"), m_output.screenLost()},
                        {QStringLiteral("identify"), m_output.identify()},
                        {QStringLiteral("overscan"), m_output.overscan()},
                        {QStringLiteral("videoErrors"), m_output.videoErrors()},
                        {QStringLiteral("videoPosition"), m_output.videoPosition()},
                        {QStringLiteral("keepAwake"), m_output.keepingAwake()},
                        {QStringLiteral("server"), m_server.serverName()}});
    }

    if (command == QLatin1String("grab")) {
        if (!m_testMode)
            return errorReply(QStringLiteral("\"grab\" is only available with --test-mode"));
        const QString path = request.value(QStringLiteral("path")).toString();
        if (path.isEmpty())
            return errorReply(QStringLiteral("\"grab\" needs a \"path\""));
        const QImage frame = m_output.grab();
        if (frame.isNull() || !frame.save(path))
            return errorReply(QStringLiteral("Could not save the frame to %1").arg(path));
        return okReply({{QStringLiteral("width"), frame.width()},
                        {QStringLiteral("height"), frame.height()}});
    }

    if (command == QLatin1String("quit"))
        return okReply();

    return errorReply(QStringLiteral("Unknown command \"%1\"").arg(command));
}

} // namespace lumen::render
