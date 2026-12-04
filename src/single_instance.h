#pragma once

#include <QLocalServer>
#include <QObject>
#include <QString>

// Lightweight single-instance IPC bridge so invoking `omarchytv` from the
// Omarchy bar plugin or app launcher focuses the existing window (and can
// deep-link to a specific channel ID) instead of spawning duplicate players.
class SingleInstance : public QObject {
    Q_OBJECT
public:
    explicit SingleInstance(const QString &serverName = {}, QObject *parent = nullptr);
    ~SingleInstance() override;

    // Returns true if an existing instance accepted the message (caller should exit).
    bool tryNotifyExisting(const QString &command = QStringLiteral("activate"));
    bool listen();

signals:
    void commandReceived(const QString &command);

private:
    QString m_serverName;
    QLocalServer m_server;
};
