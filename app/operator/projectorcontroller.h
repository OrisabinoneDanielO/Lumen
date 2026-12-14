#pragma once

#include "pjlink.h"
#include "rowmodel.h"

#include <QObject>
#include <QTimer>
#include <QVariantList>

#include <functional>

namespace lumen::app {

// Projector control over the network (PJLink class 1, see pjlink.h): the
// projectors Lumen knows (name, address, optional password), what state each
// is in, and the commands power on or off, input select and AV mute (the
// projector's own blank). Everything is asynchronous; a projector that does
// not answer is shown as unreachable, and the operator window never waits.
//
// The list and the two start/close options are kept in the settings
// ("projectors/..."); the options are off by default.
class ProjectorController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *projectors READ projectors CONSTANT)
    // Query every few seconds while the Projectors popover is open.
    Q_PROPERTY(bool polling READ polling WRITE setPolling NOTIFY pollingChanged)
    Q_PROPERTY(bool onAtStart READ onAtStart WRITE setOnAtStart NOTIFY optionsChanged)
    Q_PROPERTY(bool offAtClose READ offAtClose WRITE setOffAtClose NOTIFY optionsChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)

public:
    explicit ProjectorController(QObject *parent = nullptr);

    QObject *projectors() { return &m_model; }
    int count() const { return int(m_entries.size()); }
    bool polling() const { return m_poll.isActive(); }
    void setPolling(bool on);
    bool onAtStart() const;
    void setOnAtStart(bool on);
    bool offAtClose() const;
    void setOffAtClose(bool on);
    QString message() const { return m_message; }
    // Tests: how long a step may take (default 5 s), and the polling gap.
    void setTimeoutMs(int ms) { m_timeoutMs = ms; }
    void setPollMs(int ms) { m_poll.setInterval(ms); }

    // Adds a projector; "host" may carry a port ("192.168.1.20:4352").
    // False (with message) if the address or name is empty.
    Q_INVOKABLE bool addProjector(const QString &name, const QString &host, const QString &password = {});
    Q_INVOKABLE void removeProjector(int index);
    // Asks the projector for its power, mute and inputs.
    Q_INVOKABLE void refresh(int index);
    Q_INVOKABLE void refreshAll();
    Q_INVOKABLE void setPower(int index, bool on);
    Q_INVOKABLE void togglePower(int index);
    // The input codes the projector listed ("31"), with names ("Digital 1").
    Q_INVOKABLE QVariantList inputs(int index) const;
    Q_INVOKABLE void selectInput(int index, const QString &code);
    // AV mute: the projector's picture off (blank) or back.
    Q_INVOKABLE void setBlank(int index, bool blank);
    Q_INVOKABLE void toggleBlank(int index);

    // "Turn projectors on when Lumen starts" and "off when Lumen closes":
    // each sends its command to all projectors. shutdownAll waits (for at
    // most waitMs, in a nested event loop) for the commands to go out, since
    // the program is closing.
    void startAll();
    void shutdownAll(int waitMs = 1500);

    // The status words, "off", "on", "warming", "cooling", "unreachable",
    // "unknown" and "wrongPassword", in the current language.
    static QString statusText(const QString &status);

    // The inputs as the projector lists them: "11 12 31" -> names.
    static QVariantList parseInputs(const QString &list);
    static QString inputName(const QString &code);

signals:
    void pollingChanged();
    void optionsChanged();
    void messageChanged();
    // A projector's state changed (tests wait on this).
    void statusChanged(int index);
    // A command's session ended (tests wait on this).
    void commandFinished(int index, bool ok);

private:
    struct Entry
    {
        int id = 0; // stays the same when others are removed
        QString name;
        QString host;
        int port = PjLinkSession::defaultPort;
        QString password;
        QString status = QStringLiteral("unknown");
        QString detail; // why it is unreachable
        bool blank = false;
        QVariantList inputs;
        QString input; // the active input code
        bool busy = false;
        QList<QStringList> waiting; // command batches queued behind the current one
    };

    void load();
    void save() const;
    void publish();
    void send(int index, const QStringList &commands);
    void start(int index, const QStringList &commands);
    void apply(int index, const QStringList &commands, const PjLinkSession::Result &result);
    void setMessage(const QString &message);
    static QStringList queryCommands();

    QList<Entry> m_entries;
    RowModel m_model{{"name", "host", "status", "statusText", "detail", "blank", "inputs", "input", "hasPassword", "busy"}};
    QTimer m_poll;
    int m_timeoutMs = PjLinkSession::defaultTimeoutMs;
    QString m_message;
    int m_running = 0; // sessions in flight
    int m_nextId = 1;
};

} // namespace lumen::app
