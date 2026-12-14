#pragma once

#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <optional>

class Backend;

// Native C++20 Consolidated Local Video Vault & OCME Upload Tracker.
//
// Reads & watches ~/Media/omarchy-vault/vault-registry.json (populated by
// `omarchy-vault-sync` and studio render pipelines), surfaces every finished
// video newest-first inside Omarchy Rocks, tracks OCME upload status by SHA-256
// (automatically synced with CreatorUploadManager), and plays any video natively
// on CinemaStage via Backend's smart-local-omarchy-vault playlist.
class LocalVaultManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList videos READ filteredVideos NOTIFY vaultChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY vaultChanged)
    Q_PROPERTY(int uploadedCount READ uploadedCount NOTIFY vaultChanged)
    Q_PROPERTY(int notUploadedCount READ notUploadedCount NOTIFY vaultChanged)
    Q_PROPERTY(QString filterMode READ filterMode WRITE setFilterMode NOTIFY filterChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY filterChanged)
    Q_PROPERTY(bool rescanning READ rescanning NOTIFY rescanningChanged)
    Q_PROPERTY(QString lastSyncedAt READ lastSyncedAt NOTIFY vaultChanged)
    Q_PROPERTY(QString activeVaultPath READ activeVaultPath NOTIFY activeVideoChanged)
    Q_PROPERTY(QString vaultRootPath READ vaultRootPath CONSTANT)
    Q_PROPERTY(QStringList selectedPaths READ selectedPaths NOTIFY selectionChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    Q_PROPERTY(bool shareVaultBusy READ shareVaultBusy NOTIFY shareVaultStateChanged)
    Q_PROPERTY(QString shareVaultStatus READ shareVaultStatus NOTIFY shareVaultStateChanged)
    Q_PROPERTY(QString shareVaultError READ shareVaultError NOTIFY shareVaultStateChanged)

public:
    explicit LocalVaultManager(Backend *backend, QObject *parent = nullptr);
    ~LocalVaultManager() override = default;

    QVariantList filteredVideos() const { return m_filteredVideos; }
    int totalCount() const { return m_totalCount; }
    int uploadedCount() const { return m_uploadedCount; }
    int notUploadedCount() const { return m_notUploadedCount; }

    QString filterMode() const { return m_filterMode; }
    void setFilterMode(const QString &mode);

    QString searchQuery() const { return m_searchQuery; }
    void setSearchQuery(const QString &query);

    bool rescanning() const { return m_rescanning; }
    QString lastSyncedAt() const { return m_lastSyncedAt; }
    QString activeVaultPath() const { return m_activeVaultPath; }
    QString vaultRootPath() const { return m_vaultRoot; }
    QString encryptedCatalogDbPath() const { return m_catalogDbPath; }
    QStringList selectedPaths() const { return m_selectedPaths; }
    int selectedCount() const { return m_selectedPaths.size(); }
    bool shareVaultBusy() const { return m_shareVaultBusy; }
    QString shareVaultStatus() const { return m_shareVaultStatus; }
    QString shareVaultError() const { return m_shareVaultError; }

    void setPrivacyLockDir(const QString &lockDir);
    bool isPrivacyShieldBlockingEgress() const;
    QJsonArray searchPrivateLibraryOpaque(const QString &query = {}, int limit = 25) const;
    QJsonObject queryVideosForMcp(const QString &filterMode = {}, const QString &project = {},
                                    const QString &query = {}, int limit = 25, int offset = 0) const;
    std::optional<QJsonObject> resolveOpaqueContentRef(const QString &refOrSha) const;
    QString resolveSha256ByVaultPath(const QString &vaultOrFilePath) const;
    bool registerPulledMediaFile(const QString &filePath, const QString &sha256,
                                 const QString &title = {}, const QString &project = {},
                                 double durationSec = 0.0);
    QStringList allKnownSha256s() const;

    Q_INVOKABLE void reloadRegistry();
    Q_INVOKABLE void rescanProjects();
    Q_INVOKABLE bool playVideo(const QString &vaultOrFilePath);
    Q_INVOKABLE bool playLatest();
    Q_INVOKABLE bool toggleOcmeStatus(const QString &sha256);
    Q_INVOKABLE bool setOcmeStatus(const QString &sha256, const QString &status,
                                   const QString &contentDid = {}, const QString &mediaDid = {},
                                   const QString &splitSheetDid = {}, const QStringList &channels = {});
    Q_INVOKABLE void toggleSelect(const QString &vaultPath);
    Q_INVOKABLE bool isSelected(const QString &vaultPath) const;
    Q_INVOKABLE void selectAllVisible();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE bool shareSelectedToCubi(const QString &cubiDomainId = {},
                                         const QString &recipientKid = {},
                                         const QString &summaryLabel = {});
    Q_INVOKABLE bool pullFromCubi(const QString &cubiDomainId = {}, const QString &bundleId = {});
    Q_INVOKABLE void abortShareVaultTransfer();

    // Automatically called when CreatorUploadManager completes an upload or detects
    // an existing OCME duplicate DID for a local video file.
    void recordOcmeUploadByFileOrHash(const QString &sha256, const QString &filePath,
                                      const QString &contentDid, const QString &mediaDid = {},
                                      const QString &splitSheetDid = {}, const QStringList &channels = {});

signals:
    void vaultChanged();
    void filterChanged();
    void rescanningChanged();
    void activeVideoChanged();
    void playbackStarted(const QString &vaultPath);
    void selectionChanged();
    void shareVaultStateChanged();

private:
    void setupWatcher();
    void setupPrivacyShieldWatcher();
    void rebuildFiltered();
    bool ensureEncryptedCatalogReady();
    bool loadEncryptedCatalog(QJsonArray *videosOut, QString *updatedAtOut);
    bool saveEncryptedCatalogAtomic(const QString &updatedAt);
    bool writeRegistryAtomic();
    QString resolveSyncToolPath() const;
    QString resolveVaultCliPath() const;
    void syncVaultSmartPlaylist();

    QPointer<Backend> m_backend;
    QString m_vaultRoot;
    QString m_registryPath;
    QString m_catalogDbPath;
    QString m_catalogKeyPath;
    QString m_privacyLockDir;
    QJsonObject m_registryDoc;
    QJsonArray m_allVideos;
    QVariantList m_filteredVideos;

    int m_totalCount = 0;
    int m_uploadedCount = 0;
    int m_notUploadedCount = 0;
    QString m_filterMode = QStringLiteral("all"); // "all" | "not_uploaded" | "uploaded"
    QString m_searchQuery;
    bool m_rescanning = false;
    QString m_lastSyncedAt;
    QString m_activeVaultPath;
    QStringList m_selectedPaths;
    bool m_shareVaultBusy = false;
    QString m_shareVaultStatus;
    QString m_shareVaultError;

    QFileSystemWatcher m_watcher;
    QFileSystemWatcher m_shieldWatcher;
    QTimer m_reloadDebounce;
    qint64 m_ignoreDirWatcherUntilMs = 0;
    bool m_reloading = false;
    QPointer<QProcess> m_syncProcess;
    QPointer<QProcess> m_shareProcess;
};
