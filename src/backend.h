#pragma once

#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

#include "channel_model.h"
#include "connectors/content_connector.h"
#include "hls_live_edge_proxy.h"
#include "vault_stream_proxy.h"
#include "ocme_directory_client.h"
#include "ocme_guide_poller.h"
#include "platform/audio_meter.h"
#include "platform/device_identity.h"
#include "playlist_hub_client.h"
#include "playlist_items_model.h"
#include "preroll_catalog.h"

class LinkedPlaylistManager;

struct SessionResult {
    bool ok = false;
    QString mode;
    QString streamUrl;
    QString channelName;
    QString webFallbackUrl;
    int refreshAfterSec = 0;
    QString error;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList channels READ channels NOTIFY channelsChanged)
    Q_PROPERTY(ChannelModel *channelModel READ channelModel CONSTANT)
    Q_PROPERTY(ChannelFilterModel *filteredChannels READ filteredChannels CONSTANT)
    Q_PROPERTY(PlaylistItemsModel *editorModel READ editorModel CONSTANT)
    Q_PROPERTY(int totalChannelCount READ totalChannelCount NOTIFY channelsChanged)
    Q_PROPERTY(int smartChannelCount READ smartChannelCount NOTIFY channelsChanged)
    Q_PROPERTY(int localStudioChannelCount READ localStudioChannelCount NOTIFY channelsChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentChannelId READ currentChannelId NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentSubtitle READ currentSubtitle NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentCategory READ currentCategory NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentBadge READ currentBadge NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentDisplayNumber READ currentDisplayNumber NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentDomain READ currentDomain NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentPublicOrigin READ currentPublicOrigin NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentTvGuideUrl READ currentTvGuideUrl NOTIFY currentChannelChanged)
    Q_PROPERTY(bool currentIsOcme READ currentIsOcme NOTIFY currentChannelChanged)
    Q_PROPERTY(bool currentLive READ currentLive NOTIFY currentChannelChanged)
    Q_PROPERTY(bool currentFavorite READ currentFavorite NOTIFY currentChannelChanged)
    Q_PROPERTY(bool currentIsSmart READ currentIsSmart NOTIFY currentChannelChanged)
    Q_PROPERTY(AudioMeter *audioMeter READ audioMeter CONSTANT)
    Q_PROPERTY(QString currentSmartTrackTitle READ currentSmartTrackTitle NOTIFY smartTrackChanged)
    Q_PROPERTY(QString currentSmartTrackPosition READ currentSmartTrackPosition NOTIFY smartTrackChanged)
    Q_PROPERTY(QVariantList currentSmartTracks READ currentSmartTracks NOTIFY smartTrackChanged)
    Q_PROPERTY(int currentSmartTrackIndex READ currentSmartTrackIndex NOTIFY smartTrackChanged)
    Q_PROPERTY(QString currentArtworkUrl READ currentArtworkUrl NOTIFY currentChannelChanged)
    Q_PROPERTY(QUrl activeStreamUrl READ activeStreamUrl NOTIFY streamChanged)
    Q_PROPERTY(QUrl localPlaybackUrl READ localPlaybackUrl NOTIFY localPlaybackUrlChanged)
    Q_PROPERTY(bool currentIsPrivateVaultStream READ currentIsPrivateVaultStream NOTIFY localPlaybackUrlChanged)
    Q_PROPERTY(bool playbackRequested READ playbackRequested NOTIFY streamChanged)
    Q_PROPERTY(bool homeMode READ homeMode WRITE setHomeMode NOTIFY homeModeChanged)
    Q_PROPERTY(QUrl currentPrerollUrl READ currentPrerollUrl NOTIFY prerollChanged)
    Q_PROPERTY(QString currentPrerollTitle READ currentPrerollTitle NOTIFY prerollChanged)
    Q_PROPERTY(QString currentPrerollCaption READ currentPrerollCaption NOTIFY prerollChanged)
    Q_PROPERTY(int prerollCount READ prerollCount NOTIFY prerollChanged)
    Q_PROPERTY(QVariantList prerollClips READ prerollClips NOTIFY prerollChanged)
    Q_PROPERTY(QString prerollDirectory READ prerollDirectory CONSTANT)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playbackStateChanged)
    Q_PROPERTY(bool buffering READ buffering WRITE setBuffering NOTIFY playbackStateChanged)
    Q_PROPERTY(bool mainVideoReady READ mainVideoReady WRITE setMainVideoReady NOTIFY playbackStateChanged)
    Q_PROPERTY(qint64 mediaPositionMs READ mediaPositionMs NOTIFY timelineChanged)
    Q_PROPERTY(qint64 mediaDurationMs READ mediaDurationMs NOTIFY timelineChanged)
    Q_PROPERTY(bool mediaSeekable READ mediaSeekable NOTIFY timelineChanged)
    Q_PROPERTY(double playbackRate READ playbackRate WRITE setPlaybackRate NOTIFY playbackRateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY statusChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY statusChanged)

    // Playlist Studio editor state.
    Q_PROPERTY(QString editorChannelId READ editorChannelId NOTIFY editorChanged)
    Q_PROPERTY(QString editorTitle READ editorTitle NOTIFY editorChanged)
    Q_PROPERTY(QString editorFolder READ editorFolder NOTIFY editorChanged)
    Q_PROPERTY(QString editorPlayMode READ editorPlayMode NOTIFY editorChanged)
    Q_PROPERTY(QString editorDescription READ editorDescription NOTIFY editorChanged)
    Q_PROPERTY(QString editorGenre READ editorGenre NOTIFY editorChanged)
    Q_PROPERTY(QString editorMood READ editorMood NOTIFY editorChanged)
    Q_PROPERTY(QString editorTagsCsv READ editorTagsCsv NOTIFY editorChanged)
    Q_PROPERTY(QString editorCuratorNote READ editorCuratorNote NOTIFY editorChanged)
    Q_PROPERTY(bool editorBusy READ editorBusy NOTIFY editorChanged)
    Q_PROPERTY(bool editorHealthChecking READ editorHealthChecking NOTIFY editorChanged)

    // In-app Community Playlist Hub discovery, ratings & comments.
    Q_PROPERTY(QVariantList communityPlaylists READ communityPlaylists NOTIFY communityHubChanged)
    Q_PROPERTY(bool communityLoading READ communityLoading NOTIFY communityHubChanged)
    Q_PROPERTY(QString communityError READ communityError NOTIFY communityHubChanged)
    Q_PROPERTY(QVariantList communityComments READ communityComments NOTIFY communityHubChanged)
    Q_PROPERTY(bool communityCommentsLoading READ communityCommentsLoading NOTIFY communityHubChanged)

    // Undo stack for destructive/structural playlist edits.
    Q_PROPERTY(bool canUndoPlaylist READ canUndoPlaylist NOTIFY undoChanged)
    Q_PROPERTY(QString undoLabel READ undoLabel NOTIFY undoChanged)

    // Safe import preview & sharing state.
    Q_PROPERTY(QVariantMap pendingImport READ pendingImport NOTIFY pendingImportChanged)
    Q_PROPERTY(bool shareGistBusy READ shareGistBusy NOTIFY shareChanged)
    Q_PROPERTY(QString lastGistUrl READ lastGistUrl NOTIFY shareChanged)
    Q_PROPERTY(bool communityShareBusy READ communityShareBusy NOTIFY shareChanged)
    Q_PROPERTY(QString lastCommunityShareUrl READ lastCommunityShareUrl NOTIFY shareChanged)
    Q_PROPERTY(QString playlistHubUrl READ playlistHubUrl NOTIFY shareChanged)

    // Live OCME broadcast guide (now-playing show, track, attribution & weekly Up Next slots).
    Q_PROPERTY(QString liveShowTitle READ liveShowTitle NOTIFY broadcastGuideChanged)
    Q_PROPERTY(QString liveTrackTitle READ liveTrackTitle NOTIFY broadcastGuideChanged)
    Q_PROPERTY(QString liveTrackCreator READ liveTrackCreator NOTIFY broadcastGuideChanged)
    Q_PROPERTY(double liveProgress READ liveProgress NOTIFY broadcastGuideChanged)
    Q_PROPERTY(bool liveOnAir READ liveOnAir NOTIFY broadcastGuideChanged)
    Q_PROPERTY(QString liveChannelMode READ liveChannelMode NOTIFY broadcastGuideChanged)
    Q_PROPERTY(QString liveSlotStartTime READ liveSlotStartTime NOTIFY broadcastGuideChanged)
    Q_PROPERTY(QString liveSlotEndTime READ liveSlotEndTime NOTIFY broadcastGuideChanged)
    Q_PROPERTY(QString liveNextSlotTitle READ liveNextSlotTitle NOTIFY broadcastGuideChanged)
    Q_PROPERTY(QString liveNextSlotTime READ liveNextSlotTime NOTIFY broadcastGuideChanged)
    Q_PROPERTY(QString liveArtworkUrl READ liveArtworkUrl NOTIFY broadcastGuideChanged)
    Q_PROPERTY(QVariantMap liveShowrunner READ liveShowrunner NOTIFY broadcastGuideChanged)
    Q_PROPERTY(QVariantList liveCreators READ liveCreators NOTIFY broadcastGuideChanged)
    Q_PROPERTY(QVariantList liveProgramItems READ liveProgramItems NOTIFY broadcastGuideChanged)
    Q_PROPERTY(QVariantMap liveGoLive READ liveGoLive NOTIFY broadcastGuideChanged)
    Q_PROPERTY(bool activeChannelHasAttribution READ activeChannelHasAttribution NOTIFY broadcastGuideChanged)
    Q_PROPERTY(QVariantList scheduleSlots READ scheduleSlots NOTIFY broadcastGuideChanged)

    // OCME v2 Broadcast Network Directory & Ecosystem Discovery.
    Q_PROPERTY(QVariantList ocmeChannels READ ocmeChannels NOTIFY ocmeDirectoryChanged)
    Q_PROPERTY(QVariantList ocmeFeaturedChannels READ ocmeFeaturedChannels NOTIFY ocmeDirectoryChanged)
    Q_PROPERTY(QVariantList ocmeReservations READ ocmeReservations NOTIFY ocmeDirectoryChanged)
    Q_PROPERTY(QVariantMap ocmeNetworkStats READ ocmeNetworkStats NOTIFY ocmeNetworkStatsChanged)
    Q_PROPERTY(bool ocmeDirectoryLoading READ ocmeDirectoryLoading NOTIFY ocmeDirectoryChanged)
    Q_PROPERTY(bool ocmeDirectoryStale READ ocmeDirectoryStale NOTIFY ocmeDirectoryChanged)

    // Preferences (persisted in config.json).
    Q_PROPERTY(bool musicVideoChannelEnabled READ musicVideoChannelEnabled WRITE setMusicVideoChannelEnabled NOTIFY settingsChanged)
    Q_PROPERTY(QString mvcOrigin READ mvcOrigin WRITE setMvcOrigin NOTIFY settingsChanged)
    Q_PROPERTY(bool aimvcBrandTheme READ aimvcBrandTheme WRITE setAimvcBrandTheme NOTIFY settingsChanged)
    Q_PROPERTY(QString activeSkinId READ activeSkinId WRITE setActiveSkinId NOTIFY settingsChanged)
    Q_PROPERTY(bool autoTuneOnLaunch READ autoTuneOnLaunch WRITE setAutoTuneOnLaunch NOTIFY settingsChanged)
    Q_PROPERTY(double uiZoom READ uiZoom WRITE setUiZoom NOTIFY settingsChanged)
    Q_PROPERTY(bool ambientMode READ ambientMode WRITE setAmbientMode NOTIFY settingsChanged)
    Q_PROPERTY(bool fillScreen READ fillScreen WRITE setFillScreen NOTIFY settingsChanged)
    Q_PROPERTY(int aspectMode READ aspectMode WRITE setAspectMode NOTIFY settingsChanged)
    Q_PROPERTY(bool autoHideHud READ autoHideHud WRITE setAutoHideHud NOTIFY settingsChanged)
    Q_PROPERTY(bool wheelVolumeEnabled READ wheelVolumeEnabled WRITE setWheelVolumeEnabled NOTIFY settingsChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY audioChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY audioChanged)
    Q_PROPERTY(int customPlaylistCount READ customPlaylistCount NOTIFY channelsChanged)
    Q_PROPERTY(int favoriteCount READ favoriteCount NOTIFY favoritesChanged)

    // Live stream telemetry ("Stats for Nerds").
    Q_PROPERTY(QString videoResolution READ videoResolution NOTIFY telemetryChanged)
    Q_PROPERTY(QString videoCodec READ videoCodec NOTIFY telemetryChanged)
    Q_PROPERTY(QString audioCodec READ audioCodec NOTIFY telemetryChanged)
    Q_PROPERTY(double bufferProgress READ bufferProgress NOTIFY telemetryChanged)
    Q_PROPERTY(QString sessionOriginActive READ sessionOriginActive NOTIFY telemetryChanged)
    Q_PROPERTY(QString sessionMode READ sessionMode NOTIFY telemetryChanged)

    // Sentinel one-time email + Ed25519 machine enrollment state.
    Q_PROPERTY(bool enrolled READ enrolled NOTIFY enrollmentChanged)
    Q_PROPERTY(QString enrolledEmail READ enrolledEmail NOTIFY enrollmentChanged)
    Q_PROPERTY(QString enrolledDeviceId READ enrolledDeviceId NOTIFY enrollmentChanged)
    Q_PROPERTY(QString enrolledCreatorDid READ enrolledCreatorDid NOTIFY enrollmentChanged)
    Q_PROPERTY(QString ricGatewayUrl READ ricGatewayUrl NOTIFY enrollmentChanged)
    Q_PROPERTY(QString sentinelApiUrl READ sentinelApiUrl NOTIFY enrollmentChanged)
    Q_PROPERTY(bool hasCreatorSession READ hasCreatorSession NOTIFY enrollmentChanged)
    Q_PROPERTY(bool enrollBusy READ enrollBusy NOTIFY enrollmentChanged)
    Q_PROPERTY(bool enrollWaiting READ enrollWaiting NOTIFY enrollmentChanged)
    Q_PROPERTY(QString enrollStatus READ enrollStatus NOTIFY enrollmentChanged)
    Q_PROPERTY(QString enrollError READ enrollError NOTIFY enrollmentChanged)

    // Non-blocking toast notifications.
    Q_PROPERTY(QString toastText READ toastText NOTIFY toastChanged)
    Q_PROPERTY(QString toastKind READ toastKind NOTIFY toastChanged)
    Q_PROPERTY(int toastSeq READ toastSeq NOTIFY toastChanged)

public:
    explicit Backend(const QString &configDir = QString(), QObject *parent = nullptr);
    ~Backend() override;

    QString configDir() const { return m_configDir; }
    ConnectorManager *connectors() { return &m_connectors; }
    PlaylistHubClient *playlistHub() { return &m_playlistHub; }
    void setLinkedPlaylistManager(LinkedPlaylistManager *mgr);
    LinkedPlaylistManager *linkedPlaylistManager() const;
    VaultStreamProxy *vaultStreamProxy() { return &m_vaultStreamProxy; }
    bool currentIsPrivateVaultStream() const;
    bool playVaultStream(const VaultStreamProxy::StreamSpec &spec, const QString &title,
                         const QString &subtitle = QString());
    QString communityFeedCursor() const { return m_communityFeedCursor; }
    void setCommunityFeedCursor(const QString &cursorIso);
    void persistSettings() const { saveConfig(); }

    QVariantList channels() const;
    ChannelModel *channelModel() { return &m_channelModel; }
    ChannelFilterModel *filteredChannels() { return &m_filterModel; }
    PlaylistItemsModel *editorModel() { return &m_editorModel; }
    int totalChannelCount() const { return static_cast<int>(m_channels.size()); }
    int smartChannelCount() const { return static_cast<int>(m_smartChannels.size()); }
    int localStudioChannelCount() const;
    const QList<SmartChannel> &smartChannels() const { return m_smartChannels; }
    QStringList watchHistory() const { return m_watchHistory; }

    int currentIndex() const { return m_currentIndex; }
    QString currentChannelId() const;
    QString currentTitle() const;
    QString currentSubtitle() const;
    QString currentCategory() const;
    QString currentBadge() const;
    QString currentDisplayNumber() const;
    QString currentDomain() const;
    QString currentPublicOrigin() const;
    QString currentTvGuideUrl() const;
    bool currentIsOcme() const;
    bool currentLive() const;
    bool currentFavorite() const;
    bool currentIsSmart() const;
    AudioMeter *audioMeter() { return &m_audioMeter; }
    QString currentSmartTrackTitle() const;
    QString currentSmartTrackPosition() const;
    QVariantList currentSmartTracks() const;
    int currentSmartTrackIndex() const;
    QString currentArtworkUrl() const;
    QUrl activeStreamUrl() const { return m_activeStreamUrl; }
    QUrl localPlaybackUrl() const { return m_localPlaybackUrl; }
    bool playbackRequested() const { return m_playbackRequested; }
    bool homeMode() const { return m_homeMode; }
    void setHomeMode(bool on);
    QUrl currentPrerollUrl() const { return m_preroll.current().fileUrl; }
    QString currentPrerollTitle() const { return m_preroll.current().title; }
    QString currentPrerollCaption() const { return m_preroll.current().caption; }
    int prerollCount() const { return m_preroll.count(); }
    QVariantList prerollClips() const { return m_preroll.toVariantList(); }
    QString prerollDirectory() const { return m_preroll.userDirectory(); }
    bool playing() const { return m_playing; }
    bool buffering() const { return m_buffering; }
    bool mainVideoReady() const { return m_mainVideoReady; }
    qint64 mediaPositionMs() const { return m_mediaPositionMs; }
    qint64 mediaDurationMs() const { return m_mediaDurationMs; }
    bool mediaSeekable() const { return m_mediaSeekable; }
    double playbackRate() const { return m_playbackRate; }
    bool loading() const { return m_loading; }
    QString statusText() const { return m_statusText; }
    QString errorText() const { return m_errorText; }

    QString editorChannelId() const { return m_editorChannelId; }
    QString editorTitle() const;
    QString editorFolder() const;
    QString editorPlayMode() const;
    QString editorDescription() const;
    QString editorGenre() const;
    QString editorMood() const;
    QString editorTagsCsv() const;
    QString editorCuratorNote() const;
    bool editorBusy() const { return m_editorBusy; }
    bool editorHealthChecking() const { return m_editorHealthChecking; }

    QVariantList communityPlaylists() const { return m_communityPlaylists; }
    bool communityLoading() const { return m_communityLoading; }
    QString communityError() const { return m_communityError; }
    QVariantList communityComments() const { return m_communityComments; }
    bool communityCommentsLoading() const { return m_communityCommentsLoading; }

    bool canUndoPlaylist() const { return !m_undoStack.isEmpty(); }
    QString undoLabel() const { return m_undoStack.isEmpty() ? QString() : m_undoStack.last().label; }

    QVariantMap pendingImport() const { return m_pendingImport; }
    bool shareGistBusy() const { return m_shareGistBusy; }
    QString lastGistUrl() const { return m_lastGistUrl; }
    bool communityShareBusy() const { return m_communityShareBusy; }
    QString lastCommunityShareUrl() const { return m_lastCommunityShareUrl; }
    QString playlistHubUrl() const { return m_playlistHub.hubUrl(); }

    QString liveShowTitle() const { return m_liveShowTitle; }
    QString liveTrackTitle() const { return m_liveTrackTitle; }
    QString liveTrackCreator() const { return m_liveTrackCreator; }
    double liveProgress() const { return m_liveProgress; }
    bool liveOnAir() const { return m_liveOnAir; }
    QString liveChannelMode() const { return m_liveChannelMode; }
    QString liveSlotStartTime() const { return m_liveSlotStartTime; }
    QString liveSlotEndTime() const { return m_liveSlotEndTime; }
    QString liveNextSlotTitle() const { return m_liveNextSlotTitle; }
    QString liveNextSlotTime() const { return m_liveNextSlotTime; }
    QString liveArtworkUrl() const { return m_liveArtworkUrl; }
    QVariantMap liveShowrunner() const { return m_liveShowrunner; }
    QVariantList liveCreators() const { return m_liveCreators; }
    QVariantList liveProgramItems() const { return m_liveProgramItems; }
    QVariantMap liveGoLive() const { return m_liveGoLive; }
    bool activeChannelHasAttribution() const;
    QVariantList scheduleSlots() const { return m_scheduleSlots; }

    QVariantList ocmeChannels() const;
    QVariantList ocmeFeaturedChannels() const;
    QVariantList ocmeReservations() const;
    QVariantMap ocmeNetworkStats() const;
    bool ocmeDirectoryLoading() const { return m_ocmeClient.isLoading(); }
    bool ocmeDirectoryStale() const { return m_ocmeClient.snapshot().stale; }

    bool musicVideoChannelEnabled() const { return m_mvcEnabled; }
    QString mvcOrigin() const { return m_mvcOrigin; }
    bool aimvcBrandTheme() const { return m_aimvcBrandTheme; }
    QString activeSkinId() const { return m_activeSkinId; }
    bool autoTuneOnLaunch() const { return m_autoTuneOnLaunch; }
    double uiZoom() const { return m_uiZoom; }
    bool ambientMode() const { return m_ambientMode; }
    bool fillScreen() const { return m_fillScreen; }
    int aspectMode() const { return m_aspectMode; }
    bool autoHideHud() const { return m_autoHideHud; }
    bool wheelVolumeEnabled() const { return m_wheelVolumeEnabled; }
    double volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    int customPlaylistCount() const { return static_cast<int>(m_playlistUrls.size()); }
    int favoriteCount() const { return static_cast<int>(m_favorites.size()); }

    QString videoResolution() const { return m_videoResolution; }
    QString videoCodec() const { return m_videoCodec; }
    QString audioCodec() const { return m_audioCodec; }
    double bufferProgress() const { return m_bufferProgress; }
    QString sessionOriginActive() const { return m_sessionOriginActive; }
    QString sessionMode() const { return m_sessionMode; }

    bool enrolled() const { return !m_enrolledDeviceId.isEmpty(); }
    QString enrolledEmail() const { return m_enrolledEmail; }
    QString enrolledDeviceId() const { return m_enrolledDeviceId; }
    QString enrolledCreatorDid() const { return m_enrolledCreatorDid; }
    QString ricGatewayUrl() const { return m_ricGatewayUrl; }
    QString sentinelApiUrl() const { return m_sentinelApiUrl; }
    bool hasCreatorSession() const { return !m_sentinelAccessToken.isEmpty() || !m_sentinelRefreshToken.isEmpty(); }
    QString sentinelAccessToken() const { return m_sentinelAccessToken; }
    QString sentinelRefreshToken() const { return m_sentinelRefreshToken; }
    bool enrollBusy() const { return m_enrollBusy; }
    bool enrollWaiting() const { return m_enrollWaiting; }
    QString enrollStatus() const { return m_enrollStatus; }
    QString enrollError() const { return m_enrollError; }

    using TokenCallback = std::function<void(bool ok, const QString &accessToken, const QString &error)>;
    void ensureSentinelAccessToken(TokenCallback callback, bool forceRefresh = false);
    QNetworkAccessManager *networkManager() { return &m_network; }

    QString toastText() const { return m_toastText; }
    QString toastKind() const { return m_toastKind; }
    int toastSeq() const { return m_toastSeq; }

    void setPlaying(bool playing);
    void setBuffering(bool buffering);
    void setMainVideoReady(bool ready);
    void setPlaybackRate(double rate);
    void setMusicVideoChannelEnabled(bool enabled);
    void setMvcOrigin(const QString &origin);
    void setAimvcBrandTheme(bool enabled);
    void setActiveSkinId(const QString &skinId);
    void setPrerollSkinDir(const QString &dirPath);
    void setAutoTuneOnLaunch(bool enabled);
    void setUiZoom(double zoom);
    void setAmbientMode(bool enabled);
    void setFillScreen(bool enabled);
    void setAspectMode(int mode);
    Q_INVOKABLE void cycleAspectMode();
    void setAutoHideHud(bool enabled);
    void setWheelVolumeEnabled(bool enabled);
    void setVolume(double volume);
    void setMuted(bool muted);
    Q_INVOKABLE void adjustVolume(double delta);
    Q_INVOKABLE void resetVolumeUnity();
    Q_INVOKABLE bool seedDefaultSmartChannelsIfMissing();
    Q_INVOKABLE int restoreDefaultSmartChannels();
    Q_INVOKABLE int syncLocalStudioPlaylists(bool silent = false);
    int syncLocalStudioPlaylistsFromRoots(const QStringList &roots, bool silent = false);
    Q_INVOKABLE void tuneSkinDefault(const QString &channelId, const QString &itemId = {},
                                     const QString &fallbackTitle = {}, const QString &fallbackCreator = {},
                                     const QString &fallbackSourceUri = {}, const QString &fallbackConnector = {},
                                     int fallbackDurationSec = 0, bool isAutoLaunch = false);

    // Smart channels & Bezz playback operations.
    QString saveSmartChannel(SmartChannel channel);
    bool removeSmartChannel(const QString &channelId);
    int appendItemsToSmartChannel(const QString &channelId, const QList<MediaItem> &items);
    const SmartChannel *findSmartChannel(const QString &channelId) const;
    void playAdHocMediaItem(const MediaItem &item);

    // Playlist Studio — create, organize, reorder, merge, undo, edit items.
    Q_INVOKABLE QString createPlaylist(const QString &title, const QString &folder = QString());
    Q_INVOKABLE bool updatePlaylistMeta(const QString &channelId, const QString &title, const QString &folder,
                                        const QString &playMode, const QString &description = QString(),
                                        const QString &genre = QString(), const QString &mood = QString(),
                                        const QString &tagsCsv = QString(), const QString &curatorNote = QString());
    Q_INVOKABLE bool reorderSmartChannels(const QString &sourceId, const QString &targetId);
    Q_INVOKABLE bool reorderSmartChannelOrder(const QStringList &orderedIds);
    Q_INVOKABLE bool moveSmartChannelTrack(const QString &channelId, int fromIndex, int toIndex);
    Q_INVOKABLE bool reorderSmartChannelTracks(const QString &channelId, const QList<int> &newOrder);
    Q_INVOKABLE bool sortSmartChannelTracks(const QString &channelId, const QString &sortBy);
    Q_INVOKABLE bool shuffleSmartChannel(const QString &channelId, bool keepCurrentFirst = true,
                                         bool setPlayModeShuffle = false);
    Q_INVOKABLE int removeSmartChannelTracks(const QString &channelId, const QList<int> &indices,
                                             const QStringList &sourceUris = {});
    Q_INVOKABLE int deduplicateSmartChannel(const QString &channelId);
    Q_INVOKABLE bool playSmartChannelTrack(const QString &channelId, int trackIndex, bool fromAgent = false);
    Q_INVOKABLE bool mergePlaylists(const QString &sourceId, const QString &targetId, bool removeSource = false);
    Q_INVOKABLE bool deleteSmartChannel(const QString &channelId);
    Q_INVOKABLE bool undoLastPlaylistChange();

    Q_INVOKABLE bool openPlaylistEditor(const QString &channelId);
    Q_INVOKABLE void closePlaylistEditor();
    Q_INVOKABLE void editorMoveItem(int from, int to);
    Q_INVOKABLE void editorRemoveItem(int row);
    Q_INVOKABLE bool editorAddTrackUrl(const QString &url, const QString &title = QString());
    Q_INVOKABLE void editorShuffle();
    Q_INVOKABLE void editorDeduplicate();
    Q_INVOKABLE void editorPlayItem(int row);
    Q_INVOKABLE void editorCheckLinks();
    Q_INVOKABLE void editorExpandWithBezz();

    // Community Playlist Hub — discovery, enrolled-only rating, commenting & import.
    Q_INVOKABLE void refreshCommunityPlaylists(const QString &query = QString(), const QString &tag = QString(),
                                               const QString &genre = QString(), bool featuredOnly = false,
                                               const QString &sort = QStringLiteral("featured"));
    Q_INVOKABLE void importCommunityPlaylist(const QString &idOrSlug, bool tuneNow = true);
    Q_INVOKABLE void rateCommunityPlaylist(const QString &idOrSlug, int score);
    Q_INVOKABLE void loadCommunityComments(const QString &idOrSlug);
    Q_INVOKABLE void commentCommunityPlaylist(const QString &idOrSlug, const QString &body);

    // 4-way zero-lock-in sharing & Safe Import preview.
    Q_INVOKABLE QString shareLinkFor(const QString &channelId) const;
    Q_INVOKABLE QVariantMap playlistSummary(const QString &channelId) const;
    Q_INVOKABLE bool copyShareLink(const QString &channelId);
    Q_INVOKABLE QString exportPlaylistFile(const QString &channelId, const QString &format);
    Q_INVOKABLE void publishPlaylistGist(const QString &channelId);
    Q_INVOKABLE void publishPlaylistToHub(const QString &channelId, const QString &authorHandle = QString(),
                                          const QString &description = QString(), const QString &tagsCsv = QString());
    Q_INVOKABLE bool previewImportFromString(const QString &uriOrPath);
    Q_INVOKABLE QString confirmPendingImport(bool tuneNow = false);
    Q_INVOKABLE void cancelPendingImport();

    Q_INVOKABLE void tuneChannel(int index, bool fromAgent = false);
    Q_INVOKABLE bool tuneChannelById(const QString &channelId, bool fromAgent = false);
    Q_INVOKABLE void warmChannel(const QString &channelId);
    Q_INVOKABLE void skipSmartTrack();
    Q_INVOKABLE void previousSmartTrack();
    Q_INVOKABLE void handleMediaEnded();
    Q_INVOKABLE void toggleFavorite(const QString &channelId);
    Q_INVOKABLE bool setFavorite(const QString &channelId, bool favorite);
    Q_INVOKABLE bool isFavorite(const QString &channelId) const;
    Q_INVOKABLE void nextChannel();
    Q_INVOKABLE void previousChannel();
    Q_INVOKABLE void reloadCurrent();
    Q_INVOKABLE void stopPlayback();
    Q_INVOKABLE void returnHome();
    Q_INVOKABLE void resumePlayer();
    Q_INVOKABLE void nextPreroll(const QString &mood = {});
    Q_INVOKABLE void reloadPrerollCatalog();
    Q_INVOKABLE void reportPlaybackError(const QString &detail);
    Q_INVOKABLE void updateMediaTelemetry(const QString &resolution, const QString &videoCodec,
                                          const QString &audioCodec, double bufferProgress);
    Q_INVOKABLE void updateMediaTimeline(qint64 positionMs, qint64 durationMs, bool seekable, bool wasSeeked = false);
    Q_INVOKABLE void cyclePlaybackRate();
    Q_INVOKABLE void stepPlaybackRate(int delta);
    Q_INVOKABLE void addM3uPlaylist(const QString &urlOrPath);
    Q_INVOKABLE void clearCustomPlaylists();
    Q_INVOKABLE void showToast(const QString &message, const QString &kind = QStringLiteral("info"));
    Q_INVOKABLE void handleIpcCommand(const QString &command);

    Q_INVOKABLE void refreshBroadcastGuide(bool forceWeekly = false);
    Q_INVOKABLE void startBroadcastGuidePolling();
    Q_INVOKABLE void refreshOcmeDirectory(bool includeComingSoon = true);
    Q_INVOKABLE void setDiscoveryPanelOpen(bool open);
    Q_INVOKABLE QVariantMap channelDetails(const QString &channelId) const;
    Q_INVOKABLE void prefetchChannelSchedule(const QString &channelId);
    Q_INVOKABLE bool openExternalEcosystemUrl(const QString &url);
    Q_INVOKABLE bool tuneOcmeNumber(int channelNumber);
    Q_INVOKABLE void startEnrollment(const QString &email);
    Q_INVOKABLE void cancelEnrollment();
    Q_INVOKABLE void unlinkDevice();
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();
    Q_INVOKABLE void resetZoom();

    // Pure helpers exposed for unit tests.
    static QString defaultMvcOrigin();
    static QString resolveOrigin(const QString &overrideOrigin);
    static QString sentinelRefreshUrl(const QString &sentinelApiBase, const QString &mvcOrigin = {});
    static SessionResult parseSessionResponse(const QByteArray &jsonBytes);
    static qint64 jwtExpiresAtSec(const QString &jwt);
    static QVariantMap parseNowPlayingJson(const QByteArray &jsonBytes);
    static QVariantList parseWeeklyScheduleJson(const QByteArray &jsonBytes, const QString &currentSlotId = {},
                                                const QString &publicOrigin = {});
    static QUrl sanitizeExternalEcosystemUrl(const QString &url);
    static QList<ChannelEntry> parseM3u(const QString &m3uText);

signals:
    void channelsChanged();
    void currentChannelChanged();
    void smartTrackChanged();
    void streamChanged();
    void localPlaybackUrlChanged();
    void homeModeChanged();
    void prerollChanged();
    void playbackStateChanged();
    void timelineChanged();
    void positionSynced(qint64 positionMs, bool wasSeeked);
    void playbackRateChanged();
    void statusChanged();
    void settingsChanged();
    void audioChanged();
    void favoritesChanged();
    void telemetryChanged();
    void toastChanged();
    void editorChanged();
    void undoChanged();
    void pendingImportChanged();
    void importPreviewReady();
    void shareChanged();
    void communityHubChanged();
    void broadcastGuideChanged();
    void ocmeDirectoryChanged();
    void ocmeNetworkStatsChanged();
    void enrollmentChanged();
    void enrollmentRequired();
    void enrollmentRequiredForSharing();
    void enrollmentCompleted();
    void operatorManualAction();
    void externalPlayPauseRequested();
    void externalPlayRequested();
    void externalPauseRequested();
    void externalSeekRequested(qint64 positionMs);
    void externalSeekDeltaRequested(qint64 deltaMs);
    void raiseWindowRequested();
    void openVaultRequested(bool playLatest);

private:
    struct UndoSnapshot {
        QString label;
        QList<SmartChannel> channels;
    };

    void loadConfig();
    void saveConfig() const;
    void loadSmartChannels();
    void saveSmartChannels() const;
    void loadWatchHistory();
    void recordWatchHistory(const QString &itemId);
    void loadEnrollment();
    void saveEnrollment() const;
    void pollEnrollmentStatus();
    QString loadOrCreateTvId() const;
    void rebuildChannels();
    void setActiveStreamUrl(const QUrl &url, bool useLiveEdgeProxy = false, bool silentRefresh = false);
    void clearMediaTelemetry();
    void bootstrapMvcSession(int targetIndex, bool isRetry, bool silentRefresh = false);
    void tuneSmartChannelIndex(int targetIndex);
    void resolveAndPlayItem(const MediaItem &item, int gen, const QString &sessionLabel);
    bool tryRecoverSmartTrack(const QString &reason);
    void prefetchNextSmartItem(const SmartChannel &sc);
    void warmFeaturedPlaylists();
    void warmAdjacentOcmeChannels(const QString &activeChannelId);
    void syncActiveChannelGuideFromPoller();
    void fetchM3uUrl(const QString &url);
    void fetchNowPlayingFrom(const QString &origin, bool allowPublicFallback);
    void fetchWeeklyScheduleFrom(const QString &origin, bool allowPublicFallback);

    SmartChannel *findSmartChannelMut(const QString &channelId);
    void pushUndoSnapshot(const QString &label);
    void syncEditorToSmartChannel();
    void refreshSmartChannelSubtitle(SmartChannel &sc) const;

    QString m_configDir;
    DeviceIdentity m_deviceIdentity;
    QNetworkAccessManager m_network;
    HlsLiveEdgeProxy m_hlsProxy;
    VaultStreamProxy m_vaultStreamProxy;
    QString m_activeVaultSlotId;
    OcmeDirectoryClient m_ocmeClient;
    OcmeGuidePoller m_guidePoller;
    AudioMeter m_audioMeter;
    ConnectorManager m_connectors;
    PlaylistHubClient m_playlistHub;
    QPointer<LinkedPlaylistManager> m_linkedPlaylists;
    QList<ChannelEntry> m_channels;
    QList<ChannelEntry> m_m3uChannels;
    QList<SmartChannel> m_smartChannels;
    QStringList m_playlistUrls;
    QStringList m_watchHistory;
    QSet<QString> m_favorites;
    ChannelModel m_channelModel;
    ChannelFilterModel m_filterModel;
    PlaylistItemsModel m_editorModel;

    QString m_editorChannelId;
    bool m_editorBusy = false;
    bool m_editorHealthChecking = false;
    int m_healthGen = 0;

    QList<UndoSnapshot> m_undoStack;

    SmartChannel m_pendingImportChannel;
    bool m_hasPendingImport = false;
    QVariantMap m_pendingImport;
    bool m_shareGistBusy = false;
    QString m_lastGistUrl;
    bool m_communityShareBusy = false;
    QString m_lastCommunityShareUrl;
    QString m_communityFeedCursor;
    QVariantList m_communityPlaylists;
    bool m_communityLoading = false;
    QString m_communityError;
    QVariantList m_communityComments;
    bool m_communityCommentsLoading = false;
    QString m_activeCommentsPlaylistId;
    int m_communitySearchGen = 0;
    int m_m3uGen = 0;

    int m_currentIndex = -1;
    QString m_adHocTitle;
    QString m_adHocSubtitle;
    QUrl m_activeStreamUrl;
    QUrl m_localPlaybackUrl;
    QString m_activeProxySlotId;
    bool m_playbackRequested = false;
    bool m_homeMode = true;
    PrerollCatalog m_preroll;
    bool m_playing = false;
    bool m_buffering = false;
    bool m_mainVideoReady = false;
    qint64 m_mediaPositionMs = 0;
    qint64 m_mediaDurationMs = 0;
    bool m_mediaSeekable = false;
    double m_playbackRate = 1.0;
    bool m_loading = false;
    QString m_statusText;
    QString m_errorText;

    bool m_mvcEnabled = true;
    QString m_mvcOrigin;
    bool m_aimvcBrandTheme = true;
    QString m_activeSkinId = QStringLiteral("aimvc-lunar");
    bool m_autoTuneOnLaunch = true;
    double m_uiZoom = 1.0;
    bool m_ambientMode = true;
    bool m_fillScreen = false;
    int m_aspectMode = 0; // 0 = Ambient Fit, 1 = Cinema Fill, 2 = Studio Matte

    QTimer m_guideTimer;
    QElapsedTimer m_lastWeeklyFetchTimer;
    bool m_hasFetchedWeekly = false;
    bool m_nowPlayingInFlight = false;
    bool m_weeklyScheduleInFlight = false;
    QByteArray m_rawWeeklyScheduleJson;
    QString m_liveShowTitle;
    QString m_liveSlotId;
    QString m_liveTrackTitle;
    QString m_liveTrackCreator;
    double m_liveProgress = 0.0;
    bool m_liveOnAir = true;
    QString m_liveChannelMode;
    QString m_liveSlotStartTime;
    QString m_liveSlotEndTime;
    QString m_liveNextSlotTitle;
    QString m_liveNextSlotTime;
    QString m_liveArtworkUrl;
    QVariantMap m_liveShowrunner;
    QVariantList m_liveCreators;
    QVariantList m_liveProgramItems;
    QVariantMap m_liveGoLive;
    QVariantList m_scheduleSlots;
    bool m_autoHideHud = true;
    bool m_wheelVolumeEnabled = true;
    double m_volume = 1.0;
    bool m_muted = false;

    QString m_videoResolution;
    QString m_videoCodec;
    QString m_audioCodec;
    double m_bufferProgress = 0.0;
    QString m_sessionOriginActive;
    QString m_sessionMode;

    QString m_toastText;
    QString m_toastKind = QStringLiteral("info");
    int m_toastSeq = 0;

    QString m_tvId;
    QString m_enrolledDeviceId;
    QString m_enrolledEmail;
    QString m_enrolledCreatorDid;
    QString m_ricGatewayUrl;
    QString m_sentinelApiUrl;
    QString m_sentinelAccessToken;
    QString m_sentinelRefreshToken;
    bool m_sentinelRefreshing = false;
    QList<TokenCallback> m_pendingTokenCallbacks;
    QString m_pendingEnrollId;
    QString m_pendingPollToken;
    bool m_enrollBusy = false;
    bool m_enrollWaiting = false;
    QString m_enrollStatus;
    QString m_enrollError;
    QTimer m_enrollPollTimer;
    QTimer m_sessionRefreshTimer;
    QTimer m_volumeSaveTimer;
    QTimer m_warmKeepAliveTimer;
    bool m_featuredWarmScheduled = false;
    QElapsedTimer m_lastBootstrapTimer;
    bool m_hasBootstrapped = false;
    int m_mvcRetryCount = 0;
    int m_requestGen = 0;
    int m_enrollGen = 0;
    bool m_enrollPollInFlight = false;
    int m_smartRetryCount = 0;
    int m_smartConsecutiveSkips = 0;
    QString m_activeSmartSourceUri;
};
