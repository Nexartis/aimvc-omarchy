#include "local_vault_manager.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

#include "backend.h"
#include "connectors/content_connector.h"
#include "omarchy_kit/agent_mesh/privacy_shield_lock.hpp"
#include "omarchy_kit/crypto/pqc_primitives.hpp"

#include <fcntl.h>
#include <openssl/crypto.h>
#include <sys/stat.h>
#include <unistd.h>
#if __has_include(<sqlcipher/sqlite3.h>)
#  include <sqlcipher/sqlite3.h>
#else
#  include <sqlite3.h>
#endif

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

QByteArray readVerifiedVaultKeyHex(const QString &keyPath) {
    const QByteArray rawPath = QFile::encodeName(keyPath);
    int fd = ::open(rawPath.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
        return {};
    struct stat st {};
    QByteArray hex;
    if (::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == ::geteuid() && (st.st_mode & 0077) == 0) {
        char buf[96] = {};
        const ssize_t n = ::read(fd, buf, sizeof(buf) - 1);
        if (n > 0)
            hex = QByteArray(buf, static_cast<qsizetype>(n)).trimmed().toLower();
        OPENSSL_cleanse(buf, sizeof(buf));
    }
    ::close(fd);
    if (hex.size() != 64) {
        OPENSSL_cleanse(hex.data(), static_cast<size_t>(hex.size()));
        return {};
    }
    for (const char c : hex) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            OPENSSL_cleanse(hex.data(), static_cast<size_t>(hex.size()));
            return {};
        }
    }
    return hex;
}

QByteArray loadOrCreateVaultKeyHex(const QString &keyPath) {
    QByteArray existing = readVerifiedVaultKeyHex(keyPath);
    if (!existing.isEmpty())
        return existing;

    const QString parentDir = QFileInfo(keyPath).absolutePath();
    QDir().mkpath(parentDir);
    (void)::chmod(QFile::encodeName(parentDir).constData(), 0700);

    QByteArray rawKey = OmarchyKit::Crypto::randomBytes(32);
    QByteArray hexKey = rawKey.toHex();
    OPENSSL_cleanse(rawKey.data(), static_cast<size_t>(rawKey.size()));

    const QByteArray rawPath = QFile::encodeName(keyPath);
    int wfd = ::open(rawPath.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (wfd < 0) {
        const int err = errno;
        OPENSSL_cleanse(hexKey.data(), static_cast<size_t>(hexKey.size()));
        if (err == EEXIST)
            return readVerifiedVaultKeyHex(keyPath);
        return {};
    }
    (void)::fchmod(wfd, 0600);
    const ssize_t written = ::write(wfd, hexKey.constData(), static_cast<size_t>(hexKey.size()));
    const bool ok = (written == hexKey.size());
    if (ok)
        (void)::fsync(wfd);
    ::close(wfd);
    if (!ok) {
        (void)::unlink(rawPath.constData());
        OPENSSL_cleanse(hexKey.data(), static_cast<size_t>(hexKey.size()));
        return {};
    }
    return hexKey;
}

sqlite3 *openEncryptedCatalogDb(const QString &dbPath, const QString &keyPath) {
    QByteArray keyHex = loadOrCreateVaultKeyHex(keyPath);
    if (keyHex.size() != 64) {
        OPENSSL_cleanse(keyHex.data(), static_cast<size_t>(keyHex.size()));
        return nullptr;
    }
    const QString parentDir = QFileInfo(dbPath).absolutePath();
    QDir().mkpath(parentDir);
    (void)::chmod(QFile::encodeName(parentDir).constData(), 0700);
    const QByteArray dbRaw = QFile::encodeName(dbPath);
    // Pre-create with O_NOFOLLOW and 0600 to prevent symlink TOCTOU and 0644 window
    int preFd = ::open(dbRaw.constData(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (preFd < 0) {
        OPENSSL_cleanse(keyHex.data(), static_cast<size_t>(keyHex.size()));
        return nullptr;
    }
    struct stat st {};
    const bool validFile = (::fstat(preFd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == ::geteuid());
    if (validFile)
        (void)::fchmod(preFd, 0600);
    ::close(preFd);
    if (!validFile) {
        OPENSSL_cleanse(keyHex.data(), static_cast<size_t>(keyHex.size()));
        return nullptr;
    }

    sqlite3 *db = nullptr;
    if (sqlite3_open_v2(dbRaw.constData(), &db, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
        if (db)
            sqlite3_close(db);
        OPENSSL_cleanse(keyHex.data(), static_cast<size_t>(keyHex.size()));
        return nullptr;
    }
    QByteArray pragmaKey = "PRAGMA key = \"x'" + keyHex + "'\";";
    OPENSSL_cleanse(keyHex.data(), static_cast<size_t>(keyHex.size()));
    const int rcKey = sqlite3_exec(db, pragmaKey.constData(), nullptr, nullptr, nullptr);
    OPENSSL_cleanse(pragmaKey.data(), static_cast<size_t>(pragmaKey.size()));
    if (rcKey != SQLITE_OK) {
        sqlite3_close(db);
        return nullptr;
    }
    // Fail closed if SQLCipher is not genuinely active (zero silent plaintext SQLite fallback)
    bool hasSqlCipher = false;
    sqlite3_stmt *cvStmt = nullptr;
    if (sqlite3_prepare_v2(db, "PRAGMA cipher_version;", -1, &cvStmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(cvStmt) == SQLITE_ROW) {
            const char *ver = reinterpret_cast<const char *>(sqlite3_column_text(cvStmt, 0));
            hasSqlCipher = (ver != nullptr && ver[0] != '\0');
        }
        sqlite3_finalize(cvStmt);
    }
    if (!hasSqlCipher) {
        sqlite3_close(db);
        return nullptr;
    }
    (void)sqlite3_exec(db, "PRAGMA cipher_memory_security = ON;", nullptr, nullptr, nullptr);
    (void)sqlite3_exec(db, "PRAGMA journal_mode = WAL;", nullptr, nullptr, nullptr);
    (void)::chmod(QFile::encodeName(dbPath + QStringLiteral("-wal")).constData(), 0600);
    (void)::chmod(QFile::encodeName(dbPath + QStringLiteral("-shm")).constData(), 0600);
    const char *ddl =
        "CREATE TABLE IF NOT EXISTS vault_items ("
        "  sha256 TEXT PRIMARY KEY,"
        "  item_json TEXT NOT NULL,"
        "  updated_at TEXT NOT NULL"
        ");"
        "CREATE TABLE IF NOT EXISTS vault_meta ("
        "  meta_key TEXT PRIMARY KEY,"
        "  meta_val TEXT NOT NULL"
        ");";
    if (sqlite3_exec(db, ddl, nullptr, nullptr, nullptr) != SQLITE_OK) {
        sqlite3_close(db);
        return nullptr;
    }
    return db;
}

} // namespace

LocalVaultManager::LocalVaultManager(Backend *backend, QObject *parent)
    : QObject(parent), m_backend(backend) {
    const QString envRoot = qEnvironmentVariable("OMARCHY_VAULT_ROOT").trimmed();
    m_vaultRoot = envRoot.isEmpty() ? (QDir::homePath() + QStringLiteral("/Media/omarchy-vault")) : envRoot;
    m_registryPath = m_vaultRoot + QStringLiteral("/vault-registry.json");
    m_catalogDbPath = m_vaultRoot + QStringLiteral("/vault-catalog.db");
    m_catalogKeyPath = m_vaultRoot + QStringLiteral("/.vault-catalog.key");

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
    if (QFileInfo::exists(m_registryPath) && !m_watcher.files().contains(m_registryPath))
        m_watcher.addPath(m_registryPath);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &) {
        if (m_reloading)
            return;
        if (QDateTime::currentMSecsSinceEpoch() < m_ignoreDirWatcherUntilMs && !QFileInfo::exists(m_registryPath))
            return;
        m_reloadDebounce.start();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &changedPath) {
        if (m_reloading)
            return;
        if (changedPath != m_registryPath && QDateTime::currentMSecsSinceEpoch() < m_ignoreDirWatcherUntilMs)
            return;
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

bool LocalVaultManager::ensureEncryptedCatalogReady() {
    m_ignoreDirWatcherUntilMs = QDateTime::currentMSecsSinceEpoch() + 600;
    sqlite3 *db = openEncryptedCatalogDb(m_catalogDbPath, m_catalogKeyPath);
    if (!db)
        return false;
    m_ignoreDirWatcherUntilMs = QDateTime::currentMSecsSinceEpoch() + 600;
    sqlite3_close(db);
    return true;
}

bool LocalVaultManager::loadEncryptedCatalog(QJsonArray *videosOut, QString *updatedAtOut) {
    if (!QFileInfo::exists(m_catalogDbPath))
        return false;
    m_ignoreDirWatcherUntilMs = QDateTime::currentMSecsSinceEpoch() + 600;
    sqlite3 *db = openEncryptedCatalogDb(m_catalogDbPath, m_catalogKeyPath);
    if (!db)
        return false;
    QJsonArray items;
    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT item_json FROM vault_items ORDER BY updated_at DESC, sha256 ASC", -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *txt = reinterpret_cast<const char *>(sqlite3_column_text(stmt, 0));
            if (txt) {
                const QJsonDocument d = QJsonDocument::fromJson(QByteArray(txt));
                if (d.isObject())
                    items.append(d.object());
            }
        }
        sqlite3_finalize(stmt);
    }
    QString updatedAt;
    sqlite3_stmt *mstmt = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT meta_val FROM vault_meta WHERE meta_key = 'updatedAt' LIMIT 1", -1, &mstmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(mstmt) == SQLITE_ROW) {
            const char *txt = reinterpret_cast<const char *>(sqlite3_column_text(mstmt, 0));
            if (txt)
                updatedAt = QString::fromUtf8(txt);
        }
        sqlite3_finalize(mstmt);
    }
    sqlite3_close(db);
    m_ignoreDirWatcherUntilMs = QDateTime::currentMSecsSinceEpoch() + 600;
    if (videosOut)
        *videosOut = items;
    if (updatedAtOut)
        *updatedAtOut = updatedAt;
    return true;
}

bool LocalVaultManager::saveEncryptedCatalogAtomic(const QString &updatedAt) {
    m_ignoreDirWatcherUntilMs = QDateTime::currentMSecsSinceEpoch() + 600;
    sqlite3 *db = openEncryptedCatalogDb(m_catalogDbPath, m_catalogKeyPath);
    if (!db)
        return false;
    bool ok = (sqlite3_exec(db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) == SQLITE_OK);
    if (ok) {
        ok = (sqlite3_exec(db, "DELETE FROM vault_items;", nullptr, nullptr, nullptr) == SQLITE_OK);
    }
    sqlite3_stmt *ins = nullptr;
    if (ok && sqlite3_prepare_v2(db, "INSERT OR REPLACE INTO vault_items (sha256, item_json, updated_at) VALUES (?1, ?2, ?3)", -1, &ins, nullptr) == SQLITE_OK) {
        for (const QJsonValue &v : m_allVideos) {
            const QJsonObject obj = v.toObject();
            QString key = obj.value(QStringLiteral("sha256")).toString().trimmed().toLower();
            if (key.isEmpty())
                key = obj.value(QStringLiteral("id")).toString().trimmed();
            if (key.isEmpty())
                continue;
            const QByteArray keyUtf8 = key.toUtf8();
            const QByteArray jsonUtf8 = QJsonDocument(obj).toJson(QJsonDocument::Compact);
            const QByteArray tsUtf8 = obj.value(QStringLiteral("uploadedAt")).toString(updatedAt).toUtf8();
            sqlite3_reset(ins);
            sqlite3_clear_bindings(ins);
            sqlite3_bind_text(ins, 1, keyUtf8.constData(), static_cast<int>(keyUtf8.size()), SQLITE_TRANSIENT);
            sqlite3_bind_text(ins, 2, jsonUtf8.constData(), static_cast<int>(jsonUtf8.size()), SQLITE_TRANSIENT);
            sqlite3_bind_text(ins, 3, tsUtf8.constData(), static_cast<int>(tsUtf8.size()), SQLITE_TRANSIENT);
            if (sqlite3_step(ins) != SQLITE_DONE) {
                ok = false;
                break;
            }
        }
        sqlite3_finalize(ins);
    } else {
        ok = false;
    }
    if (ok) {
        sqlite3_stmt *ms = nullptr;
        if (sqlite3_prepare_v2(db, "INSERT OR REPLACE INTO vault_meta (meta_key, meta_val) VALUES ('updatedAt', ?1)", -1, &ms, nullptr) == SQLITE_OK) {
            const QByteArray tsUtf8 = updatedAt.toUtf8();
            sqlite3_bind_text(ms, 1, tsUtf8.constData(), static_cast<int>(tsUtf8.size()), SQLITE_TRANSIENT);
            ok = (sqlite3_step(ms) == SQLITE_DONE);
            sqlite3_finalize(ms);
        } else {
            ok = false;
        }
    }
    (void)sqlite3_exec(db, ok ? "COMMIT;" : "ROLLBACK;", nullptr, nullptr, nullptr);
    m_ignoreDirWatcherUntilMs = QDateTime::currentMSecsSinceEpoch() + 600;
    sqlite3_close(db);
    m_ignoreDirWatcherUntilMs = QDateTime::currentMSecsSinceEpoch() + 600;
    return ok;
}

QJsonArray LocalVaultManager::searchPrivateLibraryOpaque(const QString &query, int limit) const {
    const QString q = query.trimmed().toLower();
    const int cap = qBound(1, limit, 50);
    QJsonArray out;
    for (const QJsonValue &val : m_allVideos) {
        if (out.size() >= cap)
            break;
        const QJsonObject obj = val.toObject();
        const QString title = obj.value(QStringLiteral("title")).toString();
        const QString project = obj.value(QStringLiteral("project")).toString();
        const QString worldId = obj.value(QStringLiteral("worldId")).toString();
        const QString sha = obj.value(QStringLiteral("sha256")).toString().trimmed().toLower();
        if (!q.isEmpty()) {
            const QString hay = (title + QLatin1Char(' ') + project + QLatin1Char(' ') + worldId).toLower();
            if (!hay.contains(q))
                continue;
        }
        const QString refSuffix = sha.size() >= 16 ? sha.left(16) : obj.value(QStringLiteral("id")).toString();
        const QString status = obj.value(QStringLiteral("ocmeStatus")).toString(QStringLiteral("not_uploaded"));
        out.append(QJsonObject{
            {QStringLiteral("content_ref"), QStringLiteral("vault_ref:") + refSuffix},
            {QStringLiteral("title"), title.left(120)},
            {QStringLiteral("project"), project.left(80)},
            {QStringLiteral("duration_sec"), obj.value(QStringLiteral("durationSec")).toDouble(0.0)},
            {QStringLiteral("ocme_status"), status},
            {QStringLiteral("uploaded"), status == QStringLiteral("uploaded")},
        });
    }
    return out;
}

QJsonObject LocalVaultManager::queryVideosForMcp(const QString &filterMode, const QString &project,
                                                 const QString &query, int limit, int offset) const {
    const QString fm = filterMode.trimmed().toLower();
    const QString projFilter = project.trimmed().toLower();
    const QString q = query.trimmed().toLower();
    const int cap = qBound(1, limit, 100);
    const int skip = qMax(0, offset);

    QJsonArray items;
    int matchedCount = 0;
    for (const QJsonValue &val : m_allVideos) {
        const QJsonObject obj = val.toObject();
        const QString status = obj.value(QStringLiteral("ocmeStatus")).toString(QStringLiteral("not_uploaded"));
        if (fm == QLatin1String("uploaded") && status != QLatin1String("uploaded"))
            continue;
        if (fm == QLatin1String("not_uploaded") && status == QLatin1String("uploaded"))
            continue;

        const QString title = obj.value(QStringLiteral("title")).toString();
        const QString proj = obj.value(QStringLiteral("project")).toString();
        const QString projSlug = obj.value(QStringLiteral("projectSlug")).toString();
        const QString sha = obj.value(QStringLiteral("sha256")).toString().trimmed().toLower();
        if (!projFilter.isEmpty() && proj.toLower() != projFilter && projSlug.toLower() != projFilter)
            continue;
        if (!q.isEmpty()) {
            const QString hay = (title + QLatin1Char(' ') + proj + QLatin1Char(' ') + projSlug + QLatin1Char(' ') + sha).toLower();
            if (!hay.contains(q))
                continue;
        }
        ++matchedCount;
        if (matchedCount <= skip || items.size() >= cap)
            continue;
        const QString refSuffix = sha.size() >= 16 ? sha.left(16) : obj.value(QStringLiteral("id")).toString();
        items.append(QJsonObject{
            {QStringLiteral("content_ref"), QStringLiteral("vault_ref:") + refSuffix},
            {QStringLiteral("title"), title},
            {QStringLiteral("project"), proj},
            {QStringLiteral("projectSlug"), projSlug},
            {QStringLiteral("sha256"), sha},
            {QStringLiteral("durationSec"), obj.value(QStringLiteral("durationSec")).toDouble(0.0)},
            {QStringLiteral("width"), obj.value(QStringLiteral("width")).toInt(0)},
            {QStringLiteral("height"), obj.value(QStringLiteral("height")).toInt(0)},
            {QStringLiteral("sizeBytes"), static_cast<qint64>(obj.value(QStringLiteral("sizeBytes")).toDouble(0.0))},
            {QStringLiteral("ocmeStatus"), status},
            {QStringLiteral("ocmeContentDid"), obj.value(QStringLiteral("ocmeContentDid")).toString()},
            {QStringLiteral("sidecarVerified"), obj.value(QStringLiteral("sidecarVerified")).toBool(false)},
            {QStringLiteral("studioApp"), obj.value(QStringLiteral("studioApp")).toString()},
            {QStringLiteral("takeGroupId"), obj.value(QStringLiteral("takeGroupId")).toString()},
            {QStringLiteral("takeNumber"), obj.value(QStringLiteral("takeNumber")).toInt(0)},
            {QStringLiteral("triageState"), obj.value(QStringLiteral("triageState")).toString()},
            {QStringLiteral("c2paPresent"), obj.value(QStringLiteral("c2paPresent")).toBool(false)},
        });
    }
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("totalCount"), m_totalCount},
        {QStringLiteral("uploadedCount"), m_uploadedCount},
        {QStringLiteral("notUploadedCount"), m_notUploadedCount},
        {QStringLiteral("matchedCount"), matchedCount},
        {QStringLiteral("returnedCount"), static_cast<int>(items.size())},
        {QStringLiteral("lastSyncedAt"), m_lastSyncedAt},
        {QStringLiteral("items"), items},
    };
}

std::optional<QJsonObject> LocalVaultManager::resolveOpaqueContentRef(const QString &refOrSha) const {
    QString key = refOrSha.trimmed().toLower();
    if (key.isEmpty())
        return std::nullopt;
    if (key.startsWith(QStringLiteral("vault_ref:")))
        key = key.mid(10);
    if (key.isEmpty())
        return std::nullopt;
    for (const QJsonValue &val : m_allVideos) {
        const QJsonObject obj = val.toObject();
        const QString sha = obj.value(QStringLiteral("sha256")).toString().trimmed().toLower();
        const QString id = obj.value(QStringLiteral("id")).toString().trimmed().toLower();
        if ((!sha.isEmpty() && (sha == key || (key.size() >= 12 && sha.startsWith(key)))) || id == key)
            return obj;
    }
    return std::nullopt;
}

QString LocalVaultManager::resolveSha256ByVaultPath(const QString &vaultOrFilePath) const {
    const QString target = vaultOrFilePath.trimmed();
    if (target.isEmpty())
        return {};
    const QString canonTarget = QFileInfo(target).canonicalFilePath();
    for (const QJsonValue &val : m_allVideos) {
        const QJsonObject obj = val.toObject();
        const QString vp = obj.value(QStringLiteral("vaultPath")).toString().trimmed();
        const QString fp = obj.value(QStringLiteral("filePath")).toString().trimmed();
        if (vp == target || fp == target
            || (!canonTarget.isEmpty() && (QFileInfo(vp).canonicalFilePath() == canonTarget
                                           || QFileInfo(fp).canonicalFilePath() == canonTarget))) {
            const QString sha = obj.value(QStringLiteral("sha256")).toString().trimmed().toLower();
            if (sha.size() == 64)
                return sha;
        }
    }
    return {};
}

QStringList LocalVaultManager::allKnownSha256s() const {
    QStringList out;
    for (const QJsonValue &val : m_allVideos) {
        const QString sha = val.toObject().value(QStringLiteral("sha256")).toString().trimmed().toLower();
        if (sha.size() == 64 && !out.contains(sha))
            out.append(sha);
    }
    return out;
}

bool LocalVaultManager::registerPulledMediaFile(const QString &filePath, const QString &sha256,
                                                const QString &title, const QString &project,
                                                double durationSec) {
    const QFileInfo fi(filePath.trimmed());
    if (!fi.exists() || !fi.isFile() || fi.isSymLink())
        return false;
    const QString canon = fi.canonicalFilePath();
    QString actualSha;
    {
        QFile f(canon);
        if (!f.open(QIODevice::ReadOnly))
            return false;
        QCryptographicHash hasher(QCryptographicHash::Sha256);
        while (!f.atEnd())
            hasher.addData(f.read(1024 * 1024));
        actualSha = QString::fromLatin1(hasher.result().toHex());
    }
    const QString claimedSha = sha256.trimmed().toLower();
    if (!claimedSha.isEmpty() && claimedSha != actualSha)
        return false;
    for (const QJsonValue &v : m_allVideos) {
        if (v.toObject().value(QStringLiteral("sha256")).toString().toLower() == actualSha)
            return true;
    }
    const QString sha12 = actualSha.left(12);
    const QString proj = project.trimmed().isEmpty() ? QStringLiteral("linked-playlists") : project.trimmed();
    const QString cleanTitle = title.trimmed().isEmpty() ? fi.completeBaseName() : title.trimmed();
    const QString nowIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    QJsonObject entry{
        {QStringLiteral("id"), QStringLiteral("vault-") + sha12},
        {QStringLiteral("sha256"), actualSha},
        {QStringLiteral("title"), cleanTitle},
        {QStringLiteral("project"), proj},
        {QStringLiteral("filePath"), canon},
        {QStringLiteral("vaultPath"), canon},
        {QStringLiteral("symlinkPath"), canon},
        {QStringLiteral("thumbnailPath"), QString()},
        {QStringLiteral("sizeBytes"), static_cast<double>(fi.size())},
        {QStringLiteral("mtimeEpoch"), static_cast<double>(fi.lastModified().toSecsSinceEpoch())},
        {QStringLiteral("modifiedAt"), nowIso},
        {QStringLiteral("durationSec"), durationSec},
        {QStringLiteral("width"), 0},
        {QStringLiteral("height"), 0},
        {QStringLiteral("videoCodec"), QString()},
        {QStringLiteral("audioCodec"), QString()},
        {QStringLiteral("hasAudio"), false},
        {QStringLiteral("ocmeStatus"), QStringLiteral("not_uploaded")},
        {QStringLiteral("ocmeContentDid"), QString()},
        {QStringLiteral("ocmeMediaDid"), QString()},
        {QStringLiteral("ocmeSplitSheetDid"), QString()},
        {QStringLiteral("ocmeChannels"), QJsonArray{}},
        {QStringLiteral("uploadedAt"), QString()},
        {QStringLiteral("notes"), QString()},
        {QStringLiteral("duplicatePaths"), QJsonArray{}},
        {QStringLiteral("sidecarVerified"), false},
    };
    m_allVideos.prepend(entry);
    return writeRegistryAtomic();
}

void LocalVaultManager::reloadRegistry() {
    if (m_reloading)
        return;
    m_reloading = true;
    struct ReloadResetGuard {
        bool *flag;
        QTimer *debounce;
        qint64 *ignoreUntil;
        ~ReloadResetGuard() {
            *ignoreUntil = QDateTime::currentMSecsSinceEpoch() + 600;
            debounce->stop();
            *flag = false;
        }
    } reloadGuard{&m_reloading, &m_reloadDebounce, &m_ignoreDirWatcherUntilMs};

    QJsonArray dbVideos;
    QString dbUpdatedAt;
    const bool hasDb = loadEncryptedCatalog(&dbVideos, &dbUpdatedAt);

    QJsonArray jsonVideos;
    QString jsonUpdatedAt;
    bool hasJson = false;
    QFile f(m_registryPath);
    if (f.exists() && f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) {
            m_registryDoc = doc.object();
            jsonVideos = m_registryDoc.value(QStringLiteral("videos")).toArray();
            jsonUpdatedAt = m_registryDoc.value(QStringLiteral("updatedAt")).toString();
            hasJson = true;
        }
    }

    if (!hasDb && !hasJson) {
        m_allVideos = QJsonArray();
        m_totalCount = 0;
        m_uploadedCount = 0;
        m_notUploadedCount = 0;
        m_lastSyncedAt.clear();
        rebuildFiltered();
        emit vaultChanged();
        return;
    }

    // Merge SQLCipher authoritative rows with any newly scanned legacy JSON entries,
    // strictly preserving DB OCME status and DIDs across repeat scans.
    QJsonArray merged = hasDb ? dbVideos : jsonVideos;
    if (hasDb && hasJson) {
        auto ocmeRank = [](const QString &status) -> int {
            if (status == QLatin1String("uploaded"))
                return 2;
            if (status == QLatin1String("queued"))
                return 1;
            return 0;
        };
        QHash<QString, int> dbIndexBySha;
        for (int i = 0; i < merged.size(); ++i) {
            const QString k = merged.at(i).toObject().value(QStringLiteral("sha256")).toString().trimmed().toLower();
            if (!k.isEmpty() && !dbIndexBySha.contains(k))
                dbIndexBySha.insert(k, i);
        }
        for (const QJsonValue &v : jsonVideos) {
            const QJsonObject incoming = v.toObject();
            const QString k = incoming.value(QStringLiteral("sha256")).toString().trimmed().toLower();
            if (k.isEmpty())
                continue;
            const auto it = dbIndexBySha.constFind(k);
            if (it == dbIndexBySha.constEnd()) {
                dbIndexBySha.insert(k, static_cast<int>(merged.size()));
                merged.append(incoming);
                continue;
            }
            QJsonObject combined = incoming;
            const QJsonObject existing = merged.at(*it).toObject();
            const QString dbStatus = existing.value(QStringLiteral("ocmeStatus")).toString(QStringLiteral("not_uploaded"));
            const QString inStatus = incoming.value(QStringLiteral("ocmeStatus")).toString(QStringLiteral("not_uploaded"));
            if (ocmeRank(dbStatus) >= ocmeRank(inStatus))
                combined.insert(QStringLiteral("ocmeStatus"), dbStatus);
            for (const QString &fld : {QStringLiteral("ocmeContentDid"),
                                       QStringLiteral("ocmeMediaDid"),
                                       QStringLiteral("ocmeSplitSheetDid"),
                                       QStringLiteral("uploadedAt"),
                                       QStringLiteral("notes")}) {
                const QString prevVal = existing.value(fld).toString();
                if (!prevVal.trimmed().isEmpty())
                    combined.insert(fld, prevVal);
            }
            if (!existing.value(QStringLiteral("ocmeChannels")).toArray().isEmpty())
                combined.insert(QStringLiteral("ocmeChannels"), existing.value(QStringLiteral("ocmeChannels")));
            if (combined.value(QStringLiteral("title")).toString().trimmed().isEmpty()
                && !existing.value(QStringLiteral("title")).toString().trimmed().isEmpty()) {
                combined.insert(QStringLiteral("title"), existing.value(QStringLiteral("title")));
            }
            merged[*it] = combined;
        }
    }

    m_allVideos = merged;
    m_lastSyncedAt = !dbUpdatedAt.isEmpty() ? dbUpdatedAt : jsonUpdatedAt;

    // Migrate legacy plaintext vault-registry.json into encrypted SQLCipher and unlink plaintext file.
    if (hasJson) {
        const QString migrateTs = m_lastSyncedAt.isEmpty()
                                      ? QDateTime::currentDateTimeUtc().toString(Qt::ISODate)
                                      : m_lastSyncedAt;
        if (saveEncryptedCatalogAtomic(migrateTs)) {
            QFile::remove(m_registryPath);
        }
    }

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
    QVariantList out;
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
        const QString worldId = obj.value(QStringLiteral("worldId")).toString();
        const QString filePath = obj.value(QStringLiteral("filePath")).toString();
        const QString vaultPath = resolvePlayableVaultPath(obj);
        const QString contentDid = obj.value(QStringLiteral("ocmeContentDid")).toString();

        if (!q.isEmpty()) {
            const QString hay = (title + QLatin1Char(' ') + project + QLatin1Char(' ') + worldId + QLatin1Char(' ')
                                 + filePath + QLatin1Char(' ') + contentDid)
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

        QVariantMap row;
        row.insert(QStringLiteral("id"), obj.value(QStringLiteral("id")).toString());
        row.insert(QStringLiteral("sha256"), obj.value(QStringLiteral("sha256")).toString());
        row.insert(QStringLiteral("title"), title);
        row.insert(QStringLiteral("project"), project);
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
        out.append(row);
    }

    m_filteredVideos = out;
}

QString LocalVaultManager::resolveSyncToolPath() const {
    const QString envPath = qEnvironmentVariable("OMARCHY_VAULT_SYNC_BIN").trimmed();
    if (!envPath.isEmpty() && QFileInfo::exists(envPath))
        return envPath;
    const QString appBin = QCoreApplication::applicationDirPath() + QStringLiteral("/omarchy-vault-sync");
    if (QFileInfo::exists(appBin))
        return appBin;
    const QString localBin = QDir::homePath() + QStringLiteral("/.local/bin/omarchy-vault-sync");
    if (QFileInfo::exists(localBin))
        return localBin;
    const QString inPath = QStandardPaths::findExecutable(QStringLiteral("omarchy-vault-sync"));
    if (!inPath.isEmpty())
        return inPath;
    const QString devFallback = QDir::homePath() + QStringLiteral("/Projects/aimvc-omarchy/scripts/omarchy-vault-sync.py");
    if (QFileInfo::exists(devFallback))
        return devFallback;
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
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError) {
        if (proc->state() != QProcess::NotRunning)
            return;
        proc->deleteLater();
        if (m_syncProcess == proc)
            m_syncProcess = nullptr;
        if (m_rescanning) {
            m_rescanning = false;
            emit rescanningChanged();
            reloadRegistry();
        }
    });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int exitCode, QProcess::ExitStatus) {
                proc->deleteLater();
                if (m_syncProcess == proc)
                    m_syncProcess = nullptr;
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
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("OMARCHY_VAULT_ROOT"), m_vaultRoot);
    proc->setProcessEnvironment(env);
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
    QString matchedVaultPath;
    const SmartChannel *sc = m_backend->findSmartChannel(QString::fromLatin1(kVaultPlaylistId));
    for (int i = 0; i < m_allVideos.size(); ++i) {
        const QJsonObject obj = m_allVideos.at(i).toObject();
        const QString vp = resolvePlayableVaultPath(obj);
        const QString fp = obj.value(QStringLiteral("filePath")).toString();
        const QString id = obj.value(QStringLiteral("id")).toString();
        if (vp == target || fp == target || id == target) {
            matchedVaultPath = vp;
            if (sc) {
                const QString targetUrl = QUrl::fromLocalFile(vp).toString();
                for (int j = 0; j < sc->items.size(); ++j) {
                    const MediaItem &mi = sc->items.at(j);
                    if (mi.id == id || mi.sourceUri == targetUrl || mi.playableUrl == targetUrl) {
                        matchIdx = j;
                        break;
                    }
                }
            }
            if (matchIdx < 0)
                matchIdx = i;
            break;
        }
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
    int uploaded = 0;
    int queued = 0;
    for (const QJsonValue &v : m_allVideos) {
        const QString s = v.toObject().value(QStringLiteral("ocmeStatus")).toString();
        if (s == QStringLiteral("uploaded"))
            ++uploaded;
        else if (s == QStringLiteral("queued"))
            ++queued;
    }

    const QString nowIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    m_registryDoc.insert(QStringLiteral("schema"), QStringLiteral("omarchy.local-video-vault/v1"));
    m_registryDoc.insert(QStringLiteral("updatedAt"), nowIso);
    m_registryDoc.insert(QStringLiteral("vaultRoot"), m_vaultRoot);
    m_registryDoc.insert(QStringLiteral("totalVideos"), static_cast<int>(m_allVideos.size()));
    m_registryDoc.insert(QStringLiteral("uploadedCount"), uploaded);
    m_registryDoc.insert(QStringLiteral("queuedCount"), queued);
    m_registryDoc.insert(QStringLiteral("notUploadedCount"), qMax(0, static_cast<int>(m_allVideos.size()) - uploaded));
    m_registryDoc.insert(QStringLiteral("videos"), m_allVideos);

    QDir().mkpath(m_vaultRoot);
    // Persist strictly to SQLCipher-encrypted vault-catalog.db (zero plaintext JSON dumps).
    if (!saveEncryptedCatalogAtomic(nowIso))
        return false;

    m_totalCount = static_cast<int>(m_allVideos.size());
    m_uploadedCount = uploaded;
    m_notUploadedCount = qMax(0, m_totalCount - uploaded);
    m_lastSyncedAt = nowIso;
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

    const bool ok = writeRegistryAtomic();
    if (ok && m_backend) {
        m_backend->showToast(
            norm == QStringLiteral("uploaded")
                ? tr("Marked uploaded to OCME (%1 remaining)").arg(m_notUploadedCount)
                : tr("Marked pending OCME upload (%1 remaining)").arg(m_notUploadedCount),
            norm == QStringLiteral("uploaded") ? QStringLiteral("success") : QStringLiteral("info"));
    }
    return ok;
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
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError) {
        if (proc->state() != QProcess::NotRunning)
            return;
        proc->deleteLater();
        if (m_shareProcess == proc)
            m_shareProcess = nullptr;
        if (m_shareVaultBusy) {
            m_shareVaultBusy = false;
            m_shareVaultStatus.clear();
            m_shareVaultError = tr("Share Vault upload failed");
            emit shareVaultStateChanged();
        }
    });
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
        args << QStringLiteral("--pointer") << ptrCandidate;
    }
    if (!m_privacyLockDir.isEmpty())
        args << QStringLiteral("--privacy-lock-dir") << m_privacyLockDir;

    m_shareVaultBusy = true;
    m_shareVaultError.clear();
    m_shareVaultStatus = tr("Pulling & decrypting waiting Creator Cubi vault bundles...");
    emit shareVaultStateChanged();

    auto *proc = new QProcess(this);
    m_shareProcess = proc;
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError) {
        if (proc->state() != QProcess::NotRunning)
            return;
        proc->deleteLater();
        if (m_shareProcess == proc)
            m_shareProcess = nullptr;
        if (m_shareVaultBusy) {
            m_shareVaultBusy = false;
            m_shareVaultStatus.clear();
            m_shareVaultError = tr("Share Vault pull failed");
            emit shareVaultStateChanged();
        }
    });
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
