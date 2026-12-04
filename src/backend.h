#pragma once

#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>

#include "channel_model.h"

struct SessionResult {
    bool ok = false;
    QString mode;
    QString streamUrl;
    QString channelName;
    QString webFallbackUrl;
    QString error;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList channels READ channels NOTIFY channelsChanged)
    Q_PROPERTY(ChannelModel *channelModel READ channelModel CONSTANT)
    Q_PROPERTY(ChannelFilterModel *filteredChannels READ filteredChannels CONSTANT)
    Q_PROPERTY(int totalChannelCount READ totalChannelCount NOTIFY channelsChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentChannelId READ currentChannelId NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentSubtitle READ currentSubtitle NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentCategory READ currentCategory NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentBadge READ currentBadge NOTIFY currentChannelChanged)
    Q_PROPERTY(bool currentLive READ currentLive NOTIFY currentChannelChanged)
    Q_PROPERTY(bool currentFavorite READ currentFavorite NOTIFY currentChannelChanged)
    Q_PROPERTY(QUrl activeStreamUrl READ activeStreamUrl NOTIFY streamChanged)
    Q_PROPERTY(bool playbackRequested READ playbackRequested NOTIFY streamChanged)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playbackStateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY statusChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY statusChanged)

    // Preferences (persisted in config.json).
    Q_PROPERTY(bool musicVideoChannelEnabled READ musicVideoChannelEnabled WRITE setMusicVideoChannelEnabled NOTIFY settingsChanged)
    Q_PROPERTY(QString mvcOrigin READ mvcOrigin WRITE setMvcOrigin NOTIFY settingsChanged)
    Q_PROPERTY(bool ambientMode READ ambientMode WRITE setAmbientMode NOTIFY settingsChanged)
    Q_PROPERTY(bool autoHideHud READ autoHideHud WRITE setAutoHideHud NOTIFY settingsChanged)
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

    // Non-blocking toast notifications.
    Q_PROPERTY(QString toastText READ toastText NOTIFY toastChanged)
    Q_PROPERTY(QString toastKind READ toastKind NOTIFY toastChanged)
    Q_PROPERTY(int toastSeq READ toastSeq NOTIFY toastChanged)

public:
    explicit Backend(const QString &configDir = QString(), QObject *parent = nullptr);

    QVariantList channels() const;
    ChannelModel *channelModel() { return &m_channelModel; }
    ChannelFilterModel *filteredChannels() { return &m_filterModel; }
    int totalChannelCount() const { return static_cast<int>(m_channels.size()); }

    int currentIndex() const { return m_currentIndex; }
    QString currentChannelId() const;
    QString currentTitle() const;
    QString currentSubtitle() const;
    QString currentCategory() const;
    QString currentBadge() const;
    bool currentLive() const;
    bool currentFavorite() const;
    QUrl activeStreamUrl() const { return m_activeStreamUrl; }
    bool playbackRequested() const { return m_playbackRequested; }
    bool playing() const { return m_playing; }
    bool loading() const { return m_loading; }
    QString statusText() const { return m_statusText; }
    QString errorText() const { return m_errorText; }

    bool musicVideoChannelEnabled() const { return m_mvcEnabled; }
    QString mvcOrigin() const { return m_mvcOrigin; }
    bool ambientMode() const { return m_ambientMode; }
    bool autoHideHud() const { return m_autoHideHud; }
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

    QString toastText() const { return m_toastText; }
    QString toastKind() const { return m_toastKind; }
    int toastSeq() const { return m_toastSeq; }

    void setPlaying(bool playing);
    void setMusicVideoChannelEnabled(bool enabled);
    void setMvcOrigin(const QString &origin);
    void setAmbientMode(bool enabled);
    void setAutoHideHud(bool enabled);
    void setVolume(double volume);
    void setMuted(bool muted);

    Q_INVOKABLE void tuneChannel(int index);
    Q_INVOKABLE bool tuneChannelById(const QString &channelId);
    Q_INVOKABLE void toggleFavorite(const QString &channelId);
    Q_INVOKABLE bool isFavorite(const QString &channelId) const;
    Q_INVOKABLE void nextChannel();
    Q_INVOKABLE void previousChannel();
    Q_INVOKABLE void reloadCurrent();
    Q_INVOKABLE void stopPlayback();
    Q_INVOKABLE void reportPlaybackError(const QString &detail);
    Q_INVOKABLE void updateMediaTelemetry(const QString &resolution, const QString &videoCodec,
                                          const QString &audioCodec, double bufferProgress);
    Q_INVOKABLE void addM3uPlaylist(const QString &urlOrPath);
    Q_INVOKABLE void clearCustomPlaylists();
    Q_INVOKABLE void showToast(const QString &message, const QString &kind = QStringLiteral("info"));
    Q_INVOKABLE void handleIpcCommand(const QString &command);

    // Pure helpers exposed for unit tests.
    static QString defaultMvcOrigin();
    static QString resolveOrigin(const QString &overrideOrigin);
    static SessionResult parseSessionResponse(const QByteArray &jsonBytes);
    static QList<ChannelEntry> parseM3u(const QString &m3uText);

signals:
    void channelsChanged();
    void currentChannelChanged();
    void streamChanged();
    void playbackStateChanged();
    void statusChanged();
    void settingsChanged();
    void audioChanged();
    void favoritesChanged();
    void telemetryChanged();
    void toastChanged();
    void externalPlayPauseRequested();
    void externalPlayRequested();
    void externalPauseRequested();
    void raiseWindowRequested();

private:
    void loadConfig();
    void saveConfig() const;
    QString loadOrCreateTvId() const;
    void rebuildChannels();
    void bootstrapMvcSession(int targetIndex, bool isRetry);
    void fetchM3uUrl(const QString &url);

    QString m_configDir;
    QNetworkAccessManager m_network;
    QList<ChannelEntry> m_channels;
    QList<ChannelEntry> m_m3uChannels;
    QStringList m_playlistUrls;
    QSet<QString> m_favorites;
    ChannelModel m_channelModel;
    ChannelFilterModel m_filterModel;

    int m_currentIndex = -1;
    QUrl m_activeStreamUrl;
    bool m_playbackRequested = false;
    bool m_playing = false;
    bool m_loading = false;
    QString m_statusText;
    QString m_errorText;

    bool m_mvcEnabled = true;
    QString m_mvcOrigin;
    bool m_ambientMode = true;
    bool m_autoHideHud = true;
    double m_volume = 0.85;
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
    QElapsedTimer m_lastBootstrapTimer;
    bool m_hasBootstrapped = false;
    int m_requestGen = 0;
};
