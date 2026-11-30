#pragma once

#include "rowmodel.h"

#include "lumen/core/data/database.h"
#include "lumen/core/result.h"

#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QJsonObject>
#include <QObject>
#include <QTimer>

#include <functional>

class QTcpServer;
class QTcpSocket;
class QUdpSocket;

namespace lumen::app {

// Sharing plans and songs with other Lumen computers on the local network
// (batch 18). No internet and no server: computers find each other with
// small multicast announcements on the local network and talk directly over
// TCP. Sharing is off until the operator turns it on; then this computer
// shows a six-digit code, and another computer must give that code to see
// or send anything (so nobody else on the church network can browse the
// library).
//
// What travels is a .lumen file (lumenfile.h): a plan with its songs, slides
// and media, or chosen songs. Importing reuses songs and media the library
// already has.
//
// Protocol (TCP, one request per connection): the client sends one JSON line
// {"lumen": 1, "code": "123456", "cmd": "list" | "plan" | "songs" | "send",
// ...}; for "send" the .lumen file's bytes follow ("size" of them). The
// server answers one JSON line {"ok": true | false, ...}; for "plan" and
// "songs" the file's bytes follow ("size").
// Announcements (UDP multicast 239.255.76.77, sent on every real network
// adapter): {"lumen": 1, "id", "name", "port", "screen"} every two seconds
// while sharing. Ports are fixed (TCP 45460, UDP 45459) so a firewall rule
// can let them in (packaging/linux/lumen-presenter-firewalld.xml, the
// Windows installer); TCP falls back to any free port if 45460 is taken.
// "hello" answers {"name", "screen"}: the connected computer asks every few
// seconds, so it notices Allow being turned on or off.
class Sharing : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(QString code READ code NOTIFY changed)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString address READ address NOTIFY changed)
    // Every address this computer can be reached at ("192.168.1.20:45460"),
    // real network adapters first (not VPN or virtual-machine ones).
    Q_PROPERTY(QStringList addresses READ addresses NOTIFY changed)
    Q_PROPERTY(QObject *peers READ peers CONSTANT)
    Q_PROPERTY(QObject *remotePlans READ remotePlans CONSTANT)
    Q_PROPERTY(QObject *remoteSongs READ remoteSongs CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // Other computers may send to this computer's screen (off by default).
    Q_PROPERTY(bool takesScreen READ takesScreen WRITE setTakesScreen NOTIFY changed)
    // The connected computer lets this one send to its screen.
    Q_PROPERTY(bool remoteTakesScreen READ remoteTakesScreen NOTIFY changed)
    Q_PROPERTY(QString remoteName READ remoteName NOTIFY changed)

public:
    struct Options
    {
        quint16 discoveryPort = 45459;
        QHostAddress group = QHostAddress(QStringLiteral("239.255.76.77"));
        quint16 port = 45460; // TCP port to listen on (taken: any free one; 0: any)
        int timeoutMs = 15000; // a connection that stops moving this long is given up
        QString code;          // the code to use (six digits); empty: a new one
        int helloMs = 4000;    // how often the connected computer is asked "hello"
    };

    Sharing(core::data::Database &db, QString name, QString importFolder, Options options, QObject *parent = nullptr);
    Sharing(core::data::Database &db, QString name, QString importFolder, QObject *parent = nullptr)
        : Sharing(db, std::move(name), std::move(importFolder), Options{}, parent) {}
    ~Sharing() override;

    bool enabled() const { return m_server != nullptr; }
    void setEnabled(bool on);
    QString code() const { return m_code; }
    QString name() const { return m_name; }
    quint16 port() const;
    QString address() const; // "192.168.1.20:45460", for typing in by hand
    QStringList addresses() const;
    // A new code (the old one stops working); kept until changed again.
    Q_INVOKABLE void newCode();
    QObject *peers() { return &m_peerModel; }
    QObject *remotePlans() { return &m_planModel; }
    QObject *remoteSongs() { return &m_songModel; }
    QString status() const { return m_status; }
    bool busy() const { return m_busy; }
    bool remoteTakesScreen() const { return m_remoteTakesScreen; }
    bool takesScreen() const { return m_takesScreen; }
    void setTakesScreen(bool on)
    {
        if (on == m_takesScreen)
            return;
        m_takesScreen = on;
        emit changed();
    }
    QString remoteName() const { return m_remoteName; }

    // Looks for other Lumen computers (without sharing this one).
    Q_INVOKABLE void discover();

    // The other computer to talk to: a row of peers, or an address typed in
    // ("192.168.1.20:45460"); with its code.
    Q_INVOKABLE bool connectTo(int peerRow, const QString &code);
    Q_INVOKABLE bool connectToAddress(const QString &hostAndPort, const QString &code);

    // Copies from the connected computer into this library.
    Q_INVOKABLE bool copyPlan(int remotePlanRow);
    Q_INVOKABLE bool copySongs(const QVariantList &remoteSongRows);
    // Sends one of this library's plans to the connected computer.
    Q_INVOKABLE bool sendPlan(const QString &planId);

    // The connected computer (connectTo), for the live screen link.
    struct Connection
    {
        QHostAddress host;
        quint16 port = 0;
        QString code;
        QString name;
    };
    Connection connection() const { return {m_remoteHost, m_remotePort, m_remoteCode, m_remoteName}; }

    // Commands starting "screen" (another computer sending to this screen,
    // screenhost.h) go to this handler; none: they are refused. The reply
    // may carry bytes too.
    using ScreenHandler = std::function<QJsonObject(const QString &cmd, const QJsonObject &request, const QByteArray &payload)>;
    void setScreenHandler(ScreenHandler handler) { m_screenHandler = std::move(handler); }

    // Results of the last transfer, for tests and the UI.
    QString lastPlanId() const { return m_lastPlanId; }

signals:
    void changed();
    void imported(); // something was added to this library (plans, songs, media)
    void codeChanged(const QString &code); // to keep it

private:
    void hello();          // asks the connected computer what it allows
    bool m_helloBusy = false;
    QTimer m_helloTimer;
    struct Peer
    {
        QString id;
        QString name;
        QHostAddress address;
        quint16 port = 0;
        qint64 seenMs = 0;
    };

    void announce();
    void readAnnouncements();
    void refreshPeers();
    void serve(QTcpSocket *socket);
    QJsonObject handle(const QString &caller, const QJsonObject &request, const QByteArray &payload,
                       QByteArray *replyPayload);
    void listen();
    // One request to the connected computer; the reply and any file bytes.
    core::Result<QJsonObject> request(const QJsonObject &request, const QByteArray &payload = {},
                                      QByteArray *replyPayload = nullptr);
    bool fail(const QString &message);
    bool importBytes(const QByteArray &bytes, QString *summary);

    core::data::Database &m_db;
    QString m_name;
    QString m_importFolder;
    Options m_options;
    QString m_id;
    QString m_code;
    QTcpServer *m_server = nullptr;
    QUdpSocket *m_udp = nullptr;
    QTimer m_announceTimer;
    QElapsedTimer m_clock;
    QHash<QString, Peer> m_peers;
    RowModel m_peerModel{{"name", "address", "id"}};
    RowModel m_planModel{{"planId", "name", "date", "items"}};
    RowModel m_songModel{{"presentationId", "title", "author"}};
    QHostAddress m_remoteHost;
    quint16 m_remotePort = 0;
    QString m_remoteCode;
    QString m_remoteName;
    bool m_remoteTakesScreen = false;
    bool m_takesScreen = false;
    ScreenHandler m_screenHandler;
    QString m_status;
    bool m_busy = false;
    QString m_lastPlanId;
    bool m_discovering = false;
    QHash<QString, std::pair<int, qint64>> m_wrongCodes; // per calling address: count, when
};

} // namespace lumen::app
