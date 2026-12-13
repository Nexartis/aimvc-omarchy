#include "single_instance.h"

#include "platform/app_identity.h"
#include <QDir>
#include <QFileInfo>
#include <QLocalSocket>
#include <QPointer>
#include <QStandardPaths>
#include <QTimer>
#include <memory>
#include <unistd.h>

namespace {

constexpr qsizetype kMaxIpcPayloadBytes = 256 * 1024;
constexpr int kClientIdleTimeoutMs = 3000;

QString resolveSocketBaseDir() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (base.isEmpty())
        base = QDir::tempPath() + QStringLiteral("/omarchy-rocks-%1").arg(static_cast<qulonglong>(::getuid()));
    QDir().mkpath(base);
    return base;
}

} // namespace

SingleInstance::SingleInstance(const QString &serverName, QObject *parent) : QObject(parent) {
    const QString name = serverName.isEmpty() ? AppIdentity{}.ipcServerName : serverName;
    if (QDir::isAbsolutePath(name)) {
        m_socketPath = name;
        m_lockPath = name + QStringLiteral(".lock");
    } else {
        const QString base = resolveSocketBaseDir();
        m_socketPath = base + QLatin1Char('/') + name;
        m_lockPath = base + QLatin1Char('/') + name + QStringLiteral(".lock");
    }
}

SingleInstance::~SingleInstance() {
    m_server.close();
    if (m_lockFile)
        m_lockFile->unlock();
}

bool SingleInstance::tryNotifyExisting(const QString &command) {
    QLocalSocket socket;
    socket.connectToServer(m_socketPath, QIODevice::WriteOnly);
    if (!socket.waitForConnected(250))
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

    m_lockFile = std::make_unique<QLockFile>(m_lockPath);
    m_lockFile->setStaleLockTime(0);
    if (!m_lockFile->tryLock(50))
        return false;

    QLocalServer::removeServer(m_socketPath);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server.listen(m_socketPath)) {
        m_lockFile->unlock();
        return false;
    }

    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (auto *client = m_server.nextPendingConnection()) {
            auto buf = std::make_shared<QByteArray>();
            auto emitted = std::make_shared<bool>(false);
            auto *idleTimer = new QTimer(client);
            idleTimer->setSingleShot(true);
            idleTimer->setInterval(kClientIdleTimeoutMs);
            connect(idleTimer, &QTimer::timeout, client, [client, emitted] {
                *emitted = true;
                client->disconnectFromServer();
            });
            idleTimer->start();

            auto flushCommand = [this, client, buf, emitted]() {
                if (*emitted)
                    return;
                const QString cmd = QString::fromUtf8(*buf).trimmed();
                if (!cmd.isEmpty()) {
                    *emitted = true;
                    emit commandReceived(cmd);
                }
                client->disconnectFromServer();
            };

            connect(client, &QLocalSocket::readyRead, this, [client, buf, emitted, idleTimer, flushCommand] {
                idleTimer->start();
                const qsizetype remaining = kMaxIpcPayloadBytes - buf->size();
                if (remaining <= 0) {
                    *emitted = true;
                    client->disconnectFromServer();
                    return;
                }
                buf->append(client->read(remaining));
                const qsizetype nl = buf->indexOf('\n');
                if (nl >= 0) {
                    buf->truncate(nl);
                    flushCommand();
                }
            });
            connect(client, &QLocalSocket::disconnected, this, [client, flushCommand] {
                flushCommand();
                client->deleteLater();
            });
        }
    });
    return true;
}
