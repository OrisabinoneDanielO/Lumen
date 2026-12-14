#pragma once

#include <QFile>
#include <QMutex>
#include <QString>

namespace lumen::core {

// A rolling log file: lumen.log is rotated at maxBytes into lumen.log.1 and
// so on, keeping `keep` files in all (lumen.log and .1 to .(keep-1)).
// Thread-safe; never throws or crashes if the folder cannot be written (it
// then writes nothing).
class LogFile
{
public:
    LogFile(const QString &directory, const QString &fileName, qint64 maxBytes = 1024 * 1024, int keep = 5);
    ~LogFile();

    // Appends one line (a newline is added).
    void write(const QString &line);
    QString path() const { return m_path; }

private:
    void rotate();
    bool open();

    QString m_path;
    qint64 m_maxBytes;
    int m_keep;
    QMutex m_mutex;
    QFile m_file;
    qint64 m_size = 0;
};

// Where the log files live: <app local data>/logs.
QString logDirectory();

// Sends Qt's messages (qDebug and the rest) to <logDirectory>/<fileName> as
// well as to stderr (as Qt prints them). Call once, early, in main().
void installLogFile(const QString &fileName);

// The last `lines` lines of a log file (empty if it does not exist).
QString tailOfLog(const QString &path, int lines);

} // namespace lumen::core
