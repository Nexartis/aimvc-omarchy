#include "playlist_items_model.h"

#include <QRandomGenerator>
#include <QSet>
#include <limits>

#include "playlist_codec.h"

namespace {

QString formatItemDuration(int sec, bool live) {
    if (live)
        return QStringLiteral("LIVE");
    if (sec <= 0)
        return QString();
    const int h = sec / 3600;
    const int m = (sec % 3600) / 60;
    const int s = sec % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

} // namespace

PlaylistItemsModel::PlaylistItemsModel(QObject *parent) : QAbstractListModel(parent) {}

int PlaylistItemsModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant PlaylistItemsModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size())
        return {};
    const MediaItem &item = m_items.at(index.row());
    switch (role) {
    case ItemIdRole:
        return item.id;
    case ConnectorRole:
        return item.connector;
    case TitleRole:
        return item.title;
    case CreatorRole:
        return item.creator;
    case DurationSecRole:
        return item.durationSec;
    case DurationLabelRole:
        return formatItemDuration(item.durationSec, item.live);
    case ThumbnailUrlRole:
        return item.thumbnailUrl;
    case SourceUriRole:
        return item.sourceUri;
    case PlayableUrlRole:
        return item.playableUrl;
    case LiveRole:
        return item.live;
    case HealthStatusRole:
        return m_healthByKey.value(item.canonicalKey(), QStringLiteral("unknown"));
    case RowIndexRole:
        return index.row();
    default:
        return {};
    }
}

QHash<int, QByteArray> PlaylistItemsModel::roleNames() const {
    return {
        {ItemIdRole, "itemId"},
        {ConnectorRole, "connector"},
        {TitleRole, "title"},
        {CreatorRole, "creator"},
        {DurationSecRole, "durationSec"},
        {DurationLabelRole, "durationLabel"},
        {ThumbnailUrlRole, "thumbnailUrl"},
        {SourceUriRole, "sourceUri"},
        {PlayableUrlRole, "playableUrl"},
        {LiveRole, "live"},
        {HealthStatusRole, "healthStatus"},
        {RowIndexRole, "rowIndex"},
    };
}

int PlaylistItemsModel::totalDurationSec() const {
    qint64 total = 0;
    for (const MediaItem &item : m_items) {
        if (item.durationSec > 0)
            total += item.durationSec;
    }
    return static_cast<int>(qMin<qint64>(total, std::numeric_limits<int>::max()));
}

QString PlaylistItemsModel::totalDurationLabel() const {
    return PlaylistCodec::formatTotalDuration(totalDurationSec());
}

void PlaylistItemsModel::setItems(const QList<MediaItem> &items) {
    beginResetModel();
    m_items = items;
    m_healthByKey.clear();
    endResetModel();
    emit summaryChanged();
}

void PlaylistItemsModel::clear() {
    if (m_items.isEmpty())
        return;
    beginResetModel();
    m_items.clear();
    m_healthByKey.clear();
    endResetModel();
    emit summaryChanged();
}

bool PlaylistItemsModel::moveItem(int from, int to) {
    const int n = static_cast<int>(m_items.size());
    if (from < 0 || from >= n || to < 0 || to >= n || from == to)
        return false;
    // Qt beginMoveRows requires destination index + 1 when moving downward.
    const int dest = (to > from) ? (to + 1) : to;
    if (!beginMoveRows(QModelIndex(), from, from, QModelIndex(), dest))
        return false;
    m_items.move(from, to);
    endMoveRows();
    const int lo = qMin(from, to);
    const int hi = qMax(from, to);
    emit dataChanged(index(lo), index(hi), {RowIndexRole});
    return true;
}

bool PlaylistItemsModel::removeItem(int row) {
    if (row < 0 || row >= m_items.size())
        return false;
    const QString removedKey = m_items.at(row).canonicalKey();
    beginRemoveRows(QModelIndex(), row, row);
    m_items.removeAt(row);
    endRemoveRows();
    if (!removedKey.isEmpty()) {
        bool stillPresent = false;
        for (const MediaItem &item : m_items) {
            if (item.canonicalKey() == removedKey) {
                stillPresent = true;
                break;
            }
        }
        if (!stillPresent)
            m_healthByKey.remove(removedKey);
    }
    if (row < m_items.size())
        emit dataChanged(index(row), index(static_cast<int>(m_items.size()) - 1), {RowIndexRole});
    emit summaryChanged();
    return true;
}

int PlaylistItemsModel::appendItems(const QList<MediaItem> &newItems, bool dedupe) {
    QSet<QString> existing;
    if (dedupe) {
        for (const MediaItem &m : m_items)
            existing.insert(m.canonicalKey());
    }
    QList<MediaItem> toAdd;
    for (const MediaItem &m : newItems) {
        const QString key = m.canonicalKey();
        if (dedupe && !key.isEmpty() && existing.contains(key))
            continue;
        if (!key.isEmpty())
            existing.insert(key);
        toAdd.append(m);
    }
    if (toAdd.isEmpty())
        return 0;

    const int start = static_cast<int>(m_items.size());
    beginInsertRows(QModelIndex(), start, start + static_cast<int>(toAdd.size()) - 1);
    for (const MediaItem &m : toAdd)
        m_items.append(m);
    endInsertRows();
    emit summaryChanged();
    return static_cast<int>(toAdd.size());
}

void PlaylistItemsModel::shuffle() {
    if (m_items.size() < 2)
        return;
    beginResetModel();
    auto *rng = QRandomGenerator::global();
    for (int i = static_cast<int>(m_items.size()) - 1; i > 0; --i) {
        const int j = rng->bounded(i + 1);
        m_items.swapItemsAt(i, j);
    }
    endResetModel();
}

int PlaylistItemsModel::deduplicate() {
    QSet<QString> seen;
    QList<MediaItem> unique;
    unique.reserve(m_items.size());
    for (const MediaItem &m : m_items) {
        const QString key = m.canonicalKey();
        if (!key.isEmpty() && seen.contains(key))
            continue;
        if (!key.isEmpty())
            seen.insert(key);
        unique.append(m);
    }
    const int removed = static_cast<int>(m_items.size() - unique.size());
    if (removed > 0) {
        beginResetModel();
        m_items = unique;
        endResetModel();
        emit summaryChanged();
    }
    return removed;
}

void PlaylistItemsModel::setHealthStatus(int row, const QString &status) {
    if (row < 0 || row >= m_items.size())
        return;
    m_healthByKey.insert(m_items.at(row).canonicalKey(), status);
    emit dataChanged(index(row), index(row), {HealthStatusRole});
}

void PlaylistItemsModel::setHealthStatusByKey(const QString &canonicalKey, const QString &status) {
    if (canonicalKey.isEmpty())
        return;
    m_healthByKey.insert(canonicalKey, status);
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).canonicalKey() == canonicalKey)
            emit dataChanged(index(i), index(i), {HealthStatusRole});
    }
}

void PlaylistItemsModel::clearHealthStatuses() {
    if (m_healthByKey.isEmpty())
        return;
    m_healthByKey.clear();
    if (!m_items.isEmpty())
        emit dataChanged(index(0), index(static_cast<int>(m_items.size()) - 1), {HealthStatusRole});
}
