#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QString>

struct ChannelEntry {
    QString id;
    QString title;
    QString subtitle;
    QString category;
    QString badge;
    QString logoUrl;
    QString url;
    QString kind; // "mvc", "open", "m3u"
    bool live = false;
    bool favorite = false;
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
        SourceIndexRole
    };

    explicit ChannelModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setChannels(const QList<ChannelEntry> &channels);
    void setFavorites(const QSet<QString> &favoriteIds);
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
    QString m_categoryFilter = QStringLiteral("all"); // "all", "live", "favorites", "open", "m3u"
};
