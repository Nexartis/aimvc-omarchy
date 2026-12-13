#pragma once

#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include "ocme_directory_client.h"

class QNetworkReply;

struct OcmeShowrunnerAttribution {
    bool valid = false;
    QString name;
    QString label;
    QString domain;
    QString url;
    QString siteDid;
    QString showrunnerDid;
    QString characterBadgeName;

    QVariantMap toVariantMap() const;
};

struct OcmeSplitContributor {
    QString name;
    QString creatorDid;
    QString role;
    double sharePercent = -1.0;
    QString cubiUrl;
    QString cubiDomain;
    QString xHandle;

    QVariantMap toVariantMap() const;
};

struct OcmeCreatorAttribution {
    QString name;
    QString creatorDid;
    QString xHandle;
    QString cubiUrl;
    QString cubiDomain;
    QString role;
    double sharePercent = -1.0;
    int itemCount = 0;

    QVariantMap toVariantMap() const;
};

struct OcmeProgramItem {
    QString contentDid;
    QString title;
    QString creatorName;
    QString creatorDid;
    QString xHandle;
    int durationSeconds = 0;
    QString creatorCubiUrl;
    QString creatorCubiDomain;
    QList<OcmeSplitContributor> splitContributors;

    QVariantMap toVariantMap() const;
};

struct OcmeGoLiveState {
    bool active = false;
    QString showTitle;
    QString hostName;
    QString hostCreatorDid;
    QString hostXHandle;
    QString startedAt;
    bool autoSplice = false;

    QVariantMap toVariantMap() const;
};

struct OcmeChannelLiveState {
    QString localChannelId;
    qint64 fetchedAtMs = 0;
    bool reachable = false;
    bool isLive = false;
    QString channelMode; // "live" | "test" | ""
    QString slotId;
    QString broadcastId;
    QString liveShowTitle;
    QString liveTrackTitle;
    QString liveTrackCreator;
    double liveProgress = 0.0; // [0.0, 1.0]
    qint64 elapsedMs = 0;
    qint64 remainingMs = 0;
    QString slotStartTime;
    QString slotEndTime;
    QString nextSlotTitle;
    QString nextSlotTime;
    QString thumbnailUrl;
    QString streamUrl;
    QString continuousStreamUrl;
    OcmeShowrunnerAttribution showrunner;
    QList<OcmeCreatorAttribution> creators;
    QList<OcmeProgramItem> currentProgram;
    OcmeGoLiveState goLive;
    QString scheduleTimezone;
    QString updatedAt;
};

class OcmeGuidePoller : public QObject {
    Q_OBJECT

public:
    static constexpr int kActiveNowPlayingIntervalMs = 30000;
    static constexpr int kNetworkNowPlayingIntervalMs = 90000;
    static constexpr int kDiscoveryRefreshDebounceMs = 15000;
    static constexpr qint64 kWeeklyScheduleTtlMs = 900000; // 15m TTL per channel
    static constexpr int kMaxConcurrentNowPlaying = 3;
    static constexpr int kMaxScheduleCacheEntries = 16;
    static constexpr qint64 kMaxNowPlayingBytes = 512 * 1024;
    static constexpr qint64 kMaxWeeklyBytes = 2 * 1024 * 1024;
    static constexpr int kTimeoutMs = 6000;
    static constexpr int kMaxRedirects = 3;

    explicit OcmeGuidePoller(QNetworkAccessManager *nam, QObject *parent = nullptr);
    ~OcmeGuidePoller() override;

    void setChannels(const QList<OcmeChannel> &channels, const QString &ch01OriginOverride = {});
    void setActiveChannel(const QString &localChannelId);
    void setDiscoveryOpen(bool open);
    void startPolling();
    void stopPolling();
    void refreshActiveChannel(bool forceWeekly = false);
    void refreshNetworkNowPlaying(bool force = false);
    void ensureWeeklySchedule(const QString &localChannelId, bool force = false);

    const OcmeChannelLiveState *liveState(const QString &localChannelId) const;
    QVariantList scheduleSlotsFor(const QString &localChannelId) const;
    QVariantMap networkStats() const;

    static OcmeChannelLiveState parseNowPlayingPayload(const QByteArray &jsonBytes,
                                                       const QString &localChannelId,
                                                       const QString &publicOrigin);
    static QVariantList parseWeeklySchedulePayload(const QByteArray &jsonBytes,
                                                   const QString &currentSlotId = {},
                                                   const QString &publicOrigin = {});
    static QString ensureMiniPlayerQuery(const QString &nowPlayingUrl);

signals:
    void channelLiveStateChanged(const QString &localChannelId);
    void activeScheduleChanged(const QString &localChannelId);
    void networkStatsChanged();

private:
    struct TargetChannel {
        QString localChannelId;
        QString publicOrigin;
        QString nowPlayingUrl;
        QString weeklyScheduleUrl;
        bool playable = false;
        bool allowLoopback = false;
    };

    struct CachedSchedule {
        qint64 fetchedAtMs = 0;
        QByteArray rawJson;
        QVariantList scheduleSlots;
    };

    void enqueueNowPlaying(const QString &localChannelId, bool priority = false);
    void pumpNowPlayingQueue();
    void fetchNowPlayingHop(const TargetChannel &target, const QUrl &url, int redirectsRemaining, int gen);
    void fetchWeeklyScheduleHop(const TargetChannel &target, const QUrl &url, int redirectsRemaining, int gen);
    bool isAllowedPollUrl(const QUrl &url, bool allowLoopback) const;

    QNetworkAccessManager *m_nam = nullptr;
    QHash<QString, TargetChannel> m_targets;
    QStringList m_targetOrder;
    QHash<QString, OcmeChannelLiveState> m_liveStates;
    QHash<QString, CachedSchedule> m_scheduleCache;
    QStringList m_scheduleOrder;

    QString m_activeChannelId;
    bool m_pollingActive = false;
    bool m_discoveryOpen = false;
    qint64 m_lastNetworkSweepMs = 0;
    int m_generation = 0;

    QQueue<QString> m_npQueue;
    QSet<QString> m_npQueued;
    QSet<QString> m_npInFlight;
    QSet<QString> m_weeklyInFlight;
    QList<QPointer<QNetworkReply>> m_activeReplies;

    QTimer m_activeTimer;
    QTimer m_networkTimer;
};
