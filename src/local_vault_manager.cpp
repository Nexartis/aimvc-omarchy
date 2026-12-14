#include "local_vault_manager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include "backend.h"
#include "connectors/content_connector.h"
#include "omarchy_kit/agent_mesh/privacy_shield_lock.hpp"

namespace {

constexpr auto kVaultPlaylistId = "smart-local-omarchy-vault";

bool isSafeCliScalar(const QString &value, int maxLen = 160) {
    const QString s = value.trimmed();
    if (s.isEmpty() || s.size() > maxLen || s.startsWith(QLatin1Char('-')))
        return false;
    for (const QChar c : s) {
        if (c.unicode() < 0x20 || c.unicode() == 0x7f)
            return false;
    }
    return true;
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
    if (!isSafeCliScalar(value, 2048))
        return false;
    const QUrl url(value.trimmed());
    if (!url.isValid() || !url.userInfo().isEmpty() || url.hasFragment())
        return false;
    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("https"))
        return !url.host().isEmpty();
    if (scheme == QLatin1String("http")) {
        const QString h = url.host().toLower();
        return h == QLatin1String("127.0.0.1") || h == QLatin1String("localhost") || h == QLatin1String("::1");
    }
    return false;
}

QString formatDurationShort(double sec) {
    const int total = qMax(0, qRound(sec));
    const int m = total / 60;
    const int s = total % 60;
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

QString formatSizeMb(qint64 bytes) {
    if (bytes <= 0)
        return QString();
    const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
    return QStringLiteral("%1 MB").arg(mb, 0, 'f', mb >= 10.0 ? 1 : 2);
}

QString resolvePlayableVaultPath(const QJsonObject &obj) {
    const QString vp = obj.value(QStringLiteral("vaultPath")).toString().trimmed();
    if (!vp.isEmpty() && QFileInfo::exists(vp))
        return vp;
    return obj.value(QStringLiteral("filePath")).toString().trimmed();
}

class VaultRegistryLock {
public:
    explicit VaultRegistryLock(const QString &vaultRoot) {
        QDir().mkpath(vaultRoot);
        const QByteArray lockPath = QFile::encodeName(vaultRoot + QStringLiteral("/.vault-registry.lock"));
        m_fd = ::open(lockPath.constData(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
        if (m_fd >= 0) {
            while (::flock(m_fd, LOCK_EX) < 0 && errno == EINTR) {
            }
        }
    }

    ~VaultRegistryLock() {
        if (m_fd >= 0) {
            ::flock(m_fd, LOCK_UN);
            ::close(m_fd);
            m_fd = -1;
        }
    }

    VaultRegistryLock(const VaultRegistryLock &) = delete;
    VaultRegistryLock &operator=(const VaultRegistryLock &) = delete;

private:
    int m_fd = -1;
};

QString formatLufsLabel(const QJsonObject &obj) {
    const QJsonValue v = obj.value(QStringLiteral("integratedLufs"));
    if (!v.isDouble())
        return QString();
    const double lufs = v.toDouble();
    if (!std::isfinite(lufs))
        return QString();
    return QStringLiteral("%1 LUFS").arg(lufs, 0, 'f', 1);
}

QString formatBpmKeyLabel(const QJsonObject &obj) {
    const QJsonValue v = obj.value(QStringLiteral("bpm"));
    const QString key = obj.value(QStringLiteral("musicalKey")).toString().trimmed();
    QStringList parts;
    if (v.isDouble()) {
        const double bpm = v.toDouble();
        if (std::isfinite(bpm) && bpm > 0.0)
            parts.append(QStringLiteral("%1 BPM").arg(qRound(bpm)));
    }
    if (!key.isEmpty())
        parts.append(key);
    return parts.join(QStringLiteral(" · "));
}

} // namespace

LocalVaultManager::LocalVaultManager(Backend *backend, QObject *parent)
    : QObject(parent), m_backend(backend) {
    const QString envRoot = qEnvironmentVariable("OMARCHY_VAULT_ROOT").trimmed();
    m_vaultRoot = envRoot.isEmpty() ? (QDir::homePath() + QStringLiteral("/Media/omarchy-vault")) : envRoot;
    m_registryPath = m_vaultRoot + QStringLiteral("/vault-registry.json");

    m_reloadDebounce.setSingleShot(true);
    m_reloadDebounce.setInterval(200);
    connect(&m_reloadDebounce, &QTimer::timeout, this, &LocalVaultManager::reloadRegistry);

    setupWatcher();
    setupPrivacyShieldWatcher();
    reloadRegistry();
}

void LocalVaultManager::setupWatcher() {
    QDir().mkpath(m_vaultRoot);
    if (!m_watcher.directories().contains(m_vaultRoot))
        m_watcher.addPath(m_vaultRoot);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &) {
        m_reloadDebounce.start();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &) {
        m_reloadDebounce.start();
    });
}

void LocalVaultManager::setFilterMode(const QString &mode) {
    const QString norm = mode.trimmed().toLower();
    QString next = QStringLiteral("all");
    if (norm == QStringLiteral("not_uploaded") || norm == QStringLiteral("uploaded"))
        next = norm;
    if (m_filterMode == next)
        return;
    m_filterMode = next;
    rebuildFiltered();
    emit filterChanged();
    emit vaultChanged();
}

void LocalVaultManager::setSearchQuery(const QString &query) {
    if (m_searchQuery == query)
        return;
    m_searchQuery = query;
    rebuildFiltered();
    emit filterChanged();
    emit vaultChanged();
}

void LocalVaultManager::setGroupTakes(bool enabled) {
    if (m_groupTakes == enabled)
        return;
    m_groupTakes = enabled;
    rebuildFiltered();
    emit filterChanged();
    emit vaultChanged();
}

void LocalVaultManager::toggleTakeGroupExpanded(const QString &takeGroupKey) {
    const QString clean = takeGroupKey.trimmed();
    if (clean.isEmpty())
        return;
    if (m_expandedTakeGroups.contains(clean))
        m_expandedTakeGroups.remove(clean);
    else
        m_expandedTakeGroups.insert(clean);
    rebuildFiltered();
    emit vaultChanged();
}

bool LocalVaultManager::isTakeGroupExpanded(const QString &takeGroupKey) const {
    return m_expandedTakeGroups.contains(takeGroupKey.trimmed());
}

void LocalVaultManager::reloadRegistry() {
    QFile f(m_registryPath);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        m_allVideos = QJsonArray();
        m_totalCount = 0;
        m_uploadedCount = 0;
        m_notUploadedCount = 0;
        m_lastSyncedAt.clear();
        rebuildFiltered();
        emit vaultChanged();
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return;

    m_registryDoc = doc.object();
    m_allVideos = m_registryDoc.value(QStringLiteral("videos")).toArray();
    m_lastSyncedAt = m_registryDoc.value(QStringLiteral("updatedAt")).toString();

    int uploaded = 0;
    for (const QJsonValue &v : m_allVideos) {
        if (v.toObject().value(QStringLiteral("ocmeStatus")).toString() == QStringLiteral("uploaded"))
            ++uploaded;
    }
    m_totalCount = static_cast<int>(m_allVideos.size());
    m_uploadedCount = uploaded;
    m_notUploadedCount = qMax(0, m_totalCount - uploaded);

    rebuildFiltered();
    emit vaultChanged();
}

void LocalVaultManager::rebuildFiltered() {
    QVector<QVariantMap> rawRows;
    const QString q = m_searchQuery.trimmed().toLower();

    for (const QJsonValue &val : m_allVideos) {
        const QJsonObject obj = val.toObject();
        const QString status = obj.value(QStringLiteral("ocmeStatus")).toString(QStringLiteral("not_uploaded"));
        if (m_filterMode == QStringLiteral("uploaded") && status != QStringLiteral("uploaded"))
            continue;
        if (m_filterMode == QStringLiteral("not_uploaded") && status == QStringLiteral("uploaded"))
            continue;

        const QString title = obj.value(QStringLiteral("title")).toString();
        const QString project = obj.value(QStringLiteral("project")).toString();
        const QString projectSlug = obj.value(QStringLiteral("projectSlug")).toString();
        const QString worldId = obj.value(QStringLiteral("worldId")).toString();
        const QString filePath = obj.value(QStringLiteral("filePath")).toString();
        const QString vaultPath = resolvePlayableVaultPath(obj);
        const QString contentDid = obj.value(QStringLiteral("ocmeContentDid")).toString();
        const QString studioApp = obj.value(QStringLiteral("studioApp")).toString();
        const QString takeGroupId = obj.value(QStringLiteral("takeGroupId")).toString().trimmed();
        const QString triageState = obj.value(QStringLiteral("triageState")).toString();

        if (!q.isEmpty()) {
            const QString hay = (title + QLatin1Char(' ') + project + QLatin1Char(' ') + projectSlug + QLatin1Char(' ')
                                 + worldId + QLatin1Char(' ') + filePath + QLatin1Char(' ') + contentDid
                                 + QLatin1Char(' ') + studioApp + QLatin1Char(' ') + takeGroupId
                                 + QLatin1Char(' ') + triageState)
                                    .toLower();
            if (!hay.contains(q))
                continue;
        }

        const QString thumbPath = obj.value(QStringLiteral("thumbnailPath")).toString();
        const QString thumbUrl = (!thumbPath.isEmpty() && QFileInfo::exists(thumbPath))
                                     ? QUrl::fromLocalFile(thumbPath).toString()
                                     : QString();
        const double dur = obj.value(QStringLiteral("durationSec")).toDouble(0.0);
        const int w = obj.value(QStringLiteral("width")).toInt(0);
        const int h = obj.value(QStringLiteral("height")).toInt(0);
        const qint64 sz = static_cast<qint64>(obj.value(QStringLiteral("sizeBytes")).toDouble(0.0));
        const int takeNumber = obj.value(QStringLiteral("takeNumber")).toInt(0);
        const qint64 mtimeEpoch = static_cast<qint64>(obj.value(QStringLiteral("mtimeEpoch")).toDouble(0.0));
        const QString effectiveProj = projectSlug.isEmpty() ? project : projectSlug;
        const QString groupKey = takeGroupId.isEmpty() ? QString() : (effectiveProj + QStringLiteral("::") + takeGroupId);

        QVariantMap row;
        row.insert(QStringLiteral("id"), obj.value(QStringLiteral("id")).toString());
        row.insert(QStringLiteral("sha256"), obj.value(QStringLiteral("sha256")).toString());
        row.insert(QStringLiteral("title"), title);
        row.insert(QStringLiteral("project"), project);
        row.insert(QStringLiteral("projectSlug"), effectiveProj);
        row.insert(QStringLiteral("worldId"), worldId);
        row.insert(QStringLiteral("filePath"), filePath);
        row.insert(QStringLiteral("vaultPath"), vaultPath);
        row.insert(QStringLiteral("thumbnailUrl"), thumbUrl);
        row.insert(QStringLiteral("durationSec"), dur);
        row.insert(QStringLiteral("durationLabel"), formatDurationShort(dur));
        row.insert(QStringLiteral("resolutionLabel"), (w > 0 && h > 0) ? QStringLiteral("%1p").arg(h) : QString());
        row.insert(QStringLiteral("sizeLabel"), formatSizeMb(sz));
        row.insert(QStringLiteral("ocmeStatus"), status);
        row.insert(QStringLiteral("isUploaded"), status == QStringLiteral("uploaded"));
        row.insert(QStringLiteral("ocmeContentDid"), contentDid);
        row.insert(QStringLiteral("uploadedAt"), obj.value(QStringLiteral("uploadedAt")).toString());
        row.insert(QStringLiteral("hasAudio"), obj.value(QStringLiteral("hasAudio")).toBool(true));
        row.insert(QStringLiteral("sidecarVerified"), obj.value(QStringLiteral("sidecarVerified")).toBool(false));
        row.insert(QStringLiteral("studioApp"), studioApp);
        row.insert(QStringLiteral("takeGroupId"), takeGroupId);
        row.insert(QStringLiteral("takeNumber"), takeNumber);
        row.insert(QStringLiteral("mtimeEpoch"), mtimeEpoch);
        row.insert(QStringLiteral("c2paPresent"), obj.value(QStringLiteral("c2paPresent")).toBool(false));
        row.insert(QStringLiteral("lufsLabel"), formatLufsLabel(obj));
        row.insert(QStringLiteral("bpmKeyLabel"), formatBpmKeyLabel(obj));
        row.insert(QStringLiteral("triageState"), triageState);
        row.insert(QStringLiteral("takeGroupKey"), groupKey);
        row.insert(QStringLiteral("takeCount"), 1);
        row.insert(QStringLiteral("isTakeGroupExpanded"), false);
        row.insert(QStringLiteral("isTakeChild"), false);
        rawRows.append(row);
    }

    QVariantList out;
    if (!m_groupTakes) {
        for (const QVariantMap &row : rawRows)
            out.append(row);
        m_filteredVideos = out;
        return;
    }

    QHash<QString, QVector<int>> groups;
    for (int i = 0; i < rawRows.size(); ++i) {
        const QString key = rawRows.at(i).value(QStringLiteral("takeGroupKey")).toString();
        if (!key.isEmpty())
            groups[key].append(i);
    }

    QSet<int> handled;
    for (int i = 0; i < rawRows.size(); ++i) {
        if (handled.contains(i))
            continue;
        const QString key = rawRows.at(i).value(QStringLiteral("takeGroupKey")).toString();
        const QVector<int> groupIndices = key.isEmpty() ? QVector<int>{} : groups.value(key);
        if (groupIndices.size() <= 1) {
            out.append(rawRows.at(i));
            continue;
        }

        QVector<int> sorted = groupIndices;
        std::stable_sort(sorted.begin(), sorted.end(), [&rawRows](int a, int b) {
            const int ta = rawRows.at(a).value(QStringLiteral("takeNumber")).toInt();
            const int tb = rawRows.at(b).value(QStringLiteral("takeNumber")).toInt();
            if (ta != tb)
                return ta > tb;
            const qint64 ma = rawRows.at(a).value(QStringLiteral("mtimeEpoch")).toLongLong();
            const qint64 mb = rawRows.at(b).value(QStringLiteral("mtimeEpoch")).toLongLong();
            return ma > mb;
        });

        const bool expanded = m_expandedTakeGroups.contains(key);
        const int headIdx = sorted.first();
        QVariantMap head = rawRows.at(headIdx);
        head.insert(QStringLiteral("takeCount"), static_cast<int>(sorted.size()));
        head.insert(QStringLiteral("isTakeGroupExpanded"), expanded);
        head.insert(QStringLiteral("isTakeChild"), false);
        out.append(head);
        handled.insert(headIdx);

        for (int k = 1; k < sorted.size(); ++k) {
            const int childIdx = sorted.at(k);
            handled.insert(childIdx);
            if (expanded) {
                QVariantMap child = rawRows.at(childIdx);
                child.insert(QStringLiteral("takeCount"), static_cast<int>(sorted.size()));
                child.insert(QStringLiteral("isTakeGroupExpanded"), true);
                child.insert(QStringLiteral("isTakeChild"), true);
                out.append(child);
            }
        }
    }

    m_filteredVideos = out;
}

QString LocalVaultManager::resolveSyncToolPath() const {
    const QString appDirCandidate = QCoreApplication::applicationDirPath() + QStringLiteral("/omarchy-vault-sync");
    if (QFileInfo::exists(appDirCandidate))
        return appDirCandidate;
    const QString pathExe = QStandardPaths::findExecutable(QStringLiteral("omarchy-vault-sync"));
    if (!pathExe.isEmpty())
        return pathExe;
    const QStringList candidates = {
        QDir::homePath() + QStringLiteral("/.local/bin/omarchy-vault-sync"),
        QDir::homePath() + QStringLiteral("/Work/mvc-omarchy-tv/aimvc-omarchy/scripts/omarchy-vault-sync.py"),
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c))
            return c;
    }
    return QString();
}

void LocalVaultManager::rescanProjects() {
    if (m_rescanning)
        return;

    const QString tool = resolveSyncToolPath();
    if (tool.isEmpty()) {
        reloadRegistry();
        if (m_backend)
            m_backend->showToast(tr("Reloaded local Vault (%1 videos)").arg(m_totalCount));
        return;
    }

    m_rescanning = true;
    emit rescanningChanged();

    auto *proc = new QProcess(this);
    m_syncProcess = proc;
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int exitCode, QProcess::ExitStatus) {
                proc->deleteLater();
                m_rescanning = false;
                emit rescanningChanged();
                reloadRegistry();
                if (m_backend) {
                    if (exitCode == 0) {
                        m_backend->showToast(
                            tr("Vault synced · %1 videos (%2 pending OCME)").arg(m_totalCount).arg(m_notUploadedCount),
                            QStringLiteral("success"));
                    } else {
                        m_backend->showToast(tr("Vault rescan finished with warnings"), QStringLiteral("warning"));
                    }
                }
            });
    proc->start(QStringLiteral("python3"), {tool});
}

void LocalVaultManager::syncVaultSmartPlaylist() {
    if (!m_backend || m_allVideos.isEmpty())
        return;

    SmartChannel sc;
    sc.id = QString::fromLatin1(kVaultPlaylistId);
    sc.title = QStringLiteral("Omarchy Video Vault · Local Masters");
    sc.subtitle = QStringLiteral("%1 videos · %2 pending OCME").arg(m_totalCount).arg(m_notUploadedCount);
    sc.description = QStringLiteral("Consolidated local videos across all projects with OCME upload tracking.");
    sc.genre = QStringLiteral("Local Vault");
    sc.mood = QStringLiteral("Studio");
    sc.folder = QStringLiteral("Local Studio");
    sc.tags = {QStringLiteral("local"), QStringLiteral("vault"), QStringLiteral("ocme")};
    sc.playMode = QStringLiteral("sequential");
    sc.connectors = {QStringLiteral("local")};
    sc.featured = true;
    sc.featuredRank = 1;

    for (const QJsonValue &val : m_allVideos) {
        const QJsonObject obj = val.toObject();
        const QString playPath = resolvePlayableVaultPath(obj);
        if (playPath.isEmpty() || !QFileInfo::exists(playPath))
            continue;

        MediaItem item;
        item.id = obj.value(QStringLiteral("id")).toString();
        item.connector = QStringLiteral("local");
        item.title = obj.value(QStringLiteral("title")).toString();
        const QString proj = obj.value(QStringLiteral("project")).toString();
        const bool uploaded = obj.value(QStringLiteral("ocmeStatus")).toString() == QStringLiteral("uploaded");
        item.creator = proj + (uploaded ? QStringLiteral(" · ON OCME ✓") : QStringLiteral(" · NOT ON OCME"));
        item.durationSec = qRound(obj.value(QStringLiteral("durationSec")).toDouble(0.0));
        const QString thumbPath = obj.value(QStringLiteral("thumbnailPath")).toString();
        if (!thumbPath.isEmpty() && QFileInfo::exists(thumbPath))
            item.thumbnailUrl = QUrl::fromLocalFile(thumbPath).toString();
        item.sourceUri = QUrl::fromLocalFile(playPath).toString();
        item.playableUrl = item.sourceUri;
        item.channelRef = proj;
        item.live = false;
        sc.items.append(item);
    }

    if (!sc.items.isEmpty())
        m_backend->saveSmartChannel(sc);
}

bool LocalVaultManager::playVideo(const QString &vaultOrFilePath) {
    if (!m_backend)
        return false;

    const QString target = vaultOrFilePath.trimmed();
    if (target.isEmpty())
        return false;

    // Ensure local media connector is enabled so Vault files play immediately.
    if (m_backend->connectors() && !m_backend->connectors()->localMediaEnabled())
        m_backend->connectors()->setLocalMediaEnabled(true);

    syncVaultSmartPlaylist();

    int matchIdx = -1;
    int compactedIdx = 0;
    QString matchedVaultPath;
    for (int i = 0; i < m_allVideos.size(); ++i) {
        const QJsonObject obj = m_allVideos.at(i).toObject();
        const QString vp = resolvePlayableVaultPath(obj);
        if (vp.isEmpty() || !QFileInfo::exists(vp))
            continue;
        const QString fp = obj.value(QStringLiteral("filePath")).toString();
        if (vp == target || fp == target || obj.value(QStringLiteral("id")).toString() == target) {
            matchIdx = compactedIdx;
            matchedVaultPath = vp;
            break;
        }
        ++compactedIdx;
    }

    if (matchIdx < 0)
        return false;

    m_activeVaultPath = matchedVaultPath;
    emit activeVideoChanged();

    const bool ok = m_backend->playSmartChannelTrack(QString::fromLatin1(kVaultPlaylistId), matchIdx, false);
    if (ok)
        emit playbackStarted(matchedVaultPath);
    return ok;
}

bool LocalVaultManager::playLatest() {
    if (m_allVideos.isEmpty())
        reloadRegistry();
    if (m_allVideos.isEmpty())
        return false;
    const QString firstPath = resolvePlayableVaultPath(m_allVideos.first().toObject());
    return playVideo(firstPath);
}

bool LocalVaultManager::writeRegistryAtomic() {
    VaultRegistryLock lock(m_vaultRoot);
    return writeRegistryAtomicLocked();
}

bool LocalVaultManager::writeRegistryAtomicLocked() {
    int uploaded = 0;
    int queued = 0;
    for (const QJsonValue &v : m_allVideos) {
        const QString s = v.toObject().value(QStringLiteral("ocmeStatus")).toString();
        if (s == QStringLiteral("uploaded"))
            ++uploaded;
        else if (s == QStringLiteral("queued"))
            ++queued;
    }

    m_registryDoc.insert(QStringLiteral("schema"), QStringLiteral("omarchy.local-video-vault/v1"));
    m_registryDoc.insert(QStringLiteral("updatedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    m_registryDoc.insert(QStringLiteral("vaultRoot"), m_vaultRoot);
    m_registryDoc.insert(QStringLiteral("totalVideos"), static_cast<int>(m_allVideos.size()));
    m_registryDoc.insert(QStringLiteral("uploadedCount"), uploaded);
    m_registryDoc.insert(QStringLiteral("queuedCount"), queued);
    m_registryDoc.insert(QStringLiteral("notUploadedCount"), qMax(0, static_cast<int>(m_allVideos.size()) - uploaded));
    m_registryDoc.insert(QStringLiteral("videos"), m_allVideos);

    QDir().mkpath(m_vaultRoot);
    QSaveFile save(m_registryPath);
    if (!save.open(QIODevice::WriteOnly))
        return false;
    save.write(QJsonDocument(m_registryDoc).toJson(QJsonDocument::Indented));
    if (!save.commit())
        return false;

    m_totalCount = static_cast<int>(m_allVideos.size());
    m_uploadedCount = uploaded;
    m_notUploadedCount = qMax(0, m_totalCount - uploaded);
    m_lastSyncedAt = m_registryDoc.value(QStringLiteral("updatedAt")).toString();
    rebuildFiltered();
    emit vaultChanged();
    return true;
}

bool LocalVaultManager::toggleOcmeStatus(const QString &sha256) {
    const QString key = sha256.trimmed().toLower();
    for (int i = 0; i < m_allVideos.size(); ++i) {
        const QJsonObject obj = m_allVideos.at(i).toObject();
        if (obj.value(QStringLiteral("sha256")).toString().toLower() == key) {
            const bool isUp = obj.value(QStringLiteral("ocmeStatus")).toString() == QStringLiteral("uploaded");
            return setOcmeStatus(key, isUp ? QStringLiteral("not_uploaded") : QStringLiteral("uploaded"));
        }
    }
    return false;
}

bool LocalVaultManager::setOcmeStatus(const QString &sha256, const QString &status,
                                      const QString &contentDid, const QString &mediaDid,
                                      const QString &splitSheetDid, const QStringList &channels) {
    const QString key = sha256.trimmed().toLower();
    if (key.isEmpty())
        return false;
    QString norm = status.trimmed().toLower();
    if (norm != QStringLiteral("uploaded") && norm != QStringLiteral("queued"))
        norm = QStringLiteral("not_uploaded");

    bool modified = false;
    {
        VaultRegistryLock lock(m_vaultRoot);

        // Re-read fresh registry on disk under the lock so concurrent omarchy-vault-sync
        // additions are preserved across OCME status updates.
        QFile diskFile(m_registryPath);
        if (diskFile.exists() && diskFile.open(QIODevice::ReadOnly)) {
            const QJsonDocument diskDoc = QJsonDocument::fromJson(diskFile.readAll());
            if (diskDoc.isObject() && diskDoc.object().value(QStringLiteral("videos")).isArray()) {
                m_registryDoc = diskDoc.object();
                m_allVideos = m_registryDoc.value(QStringLiteral("videos")).toArray();
            }
        }

        for (int i = 0; i < m_allVideos.size(); ++i) {
            QJsonObject obj = m_allVideos.at(i).toObject();
            if (obj.value(QStringLiteral("sha256")).toString().toLower() != key)
                continue;
            obj.insert(QStringLiteral("ocmeStatus"), norm);
            if (norm == QStringLiteral("uploaded")) {
                if (!contentDid.isEmpty())
                    obj.insert(QStringLiteral("ocmeContentDid"), contentDid);
                if (!mediaDid.isEmpty())
                    obj.insert(QStringLiteral("ocmeMediaDid"), mediaDid);
                if (!splitSheetDid.isEmpty())
                    obj.insert(QStringLiteral("ocmeSplitSheetDid"), splitSheetDid);
                if (!channels.isEmpty()) {
                    QJsonArray chArr;
                    for (const QString &ch : channels)
                        chArr.append(ch);
                    obj.insert(QStringLiteral("ocmeChannels"), chArr);
                }
                if (obj.value(QStringLiteral("uploadedAt")).toString().isEmpty())
                    obj.insert(QStringLiteral("uploadedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
            } else {
                obj.insert(QStringLiteral("uploadedAt"), QString());
            }
            m_allVideos.replace(i, obj);
            modified = true;
            break;
        }

        if (!modified)
            return false;

        const bool ok = writeRegistryAtomicLocked();
        if (!ok)
            return false;
    }

    if (m_backend) {
        m_backend->showToast(
            norm == QStringLiteral("uploaded")
                ? tr("Marked uploaded to OCME (%1 remaining)").arg(m_notUploadedCount)
                : tr("Marked pending OCME upload (%1 remaining)").arg(m_notUploadedCount),
            norm == QStringLiteral("uploaded") ? QStringLiteral("success") : QStringLiteral("info"));
    }
    return true;
}

void LocalVaultManager::recordOcmeUploadByFileOrHash(const QString &sha256, const QString &filePath,
                                                     const QString &contentDid, const QString &mediaDid,
                                                     const QString &splitSheetDid, const QStringList &channels) {
    const QString key = sha256.trimmed().toLower();
    const QString canonTarget = filePath.isEmpty() ? QString() : QFileInfo(filePath).canonicalFilePath();

    for (int i = 0; i < m_allVideos.size(); ++i) {
        const QJsonObject obj = m_allVideos.at(i).toObject();
        const QString itemSha = obj.value(QStringLiteral("sha256")).toString().toLower();
        const QString itemPath = obj.value(QStringLiteral("filePath")).toString();
        const QString itemVault = resolvePlayableVaultPath(obj);
        if ((!key.isEmpty() && itemSha == key)
            || (!canonTarget.isEmpty()
                && (QFileInfo(itemPath).canonicalFilePath() == canonTarget
                    || QFileInfo(itemVault).canonicalFilePath() == canonTarget))) {
            setOcmeStatus(itemSha, QStringLiteral("uploaded"), contentDid, mediaDid, splitSheetDid, channels);
            return;
        }
    }
}

void LocalVaultManager::setPrivacyLockDir(const QString &lockDir) {
    m_privacyLockDir = lockDir.trimmed();
    setupPrivacyShieldWatcher();
}

void LocalVaultManager::setupPrivacyShieldWatcher() {
    if (!m_shieldWatcher.directories().isEmpty())
        m_shieldWatcher.removePaths(m_shieldWatcher.directories());
    const QString lockDir = m_privacyLockDir.isEmpty()
        ? OmarchyKit::AgentMesh::PrivacyShieldLock::defaultLockDir()
        : m_privacyLockDir;
    if (QFileInfo::exists(lockDir))
        m_shieldWatcher.addPath(lockDir);
    disconnect(&m_shieldWatcher, nullptr, this, nullptr);
    connect(&m_shieldWatcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
        if (m_shareVaultBusy && isPrivacyShieldBlockingEgress())
            abortShareVaultTransfer();
    });
}

bool LocalVaultManager::isPrivacyShieldBlockingEgress() const {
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

void LocalVaultManager::toggleSelect(const QString &vaultPath) {
    const QString clean = vaultPath.trimmed();
    if (clean.isEmpty() || clean.startsWith(QLatin1Char('-')))
        return;

    // Confine selectable items strictly to non-symlink regular files inside m_vaultRoot
    // that are present in the registered local Vault catalog.
    const QFileInfo rootInfo(m_vaultRoot);
    const QString canonRoot = rootInfo.canonicalFilePath();
    const QFileInfo candInfo(clean);
    const QString canonCand = candInfo.canonicalFilePath();
    if (canonRoot.isEmpty() || canonCand.isEmpty() || candInfo.isSymLink() || !candInfo.isFile())
        return;
    if (!canonCand.startsWith(canonRoot + QLatin1Char('/')))
        return;

    bool inRegistry = false;
    for (const QJsonValue &v : m_allVideos) {
        const QJsonObject obj = v.toObject();
        const QString vp = resolvePlayableVaultPath(obj);
        if (!vp.isEmpty() && QFileInfo(vp).canonicalFilePath() == canonCand) {
            inRegistry = true;
            break;
        }
    }
    if (!inRegistry)
        return;

    const int idx = m_selectedPaths.indexOf(canonCand);
    if (idx >= 0)
        m_selectedPaths.removeAt(idx);
    else
        m_selectedPaths.append(canonCand);
    emit selectionChanged();
}

bool LocalVaultManager::isSelected(const QString &vaultPath) const {
    const QString clean = vaultPath.trimmed();
    if (clean.isEmpty())
        return false;
    const QString canon = QFileInfo(clean).canonicalFilePath();
    return m_selectedPaths.contains(clean) || (!canon.isEmpty() && m_selectedPaths.contains(canon));
}

void LocalVaultManager::selectAllVisible() {
    m_selectedPaths.clear();
    const QString canonRoot = QFileInfo(m_vaultRoot).canonicalFilePath();
    for (const QVariant &v : m_filteredVideos) {
        const QString vp = v.toMap().value(QStringLiteral("vaultPath")).toString().trimmed();
        const QFileInfo fi(vp);
        const QString canon = fi.canonicalFilePath();
        if (!canonRoot.isEmpty() && !canon.isEmpty() && !fi.isSymLink() && fi.isFile()
            && canon.startsWith(canonRoot + QLatin1Char('/')) && !m_selectedPaths.contains(canon)) {
            m_selectedPaths.append(canon);
        }
    }
    emit selectionChanged();
}

void LocalVaultManager::clearSelection() {
    if (m_selectedPaths.isEmpty())
        return;
    m_selectedPaths.clear();
    emit selectionChanged();
}

QString LocalVaultManager::resolveVaultCliPath() const {
    const QString envPath = qEnvironmentVariable("OMARCHY_VAULT_CLI").trimmed();
    if (!envPath.isEmpty() && QFileInfo::exists(envPath))
        return envPath;
    const QString localBin = QDir::homePath() + QStringLiteral("/.local/bin/omarchy-vault");
    if (QFileInfo::exists(localBin))
        return localBin;
    return QStandardPaths::findExecutable(QStringLiteral("omarchy-vault"));
}

void LocalVaultManager::abortShareVaultTransfer() {
    if (m_shareProcess) {
        m_shareProcess->kill();
        m_shareProcess->deleteLater();
        m_shareProcess = nullptr;
    }
    if (m_shareVaultBusy) {
        m_shareVaultBusy = false;
        m_shareVaultError = QStringLiteral("Transfer aborted (Privacy Shield active or canceled)");
        m_shareVaultStatus.clear();
        emit shareVaultStateChanged();
    }
}

bool LocalVaultManager::shareSelectedToCubi(const QString &cubiDomainId,
                                            const QString &recipientKid,
                                            const QString &summaryLabel) {
    if (m_shareVaultBusy || m_selectedPaths.isEmpty())
        return false;
    // Fail-closed Privacy Shield guard before any network egress.
    if (isPrivacyShieldBlockingEgress()) {
        m_shareVaultError = tr("Blocked: Privacy Shield (local_only) is active.");
        m_shareVaultStatus.clear();
        emit shareVaultStateChanged();
        if (m_backend)
            m_backend->showToast(m_shareVaultError, QStringLiteral("warning"));
        return false;
    }
    // Ecosystem playlist-hub / Sentinel enrollment gate.
    if (m_backend && (!m_backend->enrolled() || !m_backend->hasCreatorSession())) {
        m_shareVaultError = tr("Connect to Omarchy Rocks Ecosystem (Sentinel) to use Share Vault.");
        m_shareVaultStatus.clear();
        emit shareVaultStateChanged();
        if (m_backend)
            m_backend->showToast(m_shareVaultError, QStringLiteral("warning"));
        return false;
    }

    const QString cli = resolveVaultCliPath();
    if (cli.isEmpty()) {
        m_shareVaultError = tr("Install the Nexartis Thread Mesh add-on (omarchy-vault) to transfer encrypted bundles.");
        m_shareVaultStatus.clear();
        emit shareVaultStateChanged();
        if (m_backend)
            m_backend->showToast(m_shareVaultError, QStringLiteral("info"));
        return false;
    }

    const QString canonRoot = QFileInfo(m_vaultRoot).canonicalFilePath();
    QStringList safeFiles;
    for (const QString &p : m_selectedPaths) {
        const QFileInfo fi(p);
        const QString canon = fi.canonicalFilePath();
        if (canonRoot.isEmpty() || canon.isEmpty() || canon.startsWith(QLatin1Char('-'))
            || fi.isSymLink() || !fi.isFile() || !canon.startsWith(canonRoot + QLatin1Char('/'))) {
            m_shareVaultError = tr("Share Vault upload failed");
            m_shareVaultStatus.clear();
            emit shareVaultStateChanged();
            return false;
        }
        safeFiles.append(canon);
    }
    if (safeFiles.isEmpty())
        return false;

    QStringList args{QStringLiteral("send")};
    const QString cubiUrl = qEnvironmentVariable("OMARCHY_CUBI_URL").trimmed();
    if (!cubiUrl.isEmpty() && isSafeCliUrl(cubiUrl))
        args << QStringLiteral("--cubi-url") << cubiUrl;
    const QString relayUrl = qEnvironmentVariable("OMARCHY_PLAYLISTS_API_URL").trimmed();
    if (!relayUrl.isEmpty() && isSafeCliUrl(relayUrl))
        args << QStringLiteral("--relay-url") << relayUrl;
    if (!cubiDomainId.trimmed().isEmpty()) {
        if (!isSafeCliId(cubiDomainId)) {
            m_shareVaultError = tr("Share Vault upload failed");
            emit shareVaultStateChanged();
            return false;
        }
        args << QStringLiteral("--domain-id") << cubiDomainId.trimmed();
    }
    if (!recipientKid.trimmed().isEmpty()) {
        if (!isSafeCliId(recipientKid)) {
            m_shareVaultError = tr("Share Vault upload failed");
            emit shareVaultStateChanged();
            return false;
        }
        args << QStringLiteral("--recipient-kid") << recipientKid.trimmed();
    }
    if (!summaryLabel.trimmed().isEmpty()) {
        if (!isSafeCliScalar(summaryLabel, 160)) {
            m_shareVaultError = tr("Share Vault upload failed");
            emit shareVaultStateChanged();
            return false;
        }
        args << QStringLiteral("--label") << summaryLabel.trimmed().left(160);
    }
    if (!m_privacyLockDir.isEmpty())
        args << QStringLiteral("--privacy-lock-dir") << m_privacyLockDir;
    args << QStringLiteral("--");
    for (const QString &p : safeFiles)
        args << p;

    m_shareVaultBusy = true;
    m_shareVaultError.clear();
    m_shareVaultStatus = tr("Encrypting & uploading %1 vault item(s) to Creator Cubi...").arg(m_selectedPaths.size());
    emit shareVaultStateChanged();

    auto *proc = new QProcess(this);
    m_shareProcess = proc;
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int exitCode, QProcess::ExitStatus exitStatus) {
                const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
                const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();
                if (m_shareProcess == proc)
                    m_shareProcess = nullptr;
                m_shareVaultBusy = false;
                if (exitStatus == QProcess::NormalExit && exitCode == 0) {
                    m_shareVaultStatus = out.isEmpty() ? tr("Encrypted bundle uploaded to Creator Cubi") : out.left(140);
                    m_shareVaultError.clear();
                    clearSelection();
                    if (m_backend)
                        m_backend->showToast(m_shareVaultStatus, QStringLiteral("success"));
                } else {
                    m_shareVaultStatus.clear();
                    m_shareVaultError = err.isEmpty() ? tr("Share Vault upload failed") : err.left(160);
                    if (m_backend)
                        m_backend->showToast(m_shareVaultError, QStringLiteral("warning"));
                }
                emit shareVaultStateChanged();
            });
    proc->start(cli, args);
    return true;
}

bool LocalVaultManager::pullFromCubi(const QString &cubiDomainId, const QString &bundleId) {
    if (m_shareVaultBusy)
        return false;
    if (isPrivacyShieldBlockingEgress()) {
        m_shareVaultError = tr("Blocked: Privacy Shield (local_only) is active.");
        m_shareVaultStatus.clear();
        emit shareVaultStateChanged();
        return false;
    }
    if (m_backend && (!m_backend->enrolled() || !m_backend->hasCreatorSession())) {
        m_shareVaultError = tr("Connect to Omarchy Rocks Ecosystem (Sentinel) to use Share Vault.");
        m_shareVaultStatus.clear();
        emit shareVaultStateChanged();
        return false;
    }
    const QString cli = resolveVaultCliPath();
    if (cli.isEmpty()) {
        m_shareVaultError = tr("Install the Nexartis Thread Mesh add-on (omarchy-vault) to pull encrypted bundles.");
        emit shareVaultStateChanged();
        return false;
    }

    QStringList args{QStringLiteral("pull"), QStringLiteral("--dest"), m_vaultRoot + QStringLiteral("/incoming")};
    const QString cubiUrl = qEnvironmentVariable("OMARCHY_CUBI_URL").trimmed();
    if (!cubiUrl.isEmpty() && isSafeCliUrl(cubiUrl))
        args << QStringLiteral("--cubi-url") << cubiUrl;
    const QString envKeyPath = qEnvironmentVariable("OMARCHY_VAULT_XWING_KEY_PATH").trimmed();
    const QString defaultKeyPath = QDir::homePath() + QStringLiteral("/.config/omarchy-rocks/vault-xwing.key.json");
    const QString effectiveKeyPath = !envKeyPath.isEmpty() ? envKeyPath : (QFileInfo::exists(defaultKeyPath) ? defaultKeyPath : QString());
    if (!effectiveKeyPath.isEmpty() && isSafeCliScalar(effectiveKeyPath, 512))
        args << QStringLiteral("--key") << effectiveKeyPath;
    if (!cubiDomainId.trimmed().isEmpty()) {
        if (!isSafeCliId(cubiDomainId)) {
            m_shareVaultError = tr("Share Vault pull failed");
            emit shareVaultStateChanged();
            return false;
        }
        args << QStringLiteral("--domain-id") << cubiDomainId.trimmed();
    }
    if (!bundleId.trimmed().isEmpty()) {
        if (!isSafeCliId(bundleId)) {
            m_shareVaultError = tr("Share Vault pull failed");
            emit shareVaultStateChanged();
            return false;
        }
        const QString ptrCandidate = m_vaultRoot + QStringLiteral("/pointers/") + bundleId.trimmed() + QStringLiteral(".json");
        if (QFileInfo::exists(ptrCandidate))
            args << QStringLiteral("--pointer") << ptrCandidate;
        else
            args << QStringLiteral("--bundle-id") << bundleId.trimmed();
    }
    if (!m_privacyLockDir.isEmpty())
        args << QStringLiteral("--privacy-lock-dir") << m_privacyLockDir;

    m_shareVaultBusy = true;
    m_shareVaultError.clear();
    m_shareVaultStatus = tr("Pulling & decrypting waiting Creator Cubi vault bundles...");
    emit shareVaultStateChanged();

    auto *proc = new QProcess(this);
    m_shareProcess = proc;
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int exitCode, QProcess::ExitStatus exitStatus) {
                const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
                const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();
                if (m_shareProcess == proc)
                    m_shareProcess = nullptr;
                m_shareVaultBusy = false;
                if (exitStatus == QProcess::NormalExit && exitCode == 0) {
                    m_shareVaultStatus = out.isEmpty() ? tr("Vault bundle decrypted into local Vault") : out.left(140);
                    m_shareVaultError.clear();
                    rescanProjects();
                    if (m_backend)
                        m_backend->showToast(m_shareVaultStatus, QStringLiteral("success"));
                } else {
                    m_shareVaultStatus.clear();
                    m_shareVaultError = err.isEmpty() ? tr("Share Vault pull failed") : err.left(160);
                    if (m_backend)
                        m_backend->showToast(m_shareVaultError, QStringLiteral("warning"));
                }
                emit shareVaultStateChanged();
            });
    proc->start(cli, args);
    return true;
}

QJsonObject LocalVaultManager::queryVideosForMcp(const QString &filterMode,
                                                 const QString &project,
                                                 const QString &query,
                                                 int limit) {
    if (m_allVideos.isEmpty() && QFileInfo::exists(m_registryPath))
        reloadRegistry();

    const QString normMode = filterMode.trimmed().toLower();
    const QString normProject = project.trimmed().toLower();
    const QString normQuery = query.trimmed().toLower();
    const int cappedLimit = qBound(1, limit, 100);

    QJsonArray items;
    int matchedTotal = 0;
    for (const QJsonValue &v : m_allVideos) {
        const QJsonObject obj = v.toObject();
        const QString status = obj.value(QStringLiteral("ocmeStatus")).toString(QStringLiteral("not_uploaded"));
        if (normMode == QLatin1String("uploaded") && status != QLatin1String("uploaded"))
            continue;
        if (normMode == QLatin1String("not_uploaded") && status == QLatin1String("uploaded"))
            continue;

        const QString proj = obj.value(QStringLiteral("project")).toString();
        if (!normProject.isEmpty() && proj.toLower() != normProject)
            continue;

        const QString title = obj.value(QStringLiteral("title")).toString();
        const QString sha = obj.value(QStringLiteral("sha256")).toString();
        if (!normQuery.isEmpty()
            && !title.toLower().contains(normQuery)
            && !proj.toLower().contains(normQuery)
            && !sha.toLower().startsWith(normQuery)) {
            continue;
        }

        ++matchedTotal;
        if (items.size() >= cappedLimit)
            continue;

        const QString vp = resolvePlayableVaultPath(obj);
        items.append(QJsonObject{
            {QStringLiteral("title"), title},
            {QStringLiteral("project"), proj},
            {QStringLiteral("sha256"), sha},
            {QStringLiteral("vaultPath"), vp},
            {QStringLiteral("filePath"), obj.value(QStringLiteral("filePath")).toString()},
            {QStringLiteral("durationSec"), obj.value(QStringLiteral("durationSec")).toDouble()},
            {QStringLiteral("width"), obj.value(QStringLiteral("width")).toInt()},
            {QStringLiteral("height"), obj.value(QStringLiteral("height")).toInt()},
            {QStringLiteral("sizeBytes"), obj.value(QStringLiteral("sizeBytes")).toInteger()},
            {QStringLiteral("ocmeStatus"), status},
            {QStringLiteral("ocmeContentDid"), obj.value(QStringLiteral("ocmeContentDid")).toString()},
            {QStringLiteral("selected"), isSelected(vp)},
            {QStringLiteral("sidecarVerified"), obj.value(QStringLiteral("sidecarVerified")).toBool(false)},
            {QStringLiteral("studioApp"), obj.value(QStringLiteral("studioApp")).toString()},
            {QStringLiteral("projectSlug"), obj.value(QStringLiteral("projectSlug")).toString()},
            {QStringLiteral("takeGroupId"), obj.value(QStringLiteral("takeGroupId")).toString()},
            {QStringLiteral("takeNumber"), obj.value(QStringLiteral("takeNumber")).toInt(0)},
            {QStringLiteral("c2paPresent"), obj.value(QStringLiteral("c2paPresent")).toBool(false)},
            {QStringLiteral("integratedLufs"), obj.value(QStringLiteral("integratedLufs"))},
            {QStringLiteral("bpm"), obj.value(QStringLiteral("bpm"))},
            {QStringLiteral("musicalKey"), obj.value(QStringLiteral("musicalKey")).toString()},
            {QStringLiteral("triageState"), obj.value(QStringLiteral("triageState")).toString()},
        });
    }

    return QJsonObject{
        {QStringLiteral("ok"), true},
        {QStringLiteral("vaultRoot"), m_vaultRoot},
        {QStringLiteral("lastSyncedAt"), m_lastSyncedAt},
        {QStringLiteral("totalCount"), m_totalCount},
        {QStringLiteral("uploadedCount"), m_uploadedCount},
        {QStringLiteral("notUploadedCount"), m_notUploadedCount},
        {QStringLiteral("matchedCount"), matchedTotal},
        {QStringLiteral("returnedCount"), static_cast<int>(items.size())},
        {QStringLiteral("items"), items},
    };
}

bool LocalVaultManager::hasVideoSha256(const QString &sha256) const {
    return !vaultPathForSha256(sha256).isEmpty();
}

QString LocalVaultManager::vaultPathForSha256(const QString &sha256) const {
    const QString key = sha256.trimmed().toLower();
    if (key.size() != 64)
        return {};
    for (const QJsonValue &v : m_allVideos) {
        const QJsonObject obj = v.toObject();
        if (obj.value(QStringLiteral("sha256")).toString().trimmed().toLower() == key) {
            const QString vp = resolvePlayableVaultPath(obj);
            if (!vp.isEmpty())
                return vp;
        }
    }
    return {};
}

QJsonObject LocalVaultManager::activeVideoMetadata() const {
    const QString activeCanon = m_activeVaultPath.isEmpty() ? QString() : QFileInfo(m_activeVaultPath).canonicalFilePath();
    if (!m_activeVaultPath.isEmpty()) {
        for (const QJsonValue &v : m_allVideos) {
            const QJsonObject obj = v.toObject();
            const QString vp = resolvePlayableVaultPath(obj);
            const QString fp = obj.value(QStringLiteral("filePath")).toString();
            if (vp == m_activeVaultPath || fp == m_activeVaultPath
                || (!activeCanon.isEmpty()
                    && (QFileInfo(vp).canonicalFilePath() == activeCanon
                        || QFileInfo(fp).canonicalFilePath() == activeCanon))) {
                return QJsonObject{
                    {QStringLiteral("sha256"), obj.value(QStringLiteral("sha256")).toString().toLower()},
                    {QStringLiteral("title"), obj.value(QStringLiteral("title")).toString()},
                    {QStringLiteral("takeGroupId"), obj.value(QStringLiteral("takeGroupId")).toString()},
                    {QStringLiteral("studioApp"), obj.value(QStringLiteral("studioApp")).toString()},
                    {QStringLiteral("cubicleThreadId"), obj.value(QStringLiteral("cubicleThreadId")).toString()},
                    {QStringLiteral("vaultPath"), vp},
                };
            }
        }
    }
    return {};
}
