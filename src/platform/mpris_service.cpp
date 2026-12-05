#include "platform/mpris_service.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QRegularExpression>

namespace {

class MprisRootAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit CONSTANT)
    Q_PROPERTY(bool CanRaise READ canRaise CONSTANT)
    Q_PROPERTY(bool HasTrackList READ hasTrackList CONSTANT)
    Q_PROPERTY(QString Identity READ identity CONSTANT)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry CONSTANT)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes CONSTANT)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes CONSTANT)

public:
    explicit MprisRootAdaptor(MprisService *service) : QDBusAbstractAdaptor(service), m_service(service) {}

    bool canQuit() const { return true; }
    bool canRaise() const { return true; }
    bool hasTrackList() const { return false; }
    QString identity() const { return m_service->identity().displayName; }
    QString desktopEntry() const { return m_service->identity().appId; }
    QStringList supportedUriSchemes() const { return {QStringLiteral("http"), QStringLiteral("https")}; }
    QStringList supportedMimeTypes() const {
        return {QStringLiteral("application/vnd.apple.mpegurl"), QStringLiteral("video/mp4")};
    }

public slots:
    void Raise() { emit m_service->raiseRequested(); }
    void Quit() { emit m_service->quitRequested(); }

private:
    MprisService *m_service;
};

class MprisPlayerAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(double MinimumRate READ minimumRate CONSTANT)
    Q_PROPERTY(double MaximumRate READ maximumRate CONSTANT)
    Q_PROPERTY(bool CanGoNext READ canGoNext)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious)
    Q_PROPERTY(bool CanPlay READ canPlay CONSTANT)
    Q_PROPERTY(bool CanPause READ canPause CONSTANT)
    Q_PROPERTY(bool CanSeek READ canSeek)
    Q_PROPERTY(bool CanControl READ canControl CONSTANT)

public:
    explicit MprisPlayerAdaptor(MprisService *service) : QDBusAbstractAdaptor(service), m_service(service) {}

    QString playbackStatus() const { return m_service->playbackStatus(); }
    double rate() const { return m_service->rate(); }
    void setRate(double r) { emit m_service->rateChangeRequested(qBound(0.5, r, 2.0)); }
    QVariantMap metadata() const { return m_service->metadata(); }
    double volume() const { return m_service->volume(); }
    void setVolume(double v) { emit m_service->volumeChangeRequested(qBound(0.0, v, 1.0)); }
    qlonglong position() const { return m_service->positionUs(); }
    double minimumRate() const { return 0.5; }
    double maximumRate() const { return 2.0; }
    bool canGoNext() const { return m_service->canGoNext(); }
    bool canGoPrevious() const { return m_service->canGoPrevious(); }
    bool canPlay() const { return true; }
    bool canPause() const { return true; }
    bool canSeek() const { return m_service->canSeek(); }
    bool canControl() const { return true; }

public slots:
    void Next() { emit m_service->nextRequested(); }
    void Previous() { emit m_service->previousRequested(); }
    void Pause() { emit m_service->pauseRequested(); }
    void PlayPause() { emit m_service->playPauseRequested(); }
    void Stop() { emit m_service->stopRequested(); }
    void Play() { emit m_service->playRequested(); }
    void Seek(qlonglong offsetUs) {
        if (m_service->canSeek())
            emit m_service->seekRequested(offsetUs);
    }
    void SetPosition(const QDBusObjectPath &trackId, qlonglong positionUs) {
        if (!m_service->canSeek())
            return;
        const QVariant currentTrack = m_service->metadata().value(QStringLiteral("mpris:trackid"));
        if (currentTrack.canConvert<QDBusObjectPath>()
            && currentTrack.value<QDBusObjectPath>().path() != trackId.path())
            return;
        emit m_service->setPositionRequested(qMax<qint64>(0, positionUs));
    }
    void OpenUri(const QString &) {}

signals:
    void Seeked(qlonglong Position);

private:
    MprisService *m_service;
};

QString sanitizeTrackSegment(const QString &raw) {
    QString s = raw;
    static const QRegularExpression bad(QStringLiteral("[^A-Za-z0-9_]"));
    s.replace(bad, QStringLiteral("_"));
    return s.isEmpty() ? QStringLiteral("live") : s;
}

} // namespace

MprisService::MprisService(const AppIdentity &identity, QObject *parent)
    : QObject(parent), m_identity(identity) {
    new MprisRootAdaptor(this);
    new MprisPlayerAdaptor(this);
}

MprisService::~MprisService() {
    if (m_registered) {
        auto bus = QDBusConnection::sessionBus();
        bus.unregisterObject(QStringLiteral("/org/mpris/MediaPlayer2"));
        bus.unregisterService(m_serviceName);
    }
}

bool MprisService::registerOnSessionBus() {
    if (m_registered)
        return true;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;

    const QString base = QStringLiteral("org.mpris.MediaPlayer2.") + sanitizeTrackSegment(m_identity.appId);
    m_serviceName = base;
    if (!bus.registerService(m_serviceName)) {
        m_serviceName = QStringLiteral("%1.instance%2").arg(base).arg(QCoreApplication::applicationPid());
        if (!bus.registerService(m_serviceName))
            return false;
    }
    if (!bus.registerObject(QStringLiteral("/org/mpris/MediaPlayer2"), this)) {
        bus.unregisterService(m_serviceName);
        return false;
    }
    m_registered = true;
    return true;
}

void MprisService::setPlaybackState(const QString &status, const QString &trackId, const QString &title,
                                    const QString &subtitle, bool canNavigate, const QString &artUrl,
                                    qint64 durationUs, bool canSeek) {
    QVariantMap changed;
    if (m_playbackStatus != status) {
        m_playbackStatus = status;
        changed.insert(QStringLiteral("PlaybackStatus"), m_playbackStatus);
    }
    if (m_canNavigate != canNavigate) {
        m_canNavigate = canNavigate;
        changed.insert(QStringLiteral("CanGoNext"), m_canNavigate);
        changed.insert(QStringLiteral("CanGoPrevious"), m_canNavigate);
    }
    if (m_canSeek != canSeek) {
        m_canSeek = canSeek;
        changed.insert(QStringLiteral("CanSeek"), m_canSeek);
    }

    QVariantMap nextMeta;
    if (!title.isEmpty()) {
        nextMeta.insert(QStringLiteral("mpris:trackid"),
                        QVariant::fromValue(QDBusObjectPath(QStringLiteral("/org/%1/track/%2")
                                                                .arg(sanitizeTrackSegment(m_identity.appId),
                                                                     sanitizeTrackSegment(trackId)))));
        nextMeta.insert(QStringLiteral("xesam:title"), title);
        if (!subtitle.isEmpty())
            nextMeta.insert(QStringLiteral("xesam:artist"), QStringList{subtitle});
        if (!artUrl.isEmpty())
            nextMeta.insert(QStringLiteral("mpris:artUrl"), artUrl);
        if (durationUs > 0)
            nextMeta.insert(QStringLiteral("mpris:length"), QVariant::fromValue<qlonglong>(durationUs));
    }
    if (m_metadata != nextMeta) {
        m_metadata = nextMeta;
        changed.insert(QStringLiteral("Metadata"), m_metadata);
    }
    if (!changed.isEmpty())
        emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"), changed);
}

void MprisService::setPositionUs(qint64 positionUs, bool emitSeekedFlag) {
    m_positionUs = qMax<qint64>(0, positionUs);
    // Per MPRIS2 spec, Position must NOT spam PropertiesChanged — emit Seeked only on discontinuities.
    if (emitSeekedFlag)
        emitSeeked(m_positionUs);
}

void MprisService::setPlaybackRate(double rate) {
    const double clamped = qBound(0.5, rate, 2.0);
    if (qFuzzyCompare(m_rate + 1.0, clamped + 1.0))
        return;
    m_rate = clamped;
    emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                          {{QStringLiteral("Rate"), m_rate}});
}

void MprisService::emitSeeked(qint64 positionUs) {
    if (!m_registered)
        return;
    QDBusMessage signal = QDBusMessage::createSignal(QStringLiteral("/org/mpris/MediaPlayer2"),
                                                     QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                                     QStringLiteral("Seeked"));
    signal << static_cast<qlonglong>(positionUs);
    QDBusConnection::sessionBus().send(signal);
}

void MprisService::setVolume(double volume) {
    const double clamped = qBound(0.0, volume, 1.0);
    if (qFuzzyCompare(m_volume + 1.0, clamped + 1.0))
        return;
    m_volume = clamped;
    emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                          {{QStringLiteral("Volume"), m_volume}});
}

void MprisService::emitPropertiesChanged(const QString &interfaceName, const QVariantMap &changed) {
    if (!m_registered)
        return;
    QDBusMessage signal = QDBusMessage::createSignal(QStringLiteral("/org/mpris/MediaPlayer2"),
                                                     QStringLiteral("org.freedesktop.DBus.Properties"),
                                                     QStringLiteral("PropertiesChanged"));
    signal << interfaceName << changed << QStringList{};
    QDBusConnection::sessionBus().send(signal);
}

#include "mpris_service.moc"
