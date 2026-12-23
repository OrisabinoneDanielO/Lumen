#include "diagnostics.h"

#include "lumen/core/buildinfo.h"
#include "lumen/core/logfile.h"

#include <QClipboard>
#include <QDate>
#include <QDebug>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>

namespace lumen::app {

namespace {

QString section(const QString &title, const QString &body)
{
    return QStringLiteral("== %1 ==\n%2\n\n").arg(title, body);
}

QString graphicsApiText()
{
    QString text;
    QDebug(&text).noquote() << QQuickWindow::graphicsApi();
    return text.trimmed();
}

QString yesNo(bool on)
{
    return on ? QStringLiteral("yes") : QStringLiteral("no");
}

} // namespace

Diagnostics::VideoDecode Diagnostics::videoDecodeFromLog(const QString &renderLogTail)
{
    VideoDecode result = VideoDecode::Unknown;
    for (const QString &line : renderLogTail.split(QLatin1Char('\n'))) {
        const int at = line.indexOf(QLatin1String("video decode: "));
        if (at < 0)
            continue;
        const QString what = line.mid(at + 14);
        if (what.startsWith(QLatin1String("hardware")))
            result = VideoDecode::Hardware;
        else if (what.startsWith(QLatin1String("software")))
            result = VideoDecode::Software;
    }
    return result;
}

QString Diagnostics::expectedHardwareDecoder()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("D3D11VA / DXVA2");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("VideoToolbox");
#else
    return QStringLiteral("VAAPI");
#endif
}

QString Diagnostics::videoSection(VideoDecode decode)
{
    QString text = QStringLiteral("Video backend: %1\nHardware decoder expected here: %2")
                       .arg(qEnvironmentVariableIsSet("QT_MEDIA_BACKEND") ? qEnvironmentVariable("QT_MEDIA_BACKEND")
                                                                         : QStringLiteral("ffmpeg (default)"),
                            expectedHardwareDecoder());
    const QByteArray types = qgetenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES");
    if (!types.isEmpty())
        text += QStringLiteral("\nQT_FFMPEG_DECODING_HW_DEVICE_TYPES: %1").arg(QString::fromLatin1(types));
    if (qEnvironmentVariableIsSet("QT_DISABLE_HW_TEXTURES_CONVERSION"))
        text += QStringLiteral("\nQT_DISABLE_HW_TEXTURES_CONVERSION is set (hardware decoding is turned off)");
    switch (decode) {
    case VideoDecode::Hardware:
        text += QStringLiteral("\nLast video: decoded with the graphics card (hardware)");
        break;
    case VideoDecode::Software:
        text += QStringLiteral("\nLast video: decoded in software (on the processor)");
        text += QStringLiteral("\nWARNING: video is being decoded in software, which can make big videos stutter. "
                               "Update the graphics driver, or use a smaller video (720p H.264).");
        break;
    case VideoDecode::Unknown:
        text += QStringLiteral("\nLast video: no video has been shown yet (play one, then copy diagnostics again)");
        break;
    }
    return text;
}

QString Diagnostics::rhiBackendName()
{
    switch (QQuickWindow::graphicsApi()) {
    case QSGRendererInterface::Direct3D11:
        return QStringLiteral("Direct3D 11");
    case QSGRendererInterface::Direct3D12:
        return QStringLiteral("Direct3D 12");
    case QSGRendererInterface::Metal:
        return QStringLiteral("Metal");
    case QSGRendererInterface::Vulkan:
        return QStringLiteral("Vulkan");
    case QSGRendererInterface::OpenGL:
        return QStringLiteral("OpenGL");
    case QSGRendererInterface::Software:
        return QStringLiteral("Software");
    default:
        return QStringLiteral("other");
    }
}

QString Diagnostics::scaleFactorsText()
{
    QStringList parts;
    for (const QScreen *screen : QGuiApplication::screens())
        parts << QStringLiteral("%1: %2").arg(screen->name()).arg(screen->devicePixelRatio());
    QString text = parts.isEmpty() ? QStringLiteral("none") : parts.join(QStringLiteral(", "));
    const QByteArray forced = qgetenv("QT_SCALE_FACTOR");
    if (!forced.isEmpty())
        text += QStringLiteral(" (QT_SCALE_FACTOR=%1)").arg(QString::fromLatin1(forced));
    return text;
}

Diagnostics::Diagnostics(QObject *parent) : Diagnostics(Options(), parent) {}

Diagnostics::Diagnostics(const Options &options, QObject *parent) : QObject(parent), m_options(options)
{
    if (m_options.logDirectory.isEmpty())
        m_options.logDirectory = core::logDirectory();
    if (m_options.targetDirectory.isEmpty())
        m_options.targetDirectory = defaultTargetDirectory();
    if (m_options.home.isEmpty())
        m_options.home = QDir::homePath();
}

Diagnostics::VideoDecode Diagnostics::lastVideoDecode() const
{
    const QString renderLog = QDir(m_options.logDirectory).filePath(QStringLiteral("lumen-render.log"));
    return videoDecodeFromLog(core::tailOfLog(renderLog, m_options.logLines));
}

QString Diagnostics::defaultTargetDirectory()
{
    for (const auto location : {QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation}) {
        const QString dir = QStandardPaths::writableLocation(location);
        if (!dir.isEmpty() && QFileInfo(dir).isDir())
            return dir;
    }
    return QDir::homePath();
}

QString Diagnostics::withoutHome(const QString &text, const QString &home)
{
    QString result = text;
    const QString clean = QDir::cleanPath(home);
    if (clean.size() > 1) {
        result.replace(clean, QStringLiteral("~"));
        const QString native = QDir::toNativeSeparators(clean);
        if (native != clean)
            result.replace(native, QStringLiteral("~"));
    }
    return result;
}

QString Diagnostics::report() const
{
    QString out;
    out += QStringLiteral("Lumen Presenter diagnostics\nCreated %1\n\n").arg(QDateTime::currentDateTime().toString(Qt::ISODate));

    out += section(QStringLiteral("Lumen"),
                   QStringLiteral("Version: %1\nQt: %2 (built with %3)")
                       .arg(core::version(), QString::fromLatin1(qVersion()), QStringLiteral(QT_VERSION_STR)));

    out += section(QStringLiteral("System"),
                   QStringLiteral("OS: %1\nKernel: %2 %3\nCPU architecture: %4\nPlatform plugin: %5")
                       .arg(QSysInfo::prettyProductName(), QSysInfo::kernelType(), QSysInfo::kernelVersion(),
                            QSysInfo::currentCpuArchitecture(), QGuiApplication::platformName()));

    // The operator window's API; the renderer logs its own at each start
    // ("graphics API", found in its log below).
    QString graphics = QStringLiteral("Operator window graphics API: %1")
                           .arg(graphicsApiText());
    const QByteArray backend = qgetenv("QT_QUICK_BACKEND");
    if (!backend.isEmpty())
        graphics += QStringLiteral("\nQT_QUICK_BACKEND: %1").arg(QString::fromLatin1(backend));
    const QByteArray rhi = qgetenv("QSG_RHI_BACKEND");
    if (!rhi.isEmpty())
        graphics += QStringLiteral("\nQSG_RHI_BACKEND: %1").arg(QString::fromLatin1(rhi));
    graphics += QStringLiteral("\nGPU/RHI backend: %1\nDisplay scale factors: %2").arg(rhiBackendName(), scaleFactorsText());
    graphics += QStringLiteral("\nGPU adapter: not queried by the operator window");
    const QString renderLog = QDir(m_options.logDirectory).filePath(QStringLiteral("lumen-render.log"));
    const QString renderTail = core::tailOfLog(renderLog, m_options.logLines);
    QString renderGraphics;
    for (const QString &line : renderTail.split(QLatin1Char('\n'))) {
        if (line.contains(QLatin1String("graphics API")))
            renderGraphics = line.section(QLatin1String("] "), 1); // the last start wins
    }
    graphics += QStringLiteral("\nOutput process (from its log): %1")
                    .arg(renderGraphics.isEmpty() ? QStringLiteral("not logged yet") : renderGraphics);
    out += section(QStringLiteral("Graphics"), graphics);

    out += section(QStringLiteral("Video"), videoSection(videoDecodeFromLog(renderTail)));

    QStringList screens;
    for (const QScreen *screen : QGuiApplication::screens()) {
        const QRect g = screen->geometry();
        screens << QStringLiteral("%1: %2x%3 at %4,%5, scale %6, %7 Hz%8")
                       .arg(screen->name())
                       .arg(g.width())
                       .arg(g.height())
                       .arg(g.x())
                       .arg(g.y())
                       .arg(screen->devicePixelRatio())
                       .arg(screen->refreshRate())
                       .arg(screen == QGuiApplication::primaryScreen() ? QStringLiteral(" (primary)") : QString());
    }
    out += section(QStringLiteral("Screens"), screens.isEmpty() ? QStringLiteral("none") : screens.join(QLatin1Char('\n')));

    QSettings settings;
    const QString lang = m_options.language ? m_options.language() : settings.value(QStringLiteral("ui/language")).toString();
    out += section(QStringLiteral("Language"),
                   QStringLiteral("UI language: %1\nSystem locale: %2")
                       .arg(lang.isEmpty() ? QStringLiteral("system default") : lang, QLocale::system().name()));

    const QString setups = QString::fromUtf8(settings.value(QStringLiteral("screens/setups")).toByteArray());
    out += section(QStringLiteral("Outputs"),
                   QStringLiteral("Main output enabled: %1\nStage display enabled: %2\nStream output enabled: %3\n"
                                  "Screen assignments: %4")
                       .arg(yesNo(settings.value(QStringLiteral("output/enabled"), true).toBool()),
                            yesNo(settings.value(QStringLiteral("stage/enabled"), false).toBool()),
                            yesNo(settings.value(QStringLiteral("stream/enabled"), false).toBool()),
                            setups.isEmpty() ? QStringLiteral("none saved") : setups));

    const QString operatorLog = QDir(m_options.logDirectory).filePath(QStringLiteral("lumen.log"));
    const QString operatorTail = core::tailOfLog(operatorLog, m_options.logLines);

    // Recent output errors: the warnings and errors of the two logs.
    QStringList problems;
    for (const QString &line : (operatorTail + QLatin1Char('\n') + renderTail).split(QLatin1Char('\n'))) {
        if (line.contains(QLatin1String("[warning]")) || line.contains(QLatin1String("[critical]"))
            || line.contains(QLatin1String("[fatal]")))
            problems << line;
    }
    if (problems.size() > 30)
        problems = problems.mid(problems.size() - 30);
    out += section(QStringLiteral("Recent warnings and errors"),
                   problems.isEmpty() ? QStringLiteral("none logged") : problems.join(QLatin1Char('\n')));

    out += section(QStringLiteral("Log: lumen.log (last %1 lines)").arg(m_options.logLines),
                   operatorTail.isEmpty() ? QStringLiteral("(empty)") : operatorTail);
    out += section(QStringLiteral("Log: lumen-render.log (last %1 lines)").arg(m_options.logLines),
                   renderTail.isEmpty() ? QStringLiteral("(empty)") : renderTail);

    return withoutHome(out, m_options.home);
}

bool Diagnostics::save()
{
    QDir().mkpath(m_options.targetDirectory);
    const QString path = QDir(m_options.targetDirectory)
                             .filePath(QStringLiteral("lumen-diagnostics-%1.txt")
                                           .arg(QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd"))));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text) || file.write(report().toUtf8()) < 0) {
        m_savedPath.clear();
        m_status = tr("Could not save the diagnostics to %1.")
                       .arg(withoutHome(QDir::toNativeSeparators(path), m_options.home));
        emit changed();
        return false;
    }
    file.close();
    // The full path in the system's own form (C:\Users\... on Windows), so
    // it can be pasted into a file dialog or Explorer as it is.
    m_savedPath = QDir::toNativeSeparators(path);
    if (QClipboard *clipboard = QGuiApplication::clipboard())
        clipboard->setText(m_savedPath);
    m_status = tr("Saved to %1 (the path is copied). Attach this file to your bug report.").arg(m_savedPath);
    emit changed();
    return true;
}

} // namespace lumen::app
