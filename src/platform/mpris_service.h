#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include "platform/app_identity.h"

// Native MPRIS2 D-Bus bridge (org.mpris.MediaPlayer2 + .Player) so keyboard
// media keys, lock screens, and Omarchy's top bar media widget control any
// Omarchy media app out of the box. Gracefully no-ops without a session bus.
class MprisService : public QObject {
    Q_OBJECT
public:
    explicit MprisService(const AppIdentity &identity = {}, QObject *parent = nullptr);
    ~MprisService() override;

    bool registerOnSessionBus();
    bool isRegistered() const { return m_registered; }

    void setPlaybackState(const QString &status, const QString &trackId, const QString &title,
                          const QString &subtitle, bool canNavigate);
    void setVolume(double volume);

    const AppIdentity &identity() const { return m_identity; }
    QString playbackStatus() const { return m_playbackStatus; }
    QVariantMap metadata() const { return m_metadata; }
    double volume() const { return m_volume; }
    bool canGoNext() const { return m_canNavigate; }
    bool canGoPrevious() const { return m_canNavigate; }

signals:
    void playRequested();
    void pauseRequested();
    void playPauseRequested();
    void nextRequested();
    void previousRequested();
    void stopRequested();
    void raiseRequested();
    void quitRequested();
    void volumeChangeRequested(double volume);

private:
    void emitPropertiesChanged(const QString &interfaceName, const QVariantMap &changed);

    AppIdentity m_identity;
    bool m_registered = false;
    QString m_serviceName;
    QString m_playbackStatus = QStringLiteral("Stopped");
    QVariantMap m_metadata;
    double m_volume = 1.0;
    bool m_canNavigate = false;
};
