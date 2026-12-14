#include "lumen/core/logfile.h"

#include "lumen/core/buildinfo.h"

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QMutexLocker>
#include <QStandardPaths>

#include <cstdio>
#include <cstdlib>
#include <memory>

namespace lumen::core {

LogFile::LogFile(const QString &directory, const QString &fileName, qint64 maxBytes, int keep)
    : m_path(QDir(directory).filePath(fileName)), m_maxBytes(maxBytes), m_keep(keep < 1 ? 1 : keep)
{
    QDir().mkpath(directory);
}

LogFile::~LogFile() = default;

bool LogFile::open()
{
    if (m_file.isOpen())
        return true;
    m_file.setFileName(m_path);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Append))
        return false;
    m_size = m_file.size();
    return true;
}

void LogFile::rotate()
{
    m_file.close();
    QFile::remove(m_path + QLatin1Char('.') + QString::number(m_keep - 1));
    for (int i = m_keep - 2; i >= 1; --i)
        QFile::rename(m_path + QLatin1Char('.') + QString::number(i), m_path + QLatin1Char('.') + QString::number(i + 1));
    if (m_keep > 1)
        QFile::rename(m_path, m_path + QLatin1String(".1"));
    else
        QFile::remove(m_path);
    m_size = 0;
}

void LogFile::write(const QString &line)
{
    const QMutexLocker lock(&m_mutex);
    if (!open())
        return;
    QByteArray bytes = line.toUtf8();
    bytes.append('\n');
    if (m_size > 0 && m_size + bytes.size() > m_maxBytes) {
        rotate();
        if (!open())
            return;
    }
    const qint64 written = m_file.write(bytes);
    if (written > 0)
        m_size += written;
    m_file.flush();
}

QString logDirectory()
{
    // The operator's app-local data folder, for both programs (the renderer's
    // own application name would put its log somewhere else).
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1Char('/')
           + organisationName() + QLatin1Char('/') + appName() + QLatin1String("/logs");
}

namespace {

LogFile *g_log = nullptr;

QString levelName(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg: return QStringLiteral("debug");
    case QtInfoMsg: return QStringLiteral("info");
    case QtWarningMsg: return QStringLiteral("warning");
    case QtCriticalMsg: return QStringLiteral("critical");
    case QtFatalMsg: return QStringLiteral("fatal");
    }
    return QStringLiteral("?");
}

void handler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    // A message sent while writing one (from this thread) is not logged again.
    static thread_local bool busy = false;
    const QString formatted = qFormatLogMessage(type, context, message);
    std::fputs(qPrintable(formatted + QLatin1Char('\n')), stderr);
    std::fflush(stderr);
    if (g_log && !busy) {
        busy = true;
        g_log->write(QStringLiteral("%1 [%2] %3: %4")
                         .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")),
                              levelName(type),
                              QString::fromUtf8(context.category ? context.category : "default"),
                              message));
        busy = false;
    }
    if (type == QtFatalMsg)
        std::abort();
}

} // namespace

void installLogFile(const QString &fileName)
{
    if (g_log)
        return;
    g_log = new LogFile(logDirectory(), fileName); // lives to the end of the program
    qInstallMessageHandler(handler);
}

QString tailOfLog(const QString &path, int lines)
{
    QFile file(path);
    if (lines <= 0 || !file.open(QIODevice::ReadOnly))
        return {};
    // Logs are capped at about 1 MB, so reading one whole is fine.
    const QStringList all = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    QStringList kept = all;
    while (!kept.isEmpty() && kept.last().isEmpty())
        kept.removeLast();
    if (kept.size() > lines)
        kept = kept.mid(kept.size() - lines);
    return kept.join(QLatin1Char('\n'));
}

} // namespace lumen::core
