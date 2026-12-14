#include "pjlink.h"

#include <QCryptographicHash>

namespace lumen::app {

QString PjLinkSession::Result::value(const QString &command) const
{
    for (const Reply &reply : replies)
        if (reply.command == command)
            return reply.value;
    return {};
}

PjLinkSession::PjLinkSession(const QString &host, int port, const QString &password, QObject *parent)
    : QObject(parent), m_host(host), m_port(port), m_password(password)
{
    qRegisterMetaType<lumen::app::PjLinkSession::Result>();
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        fail(m_socket.state() == QAbstractSocket::ConnectedState ? Error::Timeout : Error::Unreachable);
    });
    connect(&m_socket, &QTcpSocket::connected, this, &PjLinkSession::onConnected);
    connect(&m_socket, &QTcpSocket::readyRead, this, &PjLinkSession::onReadyRead);
    connect(&m_socket, &QAbstractSocket::errorOccurred, this, [this] {
        if (!m_finished)
            fail(Error::Unreachable);
    });
    connect(&m_socket, &QTcpSocket::disconnected, this, [this] {
        if (!m_finished)
            fail(m_greeted ? Error::Protocol : Error::Unreachable);
    });
}

QString PjLinkSession::digest(const QString &random, const QString &password)
{
    return QString::fromLatin1(
        QCryptographicHash::hash((random + password).toUtf8(), QCryptographicHash::Md5).toHex());
}

PjLinkSession::Reply PjLinkSession::parseReply(const QString &line)
{
    // "%1POWR=0": percent, class digit, four letters, '=', value.
    const QString text = line.trimmed();
    if (text.size() < 7 || text.at(0) != u'%' || text.at(6) != u'=')
        return {};
    return {text.mid(2, 4).toUpper(), text.mid(7)};
}

QString PjLinkSession::errorText(Error error)
{
    switch (error) {
    case Error::None: return {};
    case Error::Unreachable: return tr("Not reachable");
    case Error::Timeout: return tr("No answer");
    case Error::WrongPassword: return tr("Wrong password");
    case Error::Protocol: return tr("Not a PJLink projector");
    }
    return {};
}

void PjLinkSession::run(const QStringList &commands)
{
    m_commands = commands;
    m_timer.start(m_timeoutMs);
    m_socket.connectToHost(m_host, quint16(m_port));
}

void PjLinkSession::onConnected()
{
    m_timer.start(m_timeoutMs); // now waiting for the greeting
}

void PjLinkSession::onReadyRead()
{
    m_buffer += m_socket.readAll();
    for (;;) {
        if (m_finished)
            return;
        const int end = m_buffer.indexOf('\r');
        if (end < 0)
            break;
        const QString line = QString::fromLatin1(m_buffer.left(end)).trimmed();
        m_buffer.remove(0, end + 1);
        if (line.isEmpty())
            continue;
        if (!m_greeted) {
            // "PJLINK 0" (open), "PJLINK 1 <random>" (password), "PJLINK ERRA".
            const QStringList parts = line.split(u' ', Qt::SkipEmptyParts);
            if (parts.size() < 2 || parts.first().compare(QLatin1String("PJLINK"), Qt::CaseInsensitive) != 0) {
                fail(Error::Protocol);
                return;
            }
            if (parts.at(1) == QLatin1String("ERRA")) {
                fail(Error::WrongPassword);
                return;
            }
            if (parts.at(1) == QLatin1String("1") && parts.size() >= 3) {
                if (m_password.isEmpty()) {
                    fail(Error::WrongPassword); // it wants one and none was given
                    return;
                }
                m_prefix = digest(parts.at(2), m_password);
            } else if (parts.at(1) != QLatin1String("0")) {
                fail(Error::Protocol);
                return;
            }
            m_greeted = true;
            sendNext();
            continue;
        }
        if (line.startsWith(QLatin1String("PJLINK ERRA"), Qt::CaseInsensitive)) {
            fail(Error::WrongPassword);
            return;
        }
        const Reply reply = parseReply(line);
        if (reply.command.isEmpty()) {
            fail(Error::Protocol);
            return;
        }
        if (reply.value == QLatin1String("ERRA")) {
            fail(Error::WrongPassword);
            return;
        }
        m_result.replies.append(reply);
        sendNext();
    }
}

void PjLinkSession::sendNext()
{
    if (m_next >= m_commands.size()) {
        done();
        return;
    }
    // The digest only goes with the first command of a connection.
    const QString line = (m_next == 0 ? m_prefix : QString()) + QStringLiteral("%1") + m_commands.at(m_next);
    ++m_next;
    m_socket.write(line.toLatin1() + '\r');
    m_timer.start(m_timeoutMs);
}

void PjLinkSession::fail(Error error)
{
    if (m_finished)
        return;
    m_result.error = error;
    done();
}

void PjLinkSession::done()
{
    if (m_finished)
        return;
    m_finished = true;
    m_timer.stop();
    m_socket.abort();
    emit finished(m_result);
}

} // namespace lumen::app
