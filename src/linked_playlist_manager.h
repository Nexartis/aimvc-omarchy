#pragma once

#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include "omarchy_kit/crypto/media_companion_wire.hpp"

class Backend;
class LocalVaultManager;

class LinkedPlaylistManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList playlists READ playlists NOTIFY playlistsChanged)
    Q_PROPERTY(int count READ count NOTIFY playlistsChanged)
    Q_PROPERTY(int activeTransfersCount READ activeTransfersCount NOTIFY transfersChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY transfersChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY statusChanged)

public:
    explicit LinkedPlaylistManager(Backend *backend,
                                   LocalVaultManager *vault,
                                   const QString &stateDirOverride = {},
                                   QObject *parent = nullptr);
    ~LinkedPlaylistManager() override;

    QVariantList playlists() const { return m_playlistsView; }
    int count() const { return m_playlists.size(); }
    int activeTransfersCount() const { return m_activeProcesses.size(); }
    bool busy() const { return !m_activeProcesses.isEmpty(); }
    QString statusText() const { return m_statusText; }
    QString errorText() const { return m_errorText; }
    QString stateDir() const { return m_stateDir; }

    void setPrivacyLockDir(const QString &lockDir);
    bool isPrivacyShieldBlockingEgress() const;

    Q_INVOKABLE void reload();
    Q_INVOKABLE QVariantMap createLinkedPlaylist(const QString &title,
                                                 const QString &cubiDomainId = {},
                                                 const QStringList &memberKids = {},
                                                 const QString &syncMode = QStringLiteral("collaborative_append"));
    Q_INVOKABLE QVariantMap acceptLinkedPlaylist(const QString &playlistId,
                                                 const QString &manifestBundleId,
                                                 const QString &cubiDomainId,
                                                 const QString &grantUrl = {});
    Q_INVOKABLE QVariantMap syncLinkedPlaylist(const QString &playlistId);
    Q_INVOKABLE QVariantMap revokeMember(const QString &playlistId, const QString &memberKid);

    Q_INVOKABLE bool downloadAll(const QString &playlistId);
    Q_INVOKABLE bool downloadItemNow(const QString &playlistId, const QString &itemId);
    Q_INVOKABLE void pauseTransfers(const QString &playlistId = {});
    Q_INVOKABLE int freeLocalSpace(const QString &playlistId);
    Q_INVOKABLE bool updateSyncSettings(const QString &playlistId, const QVariantMap &patch);

    Q_INVOKABLE void toggleExpanded(const QString &playlistId);
    Q_INVOKABLE bool isExpanded(const QString &playlistId) const;
    Q_INVOKABLE void toggleSyncSettingsExpanded(const QString &playlistId);
    Q_INVOKABLE bool isSyncSettingsExpanded(const QString &playlistId) const;

    QJsonObject transferProgressSnapshot(const QString &playlistId = {}) const;
    QJsonObject playlistStatusForMcp(const QString &playlistId = {}) const;

    // Test/local helper: register or update a validated manifest directly on disk (0600 atomic).
    bool saveManifestAtomic(const OmarchyKit::Crypto::LinkedPlaylistV1 &manifest, QString *errorOut = nullptr);
    bool saveSyncSettingsAtomic(const OmarchyKit::Crypto::PlaylistSyncSettingsV1 &settings, QString *errorOut = nullptr);

signals:
    void playlistsChanged();
    void transfersChanged();
    void statusChanged();

private:
    struct ItemTransferRuntime {
        QString state = QStringLiteral("cloud"); // "local" | "cloud" | "queued" | "downloading" | "paused" | "paused_privacy_shield" | "error"
        qint64 completedChunks = 0;
        qint64 totalChunks = 0;
        qint64 bytesDownloaded = 0;
        qint64 bytesTotal = 0;
        QString priority = QStringLiteral("background");
        QString errorMessage;
    };

    void setupPrivacyShieldWatcher();
    void abortAllForPrivacyShield();
    void rebuildViewModel();
    QString resolveVaultCliPath() const;
    QString manifestPathFor(const QString &playlistId) const;
    QString syncSettingsPathFor(const QString &playlistId) const;
    void refreshHydrationFromLocalVault();
    OmarchyKit::Crypto::TransferProgressV1 buildProgressForPlaylist(const OmarchyKit::Crypto::LinkedPlaylistV1 &lp) const;
    bool startSyncPullProcess(const QString &playlistId,
                              const OmarchyKit::Crypto::LinkedPlaylistItemV1 &item,
                              const QString &priority);

    QPointer<Backend> m_backend;
    QPointer<LocalVaultManager> m_vault;
    QString m_stateDir;
    QString m_stagingDir;
    QString m_privacyLockDir;
    QFileSystemWatcher m_shieldWatcher;

    QList<OmarchyKit::Crypto::LinkedPlaylistV1> m_playlists;
    QHash<QString, OmarchyKit::Crypto::PlaylistSyncSettingsV1> m_syncSettings;
    QHash<QString, QHash<QString, ItemTransferRuntime>> m_transferStates; // playlistId -> sha256 -> state
    QHash<QString, qint64> m_lastPingSyncMs;
    QHash<QString, qint64> m_playlistSpeedBps;
    QHash<QString, QPointer<QProcess>> m_activeProcesses; // key: playlistId or playlistId:itemId

    QSet<QString> m_expandedPlaylists;
    QSet<QString> m_expandedSyncSettings;
    QVariantList m_playlistsView;
    QString m_statusText;
    QString m_errorText;
};
