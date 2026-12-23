#pragma once

#include <QObject>
#include <QString>

#include <functional>

namespace lumen::app {

// "Copy diagnostics": one plain-text report about this Lumen and computer
// (versions, system, graphics, screens, language, outputs, the tails of the
// two log files and recent warnings), saved to the Desktop and its path put
// on the clipboard, for sending with a bug report. Nothing personal: the
// home folder is written as "~" and no user name is included.
class Diagnostics : public QObject
{
    Q_OBJECT
    // The saved file's path ("" until saved), and a sentence for the window.
    Q_PROPERTY(QString savedPath READ savedPath NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)

public:
    struct Options
    {
        QString logDirectory;    // default: lumen::core::logDirectory()
        QString targetDirectory; // default: Desktop, else Documents, else home
        QString home;            // default: the user's home folder
        std::function<QString()> language; // the window's language code
        int logLines = 500;
    };

    explicit Diagnostics(QObject *parent = nullptr);
    explicit Diagnostics(const Options &options, QObject *parent = nullptr);

    // The report text.
    QString report() const;
    // Writes lumen-diagnostics-<date>.txt, copies its path to the clipboard
    // and sets savedPath/status. False (with a status saying why) on failure.
    Q_INVOKABLE bool save();

    QString savedPath() const { return m_savedPath; }
    QString status() const { return m_status; }

    enum class VideoDecode { Unknown, Hardware, Software };
    // What the render log says about the last video shown (reads the log tail).
    VideoDecode lastVideoDecode() const;
    // The last "video decode:" line in a render log tail.
    static VideoDecode videoDecodeFromLog(const QString &renderLogTail);
    // The hardware decoder family Qt's FFmpeg backend uses on this OS.
    static QString expectedHardwareDecoder();
    // The "Video" section text; the plain-words warning is added when `decode` is Software.
    static QString videoSection(VideoDecode decode);
    // The operator window's graphics API as a name (Direct3D 11, Metal, Vulkan, OpenGL, Software).
    static QString rhiBackendName();
    // "name: 1.25, name2: 1" for every screen, and QT_SCALE_FACTOR when set.
    static QString scaleFactorsText();

    // Desktop, else Documents, else the home folder.
    static QString defaultTargetDirectory();
    // `text` with the home folder written as "~".
    static QString withoutHome(const QString &text, const QString &home);

signals:
    void changed();

private:
    Options m_options;
    QString m_savedPath;
    QString m_status;
};

} // namespace lumen::app
