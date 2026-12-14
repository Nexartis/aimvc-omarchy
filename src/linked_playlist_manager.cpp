#include "linked_playlist_manager.h"

#include "backend.h"
#include "local_vault_manager.h"
#include "omarchy_kit/agent_mesh/privacy_shield_lock.hpp"
#include "omarchy_kit/core/fs_util.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <array>

namespace {

bool isSafePlaylistId(const QString &id) {
    static const QRegularExpression re(QStringLiteral("^lp_[A-Za-z0-9_-]{8,64}$"));
    return re.match(id.trimmed()).hasMatch();
}

bool isSafeCliId(const QString &value, int maxLen = 128) {
    const QString s = value.trimmed();
    if (s.isEmpty() || s.size() > maxLen || s.startsWith(QLatin1Char('-')))
        return false;
    for (const QChar c : s) {
        const ushort u = c.unicode();
        const bool ok = (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9')
                        || u == '_' || u == '-' || u == '.' || u == ':';
        if (!ok)
            return false;
    }
    return true;
}

bool isSafeCliUrl(const QString &value) {
    const QString s = value.trimmed();
    if (s.isEmpty() || s.size() > 2048 || s.startsWith(QLatin1Char('-')))
        return false;
    const QUrl u(s);
    if (!u.isValid() || !u.userInfo().isEmpty() || u.hasFragment())
        return false;
    const QString scheme = u.scheme().toLower();
    if (scheme == QLatin1String("https"))
        return !u.host().isEmpty();
    if (scheme == QLatin1String("http")) {
        const QString h = u.host().toLower();
        return h == QLatin1String("127.0.0.1") || h == QLatin1String("localhost") || h == QLatin1String("::1");
    }
    return false;
}

QString generatePlaceholder1180WrappedB64() {
    // Valid 1180-byte base64 slot until peer X-Wing wrap populates from omarchy-vault CLI.
    std::array<char, 1180> zeros{};
    zeros.fill(0x07);
    return QString::fromLatin1(QByteArray(zeros.data(), static_cast<int>(zeros.size())).toBase64());
}

QString formatBytesHuman(qint64 bytes) {
    if (bytes <= 0)
        return QStringLiteral("0 MB");
    const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
    if (mb >= 1024.0)
        return QStringLiteral("%1 GB").arg(mb / 1024.0, 0, 'f', 2);
    return QStringLiteral("%1 MB").arg(mb, 0, 'f', mb >= 10.0 ? 1 : 2);
}

QString formatDurationMs(qint64 ms) {
    const qint64 sec = qMax<qint64>(0, ms / 1000);
    return QStringLiteral("%1:%2").arg(sec / 60).arg(sec % 60, 2, 10, QLatin1Char('0'));
}

QString defaultStagingDir() {
    const QString cacheHome = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    return (cacheHome.isEmpty() ? QDir::homePath() + QStringLiteral("/.cache") : cacheHome)
           + QStringLiteral("/omarchy-vault/staging");
}

} // namespace

LinkedPlaylistManager::LinkedPlaylistManager(Backend *backend,
                                             LocalVaultManager *vault,
                                             const QString &stateDirOverride,
                                             QObject *parent)
    : QObject(parent),
      m_backend(backend),
      m_vault(vault) {
    if (!stateDirOverride.trimmed().isEmpty()) {
        m_stateDir = QDir::cleanPath(stateDirOverride.trimmed());
    } else if (m_backend && !m_backend->configDir().trimmed().isEmpty()) {
        m_stateDir = m_backend->configDir() + QStringLiteral("/linked-playlists");
    } else {
        m_stateDir = OmarchyKit::Core::FsUtil::xdgConfigDir(QStringLiteral("omarchy-rocks"))
                     + QStringLiteral("/linked-playlists");
    }
    m_stagingDir = defaultStagingDir();
    QDir().mkpath(m_stateDir);
    QFile::setPermissions(m_stateDir,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    if (m_vault) {
        connect(m_vault, &LocalVaultManager::vaultChanged, this, [this]() {
            refreshHydrationFromLocalVault();
            rebuildViewModel();
            emit playlistsChanged();
            emit transfersChanged();
        });
    }

    setupPrivacyShieldWatcher();
    reload();
}

LinkedPlaylistManager::~LinkedPlaylistManager() {
    pauseTransfers();
}

void LinkedPlaylistManager::setPrivacyLockDir(const QString &lockDir) {
    m_privacyLockDir = lockDir.trimmed();
    setupPrivacyShieldWatcher();
    if (isPrivacyShieldBlockingEgress())
        abortAllForPrivacyShield();
}

void LinkedPlaylistManager::setupPrivacyShieldWatcher() {
    if (!m_shieldWatcher.directories().isEmpty())
        m_shieldWatcher.removePaths(m_shieldWatcher.directories());
    const QString lockDir = m_privacyLockDir.isEmpty()
                                ? OmarchyKit::AgentMesh::PrivacyShieldLock::defaultLockDir()
                                : m_privacyLockDir;
    if (QFileInfo::exists(lockDir))
        m_shieldWatcher.addPath(lockDir);
    disconnect(&m_shieldWatcher, nullptr, this, nullptr);
    connect(&m_shieldWatcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
        if (isPrivacyShieldBlockingEgress())
            abortAllForPrivacyShield();
    });
}

bool LinkedPlaylistManager::isPrivacyShieldBlockingEgress() const {
    const auto insp = OmarchyKit::AgentMesh::PrivacyShieldLock::inspectLockDir(
        m_privacyLockDir, /*unlinkStale=*/false);
    if (insp.dirInvalidOrUnreadable)
        return true;
    for (const auto &lk : insp.activeLocks) {
        const auto tier = OmarchyKit::Core::parsePrivacyTier(lk.tier);
        if (tier == OmarchyKit::Core::PrivacyTier::LocalOnly)
            return true;
    }
    return false;
}

void LinkedPlaylistManager::abortAllForPrivacyShield() {
    for (auto it = m_activeProcesses.begin(); it != m_activeProcesses.end(); ++it) {
        if (it.value()) {
            it.value()->disconnect(this);
            it.value()->kill();
            it.value()->deleteLater();
        }
    }
    m_activeProcesses.clear();

    for (auto plIt = m_transferStates.begin(); plIt != m_transferStates.end(); ++plIt) {
        for (auto itemIt = plIt.value().begin(); itemIt != plIt.value().end(); ++itemIt) {
            if (itemIt.value().state == QLatin1String("downloading")
                || itemIt.value().state == QLatin1String("queued")) {
                itemIt.value().state = QStringLiteral("paused_privacy_shield");
                itemIt.value().errorMessage = QStringLiteral("Paused by Privacy Shield (local_only)");
            }
        }
    }
    m_errorText = tr("Blocked: Privacy Shield (local_only) is active.");
    m_statusText.clear();
    rebuildViewModel();
    emit transfersChanged();
    emit playlistsChanged();
    emit statusChanged();
}

QString LinkedPlaylistManager::resolveVaultCliPath() const {
    const QString envPath = qEnvironmentVariable("OMARCHY_VAULT_CLI").trimmed();
    if (!envPath.isEmpty() && QFileInfo::exists(envPath))
        return envPath;
    const QString localBin = QDir::homePath() + QStringLiteral("/.local/bin/omarchy-vault");
    if (QFileInfo::exists(localBin))
        return localBin;
    return QStandardPaths::findExecutable(QStringLiteral("omarchy-vault"));
}

QString LinkedPlaylistManager::manifestPathFor(const QString &playlistId) const {
    return QDir(m_stateDir).filePath(playlistId + QStringLiteral(".manifest.json"));
}

QString LinkedPlaylistManager::syncSettingsPathFor(const QString &playlistId) const {
    return QDir(m_stateDir).filePath(playlistId + QStringLiteral(".sync-settings.json"));
}

void LinkedPlaylistManager::reload() {
    m_playlists.clear();
    m_syncSettings.clear();

    QDir dir(m_stateDir);
    const QStringList files = dir.entryList({QStringLiteral("*.manifest.json")}, QDir::Files, QDir::Name);
    const bool allowLoopback = qEnvironmentVariable("OMARCHY_VAULT_ALLOW_LOOPBACK") == QLatin1String("1")
                               || (isSafeCliUrl(qEnvironmentVariable("OMARCHY_CUBI_URL"))
                                   && qEnvironmentVariable("OMARCHY_CUBI_URL").startsWith(QLatin1String("http://")));

    for (const QString &fn : files) {
        QFile f(dir.filePath(fn));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(f.read(4 * 1024 * 1024));
        if (!doc.isObject())
            continue;
        QString parseErr;
        const auto parsed = OmarchyKit::Crypto::LinkedPlaylistV1::fromJson(doc.object(), &parseErr, allowLoopback);
        if (!parsed.has_value())
            continue;
        m_playlists.append(*parsed);

        const QString spPath = syncSettingsPathFor(parsed->playlistId);
        auto settings = OmarchyKit::Crypto::PlaylistSyncSettingsV1::defaultForPlaylist(parsed->playlistId);
        QFile sf(spPath);
        if (sf.exists() && sf.open(QIODevice::ReadOnly)) {
            const QJsonDocument sdoc = QJsonDocument::fromJson(sf.read(256 * 1024));
            if (sdoc.isObject()) {
                QString serr;
                const auto spParsed = OmarchyKit::Crypto::PlaylistSyncSettingsV1::fromJson(sdoc.object(), &serr);
                if (spParsed.has_value() && spParsed->playlistId == parsed->playlistId)
                    settings = *spParsed;
            }
        }
        m_syncSettings.insert(parsed->playlistId, settings);
    }

    refreshHydrationFromLocalVault();
    rebuildViewModel();
    emit playlistsChanged();
    emit transfersChanged();
}

void LinkedPlaylistManager::refreshHydrationFromLocalVault() {
    for (const auto &lp : m_playlists) {
        auto &map = m_transferStates[lp.playlistId];
        for (const auto &item : lp.items) {
            if (item.kind != QLatin1String("vault_blob") || !item.sha256.has_value())
                continue;
            const QString sha = item.sha256->toLower();
            ItemTransferRuntime &rt = map[sha];
            if (item.vaultRef.has_value()) {
                rt.totalChunks = item.vaultRef->totalChunks;
                rt.bytesTotal = item.vaultRef->totalCiphertextBytes;
            }
            if (m_vault && m_vault->hasVideoSha256(sha)) {
                rt.state = QStringLiteral("local");
                rt.completedChunks = rt.totalChunks;
                rt.bytesDownloaded = rt.bytesTotal;
                rt.errorMessage.clear();
            } else if (rt.state == QLatin1String("local")) {
                rt.state = QStringLiteral("cloud");
                rt.completedChunks = 0;
                rt.bytesDownloaded = 0;
            }
        }
    }
}

bool LinkedPlaylistManager::saveManifestAtomic(const OmarchyKit::Crypto::LinkedPlaylistV1 &manifest, QString *errorOut) {
    if (!isSafePlaylistId(manifest.playlistId)) {
        if (errorOut) *errorOut = QStringLiteral("Invalid playlist_id");
        return false;
    }
    const bool allowLoopback = manifest.cubiDomain == QLatin1String("127.0.0.1")
                               || manifest.cubiDomain == QLatin1String("localhost");
    const auto revalidated = OmarchyKit::Crypto::LinkedPlaylistV1::fromJson(manifest.toJson(), errorOut, allowLoopback);
    if (!revalidated.has_value())
        return false;

    QDir().mkpath(m_stateDir);
    QSaveFile save(manifestPathFor(manifest.playlistId));
    if (!save.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = save.errorString();
        return false;
    }
    save.write(QJsonDocument(revalidated->toJson()).toJson(QJsonDocument::Indented));
    if (!save.commit()) {
        if (errorOut) *errorOut = save.errorString();
        return false;
    }
    QFile::setPermissions(manifestPathFor(manifest.playlistId), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

bool LinkedPlaylistManager::saveSyncSettingsAtomic(const OmarchyKit::Crypto::PlaylistSyncSettingsV1 &settings, QString *errorOut) {
    if (!isSafePlaylistId(settings.playlistId)) {
        if (errorOut) *errorOut = QStringLiteral("Invalid playlist_id");
        return false;
    }
    const auto revalidated = OmarchyKit::Crypto::PlaylistSyncSettingsV1::fromJson(settings.toJson(), errorOut);
    if (!revalidated.has_value())
        return false;

    QDir().mkpath(m_stateDir);
    const QString path = syncSettingsPathFor(settings.playlistId);
    QSaveFile save(path);
    if (!save.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = save.errorString();
        return false;
    }
    save.write(QJsonDocument(revalidated->toJson()).toJson(QJsonDocument::Indented));
    if (!save.commit()) {
        if (errorOut) *errorOut = save.errorString();
        return false;
    }
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

OmarchyKit::Crypto::TransferProgressV1 LinkedPlaylistManager::buildProgressForPlaylist(
    const OmarchyKit::Crypto::LinkedPlaylistV1 &lp) const {
    OmarchyKit::Crypto::TransferProgressV1 prog;
    prog.playlistId = lp.playlistId;
    prog.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    prog.privacyShieldPaused = isPrivacyShieldBlockingEgress();
    prog.speedBytesPerSec = m_playlistSpeedBps.value(lp.playlistId, 0);

    const auto &stateMap = m_transferStates.value(lp.playlistId);
    for (const auto &item : lp.items) {
        if (item.kind != QLatin1String("vault_blob") || !item.sha256.has_value())
            continue;
        ++prog.totalItems;
        const QString sha = item.sha256->toLower();
        const ItemTransferRuntime rt = stateMap.value(sha);
        const qint64 bytesTot = item.vaultRef.has_value() ? item.vaultRef->totalCiphertextBytes : rt.bytesTotal;
        const qint64 chunksTot = item.vaultRef.has_value() ? item.vaultRef->totalChunks : rt.totalChunks;

        if (rt.state == QLatin1String("local")) {
            ++prog.localItems;
        } else {
            if (rt.state == QLatin1String("cloud"))
                ++prog.cloudItems;
            if (rt.state == QLatin1String("downloading"))
                ++prog.activeDownloads;
            if (rt.state == QLatin1String("paused_privacy_shield"))
                prog.privacyShieldPaused = true;
        }
        prog.aggregateBytesDownloaded += qMin(rt.bytesDownloaded, bytesTot);
        prog.aggregateBytesTotal += bytesTot;

        OmarchyKit::Crypto::TransferProgressItemV1 pItem;
        pItem.sha256 = sha;
        if (item.vaultRef.has_value())
            pItem.bundleId = item.vaultRef->bundleId;
        pItem.state = rt.state;
        pItem.completedChunks = qMin(rt.completedChunks, chunksTot);
        pItem.totalChunks = chunksTot;
        pItem.bytesDownloaded = qMin(rt.bytesDownloaded, bytesTot);
        pItem.bytesTotal = bytesTot;
        pItem.priority = rt.priority;
        if (!rt.errorMessage.isEmpty())
            pItem.errorMessage = rt.errorMessage;
        prog.items.append(pItem);
    }

    if (prog.activeDownloads > 0 && prog.speedBytesPerSec > 0) {
        const qint64 rem = qMax<qint64>(0, prog.aggregateBytesTotal - prog.aggregateBytesDownloaded);
        prog.etaSeconds = rem / prog.speedBytesPerSec;
    }
    return prog;
}

void LinkedPlaylistManager::rebuildViewModel() {
    QVariantList out;
    for (const auto &lp : m_playlists) {
        const auto prog = buildProgressForPlaylist(lp);
        const auto settings = m_syncSettings.value(
            lp.playlistId, OmarchyKit::Crypto::PlaylistSyncSettingsV1::defaultForPlaylist(lp.playlistId));
        const auto &rtMap = m_transferStates.value(lp.playlistId);

        QVariantList itemList;
        qint64 cloudBytes = 0;
        for (const auto &item : lp.items) {
            QString itemState = QStringLiteral("local");
            qint64 bytesTot = 0;
            qint64 bytesDown = 0;
            qint64 chunksTot = 0;
            qint64 chunksDone = 0;
            if (item.kind == QLatin1String("vault_blob") && item.sha256.has_value()) {
                const ItemTransferRuntime rt = rtMap.value(item.sha256->toLower());
                itemState = rt.state;
                bytesTot = item.vaultRef.has_value() ? item.vaultRef->totalCiphertextBytes : rt.bytesTotal;
                chunksTot = item.vaultRef.has_value() ? item.vaultRef->totalChunks : rt.totalChunks;
                bytesDown = rt.bytesDownloaded;
                chunksDone = rt.completedChunks;
                if (itemState != QLatin1String("local"))
                    cloudBytes += bytesTot;
            }
            const double pct = (bytesTot > 0) ? (static_cast<double>(bytesDown) / static_cast<double>(bytesTot)) : 1.0;
            QVariantMap im{
                {QStringLiteral("itemId"), item.itemId},
                {QStringLiteral("title"), item.title},
                {QStringLiteral("kind"), item.kind},
                {QStringLiteral("sha256"), item.sha256.value_or(QString())},
                {QStringLiteral("state"), itemState},
                {QStringLiteral("progressFraction"), pct},
                {QStringLiteral("completedChunks"), chunksDone},
                {QStringLiteral("totalChunks"), chunksTot},
                {QStringLiteral("bytesLabel"), formatBytesHuman(bytesTot)},
                {QStringLiteral("durationLabel"), formatDurationMs(item.durationMs)},
                {QStringLiteral("workflowStatus"), item.workflowStatus},
                {QStringLiteral("takeNumber"), item.takeNumber.value_or(0)},
                {QStringLiteral("takeGroupId"), item.takeGroupId.value_or(QString())},
            };
            itemList.append(im);
        }

        const qint64 nonBlobCount = lp.items.size() - prog.totalItems;
        const qint64 totalDisplay = lp.items.size();
        const qint64 localDisplay = prog.localItems + nonBlobCount;
        const qint64 cloudDisplay = qMax<qint64>(0, totalDisplay - localDisplay);
        const double totalFraction =
            (prog.aggregateBytesTotal > 0)
                ? (static_cast<double>(prog.aggregateBytesDownloaded) / static_cast<double>(prog.aggregateBytesTotal))
                : 1.0;

        QVariantMap sMap{
            {QStringLiteral("mode"), settings.mode},
            {QStringLiteral("bandwidthProfile"), settings.expandedRules.bandwidthProfile},
            {QStringLiteral("customMaxMbps"), settings.expandedRules.customMaxMbps.value_or(0.0)},
            {QStringLiteral("maxParallelChunks"), settings.expandedRules.maxParallelChunks},
            {QStringLiteral("latestTakeOnly"), settings.expandedRules.autoSyncFilters.latestTakeOnly},
            {QStringLiteral("meteredNetwork"), settings.expandedRules.meteredNetwork},
            {QStringLiteral("cacheBudgetGb"),
             settings.expandedRules.cacheBudgetBytes.has_value()
                 ? static_cast<int>(*settings.expandedRules.cacheBudgetBytes / (1024LL * 1024LL * 1024LL))
                 : 0},
            {QStringLiteral("retentionTtlDays"), settings.expandedRules.retentionTtlDays.value_or(0)},
        };

        out.append(QVariantMap{
            {QStringLiteral("playlistId"), lp.playlistId},
            {QStringLiteral("title"), lp.title},
            {QStringLiteral("cubiDomain"), lp.cubiDomain},
            {QStringLiteral("domainId"), lp.domainId},
            {QStringLiteral("epoch"), lp.epoch},
            {QStringLiteral("revision"), lp.revision},
            {QStringLiteral("syncMode"), lp.syncMode},
            {QStringLiteral("memberCount"), lp.members.size()},
            {QStringLiteral("totalItems"), totalDisplay},
            {QStringLiteral("localItems"), localDisplay},
            {QStringLiteral("cloudItems"), cloudDisplay},
            {QStringLiteral("cloudBytesLabel"), formatBytesHuman(cloudBytes)},
            {QStringLiteral("activeDownloads"), prog.activeDownloads},
            {QStringLiteral("progressFraction"), totalFraction},
            {QStringLiteral("speedLabel"),
             prog.speedBytesPerSec > 0 ? (formatBytesHuman(prog.speedBytesPerSec) + QStringLiteral("/s")) : QString()},
            {QStringLiteral("privacyShieldPaused"), prog.privacyShieldPaused},
            {QStringLiteral("expanded"), m_expandedPlaylists.contains(lp.playlistId)},
            {QStringLiteral("syncSettingsExpanded"), m_expandedSyncSettings.contains(lp.playlistId)},
            {QStringLiteral("syncSettings"), sMap},
            {QStringLiteral("items"), itemList},
        });
    }
    m_playlistsView = out;
}

QVariantMap LinkedPlaylistManager::createLinkedPlaylist(const QString &title,
                                                        const QString &cubiDomainId,
                                                        const QStringList &memberKids,
                                                        const QString &syncMode) {
    if (isPrivacyShieldBlockingEgress()) {
        m_errorText = tr("Blocked: Privacy Shield (local_only) is active.");
        emit statusChanged();
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("privacy_shield_egress_blocked")}};
    }
    const QString cleanTitle = title.trimmed();
    if (cleanTitle.isEmpty() || cleanTitle.size() > 200) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_title")}};
    }
    const QString cleanDomain = cubiDomainId.trimmed().isEmpty() ? QStringLiteral("dom_local_owner") : cubiDomainId.trimmed();
    if (!isSafeCliId(cleanDomain)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_domain_id")}};
    }
    QString normSync = syncMode.trimmed();
    if (normSync != QLatin1String("single_owner") && normSync != QLatin1String("collaborative_full"))
        normSync = QStringLiteral("collaborative_append");

    const QString rawUuid = QUuid::createUuid().toString(QUuid::Id128).left(16).toLower();
    const QString playlistId = QStringLiteral("lp_01jfx") + rawUuid;
    const QString ownerKid = (m_backend && !m_backend->enrolledDeviceId().trimmed().isEmpty())
                                 ? m_backend->enrolledDeviceId().trimmed()
                                 : QStringLiteral("dev_owner_local");

    OmarchyKit::Crypto::LinkedPlaylistV1 lp;
    lp.playlistId = playlistId;
    lp.title = cleanTitle;
    lp.cubiDomain = QStringLiteral("cubicube.com");
    lp.domainId = cleanDomain;
    lp.epoch = 1;
    lp.revision = 1;
    lp.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    lp.authorKid = ownerKid;
    lp.syncMode = normSync;

    OmarchyKit::Crypto::LinkedPlaylistMemberV1 owner;
    owner.kid = ownerKid;
    owner.role = QStringLiteral("owner");
    owner.label = QStringLiteral("local-machine");
    owner.xwingSpkKid = QStringLiteral("spk_") + ownerKid;
    owner.wrappedEpochDekB64 = generatePlaceholder1180WrappedB64();
    lp.members.append(owner);

    for (const QString &rawKid : memberKids) {
        const QString mk = rawKid.trimmed();
        if (mk.isEmpty() || mk == ownerKid)
            continue;
        if (!isSafeCliId(mk))
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_member_kid")}};
        OmarchyKit::Crypto::LinkedPlaylistMemberV1 peer;
        peer.kid = mk;
        peer.role = QStringLiteral("editor");
        peer.label = mk;
        peer.xwingSpkKid = QStringLiteral("spk_") + mk;
        peer.wrappedEpochDekB64 = generatePlaceholder1180WrappedB64();
        lp.members.append(peer);
    }

    QString saveErr;
    if (!saveManifestAtomic(lp, &saveErr)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), saveErr}};
    }
    const auto defSettings = OmarchyKit::Crypto::PlaylistSyncSettingsV1::defaultForPlaylist(playlistId);
    if (!saveSyncSettingsAtomic(defSettings, &saveErr)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), saveErr}};
    }

    reload();
    m_statusText = tr("Created linked playlist \"%1\" (default: Metadata Only)").arg(cleanTitle);
    m_errorText.clear();
    emit statusChanged();

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("playlistId"), playlistId},
        {QStringLiteral("syncPolicyMode"), QStringLiteral("metadata_only")},
        {QStringLiteral("deepLink"),
         QStringLiteral("omarchy-rocks://linked-playlist/%1?domain=%2").arg(playlistId, cleanDomain)},
    };
}

QVariantMap LinkedPlaylistManager::acceptLinkedPlaylist(const QString &playlistId,
                                                        const QString &manifestBundleId,
                                                        const QString &cubiDomainId,
                                                        const QString &grantUrl) {
    if (isPrivacyShieldBlockingEgress()) {
        m_errorText = tr("Blocked: Privacy Shield (local_only) is active.");
        emit statusChanged();
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("privacy_shield_egress_blocked")}};
    }
    const QString pid = playlistId.trimmed();
    const QString bid = manifestBundleId.trimmed();
    const QString did = cubiDomainId.trimmed();
    if (!isSafePlaylistId(pid) || !isSafeCliId(bid) || !isSafeCliId(did)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_playlist_accept_args")}};
    }
    if (!grantUrl.trimmed().isEmpty() && !isSafeCliUrl(grantUrl)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unsafe_grant_url")}};
    }

    // Persist default metadata_only settings immediately (0600) so privacy/bandwidth posture is locked before sync.
    QString err;
    const auto settings = m_syncSettings.contains(pid)
                              ? m_syncSettings.value(pid)
                              : OmarchyKit::Crypto::PlaylistSyncSettingsV1::defaultForPlaylist(pid);
    if (!saveSyncSettingsAtomic(settings, &err)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), err}};
    }

    // Create stub metadata-only entry if manifest does not exist locally yet
    if (!QFileInfo::exists(manifestPathFor(pid))) {
        OmarchyKit::Crypto::LinkedPlaylistV1 stub;
        stub.playlistId = pid;
        stub.title = pid;
        stub.cubiDomain = QStringLiteral("cubicube.com");
        stub.domainId = did;
        stub.epoch = 1;
        stub.revision = 1;
        stub.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        stub.authorKid = QStringLiteral("dev_remote_owner");
        stub.syncMode = QStringLiteral("collaborative_append");
        OmarchyKit::Crypto::LinkedPlaylistMemberV1 m;
        m.kid = QStringLiteral("dev_remote_owner");
        m.role = QStringLiteral("owner");
        m.label = did;
        m.xwingSpkKid = QStringLiteral("spk_remote");
        m.wrappedEpochDekB64 = generatePlaceholder1180WrappedB64();
        stub.members.append(m);
        (void)saveManifestAtomic(stub);
    }

    const QString cli = resolveVaultCliPath();
    if (!cli.isEmpty() && !grantUrl.trimmed().isEmpty() && m_backend && m_backend->enrolled() && m_backend->hasCreatorSession()) {
        QStringList args{
            QStringLiteral("playlist-accept"),
            QStringLiteral("--playlist-id"), pid,
            QStringLiteral("--manifest-bundle-id"), bid,
            QStringLiteral("--domain-id"), did,
            QStringLiteral("--grant-url"), grantUrl.trimmed(),
            QStringLiteral("--config-dir"), m_stateDir,
        };
        if (!m_privacyLockDir.isEmpty())
            args << QStringLiteral("--privacy-lock-dir") << m_privacyLockDir;
        auto *proc = new QProcess(this);
        m_activeProcesses.insert(pid, proc);
        emit transfersChanged();
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, pid, proc](int, QProcess::ExitStatus) {
                    m_activeProcesses.remove(pid);
                    proc->deleteLater();
                    reload();
                });
        proc->start(cli, args);
    } else {
        reload();
    }

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("playlistId"), pid},
        {QStringLiteral("manifestBundleId"), bid},
        {QStringLiteral("syncPolicyMode"), settings.mode},
    };
}

QVariantMap LinkedPlaylistManager::syncLinkedPlaylist(const QString &playlistId) {
    if (isPrivacyShieldBlockingEgress()) {
        abortAllForPrivacyShield();
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("privacy_shield_egress_blocked")}};
    }
    const QString pid = playlistId.trimmed();
    if (!isSafePlaylistId(pid)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_playlist_id")}};
    }
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const qint64 lastMs = m_lastPingSyncMs.value(pid, 0);
    if (nowMs - lastMs < 1500) {
        return {{QStringLiteral("ok"), true}, {QStringLiteral("coalesced"), true}, {QStringLiteral("playlistId"), pid}};
    }
    m_lastPingSyncMs.insert(pid, nowMs);

    refreshHydrationFromLocalVault();
    rebuildViewModel();
    emit playlistsChanged();
    return {{QStringLiteral("ok"), true}, {QStringLiteral("coalesced"), false}, {QStringLiteral("playlistId"), pid}};
}

QVariantMap LinkedPlaylistManager::revokeMember(const QString &playlistId, const QString &memberKid) {
    if (isPrivacyShieldBlockingEgress()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("privacy_shield_egress_blocked")}};
    }
    const QString pid = playlistId.trimmed();
    const QString kid = memberKid.trimmed();
    if (!isSafePlaylistId(pid) || !isSafeCliId(kid)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_arguments")}};
    }

    for (auto &lp : m_playlists) {
        if (lp.playlistId != pid)
            continue;
        QVector<OmarchyKit::Crypto::LinkedPlaylistMemberV1> nextMembers;
        bool removed = false;
        bool hasOwner = false;
        for (const auto &m : lp.members) {
            if (m.kid == kid) {
                removed = true;
                continue;
            }
            if (m.role == QLatin1String("owner"))
                hasOwner = true;
            nextMembers.append(m);
        }
        if (!removed)
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("member_not_found")}};
        if (!hasOwner)
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("cannot_revoke_last_owner")}};

        const QString parentDigest = lp.sha256Hex();
        lp.members = nextMembers;
        lp.epoch += 1;
        lp.revision += 1;
        lp.parentRevisionSha256 = parentDigest;
        lp.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        QString err;
        if (!saveManifestAtomic(lp, &err))
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), err}};
        rebuildViewModel();
        emit playlistsChanged();
        return {
            {QStringLiteral("ok"), true},
            {QStringLiteral("playlistId"), pid},
            {QStringLiteral("revokedKid"), kid},
            {QStringLiteral("epoch"), lp.epoch},
            {QStringLiteral("revision"), lp.revision},
        };
    }
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("playlist_not_found")}};
}

bool LinkedPlaylistManager::startSyncPullProcess(const QString &playlistId,
                                                 const OmarchyKit::Crypto::LinkedPlaylistItemV1 &item,
                                                 const QString &priority) {
    if (isPrivacyShieldBlockingEgress()) {
        abortAllForPrivacyShield();
        return false;
    }
    if (!item.sha256.has_value() || !item.vaultRef.has_value())
        return false;
    const QString sha = item.sha256->toLower();
    if (m_vault && m_vault->hasVideoSha256(sha))
        return true;

    auto &rt = m_transferStates[playlistId][sha];
    rt.totalChunks = item.vaultRef->totalChunks;
    rt.bytesTotal = item.vaultRef->totalCiphertextBytes;
    rt.priority = priority;
    rt.state = QStringLiteral("queued");
    rt.errorMessage.clear();

    const QString cli = resolveVaultCliPath();
    if (cli.isEmpty() || !m_vault) {
        rebuildViewModel();
        emit transfersChanged();
        emit playlistsChanged();
        return false;
    }

    QString domainId;
    for (const auto &lp : m_playlists) {
        if (lp.playlistId == playlistId) {
            domainId = lp.domainId;
            break;
        }
    }
    if (!isSafeCliId(domainId) || !isSafeCliId(item.vaultRef->bundleId))
        return false;

    const QString procKey = playlistId + QLatin1Char(':') + sha;
    if (m_activeProcesses.contains(procKey))
        return true;

    const auto settings = m_syncSettings.value(
        playlistId, OmarchyKit::Crypto::PlaylistSyncSettingsV1::defaultForPlaylist(playlistId));

    QStringList args{
        QStringLiteral("sync-pull"),
        QStringLiteral("--playlist-id"), playlistId,
        QStringLiteral("--domain-id"), domainId,
        QStringLiteral("--bundle-id"), item.vaultRef->bundleId,
        QStringLiteral("--sha256"), sha,
        QStringLiteral("--dest"), m_vault->vaultRootPath() + QStringLiteral("/incoming"),
        QStringLiteral("--config-dir"), m_stateDir,
        QStringLiteral("--parallel"), QString::number(settings.expandedRules.maxParallelChunks),
    };
    const QString cubiUrl = qEnvironmentVariable("OMARCHY_CUBI_URL").trimmed();
    if (!cubiUrl.isEmpty() && isSafeCliUrl(cubiUrl))
        args << QStringLiteral("--cubi-url") << cubiUrl;
    if (!m_privacyLockDir.isEmpty())
        args << QStringLiteral("--privacy-lock-dir") << m_privacyLockDir;

    rt.state = QStringLiteral("downloading");
    auto *proc = new QProcess(this);
    m_activeProcesses.insert(procKey, proc);

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc, playlistId, sha]() {
        const QList<QByteArray> lines = proc->readAllStandardOutput().split('\n');
        for (const QByteArray &raw : lines) {
            const QByteArray trimmed = raw.trimmed();
            if (trimmed.isEmpty())
                continue;
            const QJsonDocument doc = QJsonDocument::fromJson(trimmed);
            if (!doc.isObject())
                continue;
            const QJsonObject obj = doc.object();
            if (obj.value(QStringLiteral("schema")).toString() == QLatin1String("omarchy.transfer-progress/v1")) {
                const auto parsed = OmarchyKit::Crypto::TransferProgressV1::fromJson(obj);
                if (!parsed.has_value())
                    continue;
                m_playlistSpeedBps.insert(playlistId, parsed->speedBytesPerSec);
                for (const auto &pi : parsed->items) {
                    auto &entry = m_transferStates[playlistId][pi.sha256];
                    entry.state = pi.state;
                    entry.completedChunks = pi.completedChunks;
                    entry.totalChunks = pi.totalChunks;
                    entry.bytesDownloaded = pi.bytesDownloaded;
                    entry.bytesTotal = pi.bytesTotal;
                    entry.priority = pi.priority;
                    entry.errorMessage = pi.errorMessage.value_or(QString());
                }
            }
        }
        Q_UNUSED(sha);
        rebuildViewModel();
        emit transfersChanged();
        emit playlistsChanged();
    });

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc, procKey, playlistId, sha](int exitCode, QProcess::ExitStatus exitStatus) {
                const QString stderrText = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                m_activeProcesses.remove(procKey);
                proc->deleteLater();

                auto &entry = m_transferStates[playlistId][sha];
                if (isPrivacyShieldBlockingEgress()) {
                    entry.state = QStringLiteral("paused_privacy_shield");
                    entry.errorMessage = QStringLiteral("Paused by Privacy Shield (local_only)");
                } else if (exitStatus == QProcess::NormalExit && exitCode == 0) {
                    entry.state = QStringLiteral("local");
                    entry.completedChunks = entry.totalChunks;
                    entry.bytesDownloaded = entry.bytesTotal;
                    entry.errorMessage.clear();
                    if (m_vault)
                        m_vault->rescanProjects();
                } else if (entry.state != QLatin1String("paused")
                           && entry.state != QLatin1String("paused_privacy_shield")) {
                    entry.state = QStringLiteral("error");
                    entry.errorMessage = stderrText.isEmpty() ? QStringLiteral("Transfer failed") : stderrText.left(200);
                }
                rebuildViewModel();
                emit transfersChanged();
                emit playlistsChanged();
            });

    proc->start(cli, args);
    rebuildViewModel();
    emit transfersChanged();
    emit playlistsChanged();
    return true;
}

bool LinkedPlaylistManager::downloadAll(const QString &playlistId) {
    if (isPrivacyShieldBlockingEgress()) {
        abortAllForPrivacyShield();
        return false;
    }
    bool startedAny = false;
    for (const auto &lp : m_playlists) {
        if (lp.playlistId != playlistId)
            continue;
        for (const auto &item : lp.items) {
            if (item.kind != QLatin1String("vault_blob"))
                continue;
            if (startSyncPullProcess(playlistId, item, QStringLiteral("playlist_batch")))
                startedAny = true;
        }
        break;
    }
    return startedAny;
}

bool LinkedPlaylistManager::downloadItemNow(const QString &playlistId, const QString &itemId) {
    if (isPrivacyShieldBlockingEgress()) {
        abortAllForPrivacyShield();
        return false;
    }
    for (const auto &lp : m_playlists) {
        if (lp.playlistId != playlistId)
            continue;
        for (const auto &item : lp.items) {
            if (item.itemId == itemId && item.kind == QLatin1String("vault_blob"))
                return startSyncPullProcess(playlistId, item, QStringLiteral("interactive"));
        }
    }
    return false;
}

void LinkedPlaylistManager::pauseTransfers(const QString &playlistId) {
    const QString prefix = playlistId.isEmpty() ? QString() : (playlistId + QLatin1Char(':'));
    QStringList toKill;
    for (auto it = m_activeProcesses.cbegin(); it != m_activeProcesses.cend(); ++it) {
        if (playlistId.isEmpty() || it.key() == playlistId || it.key().startsWith(prefix))
            toKill.append(it.key());
    }
    for (const QString &k : toKill) {
        if (auto p = m_activeProcesses.take(k)) {
            p->disconnect(this);
            p->kill();
            p->deleteLater();
        }
    }
    for (auto plIt = m_transferStates.begin(); plIt != m_transferStates.end(); ++plIt) {
        if (!playlistId.isEmpty() && plIt.key() != playlistId)
            continue;
        for (auto itemIt = plIt.value().begin(); itemIt != plIt.value().end(); ++itemIt) {
            if (itemIt.value().state == QLatin1String("downloading")
                || itemIt.value().state == QLatin1String("queued")) {
                itemIt.value().state = QStringLiteral("paused");
            }
        }
    }
    rebuildViewModel();
    emit transfersChanged();
    emit playlistsChanged();
}

int LinkedPlaylistManager::freeLocalSpace(const QString &playlistId) {
    // Frees staging partial files for cloud items in this playlist ONLY.
    // NEVER deletes canonical files in ~/Media/omarchy-vault/.
    int cleared = 0;
    for (const auto &lp : m_playlists) {
        if (!playlistId.isEmpty() && lp.playlistId != playlistId)
            continue;
        for (const auto &item : lp.items) {
            if (!item.vaultRef.has_value())
                continue;
            const QString bid = item.vaultRef->bundleId;
            if (!isSafeCliId(bid))
                continue;
            const QString part = QDir(m_stagingDir).filePath(bid + QStringLiteral(".part"));
            const QString st = QDir(m_stagingDir).filePath(bid + QStringLiteral(".state.json"));
            if (QFile::remove(part))
                ++cleared;
            if (QFile::remove(st))
                ++cleared;
        }
    }
    rebuildViewModel();
    emit transfersChanged();
    emit playlistsChanged();
    return cleared;
}

bool LinkedPlaylistManager::updateSyncSettings(const QString &playlistId, const QVariantMap &patch) {
    if (!isSafePlaylistId(playlistId))
        return false;
    auto current = m_syncSettings.contains(playlistId)
                       ? m_syncSettings.value(playlistId)
                       : OmarchyKit::Crypto::PlaylistSyncSettingsV1::defaultForPlaylist(playlistId);

    if (patch.contains(QStringLiteral("mode")))
        current.mode = patch.value(QStringLiteral("mode")).toString().trimmed();
    if (patch.contains(QStringLiteral("bandwidthProfile")))
        current.expandedRules.bandwidthProfile = patch.value(QStringLiteral("bandwidthProfile")).toString().trimmed();
    if (patch.contains(QStringLiteral("customMaxMbps"))) {
        const double mbps = patch.value(QStringLiteral("customMaxMbps")).toDouble();
        if (current.expandedRules.bandwidthProfile == QLatin1String("custom_mbps") && mbps > 0.0)
            current.expandedRules.customMaxMbps = mbps;
        else
            current.expandedRules.customMaxMbps.reset();
    } else if (current.expandedRules.bandwidthProfile != QLatin1String("custom_mbps")) {
        current.expandedRules.customMaxMbps.reset();
    }
    if (patch.contains(QStringLiteral("maxParallelChunks"))) {
        bool okInt = false;
        const int n = patch.value(QStringLiteral("maxParallelChunks")).toInt(&okInt);
        if (okInt)
            current.expandedRules.maxParallelChunks = qBound(1, n, 12);
    }
    if (patch.contains(QStringLiteral("latestTakeOnly")))
        current.expandedRules.autoSyncFilters.latestTakeOnly = patch.value(QStringLiteral("latestTakeOnly")).toBool();
    if (patch.contains(QStringLiteral("meteredNetwork")))
        current.expandedRules.meteredNetwork = patch.value(QStringLiteral("meteredNetwork")).toString().trimmed();
    if (patch.contains(QStringLiteral("cacheBudgetBytes"))) {
        const qint64 b = patch.value(QStringLiteral("cacheBudgetBytes")).toLongLong();
        if (b >= 1024LL * 1024LL)
            current.expandedRules.cacheBudgetBytes = b;
        else
            current.expandedRules.cacheBudgetBytes.reset();
    }
    if (patch.contains(QStringLiteral("retentionTtlDays"))) {
        const int d = patch.value(QStringLiteral("retentionTtlDays")).toInt();
        if (d >= 1 && d <= 3650)
            current.expandedRules.retentionTtlDays = d;
        else
            current.expandedRules.retentionTtlDays.reset();
    }

    QString err;
    if (!saveSyncSettingsAtomic(current, &err)) {
        m_errorText = err;
        emit statusChanged();
        return false;
    }
    m_syncSettings.insert(playlistId, current);
    rebuildViewModel();
    emit playlistsChanged();
    return true;
}

void LinkedPlaylistManager::toggleExpanded(const QString &playlistId) {
    if (m_expandedPlaylists.contains(playlistId))
        m_expandedPlaylists.remove(playlistId);
    else
        m_expandedPlaylists.insert(playlistId);
    rebuildViewModel();
    emit playlistsChanged();
}

bool LinkedPlaylistManager::isExpanded(const QString &playlistId) const {
    return m_expandedPlaylists.contains(playlistId);
}

void LinkedPlaylistManager::toggleSyncSettingsExpanded(const QString &playlistId) {
    if (m_expandedSyncSettings.contains(playlistId))
        m_expandedSyncSettings.remove(playlistId);
    else
        m_expandedSyncSettings.insert(playlistId);
    rebuildViewModel();
    emit playlistsChanged();
}

bool LinkedPlaylistManager::isSyncSettingsExpanded(const QString &playlistId) const {
    return m_expandedSyncSettings.contains(playlistId);
}

QJsonObject LinkedPlaylistManager::transferProgressSnapshot(const QString &playlistId) const {
    const QString pid = playlistId.trimmed();
    if (!pid.isEmpty()) {
        for (const auto &lp : m_playlists) {
            if (lp.playlistId == pid) {
                const auto prog = buildProgressForPlaylist(lp);
                QString verr;
                const auto validated = OmarchyKit::Crypto::TransferProgressV1::fromJson(prog.toJson(), &verr);
                return QJsonObject{
                    {QStringLiteral("ok"), validated.has_value()},
                    {QStringLiteral("playlistId"), pid},
                    {QStringLiteral("progress"), validated.has_value() ? validated->toJson() : prog.toJson()},
                };
            }
        }
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("playlist_not_found")}};
    }

    QJsonArray arr;
    for (const auto &lp : m_playlists) {
        const auto prog = buildProgressForPlaylist(lp);
        arr.append(prog.toJson());
    }
    return QJsonObject{
        {QStringLiteral("ok"), true},
        {QStringLiteral("activeTransfersCount"), activeTransfersCount()},
        {QStringLiteral("privacyShieldPaused"), isPrivacyShieldBlockingEgress()},
        {QStringLiteral("playlists"), arr},
    };
}

QJsonObject LinkedPlaylistManager::playlistStatusForMcp(const QString &playlistId) const {
    const QString pid = playlistId.trimmed();
    QJsonArray list;
    for (const auto &lp : m_playlists) {
        if (!pid.isEmpty() && lp.playlistId != pid)
            continue;
        const auto settings = m_syncSettings.value(
            lp.playlistId, OmarchyKit::Crypto::PlaylistSyncSettingsV1::defaultForPlaylist(lp.playlistId));
        const auto prog = buildProgressForPlaylist(lp);
        list.append(QJsonObject{
            {QStringLiteral("playlistId"), lp.playlistId},
            {QStringLiteral("title"), lp.title},
            {QStringLiteral("epoch"), lp.epoch},
            {QStringLiteral("revision"), lp.revision},
            {QStringLiteral("syncMode"), lp.syncMode},
            {QStringLiteral("syncSettings"), settings.toJson()},
            {QStringLiteral("progress"), prog.toJson()},
        });
    }
    if (!pid.isEmpty() && list.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("playlist_not_found")}};
    }
    return QJsonObject{
        {QStringLiteral("ok"), true},
        {QStringLiteral("count"), static_cast<int>(list.size())},
        {QStringLiteral("playlists"), list},
    };
}
