#pragma once

#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <QString>
#include <memory>

// Lightweight single-instance IPC bridge so invoking `aimvc` from the
// Omarchy bar plugin or app launcher focuses the existing window (and can
// deep-link to a specific channel ID or playlist URI) instead of spawning
// duplicate players. Uses a per-user XDG_RUNTIME_DIR socket + QLockFile so a
// busy primary instance's socket is never unlinked by a racing launcher.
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
    QString m_socketPath;
    QString m_lockPath;
    std::unique_ptr<QLockFile> m_lockFile;
    QLocalServer m_server;
};
