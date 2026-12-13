#include "channel_model.h"

#include "ocme_guide_poller.h"

ChannelModel::ChannelModel(QObject *parent) : QAbstractListModel(parent) {}

int ChannelModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_channels.size());
}

QVariant ChannelModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_channels.size())
        return {};
    const ChannelEntry &c = m_channels.at(index.row());
    switch (role) {
    case IdRole:
        return c.id;
    case TitleRole:
        return c.title;
    case SubtitleRole:
        return c.subtitle;
    case CategoryRole:
        return c.category;
    case BadgeRole:
        return c.badge;
    case LogoUrlRole:
        return c.logoUrl;
    case UrlRole:
        return c.url;
    case KindRole:
        return c.kind;
    case LiveRole:
        return c.live;
    case FavoriteRole:
        return c.favorite;
    case SourceIndexRole:
        return index.row();
    case ChannelNumberRole:
        return c.channelNumber;
    case DisplayNumberRole:
        return c.displayNumber;
    case SlugRole:
        return c.slug;
    case TaglineRole:
        return c.tagline;
    case AccentColorRole:
        return c.accentColor;
    case PosterUrlRole:
        return c.posterUrl;
    case ThumbnailUrlRole:
        return c.thumbnailUrl;
    case PublicOriginRole:
        return c.publicOrigin;
    case TvGuideUrlRole:
        return c.tvGuideUrl;
    case DirectoryVisibilityRole:
        return c.directoryVisibility;
    case PlayableRole:
        return c.playable;
    case FeaturedRole:
        return c.featured;
    case FeaturedRankRole:
        return c.featuredRank;
    case FeaturedBadgeRole:
        return c.featuredBadge;
    case ChannelModeRole:
        return c.channelMode;
    case LiveShowTitleRole:
        return c.liveShowTitle;
    case LiveTrackTitleRole:
        return c.liveTrackTitle;
    case LiveProgressRole:
        return c.liveProgress;
    case NextSlotTitleRole:
        return c.nextSlotTitle;
    case NextSlotTimeRole:
        return c.nextSlotTime;
    case ShowrunnerNameRole:
        return c.showrunnerName;
    case ShowrunnerUrlRole:
        return c.showrunnerUrl;
    case ShowrunnerDomainRole:
        return c.showrunnerDomain;
    case CreatorsRole:
        return c.creators;
    case GoLiveActiveRole:
        return c.goLiveActive;
    case GoLiveTitleRole:
        return c.goLiveTitle;
    case GoLiveHostRole:
        return c.goLiveHost;
    default:
        return {};
    }
}

QHash<int, QByteArray> ChannelModel::roleNames() const {
    return {
        {IdRole, "channelId"},
        {TitleRole, "title"},
        {SubtitleRole, "subtitle"},
        {CategoryRole, "category"},
        {BadgeRole, "badge"},
        {LogoUrlRole, "logoUrl"},
        {UrlRole, "url"},
        {KindRole, "kind"},
        {LiveRole, "live"},
        {FavoriteRole, "favorite"},
        {SourceIndexRole, "sourceIndex"},
        {ChannelNumberRole, "channelNumber"},
        {DisplayNumberRole, "displayNumber"},
        {SlugRole, "slug"},
        {TaglineRole, "tagline"},
        {AccentColorRole, "accentColor"},
        {PosterUrlRole, "posterUrl"},
        {ThumbnailUrlRole, "thumbnailUrl"},
        {PublicOriginRole, "publicOrigin"},
        {TvGuideUrlRole, "tvGuideUrl"},
        {DirectoryVisibilityRole, "directoryVisibility"},
        {PlayableRole, "playable"},
        {FeaturedRole, "featured"},
        {FeaturedRankRole, "featuredRank"},
        {FeaturedBadgeRole, "featuredBadge"},
        {ChannelModeRole, "channelMode"},
        {LiveShowTitleRole, "liveShowTitle"},
        {LiveTrackTitleRole, "liveTrackTitle"},
        {LiveProgressRole, "liveProgress"},
        {NextSlotTitleRole, "nextSlotTitle"},
        {NextSlotTimeRole, "nextSlotTime"},
        {ShowrunnerNameRole, "showrunnerName"},
        {ShowrunnerUrlRole, "showrunnerUrl"},
        {ShowrunnerDomainRole, "showrunnerDomain"},
        {CreatorsRole, "creators"},
        {GoLiveActiveRole, "goLiveActive"},
        {GoLiveTitleRole, "goLiveTitle"},
        {GoLiveHostRole, "goLiveHost"},
    };
}

void ChannelModel::setChannels(const QList<ChannelEntry> &channels) {
    beginResetModel();
    m_channels = channels;
    endResetModel();
    emit countChanged();
}

void ChannelModel::setFavorites(const QSet<QString> &favoriteIds) {
    for (int i = 0; i < m_channels.size(); ++i) {
        const bool fav = favoriteIds.contains(m_channels.at(i).id);
        if (m_channels[i].favorite != fav) {
            m_channels[i].favorite = fav;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx, {FavoriteRole});
        }
    }
}

bool ChannelModel::updateChannelLiveMetadata(const QString &channelId, const OcmeChannelLiveState &state,
                                             const QString &fallbackPosterOrLogo) {
    for (int i = 0; i < m_channels.size(); ++i) {
        if (m_channels.at(i).id != channelId)
            continue;
        ChannelEntry &c = m_channels[i];
        c.channelMode = state.channelMode;
        const bool isLiveNow = state.isLive && state.channelMode != QStringLiteral("test") && c.playable;
        c.live = isLiveNow;
        c.badge = isLiveNow ? QStringLiteral("LIVE")
                            : (c.directoryVisibility == QStringLiteral("coming_soon")
                                   ? QStringLiteral("SOON")
                                   : QStringLiteral("STANDBY"));
        c.liveShowTitle = state.liveShowTitle;
        c.liveTrackTitle = state.liveTrackTitle;
        c.liveProgress = state.liveProgress;
        c.nextSlotTitle = state.nextSlotTitle;
        c.nextSlotTime = state.nextSlotTime;
        if (!state.thumbnailUrl.isEmpty())
            c.thumbnailUrl = state.thumbnailUrl;
        else if (!fallbackPosterOrLogo.isEmpty())
            c.thumbnailUrl = fallbackPosterOrLogo;
        c.showrunnerName = state.showrunner.valid ? state.showrunner.name : QString();
        c.showrunnerUrl = state.showrunner.valid ? state.showrunner.url : QString();
        c.showrunnerDomain = state.showrunner.valid ? state.showrunner.domain : QString();
        QVariantList crList;
        crList.reserve(state.creators.size());
        for (const auto &cr : state.creators)
            crList.append(cr.toVariantMap());
        c.creators = crList;
        c.goLiveActive = state.goLive.active;
        c.goLiveTitle = state.goLive.showTitle;
        c.goLiveHost = state.goLive.hostName;

        const QModelIndex idx = index(i);
        emit dataChanged(idx, idx,
                         {LiveRole, BadgeRole, ChannelModeRole, LiveShowTitleRole, LiveTrackTitleRole,
                          LiveProgressRole, NextSlotTitleRole, NextSlotTimeRole, ThumbnailUrlRole, ShowrunnerNameRole,
                          ShowrunnerUrlRole, ShowrunnerDomainRole, CreatorsRole, GoLiveActiveRole, GoLiveTitleRole,
                          GoLiveHostRole});
        return true;
    }
    return false;
}

ChannelFilterModel::ChannelFilterModel(QObject *parent) : QSortFilterProxyModel(parent) {
    setDynamicSortFilter(true);
    connect(this, &QAbstractItemModel::rowsInserted, this, &ChannelFilterModel::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &ChannelFilterModel::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &ChannelFilterModel::countChanged);
    connect(this, &QAbstractItemModel::layoutChanged, this, &ChannelFilterModel::countChanged);
}

void ChannelFilterModel::setSearchQuery(const QString &query) {
    const QString cleaned = query.trimmed();
    if (m_searchQuery == cleaned)
        return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    beginFilterChange();
    m_searchQuery = cleaned;
    endFilterChange();
#else
    m_searchQuery = cleaned;
    invalidateFilter();
#endif
    emit filterChanged();
    emit countChanged();
}

void ChannelFilterModel::setCategoryFilter(const QString &category) {
    const QString cleaned = category.trimmed().isEmpty() ? QStringLiteral("all") : category.trimmed().toLower();
    if (m_categoryFilter == cleaned)
        return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    beginFilterChange();
    m_categoryFilter = cleaned;
    endFilterChange();
#else
    m_categoryFilter = cleaned;
    invalidateFilter();
#endif
    emit filterChanged();
    emit countChanged();
}

int ChannelFilterModel::sourceIndexForRow(int proxyRow) const {
    if (proxyRow < 0 || proxyRow >= rowCount())
        return -1;
    return mapToSource(index(proxyRow, 0)).row();
}

bool ChannelFilterModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const {
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    if (!idx.isValid())
        return false;

    if (m_categoryFilter == QStringLiteral("ocme") || m_categoryFilter == QStringLiteral("network")) {
        const QString kind = sourceModel()->data(idx, ChannelModel::KindRole).toString();
        if (kind != QStringLiteral("mvc") && kind != QStringLiteral("ocme"))
            return false;
    } else if (m_categoryFilter == QStringLiteral("live")) {
        if (!sourceModel()->data(idx, ChannelModel::LiveRole).toBool())
            return false;
    } else if (m_categoryFilter == QStringLiteral("favorites")) {
        if (!sourceModel()->data(idx, ChannelModel::FavoriteRole).toBool())
            return false;
    } else if (m_categoryFilter == QStringLiteral("open")) {
        if (sourceModel()->data(idx, ChannelModel::KindRole).toString() != QStringLiteral("open"))
            return false;
    } else if (m_categoryFilter == QStringLiteral("m3u")) {
        if (sourceModel()->data(idx, ChannelModel::KindRole).toString() != QStringLiteral("m3u"))
            return false;
    } else if (m_categoryFilter == QStringLiteral("smart")) {
        if (sourceModel()->data(idx, ChannelModel::KindRole).toString() != QStringLiteral("smart"))
            return false;
    } else if (m_categoryFilter == QStringLiteral("local")) {
        const QString badge = sourceModel()->data(idx, ChannelModel::BadgeRole).toString();
        const QString id = sourceModel()->data(idx, ChannelModel::IdRole).toString();
        if (badge != QStringLiteral("LOCAL") && !id.startsWith(QStringLiteral("smart-local-")))
            return false;
    }

    if (m_searchQuery.isEmpty())
        return true;

    const QString title = sourceModel()->data(idx, ChannelModel::TitleRole).toString();
    const QString subtitle = sourceModel()->data(idx, ChannelModel::SubtitleRole).toString();
    const QString category = sourceModel()->data(idx, ChannelModel::CategoryRole).toString();
    const QString badge = sourceModel()->data(idx, ChannelModel::BadgeRole).toString();
    const QString dispNum = sourceModel()->data(idx, ChannelModel::DisplayNumberRole).toString();
    const QString show = sourceModel()->data(idx, ChannelModel::LiveShowTitleRole).toString();
    const QString showrunner = sourceModel()->data(idx, ChannelModel::ShowrunnerNameRole).toString();
    const QString tagline = sourceModel()->data(idx, ChannelModel::TaglineRole).toString();
    return title.contains(m_searchQuery, Qt::CaseInsensitive)
           || subtitle.contains(m_searchQuery, Qt::CaseInsensitive)
           || category.contains(m_searchQuery, Qt::CaseInsensitive)
           || badge.contains(m_searchQuery, Qt::CaseInsensitive)
           || dispNum.contains(m_searchQuery, Qt::CaseInsensitive)
           || show.contains(m_searchQuery, Qt::CaseInsensitive)
           || showrunner.contains(m_searchQuery, Qt::CaseInsensitive)
           || tagline.contains(m_searchQuery, Qt::CaseInsensitive);
}
