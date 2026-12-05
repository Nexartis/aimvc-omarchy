#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QThread>
#include <QTimer>
#include <QVariantList>
#include <atomic>
#include <memory>
#include <mutex>

class Backend;
class QNetworkReply;

// Native C++17 OCME Creator Upload, Collaborator Split Sheet & Multi-Showrunner
// Publisher speaking directly to RIC Gateway (`gateway.theric.link` / `gateway-dev.theric.link`)
// using the enrolled desktop user's Sentinel JWT (with single-flight serialized refresh).
class CreatorUploadManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(QString phase READ phase NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(double uploadSpeedMbps READ uploadSpeedMbps NOTIFY progressChanged)
    Q_PROPERTY(int completedChunks READ completedChunks NOTIFY progressChanged)
    Q_PROPERTY(int totalChunks READ totalChunks NOTIFY progressChanged)

    // Dynamic active Showrunner destinations from GET /api/sites.
    Q_PROPERTY(QVariantList showrunnerSites READ showrunnerSites NOTIFY sitesChanged)
    Q_PROPERTY(bool sitesLoading READ sitesLoading NOTIFY sitesChanged)
    Q_PROPERTY(QString sitesError READ sitesError NOTIFY sitesChanged)
    Q_PROPERTY(int selectedShowrunnerCount READ selectedShowrunnerCount NOTIFY sitesChanged)

    // Collaborator Registry search results from GET /api/creators/search?q=...
    Q_PROPERTY(QVariantList creatorSearchResults READ creatorSearchResults NOTIFY searchChanged)
    Q_PROPERTY(bool searchingCreators READ searchingCreators NOTIFY searchChanged)

    // Video preflight metadata + OpenSSL SHA-256 hash + duplicate detection.
    Q_PROPERTY(QString filePath READ filePath NOTIFY fileChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY fileChanged)
    Q_PROPERTY(qint64 fileSize READ fileSize NOTIFY fileChanged)
    Q_PROPERTY(QString fileSizeLabel READ fileSizeLabel NOTIFY fileChanged)
    Q_PROPERTY(QString mimeType READ mimeType NOTIFY fileChanged)
    Q_PROPERTY(QString fileHash READ fileHash NOTIFY fileChanged)
    Q_PROPERTY(double durationSeconds READ durationSeconds NOTIFY fileChanged)
    Q_PROPERTY(int videoWidth READ videoWidth NOTIFY fileChanged)
    Q_PROPERTY(int videoHeight READ videoHeight NOTIFY fileChanged)
    Q_PROPERTY(QString posterDataUrl READ posterDataUrl NOTIFY fileChanged)
    Q_PROPERTY(bool duplicateDetected READ duplicateDetected NOTIFY fileChanged)
    Q_PROPERTY(QString duplicateContentDid READ duplicateContentDid NOTIFY fileChanged)

    // Authoritative Split Sheet allocations (strict sum === 100.0 ± 0.001).
    Q_PROPERTY(QVariantList splitAllocations READ splitAllocations NOTIFY splitSheetChanged)
    Q_PROPERTY(double splitTotalPercent READ splitTotalPercent NOTIFY splitSheetChanged)
    Q_PROPERTY(bool splitValid READ splitValid NOTIFY splitSheetChanged)
    Q_PROPERTY(QString splitError READ splitError NOTIFY splitSheetChanged)

    // Final published OCME Content / Media / SplitSheet DIDs & invite outcomes.
    Q_PROPERTY(QString publishedContentDid READ publishedContentDid NOTIFY publishResultChanged)
    Q_PROPERTY(QString publishedMediaDid READ publishedMediaDid NOTIFY publishResultChanged)
    Q_PROPERTY(QString publishedSplitSheetDid READ publishedSplitSheetDid NOTIFY publishResultChanged)
    Q_PROPERTY(QString publishedStatus READ publishedStatus NOTIFY publishResultChanged)
    Q_PROPERTY(int pendingInvites READ pendingInvites NOTIFY publishResultChanged)
    Q_PROPERTY(int invitationsSent READ invitationsSent NOTIFY publishResultChanged)
    Q_PROPERTY(QString invitationWarning READ invitationWarning NOTIFY publishResultChanged)
    Q_PROPERTY(QVariantList sharedShowrunnerResults READ sharedShowrunnerResults NOTIFY publishResultChanged)

public:
    explicit CreatorUploadManager(Backend *backend, QObject *parent = nullptr);
    ~CreatorUploadManager() override;

    bool busy() const { return m_busy; }
    QString phase() const { return m_phase; }
    QString statusText() const { return m_statusText; }
    QString errorText() const { return m_errorText; }
    double progress() const { return m_progress; }
    double uploadSpeedMbps() const { return m_uploadSpeedMbps; }
    int completedChunks() const { return m_completedChunks; }
    int totalChunks() const { return m_totalChunks; }

    QVariantList showrunnerSites() const { return m_showrunnerSites; }
    bool sitesLoading() const { return m_sitesLoading; }
    QString sitesError() const { return m_sitesError; }
    int selectedShowrunnerCount() const;

    QVariantList creatorSearchResults() const { return m_creatorSearchResults; }
    bool searchingCreators() const { return m_searchingCreators; }

    QString filePath() const { return m_filePath; }
    QString fileName() const { return m_fileName; }
    qint64 fileSize() const { return m_fileSize; }
    QString fileSizeLabel() const;
    QString mimeType() const { return m_mimeType; }
    QString fileHash() const { return m_fileHash; }
    double durationSeconds() const { return m_durationSeconds; }
    int videoWidth() const { return m_videoWidth; }
    int videoHeight() const { return m_videoHeight; }
    QString posterDataUrl() const { return m_posterDataUrl; }
    bool duplicateDetected() const { return m_duplicateDetected; }
    QString duplicateContentDid() const { return m_duplicateContentDid; }

    QVariantList splitAllocations() const { return m_splitAllocations; }
    double splitTotalPercent() const { return m_splitTotalPercent; }
    bool splitValid() const { return m_splitValid; }
    QString splitError() const { return m_splitError; }

    QString publishedContentDid() const { return m_publishedContentDid; }
    QString publishedMediaDid() const { return m_publishedMediaDid; }
    QString publishedSplitSheetDid() const { return m_publishedSplitSheetDid; }
    QString publishedStatus() const { return m_publishedStatus; }
    int pendingInvites() const { return m_pendingInvites; }
    int invitationsSent() const { return m_invitationsSent; }
    QString invitationWarning() const { return m_invitationWarning; }
    QVariantList sharedShowrunnerResults() const { return m_sharedShowrunnerResults; }

    Q_INVOKABLE void loadShowrunners();
    Q_INVOKABLE void toggleShowrunnerSite(const QString &siteDid);
    Q_INVOKABLE void selectAllShowrunners(bool selected);
    Q_INVOKABLE void searchCreators(const QString &query);
    Q_INVOKABLE void clearCreatorSearch();

    Q_INVOKABLE void resetSplitSheet();
    Q_INVOKABLE bool addCollaborator(const QString &email, const QString &name = {},
                                     const QString &did = {}, bool registered = false,
                                     const QString &role = QStringLiteral("collaborator"));
    Q_INVOKABLE void removeCollaborator(int index);
    Q_INVOKABLE void updateCollaboratorPercent(int index, double percent);
    Q_INVOKABLE void updateCollaboratorRole(int index, const QString &role);
    Q_INVOKABLE void splitEvenly();

    Q_INVOKABLE void selectVideoFile(const QString &localPathOrUrl);
    Q_INVOKABLE void startUploadAndPublish(const QString &title, const QString &description,
                                           const QString &genre, const QString &keywordsCsv,
                                           bool shareWithShowrunners);
    Q_INVOKABLE void cancelUpload();
    Q_INVOKABLE void resendCollaboratorInvites();
    Q_INVOKABLE void reset();
    Q_INVOKABLE QString cubicubeLaunchUrl() const;
    Q_INVOKABLE void copyToClipboard(const QString &text, const QString &label = {}) const;

    // Pure static helpers exposed for unit tests.
    static QString computeFileSha256Hex(const QString &filePath);
    static QString detectMimeType(const QString &filePath);
    static QStringList parseKeywordsCsv(const QString &csv);
    static bool validateSplitAllocations(const QVariantList &allocations,
                                         double *sumOut = nullptr,
                                         QString *errorOut = nullptr);
    static QJsonObject buildPublishPayload(const QString &title, const QString &description,
                                           const QString &genre, const QStringList &keywords,
                                           const QVariantList &allocations);
    static QJsonObject buildPublishTargetPayload(const QString &siteDid, const QString &showrunnerDid,
                                                 const QString &showrunnerSlug,
                                                 const QStringList &cumulativePublishedSites);
    static QVariantList parseAndOrderShowrunnerSites(const QJsonArray &sitesArray,
                                                     const QSet<QString> &prevSelected,
                                                     bool applyDefaultSelection);

signals:
    void stateChanged();
    void progressChanged();
    void sitesChanged();
    void searchChanged();
    void fileChanged();
    void splitSheetChanged();
    void publishResultChanged();
    void uploadSucceeded(const QString &contentDid);

private:
    struct PendingPart {
        int partNumber = 0;
        QString etag;
    };

    QString resolvedGatewayBase() const;
    void recomputeSplitValidation();
    void setPhaseState(const QString &phase, const QString &status, bool busy, const QString &error = {});
    void checkDuplicateOnGateway();
    void beginMultipartInit(const QString &accessToken);
    void uploadNextChunk();
    void finalizeMultipartUpload();
    void pollAsyncFinalizeJob();
    void publishDraftContent(const QString &draftDid);
    void shareWithSelectedShowrunners(const QString &canonicalDid);
    void publishNextShowrunnerTarget(const QString &canonicalDid, int idx);

    Backend *m_backend = nullptr;
    QPointer<QNetworkReply> m_activeReply;
    QTimer m_finalizePollTimer;
    int m_opGen = 0;

    bool m_busy = false;
    QString m_phase = QStringLiteral("idle");
    QString m_statusText;
    QString m_errorText;
    double m_progress = 0.0;
    double m_uploadSpeedMbps = 0.0;
    int m_completedChunks = 0;
    int m_totalChunks = 0;

    QVariantList m_showrunnerSites;
    bool m_sitesLoading = false;
    bool m_hasAppliedDefaultSiteSelection = false;
    QString m_sitesError;

    QVariantList m_creatorSearchResults;
    bool m_searchingCreators = false;

    QString m_filePath;
    QString m_fileName;
    qint64 m_fileSize = 0;
    QString m_mimeType;
    QString m_fileHash;
    double m_durationSeconds = 0.0;
    int m_videoWidth = 0;
    int m_videoHeight = 0;
    QString m_posterDataUrl;
    bool m_duplicateDetected = false;
    QString m_duplicateContentDid;
    QString m_duplicateStorageKey;

    QVariantList m_splitAllocations;
    double m_splitTotalPercent = 100.0;
    bool m_splitValid = true;
    QString m_splitError;

    // Active upload session state.
    QString m_pendingTitle;
    QString m_pendingDescription;
    QString m_pendingGenre = QStringLiteral("music_video");
    QStringList m_pendingKeywords;
    bool m_pendingShareWithShowrunners = false;
    QString m_uploadId;
    QString m_storageKey;
    qint64 m_chunkSize = 0;
    QStringList m_presignedUrls;
    QList<PendingPart> m_uploadedParts;
    QList<int> m_remainingChunkIndices;
    QString m_asyncFinalizeJobId;
    bool m_finalizePollInFlight = false;
    QPointer<QNetworkReply> m_finalizePollReply;
    QPointer<QThread> m_probeThread;
    struct LifecycleGuard {
        std::mutex mutex;
        std::atomic_bool destroyed{false};
        CreatorUploadManager *owner = nullptr;
    };
    std::shared_ptr<LifecycleGuard> m_lifecycle;
    qint64 m_uploadStartMs = 0;
    qint64 m_bytesSentTotal = 0;
    QVariantList m_targetSitesQueue;
    QStringList m_cumulativePublishedSites;

    QString m_publishedContentDid;
    QString m_publishedMediaDid;
    QString m_publishedSplitSheetDid;
    QString m_publishedStatus;
    int m_pendingInvites = 0;
    int m_invitationsSent = 0;
    QString m_invitationWarning;
    QVariantList m_sharedShowrunnerResults;
};
