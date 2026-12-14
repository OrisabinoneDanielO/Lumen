#include "keepawake.h"

#include <QtGlobal>

#include <atomic>
#include <utility>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#elif defined(Q_OS_MACOS)
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/pwr_mgt/IOPMLib.h>
#elif defined(LUMEN_HAVE_DBUS)
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#endif

namespace lumen::render {

namespace {

std::atomic<int> activeCount{0};

#ifdef Q_OS_MACOS
IOPMAssertionID displayAssertion = kIOPMNullAssertionID;
IOPMAssertionID systemAssertion = kIOPMNullAssertionID;
#elif defined(LUMEN_HAVE_DBUS)
quint32 inhibitCookie = 0;
bool inhibited = false;
#endif

void applySystem(bool active)
{
#ifdef Q_OS_WIN
    // ES_CONTINUOUS keeps the request until it is changed; without the other
    // flags it clears it.
    SetThreadExecutionState(active ? (ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED) : ES_CONTINUOUS);
#elif defined(Q_OS_MACOS)
    if (active) {
        if (displayAssertion == kIOPMNullAssertionID)
            IOPMAssertionCreateWithName(kIOPMAssertionTypeNoDisplaySleep, kIOPMAssertionLevelOn,
                                        CFSTR("Lumen Presenter is showing an output"), &displayAssertion);
        if (systemAssertion == kIOPMNullAssertionID)
            IOPMAssertionCreateWithName(kIOPMAssertionTypePreventUserIdleSystemSleep, kIOPMAssertionLevelOn,
                                        CFSTR("Lumen Presenter is showing an output"), &systemAssertion);
    } else {
        if (displayAssertion != kIOPMNullAssertionID)
            IOPMAssertionRelease(displayAssertion);
        if (systemAssertion != kIOPMNullAssertionID)
            IOPMAssertionRelease(systemAssertion);
        displayAssertion = systemAssertion = kIOPMNullAssertionID;
    }
#elif defined(LUMEN_HAVE_DBUS)
    // The desktop's screen saver service (GNOME, KDE and others offer it).
    // A missing service or session bus is not an error: nothing is kept on.
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString service = QStringLiteral("org.freedesktop.ScreenSaver");
    if (!bus.isConnected() || !bus.interface() || !bus.interface()->isServiceRegistered(service))
        return;
    const auto call = [&](const QString &method, const QVariantList &args) {
        QDBusMessage message = QDBusMessage::createMethodCall(service, QStringLiteral("/org/freedesktop/ScreenSaver"),
                                                              QStringLiteral("org.freedesktop.ScreenSaver"), method);
        message.setArguments(args);
        return bus.call(message, QDBus::Block, 2000);
    };
    if (active && !inhibited) {
        const QDBusMessage reply = call(QStringLiteral("Inhibit"),
                                        {QStringLiteral("Lumen Presenter"), QStringLiteral("An output is showing")});
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            inhibitCookie = reply.arguments().constFirst().toUInt();
            inhibited = true;
        }
    } else if (!active && inhibited) {
        call(QStringLiteral("UnInhibit"), {inhibitCookie});
        inhibited = false;
    }
#else
    Q_UNUSED(active);
#endif
}

} // namespace

KeepAwake::KeepAwake() : m_apply(applySystem) {}

KeepAwake::KeepAwake(Apply apply) : m_apply(std::move(apply)) {}

KeepAwake::~KeepAwake()
{
    setActive(false);
}

void KeepAwake::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    activeCount += active ? 1 : -1;
    if (m_apply)
        m_apply(active);
}

bool KeepAwake::isInhibiting()
{
    return activeCount.load() > 0;
}

bool KeepAwake::supported()
{
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS) || defined(LUMEN_HAVE_DBUS)
    return true;
#else
    return false;
#endif
}

} // namespace lumen::render
