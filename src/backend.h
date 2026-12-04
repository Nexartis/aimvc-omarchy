#pragma once

#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>

struct ChannelEntry {
    QString id;
    QString title;
    QString subtitle;
    QString category;
    QString badge;
    QString url;
    QString kind; // "mvc", "open", "m3u"
    bool live = false;
};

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
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentSubtitle READ currentSubtitle NOTIFY currentChannelChanged)
    Q_PROPERTY(QString currentCategory READ currentCategory NOTIFY currentChannelChanged)
    Q_PROPERTY(bool currentLive READ currentLive NOTIFY currentChannelChanged)
    Q_PROPERTY(QUrl activeStreamUrl READ activeStreamUrl NOTIFY streamChanged)
    Q_PROPERTY(bool playbackRequested READ playbackRequested NOTIFY streamChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY statusChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY statusChanged)
    Q_PROPERTY(bool musicVideoChannelEnabled READ musicVideoChannelEnabled WRITE setMusicVideoChannelEnabled NOTIFY settingsChanged)
    Q_PROPERTY(QString mvcOrigin READ mvcOrigin WRITE setMvcOrigin NOTIFY settingsChanged)
    Q_PROPERTY(int customPlaylistCount READ customPlaylistCount NOTIFY channelsChanged)

public:
    explicit Backend(const QString &configDir = QString(), QObject *parent = nullptr);

    QVariantList channels() const;
    int currentIndex() const { return m_currentIndex; }
    QString currentTitle() const;
    QString currentSubtitle() const;
    QString currentCategory() const;
    bool currentLive() const;
    QUrl activeStreamUrl() const { return m_activeStreamUrl; }
    bool playbackRequested() const { return m_playbackRequested; }
    bool loading() const { return m_loading; }
    QString statusText() const { return m_statusText; }
    QString errorText() const { return m_errorText; }
    bool musicVideoChannelEnabled() const { return m_mvcEnabled; }
    QString mvcOrigin() const { return m_mvcOrigin; }
    int customPlaylistCount() const { return m_playlistUrls.size(); }

    void setMusicVideoChannelEnabled(bool enabled);
    void setMvcOrigin(const QString &origin);

    Q_INVOKABLE void tuneChannel(int index);
    Q_INVOKABLE void nextChannel();
    Q_INVOKABLE void previousChannel();
    Q_INVOKABLE void reloadCurrent();
    Q_INVOKABLE void stopPlayback();
    Q_INVOKABLE void reportPlaybackError(const QString &detail);
    Q_INVOKABLE void addM3uPlaylist(const QString &urlOrPath);
    Q_INVOKABLE void clearCustomPlaylists();

    // Pure helpers exposed for unit tests.
    static QString defaultMvcOrigin();
    static QString resolveOrigin(const QString &overrideOrigin);
    static SessionResult parseSessionResponse(const QByteArray &jsonBytes);
    static QList<ChannelEntry> parseM3u(const QString &m3uText);

signals:
    void channelsChanged();
    void currentChannelChanged();
    void streamChanged();
    void statusChanged();
    void settingsChanged();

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

    int m_currentIndex = -1;
    QUrl m_activeStreamUrl;
    bool m_playbackRequested = false;
    bool m_loading = false;
    QString m_statusText;
    QString m_errorText;
    bool m_mvcEnabled = true;
    QString m_mvcOrigin;
    QString m_tvId;
    QElapsedTimer m_lastBootstrapTimer;
    bool m_hasBootstrapped = false;
    int m_requestGen = 0;
};
