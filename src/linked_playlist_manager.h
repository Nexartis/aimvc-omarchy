#pragma once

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

#include <memory>

#include "omarchy_kit/crypto/device_identity.hpp"
#include "omarchy_kit/crypto/media_companion_wire.hpp"
#include "omarchy_kit/crypto/xwing_kem.hpp"

class Backend;
class LocalVaultManager;

// Clean SQLCipher/SQLite3-backed Linked Playlist & One-Way Sync Manager.
// Uses OmarchyKit::Crypto directly:
//   - Ed25519 author-signed monotonic manifests (`omarchy.signed-linked-playlist/v1`)
//   - Real X-Wing epoch DEK wrap/unwrap + MediaCompanionCrypto item DEK wrap/unwrap
//   - Strict `single_owner` one-way subscriber lock (`one_way_read_only_subscriber`)
//   - Automatic playable Smart Channel (`smart-linked-<playlist_id>`) sync in Backend
//   - Fail-closed PrivacyShieldLock (`local_only`) egress guard & process abort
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

    QString localDeviceKid() const { return m_deviceKid; }
    QString localEd25519PubB64() const { return m_edPubB64; }
    QString localXWingPubB64() const;
    QString localDeviceKeyPath() const { return m_deviceKeyPath; }

    void setPrivacyLockDir(const QString &lockDir);
    bool isPrivacyShieldBlockingEgress() const;

    Q_INVOKABLE void reload();
    Q_INVOKABLE QVariantMap createLinkedPlaylist(const QString &title,
                                                 const QString &cubiDomainId = {},
                                                 const QStringList &memberKids = {},
                                                 const QString &syncMode = QStringLiteral("single_owner"));
    QVariantMap createOneWayPlaylistWithMembers(const QString &title,
                                                const QString &cubiDomain,
                                                const QString &domainId,
                                                const QJsonArray &viewerMembers,
                                                const QString &syncMode = QStringLiteral("single_owner"),
                                                const QString &playlistIdOverride = {});
    QVariantMap addVaultItemsToPlaylist(const QString &playlistId,
                                        const QStringList &refsOrShas,
                                        const QString &vaultUrl = {},
                                        const QString &vaultScope = {},
                                        bool allowLoopback = false);
    QVariantMap acceptOrSyncSignedManifest(const QJsonObject &signedEnvelope,
                                           const QString &pinnedAuthorPubB64,
                                           const QString &vaultUrl = {},
                                           const QString &vaultScope = {},
                                           bool allowLoopback = false,
                                           bool pullBlobsNow = true);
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
    Q_INVOKABLE QVariantMap streamItemViaVaultProxy(const QString &playlistId,
                                                    const QString &itemId,
                                                    const QString &vaultUrl = {},
                                                    const QString &vaultScope = {},
                                                    bool allowLoopback = false);

    Q_INVOKABLE void toggleExpanded(const QString &playlistId);
    Q_INVOKABLE bool isExpanded(const QString &playlistId) const;
    Q_INVOKABLE void toggleSyncSettingsExpanded(const QString &playlistId);
    Q_INVOKABLE bool isSyncSettingsExpanded(const QString &playlistId) const;

    QJsonObject transferProgressSnapshot(const QString &playlistId = {}) const;
    QJsonObject playlistStatusForMcp(const QString &playlistId = {}) const;
    QString itemIdAt(const QString &playlistId, int index) const;
    QJsonObject signedManifestEnvelopeFor(const QString &playlistId) const;
    QJsonObject buildPingFor(const QString &playlistId, const QString &manifestBundleId = {}, const QString &grantUrl = {}) const;
    QJsonObject publishSignedManifestToVault(const QString &playlistId,
                                             const QString &recipientXWingPubB64,
                                             const QString &vaultUrl,
                                             const QString &vaultScope,
                                             bool allowLoopback,
                                             QString *errorOut = nullptr);
    QVariantMap pullAndAcceptManifestPointer(const QJsonObject &manifestPointer,
                                             const QString &pinnedAuthorPubB64,
                                             const QString &vaultUrl,
                                             const QString &vaultScope,
                                             bool allowLoopback,
                                             bool pullBlobsNow = true);

    bool saveManifestAtomic(const OmarchyKit::Crypto::LinkedPlaylistV1 &manifest, QString *errorOut = nullptr);
    bool saveSignedManifestRecord(const QJsonObject &signedEnvelope,
                                  const QString &pinnedAuthorPubB64,
                                  QString *errorOut = nullptr);
    bool saveSyncSettingsAtomic(const OmarchyKit::Crypto::PlaylistSyncSettingsV1 &settings, QString *errorOut = nullptr);
    void loadMemberPubkeys();
    bool saveMemberPubkeysAtomic();

signals:
    void playlistsChanged();
    void transfersChanged();
    void statusChanged();

private:
    struct ItemTransferRuntime {
        QString state = QStringLiteral("cloud");
        qint64 completedChunks = 0;
        qint64 totalChunks = 0;
        qint64 bytesDownloaded = 0;
        qint64 bytesTotal = 0;
        QString priority = QStringLiteral("background");
        QString errorMessage;
    };

    bool ensureDeviceIdentityReady();
    bool ensureDbReady();
    void loadFromDb();
    bool persistPlaylistRecord(const QJsonObject &signedEnvelope,
                               const QString &pinnedAuthorPubB64,
                               const OmarchyKit::Crypto::PlaylistSyncSettingsV1 &settings);
    void syncSmartChannelForPlaylist(const OmarchyKit::Crypto::LinkedPlaylistV1 &lp);
    QJsonObject signManifest(const OmarchyKit::Crypto::LinkedPlaylistV1 &manifest) const;
    bool verifySignedManifestEnvelope(const QJsonObject &signedEnvelope,
                                      const QString &pinnedAuthorPubB64,
                                      const OmarchyKit::Crypto::LinkedPlaylistV1 *previous,
                                      OmarchyKit::Crypto::LinkedPlaylistV1 *manifestOut,
                                      QString *manifestShaOut,
                                      QString *errorOut,
                                      bool allowLoopback = true) const;
    std::optional<QByteArray> unwrapLocalEpochDek(const OmarchyKit::Crypto::LinkedPlaylistV1 &lp, QString *errorOut = nullptr) const;

    void setupPrivacyShieldWatcher();
    void abortAllForPrivacyShield();
    void rebuildViewModel();
    QString resolveVaultCliPath() const;
    void refreshHydrationFromLocalVault();
    OmarchyKit::Crypto::TransferProgressV1 buildProgressForPlaylist(const OmarchyKit::Crypto::LinkedPlaylistV1 &lp) const;
    bool startSyncPullProcess(const QString &playlistId,
                              const OmarchyKit::Crypto::LinkedPlaylistItemV1 &item,
                              const QString &priority);

    QPointer<Backend> m_backend;
    QPointer<LocalVaultManager> m_vault;
    QString m_stateDir;
    QString m_dbPath;
    QString m_dbKeyPath;
    QString m_deviceKeyPath;
    QString m_memberPubkeysPath;
    QString m_stagingDir;
    QString m_privacyLockDir;
    QFileSystemWatcher m_shieldWatcher;

    QString m_deviceKid;
    QString m_edPubB64;
    QByteArray m_edPrivSeed32;
    QByteArray m_edPub32;
    OmarchyKit::Crypto::XWingKem::KeyPair m_xwingKeys;

    QList<OmarchyKit::Crypto::LinkedPlaylistV1> m_playlists;
    QHash<QString, QJsonObject> m_signedEnvelopes;
    QHash<QString, QString> m_pinnedAuthorPubs;
    QHash<QString, QString> m_memberXWingPubs;
    QHash<QString, OmarchyKit::Crypto::PlaylistSyncSettingsV1> m_syncSettings;
    QHash<QString, QHash<QString, ItemTransferRuntime>> m_transferStates;
    QHash<QString, qint64> m_playlistSpeedBps;
    QHash<QString, QPointer<QProcess>> m_activeProcesses;

    QSet<QString> m_expandedPlaylists;
    QSet<QString> m_expandedSyncSettings;
    QVariantList m_playlistsView;
    QString m_statusText;
    QString m_errorText;
};
