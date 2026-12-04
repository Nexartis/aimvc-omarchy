#include "single_instance.h"

#include <QLocalSocket>
#include <QStandardPaths>

SingleInstance::SingleInstance(const QString &serverName, QObject *parent)
    : QObject(parent),
      m_serverName(serverName.isEmpty() ? QStringLiteral("omarchytv-desktop-ipc") : serverName) {}

SingleInstance::~SingleInstance() {
    m_server.close();
}

bool SingleInstance::tryNotifyExisting(const QString &command) {
    QLocalSocket socket;
    socket.connectToServer(m_serverName, QIODevice::WriteOnly);
    if (!socket.waitForConnected(200))
        return false;
    socket.write((command.trimmed() + QLatin1Char('\n')).toUtf8());
    socket.flush();
    socket.waitForBytesWritten(300);
    socket.disconnectFromServer();
    return true;
}

bool SingleInstance::listen() {
    if (m_server.isListening())
        return true;
    QLocalServer::removeServer(m_serverName);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server.listen(m_serverName))
        return false;
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (auto *client = m_server.nextPendingConnection()) {
            connect(client, &QLocalSocket::readyRead, this, [this, client] {
                const QString cmd = QString::fromUtf8(client->readAll()).trimmed();
                if (!cmd.isEmpty())
                    emit commandReceived(cmd);
            });
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
        }
    });
    return true;
}
