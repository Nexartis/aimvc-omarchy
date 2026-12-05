#include "platform/idle_inhibitor.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>

namespace {
constexpr auto kService = "org.freedesktop.ScreenSaver";
constexpr auto kPath = "/org/freedesktop/ScreenSaver";
constexpr auto kInterface = "org.freedesktop.ScreenSaver";
} // namespace

IdleInhibitor::IdleInhibitor(const QString &appName, const QString &reason, QObject *parent)
    : QObject(parent), m_appName(appName), m_reason(reason) {
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        m_watcher = new QDBusServiceWatcher(QString::fromLatin1(kService), bus,
                                            QDBusServiceWatcher::WatchForUnregistration
                                                | QDBusServiceWatcher::WatchForRegistration,
                                            this);
        connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
            m_hasCookie = false;
            m_cookie = 0;
        });
        connect(m_watcher, &QDBusServiceWatcher::serviceRegistered, this, [this] {
            if (m_active && !m_hasCookie && !m_acquiring)
                acquire();
        });
    }
}

IdleInhibitor::~IdleInhibitor() {
    release();
}

void IdleInhibitor::setActive(bool active) {
    if (m_active == active && (!active || m_hasCookie || m_acquiring))
        return;
    m_active = active;
    if (active)
        acquire();
    else
        release();
}

void IdleInhibitor::acquire() {
    if (m_hasCookie || m_acquiring)
        return;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;

    m_acquiring = true;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(kService), QString::fromLatin1(kPath),
        QString::fromLatin1(kInterface), QStringLiteral("Inhibit"));
    msg << m_appName << m_reason;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg, 3000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        m_acquiring = false;
        QDBusPendingReply<quint32> reply = *watcher;
        watcher->deleteLater();
        if (!reply.isValid())
            return;
        m_cookie = reply.value();
        m_hasCookie = true;
        if (!m_active)
            release();
    });
}

void IdleInhibitor::release() {
    if (!m_hasCookie)
        return;
    const quint32 cookie = m_cookie;
    m_hasCookie = false;
    m_cookie = 0;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(kService), QString::fromLatin1(kPath),
        QString::fromLatin1(kInterface), QStringLiteral("UnInhibit"));
    msg << cookie;
    bus.asyncCall(msg, 1500);
}
