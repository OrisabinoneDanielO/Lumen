#pragma once

#include "diagnostics.h"
#include "servicedata.h"

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>

#include <functional>
#include <vector>

namespace lumen::app {

// "Check before the service" (Plan menu): one click checks what usually goes
// wrong on a Sunday and lists each finding as ok / warn / fail with a
// plain-words fix: the outputs and their screens, every plan item's files,
// fonts, slides and passages, video decoding, free disk space, the newest
// backup and the render process.
//
// The class reads the app through `Inputs` (functions, so a test can give it
// any state and main.cpp gives it the real one). Every input is optional: an
// empty one skips its checks silently.
//
// results: [{id, status ("ok"|"warn"|"fail"), title, detail, itemIndex}];
// itemIndex is the plan item the finding is about, or -1.
class PreServiceCheck : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList results READ results NOTIFY changed)
    // "ok", "warn" or "fail": the worst of the results; "" before the first run.
    Q_PROPERTY(QString overall READ overall NOTIFY changed)
    // How many results are not ok.
    Q_PROPERTY(int problems READ problems NOTIFY changed)

public:
    struct Output
    {
        QString name;              // "Main", "Stage", "Stream"
        bool on = false;
        bool needsScreen = true;   // the stream output has no screen of its own
        int screen = -1;           // index of the screen it is on; -1: none connected
        bool onOperatorScreen = false;
        bool lost = false;         // its screen was unplugged
    };

    struct Inputs
    {
        std::function<const std::vector<ItemView> *()> items;
        std::function<QList<Output>()> outputs;
        std::function<bool(const QString &)> fontInstalled; // default: Qt's font database and the bundled fonts
        std::function<QString()> libraryFolder;
        std::function<qint64(const QString &)> freeBytes;   // default: QStorageInfo
        std::function<Diagnostics::VideoDecode()> videoDecode;
        std::function<bool()> backupsAvailable;
        std::function<QDateTime()> lastBackup;              // invalid: none yet
        std::function<int()> renderState;                   // -1 no render process, 0 not answering, 1 answering
        std::function<QDateTime()> now;                     // default: now
    };

    explicit PreServiceCheck(Inputs inputs, QObject *parent = nullptr);

    QVariantList results() const { return m_results; }
    QString overall() const { return m_overall; }
    int problems() const { return m_problems; }

    Q_INVOKABLE void run();

    static constexpr qint64 lowDiskBytes = qint64(1) << 30; // 1 GiB
    static constexpr int staleBackupDays = 3;

signals:
    void changed();

private:
    void add(const QString &id, const QString &status, const QString &title, const QString &detail, int itemIndex = -1);
    void checkOutputs();
    void checkItems();
    void checkVideo();
    void checkDisk();
    void checkBackup();
    void checkRender();

    Inputs m_in;
    QVariantList m_results;
    QString m_overall;
    int m_problems = 0;
};

} // namespace lumen::app
