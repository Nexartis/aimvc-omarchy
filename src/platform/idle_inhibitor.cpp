#include "platform/idle_inhibitor.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>

IdleInhibitor::IdleInhibitor(const QString &appName, const QString &reason, QObject *parent)
    : QObject(parent), m_appName(appName), m_reason(reason) {}

IdleInhibitor::~IdleInhibitor() {
    release();
}

void IdleInhibitor::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    if (active)
        acquire();
    else
        release();
}

void IdleInhibitor::acquire() {
    if (m_hasCookie)
        return;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    QDBusInterface iface(QStringLiteral("org.freedesktop.ScreenSaver"),
                         QStringLiteral("/org/freedesktop/ScreenSaver"),
                         QStringLiteral("org.freedesktop.ScreenSaver"), bus);
    if (!iface.isValid())
        return;
    QDBusReply<quint32> reply = iface.call(QStringLiteral("Inhibit"), m_appName, m_reason);
    if (reply.isValid()) {
        m_cookie = reply.value();
        m_hasCookie = true;
    }
}

void IdleInhibitor::release() {
    if (!m_hasCookie)
        return;
    m_hasCookie = false;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    QDBusInterface iface(QStringLiteral("org.freedesktop.ScreenSaver"),
                         QStringLiteral("/org/freedesktop/ScreenSaver"),
                         QStringLiteral("org.freedesktop.ScreenSaver"), bus);
    if (iface.isValid())
        iface.call(QStringLiteral("UnInhibit"), m_cookie);
}
