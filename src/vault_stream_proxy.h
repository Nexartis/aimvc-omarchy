#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QTcpServer>
#include <QUrl>

#include <omarchy_kit/crypto/vault_bundle.hpp>

#include <optional>

class QHostAddress;
class QNetworkReply;
class QTcpSocket;
class QTimer;

// Loopback-only, RAM-only verifiable streaming proxy for private encrypted Voyager Content Vault
// bundles. Decrypted plaintext NEVER touches disk.
//
// Security & reliability invariants:
//   - Binds strictly to 127.0.0.1:<ephemeral> with a 256-bit random path token compared in
//     constant time; rejects browser Origin headers, non-loopback or port-mismatched Host
//     headers, duplicate Host, Transfer-Encoding, non-zero Content-Length, and query strings.
//   - Opaque slot-ID URLs (`/vault/<token>/slot/<slotId>`): never embeds bundle_id, VaultGrant,
//     DEK, manifest hash, or filenames in loopback URLs.
//   - Upstream chunk and Merkle proof fetches carry `Authorization: VaultGrant <token>` strictly
//     in the HTTP header (never query params) with redirects disabled (`ManualRedirectPolicy`)
//     and strict SSRF checks via `HlsLiveEdgeProxy::isAllowedUpstreamUrl`.
//   - Every 512 KiB (or configured) chunk is verified against the pinned ciphertext Merkle root
//     via `VaultBundleCrypto::verifyChunkMerkleProof` AND authenticated via AES-256-GCM with
//     canonical chunk AAD before a single plaintext byte is written to the player socket.
//   - Bounded RAM-only LRU cache (max 8 chunks) with `OPENSSL_cleanse` on every eviction,
//     slot clear, stop(), destructor, or PrivacyShieldLock (`local_only`) activation.
//   - Private vault streams MUST NEVER be cast over LAN or leaked via MPRIS metadata.
class VaultStreamProxy : public QObject {
    Q_OBJECT

public:
    static constexpr int kMaxCachedChunks = 8;

    struct StreamSpec {
        QString slotId;
        QUrl bundleBaseUrl; // e.g. https://vault.example/v1/vault/bundles/<bundleId>
        QString bundleId;
        QString domainId; // vault_scope / domainId bound into chunk AAD
        QString vaultGrant; // Sent ONLY in Authorization: VaultGrant <token>
        QByteArray dek32; // 32-byte bundle DEK; cleansed on clear/stop
        QString manifestSha256; // 64 lowercase hex
        QString ciphertextMerkleSha256; // 64 lowercase hex
        qint64 chunkSizeBytes = OmarchyKit::Crypto::kVaultStreamChunkSizeBytes;
        qint64 totalChunks = 0;
        qint64 plaintextTotalBytes = 0;
        qint64 payloadOffsetBytes = 0;
        qint64 payloadLengthBytes = 0; // 0 => plaintextTotalBytes - payloadOffsetBytes
        QByteArray mimeType = QByteArrayLiteral("video/mp4");
        bool allowLoopback = false;
    };

    struct ByteRange {
        qint64 start = 0;
        qint64 end = 0; // inclusive
    };

    enum class RangeParseStatus {
        None,
        Valid,
        Invalid,
        Unsatisfiable
    };

    struct RangeParseResult {
        RangeParseStatus status = RangeParseStatus::None;
        ByteRange range;
    };

    struct DecryptChunkResult {
        bool ok = false;
        QByteArray plaintext;
        QString error;
    };

    static constexpr int kDefaultTransferStallTimeoutMs = 15000;

    explicit VaultStreamProxy(QObject *parent = nullptr);
    ~VaultStreamProxy() override;

    void setTransferStallTimeoutMs(int timeoutMs);
    int transferStallTimeoutMs() const { return m_transferStallTimeoutMs; }

    bool ensureStarted();
    void stop();
    bool isRunning() const;
    quint16 port() const;

    void setPrivacyLockDir(const QString &lockDir);
    bool isPrivacyShieldActive() const;
    void purgeAllSensitiveState();

    // Register (or replace) a private encrypted vault stream slot and return its opaque loopback URL.
    QUrl registerStream(const StreamSpec &spec);
    void clearSlot(const QString &slotId);
    bool hasSlot(const QString &slotId) const;
    int cachedChunkCount() const { return m_cache.size(); }

    static bool isValidSlotId(const QString &slotId);
    static bool isValidSpec(const StreamSpec &spec, QString *errorOut = nullptr);
    static bool isAllowedResolvedAddress(const QHostAddress &addr, bool allowLoopback);
    static bool isAllowedResolvedUpstreamUrl(const QUrl &url, bool allowLoopback, QString *errorOut = nullptr);
    static bool isVaultProxyUrl(const QUrl &url);
    static RangeParseResult parseRangeHeader(const QByteArray &rangeHeader, qint64 totalLength);
    static std::optional<OmarchyKit::Crypto::VaultMerkleProof> parseMerkleProofJson(
        const QByteArray &jsonBytes, const QString &expectedBundleId, QString *errorOut = nullptr);
    static DecryptChunkResult verifyAndDecryptChunk(
        const StreamSpec &spec, qint64 chunkIndex, const QByteArray &ciphertextWithTag,
        const OmarchyKit::Crypto::VaultMerkleProof &proof);

signals:
    void privacyPurged();
    void chunkVerificationFailed(const QString &slotId, qint64 chunkIndex, const QString &reason);

private:
    struct SlotEntry {
        StreamSpec spec;
        quint64 revision = 0;
    };

    struct CacheKey {
        QString slotId;
        quint64 revision = 0;
        qint64 chunkIndex = 0;
        bool operator==(const CacheKey &other) const = default;
    };

    struct CacheEntry {
        CacheKey key;
        QByteArray plaintext;
    };

    struct StreamTransfer;

    static void cleanseSpec(StreamSpec &spec);
    static qint64 expectedPlaintextChunkSize(const StreamSpec &spec, qint64 chunkIndex);

    void handleNewConnection();
    void handleHttpRequest(QTcpSocket *socket, const QByteArray &rawRequest);
    void sendSimpleResponse(QTcpSocket *socket, int statusCode, const QByteArray &reason,
                            const QByteArray &contentType, const QByteArray &body,
                            bool headOnly = false, const QByteArray &extraHeaders = QByteArray());
    void sendStreamHeaders(QTcpSocket *socket, const StreamSpec &spec, bool isPartial,
                           qint64 rangeStart, qint64 rangeEnd, qint64 totalLength);
    void pumpTransfer(const std::shared_ptr<StreamTransfer> &tx);
    void startStallTimer(const std::shared_ptr<StreamTransfer> &tx);
    void resetStallTimer(const std::shared_ptr<StreamTransfer> &tx);
    void stopStallTimer(const std::shared_ptr<StreamTransfer> &tx);
    void fetchChunkAndProof(const std::shared_ptr<StreamTransfer> &tx, qint64 chunkIndex);
    void onChunkOrProofFinished(const std::shared_ptr<StreamTransfer> &tx, qint64 chunkIndex);
    void failTransfer(const std::shared_ptr<StreamTransfer> &tx, int statusCode,
                      const QByteArray &reason, const QByteArray &body);

    const QByteArray *lookupCachedChunk(const CacheKey &key);
    void insertCachedChunk(const CacheKey &key, QByteArray plaintext);
    void evictSlotFromCache(const QString &slotId);
    void clearCacheSecure();
    void purgeSensitiveStateInternal(QTcpSocket *excludeSocket);

    QTcpServer m_server;
    QNetworkAccessManager m_network;
    QByteArray m_token;
    QString m_privacyLockDir;
    QHash<QString, SlotEntry> m_slots;
    QQueue<QString> m_slotOrder;
    QList<CacheEntry> m_cache; // MRU at back, LRU at front; max kMaxCachedChunks
    QSet<QTcpSocket *> m_activeSockets;
    QSet<QNetworkReply *> m_activeReplies;
    quint64 m_nextRevision = 0;
    quint64 m_generation = 0;
    int m_transferStallTimeoutMs = kDefaultTransferStallTimeoutMs;
};
