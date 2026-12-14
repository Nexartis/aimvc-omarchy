#include "platform/mpris_service.h"

#include <QUrl>

namespace {
bool isPrivateVaultLoopbackUrl(const QString &raw) {
    const QUrl url(raw);
    if (!url.isValid() || url.scheme().toLower() != QLatin1String("http"))
        return false;
    const QString host = url.host().toLower();
    if (host != QLatin1String("127.0.0.1") && host != QLatin1String("localhost") && host != QLatin1String("::1"))
        return false;
    return url.path().startsWith(QLatin1String("/vault/"));
}
} // namespace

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
    m_lastCanNavigate = canNavigate;
    m_lastCanSeek = canSeek;

    const bool isVaultUrl = isPrivateVaultLoopbackUrl(trackId) || isPrivateVaultLoopbackUrl(artUrl);
    if (m_privacyRedacted || isVaultUrl) {
        // SECURITY: Never cache unredacted private session / vault metadata in member fields
        // so toggling setPrivacyRedacted(false) before the next non-private setPlaybackState
        // can NEVER republish private vault titles, subtitles, artwork, or durations to D-Bus.
        m_lastWasPrivate = true;
        m_lastTrackId = QStringLiteral("private_session");
        m_lastTitle.clear();
        m_lastSubtitle.clear();
        m_lastArtUrl.clear();
        m_lastDurationUs = 0;
        applyPlaybackState();
        return;
    }

    m_lastWasPrivate = false;
    m_lastTrackId = trackId;
    m_lastTitle = title;
    m_lastSubtitle = subtitle;
    m_lastArtUrl = artUrl;
    m_lastDurationUs = durationUs;
    applyPlaybackState();
}

void MprisService::applyPlaybackState() {
    if (m_privacyRedacted) {
        const QString redactedTitle = m_lastStatus == QLatin1String("Stopped")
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
    if (m_lastWasPrivate) {
        m_kit.setPlaybackState(
            QStringLiteral("Stopped"),
            QStringLiteral("private_session"),
            QString(),
            QString(),
            false,
            QString(),
            0,
            false);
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
