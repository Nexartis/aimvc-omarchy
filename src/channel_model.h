#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QString>
#include <QVariantList>

struct OcmeChannelLiveState;

struct ChannelEntry {
    QString id;
    QString title;
    QString subtitle;
    QString category;
    QString badge;
    QString logoUrl;
    QString url;
    QString kind; // "mvc", "ocme", "smart", "open", "m3u"
    bool live = false;
    bool favorite = false;

    // OCME v2 Network & Live EPG metadata.
    int channelNumber = 0;
    QString displayNumber;
    QString slug;
    QString tagline;
    QString accentColor;
    QString posterUrl;
    QString thumbnailUrl;
    QString publicOrigin;
    QString tvGuideUrl;
    QString directoryVisibility; // "public" | "coming_soon" | "unlisted" | "hidden"
    bool playable = true;
    bool featured = false;
    int featuredRank = 0;
    QString featuredBadge;
    QString channelMode; // "live" | "test"
    QString liveShowTitle;
    QString liveTrackTitle;
    double liveProgress = 0.0;
    QString nextSlotTitle;
    QString nextSlotTime;
    QString showrunnerName;
    QString showrunnerUrl;
    QString showrunnerDomain;
    QVariantList creators;
    bool goLiveActive = false;
    QString goLiveTitle;
    QString goLiveHost;
};

class ChannelModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        TitleRole,
        SubtitleRole,
        CategoryRole,
        BadgeRole,
        LogoUrlRole,
        UrlRole,
        KindRole,
        LiveRole,
        FavoriteRole,
        SourceIndexRole,
        ChannelNumberRole,
        DisplayNumberRole,
        SlugRole,
        TaglineRole,
        AccentColorRole,
        PosterUrlRole,
        ThumbnailUrlRole,
        PublicOriginRole,
        TvGuideUrlRole,
        DirectoryVisibilityRole,
        PlayableRole,
        FeaturedRole,
        FeaturedRankRole,
        FeaturedBadgeRole,
        ChannelModeRole,
        LiveShowTitleRole,
        LiveTrackTitleRole,
        LiveProgressRole,
        NextSlotTitleRole,
        NextSlotTimeRole,
        ShowrunnerNameRole,
        ShowrunnerUrlRole,
        ShowrunnerDomainRole,
        CreatorsRole,
        GoLiveActiveRole,
        GoLiveTitleRole,
        GoLiveHostRole
    };

    explicit ChannelModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setChannels(const QList<ChannelEntry> &channels);
    void setFavorites(const QSet<QString> &favoriteIds);
    bool updateChannelLiveMetadata(const QString &channelId, const OcmeChannelLiveState &state,
                                   const QString &fallbackPosterOrLogo = {});
    const QList<ChannelEntry> &channels() const { return m_channels; }

signals:
    void countChanged();

private:
    QList<ChannelEntry> m_channels;
};

class ChannelFilterModel : public QSortFilterProxyModel {
    Q_OBJECT
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY filterChanged)
    Q_PROPERTY(QString categoryFilter READ categoryFilter WRITE setCategoryFilter NOTIFY filterChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    explicit ChannelFilterModel(QObject *parent = nullptr);

    QString searchQuery() const { return m_searchQuery; }
    void setSearchQuery(const QString &query);

    QString categoryFilter() const { return m_categoryFilter; }
    void setCategoryFilter(const QString &category);

    Q_INVOKABLE int sourceIndexForRow(int proxyRow) const;

signals:
    void filterChanged();
    void countChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    QString m_searchQuery;
    QString m_categoryFilter = QStringLiteral("all"); // "all", "ocme", "live", "favorites", "smart", "open", "m3u"
};
