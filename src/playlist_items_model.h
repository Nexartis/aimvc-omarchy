#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QString>

#include "connectors/content_connector.h"

// Smooth QAbstractListModel backing the Playlist Studio item editor.
// Uses beginMoveRows/endMoveRows and beginRemoveRows/endRemoveRows so QML
// ListView.displaced animations stay 60fps during drag-and-drop reordering.
class PlaylistItemsModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY summaryChanged)
    Q_PROPERTY(int totalDurationSec READ totalDurationSec NOTIFY summaryChanged)
    Q_PROPERTY(QString totalDurationLabel READ totalDurationLabel NOTIFY summaryChanged)

public:
    enum Role {
        ItemIdRole = Qt::UserRole + 1,
        ConnectorRole,
        TitleRole,
        CreatorRole,
        DurationSecRole,
        DurationLabelRole,
        ThumbnailUrlRole,
        SourceUriRole,
        PlayableUrlRole,
        LiveRole,
        HealthStatusRole,
        RowIndexRole,
    };

    explicit PlaylistItemsModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_items.size()); }
    int totalDurationSec() const;
    QString totalDurationLabel() const;

    const QList<MediaItem> &items() const { return m_items; }
    void setItems(const QList<MediaItem> &items);
    void clear();

    bool moveItem(int from, int to);
    bool removeItem(int row);
    int appendItems(const QList<MediaItem> &newItems, bool dedupe = true);
    void shuffle();
    int deduplicate();
    void setHealthStatus(int row, const QString &status);
    void setHealthStatusByKey(const QString &canonicalKey, const QString &status);
    void clearHealthStatuses();

signals:
    void summaryChanged();

private:
    QList<MediaItem> m_items;
    QHash<QString, QString> m_healthByKey; // canonicalKey -> "unknown"|"checking"|"ok"|"dead"
};
