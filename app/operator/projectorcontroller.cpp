#include "projectorcontroller.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

namespace lumen::app {

namespace {

constexpr auto listKey = "projectors/list";
constexpr auto onAtStartKey = "projectors/onAtStart";
constexpr auto offAtCloseKey = "projectors/offAtClose";
constexpr int pollMs = 10000;

} // namespace

ProjectorController::ProjectorController(QObject *parent) : QObject(parent)
{
    m_poll.setInterval(pollMs);
    connect(&m_poll, &QTimer::timeout, this, &ProjectorController::refreshAll);
    load();
    publish();
}

void ProjectorController::load()
{
    const QJsonArray list = QJsonDocument::fromJson(QSettings().value(QLatin1String(listKey)).toString().toUtf8()).array();
    for (const QJsonValue &value : list) {
        const QJsonObject o = value.toObject();
        Entry e;
        e.id = m_nextId++;
        e.name = o.value(QStringLiteral("name")).toString();
        e.host = o.value(QStringLiteral("host")).toString();
        e.port = o.value(QStringLiteral("port")).toInt(PjLinkSession::defaultPort);
        e.password = o.value(QStringLiteral("password")).toString();
        if (!e.host.isEmpty())
            m_entries.append(e);
    }
}

void ProjectorController::save() const
{
    QJsonArray list;
    for (const Entry &e : m_entries)
        list.append(QJsonObject{{"name", e.name}, {"host", e.host}, {"port", e.port}, {"password", e.password}});
    QSettings().setValue(QLatin1String(listKey), QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact)));
}

QString ProjectorController::statusText(const QString &status)
{
    if (status == QLatin1String("on")) return tr("On");
    if (status == QLatin1String("off")) return tr("Off");
    if (status == QLatin1String("warming")) return tr("Warming up");
    if (status == QLatin1String("cooling")) return tr("Cooling down");
    if (status == QLatin1String("unreachable")) return tr("Not reachable");
    if (status == QLatin1String("wrongPassword")) return tr("Wrong password");
    return tr("Checking…");
}

QString ProjectorController::inputName(const QString &code)
{
    if (code.size() != 2)
        return code;
    const QString number = code.mid(1);
    switch (code.at(0).unicode()) {
    case '1': return tr("RGB %1").arg(number);
    case '2': return tr("Video %1").arg(number);
    case '3': return tr("Digital %1").arg(number);
    case '4': return tr("Storage %1").arg(number);
    case '5': return tr("Network %1").arg(number);
    default: return code;
    }
}

QVariantList ProjectorController::parseInputs(const QString &list)
{
    QVariantList inputs;
    for (const QString &code : list.split(u' ', Qt::SkipEmptyParts)) {
        if (code.size() == 2 && code.at(0).isDigit() && code.at(1).isDigit())
            inputs.append(QVariantMap{{"code", code}, {"name", inputName(code)}});
    }
    return inputs;
}

QStringList ProjectorController::queryCommands()
{
    return {QStringLiteral("POWR ?"), QStringLiteral("AVMT ?"), QStringLiteral("INST ?"), QStringLiteral("INPT ?")};
}

void ProjectorController::publish()
{
    QList<QVariantMap> rows;
    for (const Entry &e : m_entries) {
        rows.append({{"name", e.name},
                     {"host", e.port == PjLinkSession::defaultPort ? e.host : QStringLiteral("%1:%2").arg(e.host).arg(e.port)},
                     {"status", e.status},
                     {"statusText", statusText(e.status)},
                     {"detail", e.detail},
                     {"blank", e.blank},
                     {"inputs", e.inputs},
                     {"input", e.input},
                     {"hasPassword", !e.password.isEmpty()},
                     {"busy", e.busy}});
    }
    m_model.updateRows(rows);
}

void ProjectorController::setMessage(const QString &message)
{
    if (m_message == message)
        return;
    m_message = message;
    emit messageChanged();
}

void ProjectorController::setPolling(bool on)
{
    if (on == m_poll.isActive())
        return;
    if (on) {
        m_poll.start();
        refreshAll();
    } else {
        m_poll.stop();
    }
    emit pollingChanged();
}

bool ProjectorController::onAtStart() const { return QSettings().value(QLatin1String(onAtStartKey), false).toBool(); }
bool ProjectorController::offAtClose() const { return QSettings().value(QLatin1String(offAtCloseKey), false).toBool(); }

void ProjectorController::setOnAtStart(bool on)
{
    QSettings().setValue(QLatin1String(onAtStartKey), on);
    emit optionsChanged();
}

void ProjectorController::setOffAtClose(bool on)
{
    QSettings().setValue(QLatin1String(offAtCloseKey), on);
    emit optionsChanged();
}

bool ProjectorController::addProjector(const QString &name, const QString &hostText, const QString &password)
{
    QString host = hostText.trimmed();
    int port = PjLinkSession::defaultPort;
    // "192.168.1.20:4352" (not an IPv6 address, which has several colons).
    if (host.count(u':') == 1) {
        bool numeric = false;
        const int found = host.section(u':', 1).toInt(&numeric);
        if (numeric && found > 0 && found < 65536) {
            port = found;
            host = host.section(u':', 0, 0);
        }
    }
    if (host.isEmpty()) {
        setMessage(tr("Type the projector's IP address"));
        return false;
    }
    Entry e;
    e.id = m_nextId++;
    e.host = host;
    e.port = port;
    e.name = name.simplified().isEmpty() ? host : name.simplified();
    e.password = password;
    m_entries.append(e);
    setMessage({});
    save();
    publish();
    refresh(int(m_entries.size()) - 1);
    return true;
}

void ProjectorController::removeProjector(int index)
{
    if (index < 0 || index >= m_entries.size())
        return;
    m_entries.removeAt(index);
    save();
    publish();
}

void ProjectorController::refresh(int index)
{
    if (index < 0 || index >= m_entries.size())
        return;
    // Not again while a question is already out (polling must not pile up).
    if (m_entries.at(index).busy)
        return;
    send(index, queryCommands());
}

void ProjectorController::refreshAll()
{
    for (int i = 0; i < m_entries.size(); ++i)
        refresh(i);
}

void ProjectorController::setPower(int index, bool on)
{
    if (index < 0 || index >= m_entries.size())
        return;
    send(index, {on ? QStringLiteral("POWR 1") : QStringLiteral("POWR 0"), QStringLiteral("POWR ?")});
}

void ProjectorController::togglePower(int index)
{
    if (index < 0 || index >= m_entries.size())
        return;
    const QString status = m_entries.at(index).status;
    setPower(index, status == QLatin1String("off") || status == QLatin1String("cooling") || status == QLatin1String("unreachable")
                        || status == QLatin1String("unknown"));
}

QVariantList ProjectorController::inputs(int index) const
{
    return index >= 0 && index < m_entries.size() ? m_entries.at(index).inputs : QVariantList();
}

void ProjectorController::selectInput(int index, const QString &code)
{
    if (index < 0 || index >= m_entries.size() || code.size() != 2 || !code.at(0).isDigit() || !code.at(1).isDigit())
        return;
    send(index, {QStringLiteral("INPT ") + code, QStringLiteral("INPT ?")});
}

void ProjectorController::setBlank(int index, bool blank)
{
    if (index < 0 || index >= m_entries.size())
        return;
    send(index, {blank ? QStringLiteral("AVMT 31") : QStringLiteral("AVMT 30"), QStringLiteral("AVMT ?")});
}

void ProjectorController::toggleBlank(int index)
{
    if (index >= 0 && index < m_entries.size())
        setBlank(index, !m_entries.at(index).blank);
}

void ProjectorController::startAll()
{
    for (int i = 0; i < m_entries.size(); ++i)
        setPower(i, true);
}

void ProjectorController::shutdownAll(int waitMs)
{
    for (int i = 0; i < m_entries.size(); ++i)
        send(i, {QStringLiteral("POWR 0")});
    if (m_running == 0)
        return;
    QEventLoop loop;
    QTimer limit;
    limit.setSingleShot(true);
    connect(&limit, &QTimer::timeout, &loop, &QEventLoop::quit);
    connect(this, &ProjectorController::commandFinished, &loop, [this, &loop] {
        if (m_running == 0)
            loop.quit();
    });
    limit.start(waitMs);
    loop.exec();
}

void ProjectorController::send(int index, const QStringList &commands)
{
    Entry &e = m_entries[index];
    if (e.busy) {
        e.waiting.append(commands);
        return;
    }
    start(index, commands);
}

void ProjectorController::start(int index, const QStringList &commands)
{
    Entry &e = m_entries[index];
    e.busy = true;
    ++m_running;
    const int id = e.id;
    auto *session = new PjLinkSession(e.host, e.port, e.password, this);
    session->setTimeoutMs(m_timeoutMs);
    connect(session, &PjLinkSession::finished, this, [this, id, commands, session](const PjLinkSession::Result &result) {
        session->deleteLater();
        --m_running;
        int at = -1;
        for (int i = 0; i < m_entries.size(); ++i)
            if (m_entries.at(i).id == id)
                at = i;
        if (at < 0) { // removed while it ran
            emit commandFinished(-1, false);
            return;
        }
        apply(at, commands, result);
        Entry &entry = m_entries[at];
        entry.busy = false;
        if (!entry.waiting.isEmpty())
            start(at, entry.waiting.takeFirst());
        publish();
        emit commandFinished(at, result.ok());
    });
    session->run(commands);
    publish();
}

void ProjectorController::apply(int index, const QStringList &commands, const PjLinkSession::Result &result)
{
    Entry &e = m_entries[index];
    if (!result.ok()) {
        e.status = result.error == PjLinkSession::Error::WrongPassword ? QStringLiteral("wrongPassword") : QStringLiteral("unreachable");
        e.detail = PjLinkSession::errorText(result.error);
        e.inputs.clear();
        emit statusChanged(index);
        return;
    }
    e.detail.clear();
    QString refused;
    for (int i = 0; i < result.replies.size(); ++i) {
        const PjLinkSession::Reply &reply = result.replies.at(i);
        const QString &value = reply.value;
        const bool asked = i < commands.size() && commands.at(i).endsWith(u'?');
        if (reply.isError()) {
            // Not all answers matter: a projector that is off refuses the picture and input questions.
            if (!asked)
                refused = tr("%1: the projector did not accept the command (%2)").arg(e.name, value);
            continue;
        }
        if (reply.command == QLatin1String("POWR") && asked) {
            e.status = value == QLatin1String("0") ? QStringLiteral("off")
                       : value == QLatin1String("1") ? QStringLiteral("on")
                       : value == QLatin1String("2") ? QStringLiteral("cooling")
                       : value == QLatin1String("3") ? QStringLiteral("warming") : QStringLiteral("unknown");
        } else if (reply.command == QLatin1String("AVMT") && asked) {
            e.blank = value == QLatin1String("31") || value == QLatin1String("11");
        } else if (reply.command == QLatin1String("INST") && asked) {
            e.inputs = parseInputs(value);
        } else if (reply.command == QLatin1String("INPT") && asked) {
            e.input = value;
        }
    }
    // Power questions that were refused leave the status as it was, but a projector that
    // answered at all is not "unreachable".
    if (e.status == QLatin1String("unreachable") || e.status == QLatin1String("wrongPassword"))
        e.status = QStringLiteral("unknown");
    setMessage(refused);
    emit statusChanged(index);
}

} // namespace lumen::app
