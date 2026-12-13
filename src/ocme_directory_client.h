#pragma once

#include <QList>
#include <QMap>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUrl>

class QHostAddress;
class QJsonObject;
class QNetworkReply;

struct OcmeStreamOverrides {
    QString hlsMasterUrl;
    QString hlsUrl;
    QString nowPlayingUrl;
    QString tvGuideUrl;
};

struct OcmeChannelBranding {
    QString displayName;
    QString shortName;
    QString tagline;
    bool hasIsFeatured = false;
    bool isFeatured = false;
    int featuredRank = 0; // 0 == null; valid 1..3
    QString featuredBadge;
    QString logoUrl;
    QString posterUrl;
    QString accentColor; // lowercase #rgb | #rrggbb | #rrggbbaa
    QMap<QString, QString> socialLinks;
    QStringList originAliases;
    OcmeStreamOverrides streamOverrides;
    bool placeholder = false;
};

struct OcmeChannel {
    QString id;                  // sanitized registry id (max 128)
    QString name;                // sanitized name (max 160)
    QString shortName;           // max 40
    QString slug;                // ^[a-z0-9]+(?:-[a-z0-9]+)*$ (max 80)
    QString tagline;             // default "24/7 Open Creator Broadcast" (max 200)
    QString description;         // max 2000
    int channelNumber = 0;       // 0 == null; valid 1..999999
    QString displayNumber;       // "CH 01".."CH 99", "CH 100"
    int sortOrder = 100;         // 0..999999
    QString directoryVisibility; // "public" | "coming_soon" | "unlisted" | "hidden"
    QString status;              // lowercased max 32 ("active", "inactive", "draft", "archived", ...)
    QString url;                 // normalized https origin
    QString publicOrigin;        // normalized https origin (or empty)
    QString broadcasterDid;      // max 256
    QString hlsUrl;
    QString hlsMasterUrl;
    QString nowPlayingUrl;
    QString tvGuideUrl;
    bool isFeatured = false;
    int featuredRank = 0;        // 0 == null; valid 1..3
    QString featuredBadge;
    OcmeChannelBranding branding;
    int version = 1;
    QString updatedAt;

    bool isPlayable() const;
    QString canonicalLocalChannelId() const;
    QString displayDomain() const;
};

struct OcmeChannelReservation {
    int channelNumber = 0; // 1..999999
    QString slug;
    QString label;       // max 120
    QString reason;      // max 240
    QString reservedFor; // max 120
    QString status;      // max 32
    QString createdAt;   // max 64
};

struct OcmeDirectorySnapshot {
    bool success = false;
    QList<OcmeChannel> channels;
    QList<OcmeChannelReservation> reservations;
    QString etag;
    QString generatedAt;
    QString requestId;
    qint64 fetchedAtMs = 0;
    bool notModified = false;
    bool fromCache = false;
    bool stale = false;
    QString error;
};

class OcmeDirectoryClient : public QObject {
    Q_OBJECT

public:
    static constexpr const char *kDefaultRegistryOrigin = "https://prod.ocmeregistry.com";
    static constexpr const char *kPublicChannelsPath = "/api/public/channels";
    static constexpr qint64 kMaxResponseBytes = 512 * 1024;
    static constexpr qint64 kMaxCacheFileBytes = 1024 * 1024;
    static constexpr int kRequestTimeoutMs = 8000;
    static constexpr int kMaxRedirects = 3;

    explicit OcmeDirectoryClient(QNetworkAccessManager *nam, const QString &cacheFilePath,
                                 QObject *parent = nullptr);
    ~OcmeDirectoryClient() override;

    void setCacheFilePath(const QString &path);
    QString cacheFilePath() const { return m_cacheFilePath; }
    void setRegistryOriginOverride(const QString &origin);
    QString resolvedEndpointUrl(bool includeComingSoon = true) const;

    bool loadFromDiskCacheOrFallback();
    void fetchAsync(bool includeComingSoon = true);

    const OcmeDirectorySnapshot &snapshot() const { return m_snapshot; }
    const OcmeChannel *findByLocalId(const QString &localOrOcmeId) const;
    QList<OcmeChannel> featuredChannels() const;
    bool isLoading() const { return m_inFlight; }

    static bool isPublicHostname(const QString &hostname);
    static bool isGlobalIpAddress(const QHostAddress &addr);
    static QString normalizeHttpsOrigin(const QString &raw);
    static QString normalizeHttpsUrl(const QString &raw);
    static QString resolvePublicHttpsUrl(const QString &rawOrRelPath, const QString &publicOrigin,
                                         const QStringList &originAliases = {});
    static QString sanitizeText(const QString &raw, int maxLen);
    static QString normalizeHexColor(const QString &raw);
    static QString normalizeSlug(const QString &raw);
    static QString sanitizeEtag(const QString &raw);
    static QString formatChannelNumber(int channelNumber);
    static bool parseChannel(const QJsonObject &raw, OcmeChannel *out);
    static bool parseReservation(const QJsonObject &raw, OcmeChannelReservation *out);
    static OcmeDirectorySnapshot parseDirectoryResponse(const QByteArray &jsonBytes,
                                                        const QString &responseEtag = {},
                                                        const QString &headerRequestId = {});
    static OcmeChannel fallbackFlagshipChannel();
    static QJsonObject serializeChannel(const OcmeChannel &ch);

signals:
    void directoryUpdated(bool changed, bool fromCache, bool stale);
    void fetchStateChanged();

private:
    void startFetchHop(const QUrl &url, const QString &ifNoneMatch, int redirectsRemaining, int gen);
    bool saveToDiskCache() const;
    static QJsonObject serializeReservation(const OcmeChannelReservation &r);

    QNetworkAccessManager *m_nam = nullptr;
    QString m_cacheFilePath;
    QString m_registryOriginOverride;
    OcmeDirectorySnapshot m_snapshot;
    QPointer<QNetworkReply> m_activeReply;
    bool m_inFlight = false;
    int m_fetchGen = 0;
};
