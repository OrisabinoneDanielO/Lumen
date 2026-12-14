#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTcpSocket>
#include <QTimer>

namespace lumen::app {

// PJLink (class 1, JBMIA, TCP port 4352): the open standard most projectors
// speak for power, input and AV mute over the network.
//
// The protocol part is written afresh in C++ for Lumen. How the exchange
// goes (a greeting that asks for a password or not, MD5 of the random number
// and the password before the first command, one command and one reply at a
// time) was studied from OpenLP's PJLink client (https://openlp.org, GPL),
// which Lumen thanks; no code was copied.
//
// A PjLinkSession is one connection: connect, greet, send the commands one by
// one, read each reply, close. It is asynchronous (QTcpSocket) and every step
// waits at most the timeout (5 s), so it never blocks the operator window.
class PjLinkSession : public QObject
{
    Q_OBJECT

public:
    enum class Error {
        None,
        Unreachable,   // could not connect
        Timeout,       // connected, but no answer in time
        WrongPassword, // the projector wants a password and ours was refused or missing
        Protocol,      // not a PJLink answer
    };
    struct Reply
    {
        QString command; // "POWR", "INPT", ...
        QString value;   // "0", "31", "OK", "ERR2", ...
        bool isError() const { return value.startsWith(QLatin1String("ERR")); }
    };
    struct Result
    {
        Error error = Error::None;
        QList<Reply> replies; // in the order of the commands that were answered
        bool ok() const { return error == Error::None; }
        // The value of a command's reply, or "" if it was not answered.
        QString value(const QString &command) const;
    };

    static constexpr int defaultPort = 4352;
    static constexpr int defaultTimeoutMs = 5000;

    PjLinkSession(const QString &host, int port, const QString &password, QObject *parent = nullptr);
    void setTimeoutMs(int ms) { m_timeoutMs = ms; }

    // Sends the commands, such as "POWR ?" or "INPT 31" (the class digit is
    // added). finished() comes once, whatever happens.
    void run(const QStringList &commands);

    // The MD5 (hex, lower case) of the projector's random number and the
    // password, which goes in front of the first command.
    static QString digest(const QString &random, const QString &password);
    // "%1POWR=1" -> {"POWR", "1"}; an empty command if it is not a reply.
    static Reply parseReply(const QString &line);

    static QString errorText(Error error);

signals:
    void finished(const lumen::app::PjLinkSession::Result &result);

private:
    void onConnected();
    void onReadyRead();
    void sendNext();
    void fail(Error error);
    void done();

    QString m_host;
    int m_port;
    QString m_password;
    int m_timeoutMs = defaultTimeoutMs;
    QStringList m_commands;
    int m_next = 0;
    QTcpSocket m_socket;
    QTimer m_timer;
    QByteArray m_buffer;
    QString m_prefix; // the digest for the first command, when a password is asked for
    bool m_greeted = false;
    bool m_finished = false;
    Result m_result;
};

} // namespace lumen::app

Q_DECLARE_METATYPE(lumen::app::PjLinkSession::Result)
