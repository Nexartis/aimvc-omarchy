#pragma once

#include <QObject>

// Prevents screen blanking and idle lock while live video is playing via the
// standard org.freedesktop.ScreenSaver D-Bus interface (supported on Hyprland
// via hypridle / xdg-desktop-portal / logind). Releases automatically on pause.
class IdleInhibitor : public QObject {
    Q_OBJECT
public:
    explicit IdleInhibitor(QObject *parent = nullptr);
    ~IdleInhibitor() override;

    void setActive(bool active);
    bool isActive() const { return m_active; }

private:
    void acquire();
    void release();

    bool m_active = false;
    bool m_hasCookie = false;
    quint32 m_cookie = 0;
};
