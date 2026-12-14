#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

#include "omarchy_kit/platform_gui/mpris_service.hpp"
#include "platform/app_identity.h"

// Native MPRIS2 D-Bus bridge backed by OmarchyKit::PlatformGui::MprisService,
// adding automatic metadata redaction when PrivacyShieldLock / mesh privacy
// reports local_only or existence_hidden.
class MprisService : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool privacyRedacted READ privacyRedacted WRITE setPrivacyRedacted NOTIFY privacyRedactedChanged)

public:
    explicit MprisService(const AppIdentity &identity = {}, QObject *parent = nullptr);
    ~MprisService() override;

    bool registerOnSessionBus() { return m_kit.registerOnSessionBus(); }
    bool isRegistered() const { return m_kit.isRegistered(); }

    void setPrivacyRedacted(bool redacted);
    bool privacyRedacted() const { return m_privacyRedacted; }

    void setPlaybackState(const QString &status, const QString &trackId, const QString &title,
                          const QString &subtitle, bool canNavigate, const QString &artUrl = {},
                          qint64 durationUs = 0, bool canSeek = false);
    void setPositionUs(qint64 positionUs, bool emitSeeked = false) { m_kit.setPositionUs(positionUs, emitSeeked); }
    void setPlaybackRate(double rate) { m_kit.setPlaybackRate(rate); }
    void setVolume(double volume) { m_kit.setVolume(volume); }

    const AppIdentity &identity() const { return m_identity; }
    QString playbackStatus() const { return m_kit.playbackStatus(); }
    QVariantMap metadata() const { return m_kit.metadata(); }
    double volume() const { return m_kit.volume(); }
    double rate() const { return m_kit.rate(); }
    qint64 positionUs() const { return m_kit.positionUs(); }
    bool canSeek() const { return m_kit.canSeek(); }
    bool canGoNext() const { return m_kit.canGoNext(); }
    bool canGoPrevious() const { return m_kit.canGoPrevious(); }

signals:
    void privacyRedactedChanged();
    void playRequested();
    void pauseRequested();
    void playPauseRequested();
    void nextRequested();
    void previousRequested();
    void stopRequested();
    void raiseRequested();
    void quitRequested();
    void volumeChangeRequested(double volume);
    void seekRequested(qint64 offsetUs);
    void setPositionRequested(qint64 positionUs);
    void rateChangeRequested(double rate);

private:
    void applyPlaybackState();

    AppIdentity m_identity;
    OmarchyKit::PlatformGui::MprisService m_kit;
    bool m_privacyRedacted = false;
    bool m_lastWasPrivate = false;
    bool m_hasState = false;
    QString m_lastStatus = QStringLiteral("Stopped");
    QString m_lastTrackId;
    QString m_lastTitle;
    QString m_lastSubtitle;
    bool m_lastCanNavigate = false;
    QString m_lastArtUrl;
    qint64 m_lastDurationUs = 0;
    bool m_lastCanSeek = false;
};
