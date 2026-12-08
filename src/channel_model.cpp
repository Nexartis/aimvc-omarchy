#include "channel_model.h"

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

    if (m_categoryFilter == QStringLiteral("live")) {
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
    return title.contains(m_searchQuery, Qt::CaseInsensitive)
           || subtitle.contains(m_searchQuery, Qt::CaseInsensitive)
           || category.contains(m_searchQuery, Qt::CaseInsensitive)
           || badge.contains(m_searchQuery, Qt::CaseInsensitive);
}
