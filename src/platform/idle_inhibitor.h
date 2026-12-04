#pragma once

#include <QObject>
#include <QString>

// Prevents screen blanking and idle lock while media is playing via the
// standard org.freedesktop.ScreenSaver D-Bus interface. Releases automatically
// on pause, stop, or destruction.
class IdleInhibitor : public QObject {
    Q_OBJECT
public:
    explicit IdleInhibitor(const QString &appName = QStringLiteral("AI Music Video Channel"),
                           const QString &reason = QStringLiteral("Watching live video"),
                           QObject *parent = nullptr);
    ~IdleInhibitor() override;

    void setActive(bool active);
    bool isActive() const { return m_active; }

private:
    void acquire();
    void release();

    QString m_appName;
    QString m_reason;
    bool m_active = false;
    bool m_hasCookie = false;
    quint32 m_cookie = 0;
};
