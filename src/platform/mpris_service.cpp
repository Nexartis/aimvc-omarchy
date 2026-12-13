#include "platform/mpris_service.h"

MprisService::MprisService(const AppIdentity &identity, QObject *parent)
    : QObject(parent),
      m_identity(identity),
      m_kit(identity.toKitIdentity(), this) {
    connect(&m_kit, &OmarchyKit::PlatformGui::MprisService::playRequested, this, &MprisService::playRequested);
    connect(&m_kit, &OmarchyKit::PlatformGui::MprisService::pauseRequested, this, &MprisService::pauseRequested);
    connect(&m_kit, &OmarchyKit::PlatformGui::MprisService::playPauseRequested, this, &MprisService::playPauseRequested);
    connect(&m_kit, &OmarchyKit::PlatformGui::MprisService::nextRequested, this, &MprisService::nextRequested);
    connect(&m_kit, &OmarchyKit::PlatformGui::MprisService::previousRequested, this, &MprisService::previousRequested);
    connect(&m_kit, &OmarchyKit::PlatformGui::MprisService::stopRequested, this, &MprisService::stopRequested);
    connect(&m_kit, &OmarchyKit::PlatformGui::MprisService::raiseRequested, this, &MprisService::raiseRequested);
    connect(&m_kit, &OmarchyKit::PlatformGui::MprisService::quitRequested, this, &MprisService::quitRequested);
    connect(&m_kit, &OmarchyKit::PlatformGui::MprisService::volumeChangeRequested, this, &MprisService::volumeChangeRequested);
    connect(&m_kit, &OmarchyKit::PlatformGui::MprisService::seekRequested, this, &MprisService::seekRequested);
    connect(&m_kit, &OmarchyKit::PlatformGui::MprisService::setPositionRequested, this, &MprisService::setPositionRequested);
    connect(&m_kit, &OmarchyKit::PlatformGui::MprisService::rateChangeRequested, this, &MprisService::rateChangeRequested);
}

MprisService::~MprisService() = default;

void MprisService::setPrivacyRedacted(bool redacted) {
    if (m_privacyRedacted == redacted)
        return;
    m_privacyRedacted = redacted;
    if (m_hasState)
        applyPlaybackState();
    emit privacyRedactedChanged();
}

void MprisService::setPlaybackState(const QString &status, const QString &trackId, const QString &title,
                                    const QString &subtitle, bool canNavigate, const QString &artUrl,
                                    qint64 durationUs, bool canSeek) {
    m_hasState = true;
    m_lastStatus = status;
    m_lastTrackId = trackId;
    m_lastTitle = title;
    m_lastSubtitle = subtitle;
    m_lastCanNavigate = canNavigate;
    m_lastArtUrl = artUrl;
    m_lastDurationUs = durationUs;
    m_lastCanSeek = canSeek;
    applyPlaybackState();
}

void MprisService::applyPlaybackState() {
    if (m_privacyRedacted) {
        const QString redactedTitle = m_lastTitle.isEmpty() && m_lastStatus == QLatin1String("Stopped")
                                          ? QString()
                                          : QStringLiteral("Omarchy Rocks — Private Session");
        m_kit.setPlaybackState(
            m_lastStatus,
            QStringLiteral("private_session"),
            redactedTitle,
            QString(),
            m_lastCanNavigate,
            QString(),
            0,
            m_lastCanSeek);
        return;
    }

    m_kit.setPlaybackState(
        m_lastStatus,
        m_lastTrackId,
        m_lastTitle,
        m_lastSubtitle,
        m_lastCanNavigate,
        m_lastArtUrl,
        m_lastDurationUs,
        m_lastCanSeek);
}
