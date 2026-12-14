#include "linked_playlist_manager.h"

#include "backend.h"
#include "local_vault_manager.h"
#include "omarchy_kit/agent_mesh/privacy_shield_lock.hpp"
#include "omarchy_kit/core/fs_util.hpp"
#include "omarchy_kit/crypto/jcs_canonicalizer.hpp"
#include "omarchy_kit/crypto/pqc_primitives.hpp"
#include "omarchy_kit/crypto/vault_bundle.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <fcntl.h>
#include <openssl/crypto.h>
#include <sys/stat.h>
#include <unistd.h>
#if __has_include(<sqlcipher/sqlite3.h>)
#  include <sqlcipher/sqlite3.h>
#else
#  include <sqlite3.h>
#endif

using namespace OmarchyKit::Crypto;

namespace {

constexpr auto kSignedLinkedPlaylistSchemaV1 = "omarchy.signed-linked-playlist/v1";
constexpr auto kSmartLinkedPrefix = "smart-linked-";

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

bool isSafeItemId(const QString &value) {
    static const QRegularExpression re(QStringLiteral("\\Alpi_[A-Za-z0-9_-]{4,64}\\z"));
    return re.match(value).hasMatch();
}

bool isSafeVaultScope(const QString &value) {
    static const QRegularExpression re(QStringLiteral("\\A(?:op|org|dom):[A-Za-z0-9._-]{1,96}\\z"));
    return re.match(value).hasMatch();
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
    const QString h = u.host().toLower();
    if (scheme == QLatin1String("http")) {
        return h == QLatin1String("127.0.0.1") || h == QLatin1String("localhost") || h == QLatin1String("::1");
    }
    return false;
}

QByteArray mimeTypeForFileName(const QString &fileName) {
    const QString ext = QFileInfo(fileName).suffix().trimmed().toLower();
    if (ext == QLatin1String("mp4") || ext == QLatin1String("m4v"))
        return QByteArrayLiteral("video/mp4");
    if (ext == QLatin1String("webm"))
        return QByteArrayLiteral("video/webm");
    if (ext == QLatin1String("mkv"))
        return QByteArrayLiteral("video/x-matroska");
    if (ext == QLatin1String("mov"))
        return QByteArrayLiteral("video/quicktime");
    if (ext == QLatin1String("m4a"))
        return QByteArrayLiteral("audio/mp4");
    if (ext == QLatin1String("mp3"))
        return QByteArrayLiteral("audio/mpeg");
    if (ext == QLatin1String("flac"))
        return QByteArrayLiteral("audio/flac");
    if (ext == QLatin1String("wav"))
        return QByteArrayLiteral("audio/wav");
    return QByteArrayLiteral("video/mp4");
}

QString buildVaultStreamSlotId(const QString &playlistId, const QString &itemId) {
    QString raw = QStringLiteral("lp_") + playlistId.left(20) + QLatin1Char('_') + itemId.left(20);
    QString clean;
    clean.reserve(raw.size());
    for (const QChar c : raw) {
        const ushort u = c.unicode();
        const bool ok = (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z')
                        || (u >= '0' && u <= '9') || u == '_' || u == '-';
        clean.append(ok ? c : QLatin1Char('_'));
    }
    return clean.left(64);
}

// Repairs legacy 0644 files created when ownerOnly was accidentally passed as false,
// strictly checking non-symlink + regular file + current UID ownership first.
void ensureOwnerOnlyMode0600IfOwnedRegular(const QString &path) {
    const QByteArray raw = QFile::encodeName(path.trimmed());
    if (raw.isEmpty())
        return;
    const int fd = ::open(raw.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
        return;
    struct stat st {};
    if (::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == ::geteuid() && (st.st_mode & 0777) != 0600)
        (void)::fchmod(fd, 0600);
    ::close(fd);
}

bool isSafeExtractedPath(const QString &extractDir, const QString &pathOrRel, QString *fullPathOut) {
    const QString trimmed = pathOrRel.trimmed();
    if (trimmed.isEmpty() || trimmed.contains(QLatin1Char('\\')) || trimmed.contains(QChar(0)))
        return false;
    const QFileInfo rootFi(extractDir);
    const QString canonRoot = rootFi.canonicalFilePath();
    if (canonRoot.isEmpty() || rootFi.isSymLink())
        return false;

    QString rel = trimmed;
    if (trimmed.startsWith(QLatin1Char('/'))) {
        // `omarchy-vault vault-pull` emits canonicalized absolute paths under extractDir;
        // derive the relative suffix under canonRoot and enforce identical traversal & symlink guards.
        const QString prefix = canonRoot + QLatin1Char('/');
        if (!trimmed.startsWith(prefix))
            return false;
        rel = trimmed.mid(prefix.size());
    }
    const QStringList parts = rel.split(QLatin1Char('/'), Qt::KeepEmptyParts);
    for (const QString &part : parts) {
        if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String(".."))
            return false;
    }
    const QString candidate = QDir(canonRoot).filePath(rel);
    const QFileInfo candFi(candidate);
    if (!candFi.exists() || candFi.isSymLink() || !candFi.isFile())
        return false;
    const QString canonCand = candFi.canonicalFilePath();
    if (!canonCand.startsWith(canonRoot + QLatin1Char('/')))
        return false;
    if (fullPathOut)
        *fullPathOut = canonCand;
    return true;
}

QByteArray ed25519SeedToPkcs8Pem(const QByteArray &seed32) {
    static const QByteArray kPrefix = QByteArray::fromHex("302e020100300506032b657004220420");
    const QByteArray der = kPrefix + seed32;
    const QByteArray b64 = der.toBase64();
    QByteArray pem = "-----BEGIN PRIVATE KEY-----\n";
    for (int i = 0; i < b64.size(); i += 64) {
        pem += b64.mid(i, 64) + '\n';
    }
    pem += "-----END PRIVATE KEY-----\n";
    return pem;
}

QByteArray pkcs8PemToEd25519Seed32(const QString &pemText) {
    QString clean = pemText;
    clean.remove(QStringLiteral("-----BEGIN PRIVATE KEY-----"));
    clean.remove(QStringLiteral("-----END PRIVATE KEY-----"));
    clean.remove(QRegularExpression(QStringLiteral("\\s+")));
    const QByteArray der = QByteArray::fromBase64(clean.toLatin1());
    static const QByteArray kPrefix = QByteArray::fromHex("302e020100300506032b657004220420");
    if (der.size() != kPrefix.size() + 32 || !der.startsWith(kPrefix))
        return {};
    return der.mid(kPrefix.size(), 32);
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

QByteArray readVerifiedDbKeyHex(const QString &keyPath) {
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
    if (hex.size() == 64 && isLowerHex64(QString::fromLatin1(hex)))
        return hex;
    cleanseByteArray(hex);
    return {};
}

QByteArray loadOrCreateDbKeyHex(const QString &keyPath) {
    QByteArray existing = readVerifiedDbKeyHex(keyPath);
    if (!existing.isEmpty())
        return existing;

    QByteArray rawKey = randomBytes(32);
    QByteArray hexKey = rawKey.toHex();
    cleanseByteArray(rawKey);
    OmarchyKit::Core::FsUtil::ensurePrivateDir0700(QFileInfo(keyPath).absolutePath());
    const QByteArray rawPath = QFile::encodeName(keyPath);
    int wfd = ::open(rawPath.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (wfd < 0) {
        const int err = errno;
        cleanseByteArray(hexKey);
        if (err == EEXIST)
            return readVerifiedDbKeyHex(keyPath);
        return {};
    }
    (void)::fchmod(wfd, 0600);
    const bool ok = (::write(wfd, hexKey.constData(), static_cast<size_t>(hexKey.size())) == hexKey.size());
    if (ok)
        (void)::fsync(wfd);
    ::close(wfd);
    if (!ok) {
        cleanseByteArray(hexKey);
        return {};
    }
    return hexKey;
}

sqlite3 *openLinkedPlaylistsDb(const QString &dbPath, const QString &keyPath) {
    QByteArray keyHex = loadOrCreateDbKeyHex(keyPath);
    if (keyHex.size() != 64) {
        cleanseByteArray(keyHex);
        return nullptr;
    }
    OmarchyKit::Core::FsUtil::ensurePrivateDir0700(QFileInfo(dbPath).absolutePath());
    const QByteArray dbRaw = QFile::encodeName(dbPath);
    struct stat st {};
    if (::lstat(dbRaw.constData(), &st) == 0 && S_ISLNK(st.st_mode)) {
        cleanseByteArray(keyHex);
        return nullptr;
    }
    int preFd = ::open(dbRaw.constData(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (preFd < 0) {
        cleanseByteArray(keyHex);
        return nullptr;
    }
    struct stat preSt {};
    const bool validDb = (::fstat(preFd, &preSt) == 0 && S_ISREG(preSt.st_mode) && preSt.st_uid == ::geteuid());
    if (validDb)
        (void)::fchmod(preFd, 0600);
    ::close(preFd);
    if (!validDb) {
        cleanseByteArray(keyHex);
        return nullptr;
    }

    sqlite3 *db = nullptr;
    if (sqlite3_open_v2(dbRaw.constData(), &db, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
        if (db)
            sqlite3_close(db);
        cleanseByteArray(keyHex);
        return nullptr;
    }
    QByteArray pragmaKey = "PRAGMA key = \"x'" + keyHex + "'\";";
    cleanseByteArray(keyHex);
    const int rcKey = sqlite3_exec(db, pragmaKey.constData(), nullptr, nullptr, nullptr);
    cleanseByteArray(pragmaKey);
    if (rcKey != SQLITE_OK) {
        sqlite3_close(db);
        return nullptr;
    }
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
    sqlite3_busy_timeout(db, 3000);
    (void)::chmod(QFile::encodeName(dbPath + QStringLiteral("-wal")).constData(), 0600);
    (void)::chmod(QFile::encodeName(dbPath + QStringLiteral("-shm")).constData(), 0600);
    const char *ddl =
        "CREATE TABLE IF NOT EXISTS linked_playlists ("
        "  playlist_id TEXT PRIMARY KEY,"
        "  epoch INTEGER NOT NULL,"
        "  revision INTEGER NOT NULL,"
        "  manifest_sha256 TEXT NOT NULL,"
        "  author_pubkey_b64 TEXT NOT NULL,"
        "  signed_envelope_json TEXT NOT NULL,"
        "  sync_settings_json TEXT NOT NULL,"
        "  sync_seq INTEGER NOT NULL DEFAULT 0,"
        "  updated_at TEXT NOT NULL"
        ");";
    if (sqlite3_exec(db, ddl, nullptr, nullptr, nullptr) != SQLITE_OK) {
        sqlite3_close(db);
        return nullptr;
    }
    return db;
}

QString epochContextManifestSha(const QString &playlistId, qint64 epoch) {
    return sha256Hex(QStringLiteral("%1:epoch:%2").arg(playlistId).arg(epoch).toUtf8());
}

QString epochWrapBundleId(const QString &playlistId) {
    return QStringLiteral("vb_") + playlistId;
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
    m_dbPath = m_stateDir + QStringLiteral("/linked-playlists.db");
    m_dbKeyPath = m_stateDir + QStringLiteral("/.linked-playlists.key");
    m_deviceKeyPath = m_stateDir + QStringLiteral("/.linked-device.json");
    m_memberPubkeysPath = m_stateDir + QStringLiteral("/.member-pubkeys.json");
    m_stagingDir = defaultStagingDir();
    OmarchyKit::Core::FsUtil::ensurePrivateDir0700(m_stateDir);

    ensureDeviceIdentityReady();
    ensureDbReady();
    loadMemberPubkeys();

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
    cleanseByteArray(m_edPrivSeed32);
    m_xwingKeys.cleanse();
}

QString LinkedPlaylistManager::localXWingPubB64() const {
    return m_xwingKeys.isValid() ? QString::fromLatin1(m_xwingKeys.publicKey1216().toBase64()) : QString();
}

bool LinkedPlaylistManager::ensureDeviceIdentityReady() {
    if (m_edPrivSeed32.size() == 32 && m_xwingKeys.isValid() && !m_deviceKid.isEmpty())
        return true;

    ensureOwnerOnlyMode0600IfOwnedRegular(m_deviceKeyPath);
    const std::optional<QByteArray> existing =
        OmarchyKit::Core::FsUtil::readOwnedFileStrict(m_deviceKeyPath, /*requireOwnerOnlyMode=*/true, 16384);
    if (existing.has_value()) {
        const QJsonDocument doc = QJsonDocument::fromJson(*existing);
        if (doc.isObject()) {
            const QJsonObject obj = doc.object();
            const QString kid = obj.value(QStringLiteral("device_kid")).toString().trimmed();
            QByteArray edSeed = pkcs8PemToEd25519Seed32(obj.value(QStringLiteral("ed25519_private_pem")).toString());
            QByteArray xSeed = QByteArray::fromHex(obj.value(QStringLiteral("xwing_seed32_hex")).toString().trimmed().toLatin1());
            if (!kid.isEmpty() && edSeed.size() == 32 && xSeed.size() == 32) {
                XWingKem::KeyPair kp = XWingKem::deriveKeyPairFromSeed(xSeed);
                cleanseByteArray(xSeed);
                if (kp.isValid()) {
                    m_deviceKid = kid;
                    m_edPrivSeed32 = edSeed;
                    m_edPub32 = ed25519PublicFromSeed(edSeed);
                    m_edPubB64 = QString::fromLatin1(m_edPub32.toBase64());
                    m_xwingKeys = std::move(kp);
                    return true;
                }
            }
            cleanseByteArray(edSeed);
            cleanseByteArray(xSeed);
        }
    }

    Ed25519KeyPairRaw ed = generateEd25519KeypairRaw();
    XWingKem::KeyPair xw = XWingKem::generate();
    if (ed.seed32.size() != 32 || !xw.isValid())
        return false;

    const QString kid = QStringLiteral("dev_") + sha256Hex(ed.pubkey32).left(12);
    const QByteArray edPem = ed25519SeedToPkcs8Pem(ed.seed32);
    const QJsonObject doc{
        {QStringLiteral("schema"), QStringLiteral("omarchy.vault-device-key/v1")},
        {QStringLiteral("device_kid"), kid},
        {QStringLiteral("ed25519_pub_b64"), ed.pubkeyB64},
        {QStringLiteral("ed25519_private_pem"), QString::fromUtf8(edPem)},
        {QStringLiteral("xwing_spk_kid"), QStringLiteral("spk_") + kid},
        {QStringLiteral("xwing_seed32_hex"), QString::fromLatin1(xw.seed32.toHex())},
        {QStringLiteral("xwing_pub1216_b64"), QString::fromLatin1(xw.publicKey1216().toBase64())},
        {QStringLiteral("created_at"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
    };
    const QByteArray bytes = QJsonDocument(doc).toJson(QJsonDocument::Indented);
    if (!OmarchyKit::Core::FsUtil::writeAtomicFile(m_deviceKeyPath, bytes, /*ownerOnly=*/true))
        return false;

    m_deviceKid = kid;
    m_edPrivSeed32 = ed.seed32;
    m_edPub32 = ed.pubkey32;
    m_edPubB64 = ed.pubkeyB64;
    m_xwingKeys = std::move(xw);
    return true;
}

bool LinkedPlaylistManager::ensureDbReady() {
    sqlite3 *db = openLinkedPlaylistsDb(m_dbPath, m_dbKeyPath);
    if (!db)
        return false;
    sqlite3_close(db);
    return true;
}

void LinkedPlaylistManager::setPrivacyLockDir(const QString &lockDir) {
    m_privacyLockDir = lockDir.trimmed();
    if (m_backend && m_backend->vaultStreamProxy())
        m_backend->vaultStreamProxy()->setPrivacyLockDir(m_privacyLockDir);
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
    if (m_backend && m_backend->vaultStreamProxy())
        m_backend->vaultStreamProxy()->purgeAllSensitiveState();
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
    m_errorText = QStringLiteral("Paused: Privacy Shield (local_only) is active.");
    m_statusText.clear();
    rebuildViewModel();
    emit transfersChanged();
    emit playlistsChanged();
    emit statusChanged();
}

QJsonObject LinkedPlaylistManager::signManifest(const LinkedPlaylistV1 &manifest) const {
    const QByteArray canonical = manifest.canonicalJsonBytes();
    const QString manifestSha = sha256Hex(canonical);
    const QByteArray sig = signEd25519Raw(m_edPrivSeed32, canonical);
    return QJsonObject{
        {QStringLiteral("schema"), QString::fromLatin1(kSignedLinkedPlaylistSchemaV1)},
        {QStringLiteral("v"), 1},
        {QStringLiteral("manifest"), manifest.toJson()},
        {QStringLiteral("manifest_sha256"), manifestSha},
        {QStringLiteral("author_pubkey_b64"), m_edPubB64},
        {QStringLiteral("author_signature_b64"), QString::fromLatin1(sig.toBase64())},
    };
}

bool LinkedPlaylistManager::verifySignedManifestEnvelope(const QJsonObject &signedEnvelope,
                                                         const QString &pinnedAuthorPubB64,
                                                         const LinkedPlaylistV1 *previous,
                                                         LinkedPlaylistV1 *manifestOut,
                                                         QString *manifestShaOut,
                                                         QString *errorOut,
                                                         bool allowLoopback) const {
    if (signedEnvelope.value(QStringLiteral("schema")).toString() != QLatin1String(kSignedLinkedPlaylistSchemaV1)
        || signedEnvelope.value(QStringLiteral("v")).toInt() != 1) {
        if (errorOut) *errorOut = QStringLiteral("invalid_signed_manifest_schema");
        return false;
    }
    const QString envPubB64 = signedEnvelope.value(QStringLiteral("author_pubkey_b64")).toString().trimmed();
    if (pinnedAuthorPubB64.trimmed().isEmpty() || envPubB64 != pinnedAuthorPubB64.trimmed()) {
        if (errorOut) *errorOut = QStringLiteral("author_pubkey_mismatch");
        return false;
    }
    const QByteArray pub32 = QByteArray::fromBase64(envPubB64.toLatin1());
    const QByteArray sig64 = QByteArray::fromBase64(signedEnvelope.value(QStringLiteral("author_signature_b64")).toString().toLatin1());
    if (pub32.size() != 32 || sig64.size() != 64) {
        if (errorOut) *errorOut = QStringLiteral("invalid_ed25519_key_or_signature");
        return false;
    }

    QString parseErr;
    const auto parsed = LinkedPlaylistV1::fromJson(
        signedEnvelope.value(QStringLiteral("manifest")).toObject(),
        &parseErr,
        allowLoopback);
    if (!parsed.has_value()) {
        if (errorOut) *errorOut = parseErr.isEmpty() ? QStringLiteral("invalid_manifest") : parseErr;
        return false;
    }

    const QByteArray canonical = parsed->canonicalJsonBytes(&parseErr);
    if (canonical.isEmpty()) {
        if (errorOut) *errorOut = parseErr;
        return false;
    }
    const QString actualSha = sha256Hex(canonical);
    if (signedEnvelope.value(QStringLiteral("manifest_sha256")).toString() != actualSha) {
        if (errorOut) *errorOut = QStringLiteral("manifest_sha256_mismatch");
        return false;
    }
    if (!verifyEd25519Raw(pub32, canonical, sig64)) {
        if (errorOut) *errorOut = QStringLiteral("author_signature_invalid");
        return false;
    }

    bool authorIsMember = false;
    QString authorRole;
    for (const auto &m : parsed->members) {
        if (m.kid == parsed->authorKid) {
            authorIsMember = true;
            authorRole = m.role;
            break;
        }
    }
    if (!authorIsMember) {
        if (errorOut) *errorOut = QStringLiteral("author_not_in_members");
        return false;
    }
    if (parsed->syncMode == QLatin1String("single_owner") && authorRole != QLatin1String("owner")) {
        if (errorOut) *errorOut = QStringLiteral("one_way_read_only_subscriber");
        return false;
    }
    if (authorRole == QLatin1String("viewer") || authorRole == QLatin1String("curator_agent")) {
        if (errorOut) *errorOut = QStringLiteral("unauthorized_author_role");
        return false;
    }

    if (previous) {
        if (parsed->playlistId != previous->playlistId) {
            if (errorOut) *errorOut = QStringLiteral("playlist_id_mismatch");
            return false;
        }
        if (parsed->epoch < previous->epoch) {
            if (errorOut) *errorOut = QStringLiteral("monotonic_epoch_rollback_rejected");
            return false;
        }
        if (parsed->revision <= previous->revision) {
            if (errorOut) *errorOut = QStringLiteral("monotonic_revision_rollback_rejected");
            return false;
        }
        {
            const QString prevSha = previous->sha256Hex();
            if (!parsed->parentRevisionSha256.has_value() || *parsed->parentRevisionSha256 != prevSha) {
                if (errorOut) *errorOut = QStringLiteral("parent_revision_sha256_chain_broken");
                return false;
            }
        }
        if (authorRole != QLatin1String("owner")) {
            if (parsed->epoch != previous->epoch) {
                if (errorOut) *errorOut = QStringLiteral("unauthorized_epoch_bump");
                return false;
            }
            const auto prevCanonMembers = OmarchyKit::Crypto::JcsCanonicalizer::canonicalize(previous->toJson().value(QStringLiteral("members")));
            const auto nextCanonMembers = OmarchyKit::Crypto::JcsCanonicalizer::canonicalize(parsed->toJson().value(QStringLiteral("members")));
            if (prevCanonMembers != nextCanonMembers) {
                if (errorOut) *errorOut = QStringLiteral("unauthorized_members_mutation");
                return false;
            }
        }
        if (previous->syncMode == QLatin1String("single_owner")) {
            if (parsed->syncMode != QLatin1String("single_owner")) {
                if (errorOut) *errorOut = QStringLiteral("one_way_read_only_subscriber");
                return false;
            }
            QString prevOwnerKid;
            for (const auto &m : previous->members) {
                if (m.role == QLatin1String("owner")) {
                    prevOwnerKid = m.kid;
                    break;
                }
            }
            if (!prevOwnerKid.isEmpty() && parsed->authorKid != prevOwnerKid) {
                if (errorOut) *errorOut = QStringLiteral("one_way_read_only_subscriber");
                return false;
            }
        }
        // Sticky tombstones: previously tombstoned item IDs must never be dropped.
        QSet<QString> nextTombs;
        for (const auto &t : parsed->tombstones)
            nextTombs.insert(t.itemId);
        for (const auto &pt : previous->tombstones) {
            if (!nextTombs.contains(pt.itemId)) {
                if (errorOut) *errorOut = QStringLiteral("sticky_tombstone_removed");
                return false;
            }
        }
    }

    if (manifestOut) *manifestOut = *parsed;
    if (manifestShaOut) *manifestShaOut = actualSha;
    return true;
}

std::optional<QByteArray> LinkedPlaylistManager::unwrapLocalEpochDek(const LinkedPlaylistV1 &lp, QString *errorOut) const {
    if (!m_xwingKeys.isValid()) {
        if (errorOut) *errorOut = QStringLiteral("local_xwing_key_unavailable");
        return std::nullopt;
    }
    for (const auto &m : lp.members) {
        if (m.kid == m_deviceKid) {
            return VaultBundleCrypto::unwrapDekForRecipientXWing(
                m.wrappedEpochDekB64,
                m_xwingKeys,
                epochWrapBundleId(lp.playlistId),
                epochContextManifestSha(lp.playlistId, lp.epoch),
                errorOut);
        }
    }
    if (errorOut) *errorOut = QStringLiteral("local_device_not_in_playlist_members");
    return std::nullopt;
}

bool LinkedPlaylistManager::persistPlaylistRecord(const QJsonObject &signedEnvelope,
                                                  const QString &pinnedAuthorPubB64,
                                                  const PlaylistSyncSettingsV1 &settings) {
    const QJsonObject mObj = signedEnvelope.value(QStringLiteral("manifest")).toObject();
    const QString pid = mObj.value(QStringLiteral("playlist_id")).toString();
    const qint64 epoch = mObj.value(QStringLiteral("epoch")).toInteger(1);
    const qint64 revision = mObj.value(QStringLiteral("revision")).toInteger(1);
    const QString manifestSha = signedEnvelope.value(QStringLiteral("manifest_sha256")).toString();
    const QString updatedAt = mObj.value(QStringLiteral("updated_at")).toString();

    sqlite3 *db = openLinkedPlaylistsDb(m_dbPath, m_dbKeyPath);
    if (!db)
        return false;

    const QByteArray pidUtf8 = pid.toUtf8();
    const QByteArray shaUtf8 = manifestSha.toUtf8();
    const QByteArray pubUtf8 = pinnedAuthorPubB64.toUtf8();
    const QByteArray envUtf8 = QJsonDocument(signedEnvelope).toJson(QJsonDocument::Compact);
    const QByteArray setUtf8 = settings.canonicalJsonBytes();
    const QByteArray updUtf8 = updatedAt.toUtf8();

    sqlite3_stmt *stmt = nullptr;
    bool ok = false;
    if (sqlite3_prepare_v2(
            db,
            "INSERT OR REPLACE INTO linked_playlists "
            "(playlist_id, epoch, revision, manifest_sha256, author_pubkey_b64, signed_envelope_json, sync_settings_json, sync_seq, updated_at) "
            "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, COALESCE((SELECT sync_seq FROM linked_playlists WHERE playlist_id = ?1), 0) + 1, ?8)",
            -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, pidUtf8.constData(), static_cast<int>(pidUtf8.size()), SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 2, epoch);
        sqlite3_bind_int64(stmt, 3, revision);
        sqlite3_bind_text(stmt, 4, shaUtf8.constData(), static_cast<int>(shaUtf8.size()), SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 5, pubUtf8.constData(), static_cast<int>(pubUtf8.size()), SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 6, envUtf8.constData(), static_cast<int>(envUtf8.size()), SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 7, setUtf8.constData(), static_cast<int>(setUtf8.size()), SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 8, updUtf8.constData(), static_cast<int>(updUtf8.size()), SQLITE_TRANSIENT);
        ok = (sqlite3_step(stmt) == SQLITE_DONE);
        sqlite3_finalize(stmt);
    }
    sqlite3_close(db);
    return ok;
}

void LinkedPlaylistManager::loadFromDb() {
    m_playlists.clear();
    m_signedEnvelopes.clear();
    m_pinnedAuthorPubs.clear();
    m_syncSettings.clear();

    if (!QFileInfo::exists(m_dbPath))
        return;
    sqlite3 *db = openLinkedPlaylistsDb(m_dbPath, m_dbKeyPath);
    if (!db)
        return;

    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(
            db,
            "SELECT playlist_id, author_pubkey_b64, signed_envelope_json, sync_settings_json FROM linked_playlists ORDER BY updated_at DESC, playlist_id ASC",
            -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *pubTxt = reinterpret_cast<const char *>(sqlite3_column_text(stmt, 1));
            const char *envTxt = reinterpret_cast<const char *>(sqlite3_column_text(stmt, 2));
            const char *setTxt = reinterpret_cast<const char *>(sqlite3_column_text(stmt, 3));
            if (!pubTxt || !envTxt)
                continue;
            const QString pinnedPub = QString::fromUtf8(pubTxt);
            const QJsonDocument envDoc = QJsonDocument::fromJson(QByteArray(envTxt));
            if (!envDoc.isObject())
                continue;
            const QJsonObject envObj = envDoc.object();
            LinkedPlaylistV1 lp;
            if (!verifySignedManifestEnvelope(envObj, pinnedPub, nullptr, &lp, nullptr, nullptr, /*allowLoopback=*/true))
                continue;
            m_playlists.append(lp);
            m_signedEnvelopes.insert(lp.playlistId, envObj);
            m_pinnedAuthorPubs.insert(lp.playlistId, pinnedPub);
            PlaylistSyncSettingsV1 settings = PlaylistSyncSettingsV1::defaultForPlaylist(lp.playlistId);
            if (setTxt) {
                const QJsonDocument sDoc = QJsonDocument::fromJson(QByteArray(setTxt));
                if (sDoc.isObject()) {
                    const auto parsedSet = PlaylistSyncSettingsV1::fromJson(sDoc.object());
                    if (parsedSet.has_value() && parsedSet->playlistId == lp.playlistId)
                        settings = *parsedSet;
                }
            }
            m_syncSettings.insert(lp.playlistId, settings);
        }
        sqlite3_finalize(stmt);
    }
    sqlite3_close(db);
}

void LinkedPlaylistManager::reload() {
    loadMemberPubkeys();
    loadFromDb();
    refreshHydrationFromLocalVault();
    rebuildViewModel();
    emit playlistsChanged();
    emit transfersChanged();
}

void LinkedPlaylistManager::loadMemberPubkeys() {
    m_memberXWingPubs.clear();
    if (m_memberPubkeysPath.isEmpty())
        return;
    ensureOwnerOnlyMode0600IfOwnedRegular(m_memberPubkeysPath);
    const auto raw = OmarchyKit::Core::FsUtil::readOwnedFileStrict(m_memberPubkeysPath, /*requireOwnerOnlyMode=*/true, 262144);
    if (!raw.has_value())
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(*raw);
    if (!doc.isObject())
        return;
    const QJsonObject obj = doc.object();
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        const QString kid = it.key().trimmed();
        const QString pubB64 = it.value().toString().trimmed();
        if (!kid.isEmpty() && !pubB64.isEmpty())
            m_memberXWingPubs.insert(kid, pubB64);
    }
}

bool LinkedPlaylistManager::saveMemberPubkeysAtomic() {
    if (m_memberPubkeysPath.isEmpty())
        return false;
    QJsonObject obj;
    for (auto it = m_memberXWingPubs.constBegin(); it != m_memberXWingPubs.constEnd(); ++it)
        obj.insert(it.key(), it.value());
    return OmarchyKit::Core::FsUtil::writeAtomicFile(
        m_memberPubkeysPath,
        QJsonDocument(obj).toJson(QJsonDocument::Compact),
        /*ownerOnly=*/true);
}

void LinkedPlaylistManager::syncSmartChannelForPlaylist(const LinkedPlaylistV1 &lp) {
    if (!m_backend)
        return;

    QHash<QString, QString> shaToLocalPath;
    if (m_vault) {
        for (const QString &sha : m_vault->allKnownSha256s()) {
            const auto entry = m_vault->resolveOpaqueContentRef(sha);
            if (entry.has_value()) {
                QString p = entry->value(QStringLiteral("vaultPath")).toString().trimmed();
                if (p.isEmpty() || !QFileInfo::exists(p))
                    p = entry->value(QStringLiteral("filePath")).toString().trimmed();
                if (!p.isEmpty() && QFileInfo::exists(p))
                    shaToLocalPath.insert(sha, p);
            }
        }
    }

    SmartChannel sc;
    sc.id = QString::fromLatin1(kSmartLinkedPrefix) + lp.playlistId;
    sc.title = lp.title;
    sc.subtitle = QStringLiteral("Linked %1 · %2 items · rev %3")
                      .arg(lp.syncMode == QLatin1String("single_owner") ? QStringLiteral("One-Way") : QStringLiteral("Shared"))
                      .arg(lp.items.size())
                      .arg(lp.revision);
    sc.description = QStringLiteral("Synchronized encrypted archive playlist (%1)").arg(lp.playlistId);
    sc.genre = QStringLiteral("Linked Vault");
    sc.mood = QStringLiteral("Studio");
    sc.folder = QStringLiteral("Linked Playlists");
    sc.tags = {QStringLiteral("linked"), QStringLiteral("vault"), lp.syncMode};
    sc.playMode = QStringLiteral("sequential");
    sc.connectors = {QStringLiteral("local")};

    for (const auto &it : lp.items) {
        if (!it.sha256.has_value())
            continue;
        const QString localPath = shaToLocalPath.value(it.sha256->toLower());
        if (localPath.isEmpty())
            continue;
        MediaItem mi;
        mi.id = it.itemId;
        mi.connector = QStringLiteral("local");
        mi.title = it.title;
        mi.creator = lp.cubiDomain;
        mi.durationSec = qMax(0, static_cast<int>(it.durationMs / 1000));
        mi.sourceUri = QUrl::fromLocalFile(localPath).toString();
        mi.playableUrl = mi.sourceUri;
        mi.channelRef = lp.playlistId;
        mi.live = false;
        sc.items.append(mi);
    }

    if (!sc.items.isEmpty())
        m_backend->saveSmartChannel(sc);
}

bool LinkedPlaylistManager::saveManifestAtomic(const LinkedPlaylistV1 &manifest, QString *errorOut) {
    if (!ensureDeviceIdentityReady()) {
        if (errorOut) *errorOut = QStringLiteral("device_identity_unavailable");
        return false;
    }
    const QJsonObject signedEnv = signManifest(manifest);
    return saveSignedManifestRecord(signedEnv, m_edPubB64, errorOut);
}

bool LinkedPlaylistManager::saveSignedManifestRecord(const QJsonObject &signedEnvelope,
                                                     const QString &pinnedAuthorPubB64,
                                                     QString *errorOut) {
    LinkedPlaylistV1 validated;
    if (!verifySignedManifestEnvelope(signedEnvelope, pinnedAuthorPubB64, nullptr, &validated, nullptr, errorOut, /*allowLoopback=*/true))
        return false;
    PlaylistSyncSettingsV1 settings = m_syncSettings.contains(validated.playlistId)
                                          ? m_syncSettings.value(validated.playlistId)
                                          : PlaylistSyncSettingsV1::defaultForPlaylist(validated.playlistId);
    if (!persistPlaylistRecord(signedEnvelope, pinnedAuthorPubB64, settings)) {
        if (errorOut) *errorOut = QStringLiteral("failed_to_persist_linked_playlist");
        return false;
    }
    return true;
}

bool LinkedPlaylistManager::saveSyncSettingsAtomic(const PlaylistSyncSettingsV1 &settings, QString *errorOut) {
    if (!isSafePlaylistId(settings.playlistId)) {
        if (errorOut) *errorOut = QStringLiteral("invalid_playlist_id");
        return false;
    }
    if (!m_signedEnvelopes.contains(settings.playlistId)) {
        if (errorOut) *errorOut = QStringLiteral("playlist_not_found");
        return false;
    }
    if (!persistPlaylistRecord(
            m_signedEnvelopes.value(settings.playlistId),
            m_pinnedAuthorPubs.value(settings.playlistId),
            settings)) {
        if (errorOut) *errorOut = QStringLiteral("failed_to_save_sync_settings");
        return false;
    }
    m_syncSettings.insert(settings.playlistId, settings);
    return true;
}

QVariantMap LinkedPlaylistManager::createLinkedPlaylist(const QString &title,
                                                        const QString &cubiDomainId,
                                                        const QStringList &memberKids,
                                                        const QString &syncMode) {
    QJsonArray members;
    for (const QString &kid : memberKids) {
        const QString clean = kid.trimmed();
        if (!clean.isEmpty() && clean != m_deviceKid) {
            members.append(QJsonObject{
                {QStringLiteral("kid"), clean},
                {QStringLiteral("role"), QStringLiteral("viewer")},
                {QStringLiteral("label"), clean},
            });
        }
    }
    const QString dom = cubiDomainId.trimmed().isEmpty() ? QStringLiteral("dom_local") : cubiDomainId.trimmed();
    return createOneWayPlaylistWithMembers(title, QStringLiteral("vault.local"), dom, members, syncMode);
}

QVariantMap LinkedPlaylistManager::createOneWayPlaylistWithMembers(const QString &title,
                                                                  const QString &cubiDomain,
                                                                  const QString &domainId,
                                                                  const QJsonArray &viewerMembers,
                                                                  const QString &syncMode,
                                                                  const QString &playlistIdOverride) {
    if (!ensureDeviceIdentityReady())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("device_identity_unavailable")}};

    const QString cleanTitle = title.trimmed();
    if (cleanTitle.isEmpty() || cleanTitle.size() > 200)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_playlist_title")}};

    const QString mode = syncMode.trimmed().isEmpty() ? QStringLiteral("single_owner") : syncMode.trimmed();
    if (mode != QLatin1String("single_owner") && mode != QLatin1String("collaborative_append") && mode != QLatin1String("collaborative_full"))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_sync_mode")}};

    QString pid = playlistIdOverride.trimmed();
    if (pid.isEmpty()) {
        const QString hex = QUuid::createUuid().toString(QUuid::Id128);
        pid = QStringLiteral("lp_") + hex.left(20);
    }
    if (!isSafePlaylistId(pid))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_playlist_id")}};

    QByteArray epochDek32 = randomBytes(32);
    SecretByteArrayGuard dekGuard(epochDek32);
    const QString ctxSha = epochContextManifestSha(pid, 1);

    LinkedPlaylistV1 lp;
    lp.playlistId = pid;
    lp.title = cleanTitle;
    lp.cubiDomain = cubiDomain.trimmed().isEmpty() ? QStringLiteral("vault.local") : cubiDomain.trimmed();
    lp.domainId = domainId.trimmed().isEmpty() ? QStringLiteral("dom_local") : domainId.trimmed();
    lp.epoch = 1;
    lp.revision = 1;
    lp.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    lp.authorKid = m_deviceKid;
    lp.syncMode = mode;

    QString wrapErr;
    const auto ownerWrapped = VaultBundleCrypto::wrapDekForRecipientXWing(
        epochDek32, m_xwingKeys.publicKey1216(), epochWrapBundleId(pid), ctxSha, {}, {}, &wrapErr);
    if (!ownerWrapped.has_value())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), wrapErr}};

    LinkedPlaylistMemberV1 owner;
    owner.kid = m_deviceKid;
    owner.role = QStringLiteral("owner");
    owner.label = QStringLiteral("ozzy.local");
    owner.xwingSpkKid = QStringLiteral("spk_") + m_deviceKid;
    owner.wrappedEpochDekB64 = *ownerWrapped;
    lp.members.append(owner);

    for (const QJsonValue &mv : viewerMembers) {
        const QJsonObject mo = mv.toObject();
        const QString kid = mo.value(QStringLiteral("kid")).toString().trimmed();
        const QString pubB64 = mo.value(QStringLiteral("xwing_pub1216_b64")).toString(
            mo.value(QStringLiteral("xwing_pub_b64")).toString()).trimmed();
        if (kid.isEmpty() || !isSafeCliId(kid) || kid == m_deviceKid)
            continue;
        QByteArray pub1216 = QByteArray::fromBase64(pubB64.toLatin1());
        if (pub1216.size() != XWingKem::kPublicKeyBytes) {
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("member_missing_valid_1216B_xwing_pubkey")}};
        }
        const auto wrapped = VaultBundleCrypto::wrapDekForRecipientXWing(
            epochDek32, pub1216, epochWrapBundleId(pid), ctxSha, {}, {}, &wrapErr);
        if (!wrapped.has_value())
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), wrapErr}};
        m_memberXWingPubs.insert(kid, pubB64);
        LinkedPlaylistMemberV1 mem;
        mem.kid = kid;
        mem.role = (mode == QLatin1String("single_owner"))
                       ? QStringLiteral("viewer")
                       : mo.value(QStringLiteral("role")).toString(QStringLiteral("viewer"));
        mem.label = mo.value(QStringLiteral("label")).toString(
            mo.value(QStringLiteral("display_name")).toString(kid));
        mem.xwingSpkKid = mo.value(QStringLiteral("xwing_spk_kid")).toString(QStringLiteral("spk_") + kid);
        mem.wrappedEpochDekB64 = *wrapped;
        lp.members.append(mem);
    }

    QString saveErr;
    if (!saveManifestAtomic(lp, &saveErr))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), saveErr}};
    (void)saveMemberPubkeysAtomic();

    reload();
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("playlistId"), pid},
        {QStringLiteral("syncMode"), lp.syncMode},
        {QStringLiteral("epoch"), lp.epoch},
        {QStringLiteral("revision"), lp.revision},
        {QStringLiteral("authorKid"), lp.authorKid},
        {QStringLiteral("authorPubkeyB64"), m_edPubB64},
        {QStringLiteral("signedManifest"), m_signedEnvelopes.value(pid)},
    };
}

QVariantMap LinkedPlaylistManager::addVaultItemsToPlaylist(const QString &playlistId,
                                                           const QStringList &refsOrShas,
                                                           const QString &vaultUrl,
                                                           const QString &vaultScope,
                                                           bool allowLoopback) {
    if (isPrivacyShieldBlockingEgress())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("privacy_shield_egress_blocked")}};
    if (!m_vault)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("vault_unavailable")}};

    const QString pid = playlistId.trimmed();
    int foundIdx = -1;
    for (int i = 0; i < m_playlists.size(); ++i) {
        if (m_playlists.at(i).playlistId == pid) {
            foundIdx = i;
            break;
        }
    }
    if (foundIdx < 0)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("playlist_not_found")}};

    LinkedPlaylistV1 next = m_playlists.at(foundIdx);
    bool isOwner = false;
    for (const auto &m : next.members) {
        if (m.kid == m_deviceKid && m.role == QLatin1String("owner")) {
            isOwner = true;
            break;
        }
    }
    if (next.syncMode == QLatin1String("single_owner") && !isOwner) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("one_way_read_only_subscriber")}};
    }

    QString dekErr;
    auto epochDekOpt = unwrapLocalEpochDek(next, &dekErr);
    if (!epochDekOpt.has_value())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), dekErr}};
    QByteArray epochDek32 = *epochDekOpt;
    SecretByteArrayGuard dekGuard(epochDek32);

    const QString cli = resolveVaultCliPath();
    const bool useRemoteVault = !vaultUrl.trimmed().isEmpty();
    if (useRemoteVault && (!isSafeCliUrl(vaultUrl) || cli.isEmpty()))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("vault_cli_or_url_unavailable")}};

    QStringList aclKids;
    for (const auto &m : next.members)
        aclKids.append(m.kid);

    QSet<QString> existingShas;
    for (const auto &it : next.items) {
        if (it.sha256.has_value())
            existingShas.insert(it.sha256->toLower());
    }

    int addedCount = 0;
    const QString prevSha = next.sha256Hex();
    for (const QString &ref : refsOrShas) {
        const auto entryOpt = m_vault->resolveOpaqueContentRef(ref);
        if (!entryOpt.has_value())
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("vault_item_not_found")}};
        const QJsonObject entry = *entryOpt;
        const QString sha = entry.value(QStringLiteral("sha256")).toString().trimmed().toLower();
        if (!isLowerHex64(sha))
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_item_sha256")}};
        if (existingShas.contains(sha))
            continue;

        QString localPath = entry.value(QStringLiteral("vaultPath")).toString().trimmed();
        if (localPath.isEmpty() || !QFileInfo::exists(localPath))
            localPath = entry.value(QStringLiteral("filePath")).toString().trimmed();
        const QFileInfo fi(localPath);
        if (localPath.isEmpty() || !fi.exists() || !fi.isFile() || fi.isSymLink())
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("vault_file_missing_or_unsafe")}};

        const QString itemId = QStringLiteral("lpi_") + sha.left(12);
        QByteArray itemDek32 = randomBytes(32);
        SecretByteArrayGuard itemDekGuard(itemDek32);

        LinkedPlaylistVaultRefV1 vref;
        if (useRemoteVault) {
            const QString bundleId = QStringLiteral("vb_") + QUuid::createUuid().toString(QUuid::Id128).left(20);
            const QString scope = vaultScope.trimmed().isEmpty() ? QStringLiteral("op:local") : vaultScope.trimmed();

            QProcess proc;
            QStringList args{
                QStringLiteral("vault-send"),
                QStringLiteral("--vault-url"), vaultUrl.trimmed(),
                QStringLiteral("--vault-scope"), scope,
                QStringLiteral("--key"), m_deviceKeyPath,
                QStringLiteral("--recipient-pub-b64"), localXWingPubB64(),
                QStringLiteral("--acl-kids"), aclKids.join(QLatin1Char(',')),
                QStringLiteral("--bundle-id"), bundleId,
                QStringLiteral("--label"), entry.value(QStringLiteral("title")).toString().left(120),
            };
            if (!m_privacyLockDir.isEmpty())
                args << QStringLiteral("--privacy-lock-dir") << m_privacyLockDir;
            if (allowLoopback)
                args << QStringLiteral("--allow-loopback");
            args << QStringLiteral("--") << fi.canonicalFilePath();
            proc.start(cli, args);
            if (!proc.waitForFinished(120000) || proc.exitCode() != 0) {
                return {
                    {QStringLiteral("ok"), false},
                    {QStringLiteral("error"), QString::fromUtf8(proc.readAllStandardError()).trimmed()},
                };
            }
            const QJsonObject outObj = QJsonDocument::fromJson(proc.readAllStandardOutput()).object();
            const QJsonObject ptrObj = outObj.value(QStringLiteral("pointer")).toObject();
            const QString wrappedForOwner = ptrObj.value(QStringLiteral("wrapped_dek_b64")).toString();
            const QString realManifestSha = ptrObj.value(QStringLiteral("manifest_sha256")).toString();
            const auto unwrappedActual = VaultBundleCrypto::unwrapDekForRecipientXWing(
                wrappedForOwner, m_xwingKeys, bundleId, realManifestSha);
            if (!unwrappedActual.has_value())
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("failed_to_unwrap_uploaded_dek")}};

            QByteArray actualDek = *unwrappedActual;
            SecretByteArrayGuard actualGuard(actualDek);
            const auto epochWrapped = MediaCompanionCrypto::wrapItemDekWithEpochDek(
                epochDek32, actualDek, pid, next.epoch, itemId);
            if (!epochWrapped.has_value())
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("epoch_item_wrap_failed")}};

            vref.bundleId = bundleId;
            vref.grantUrl = ptrObj.value(QStringLiteral("grant_url")).toString();
            vref.manifestSha256 = realManifestSha;
            vref.ciphertextMerkleSha256 = ptrObj.value(QStringLiteral("ciphertext_merkle_sha256")).toString();
            vref.chunkSizeBytes = ptrObj.value(QStringLiteral("chunk_size_bytes")).toInteger(524288);
            vref.totalChunks = ptrObj.value(QStringLiteral("total_chunks")).toInteger(1);
            vref.totalCiphertextBytes = ptrObj.value(QStringLiteral("total_ciphertext_bytes")).toInteger(0);
            vref.epochWrappedItemDekB64 = *epochWrapped;
            const qint64 plaintextTotal = outObj.value(QStringLiteral("plaintext_total_bytes")).toInteger(0);
            if (plaintextTotal > 0)
                vref.plaintextTotalBytes = plaintextTotal;
            const QJsonObject entryOffsets = outObj.value(QStringLiteral("entry_offsets")).toObject();
            QJsonObject matchedOffset = entryOffsets.value(fi.fileName()).toObject();
            if (matchedOffset.isEmpty() && !entryOffsets.isEmpty()) {
                for (auto eIt = entryOffsets.constBegin(); eIt != entryOffsets.constEnd(); ++eIt) {
                    const QJsonObject cand = eIt.value().toObject();
                    if (cand.value(QStringLiteral("sha256")).toString().trimmed().compare(sha, Qt::CaseInsensitive) == 0) {
                        matchedOffset = cand;
                        break;
                    }
                }
                if (matchedOffset.isEmpty())
                    matchedOffset = entryOffsets.constBegin().value().toObject();
            }
            const qint64 offBytes = matchedOffset.value(QStringLiteral("offsetBytes")).toInteger(-1);
            const qint64 lenBytes = matchedOffset.value(QStringLiteral("lengthBytes")).toInteger(0);
            if (offBytes >= 0 && lenBytes > 0) {
                vref.payloadOffsetBytes = offBytes;
                vref.payloadLengthBytes = lenBytes;
            }
            vref.mimeType = QString::fromLatin1(mimeTypeForFileName(fi.fileName()));
        } else {
            const auto epochWrapped = MediaCompanionCrypto::wrapItemDekWithEpochDek(
                epochDek32, itemDek32, pid, next.epoch, itemId);
            if (!epochWrapped.has_value())
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("epoch_item_wrap_failed")}};
            vref.bundleId = QStringLiteral("vb_") + sha.left(20);
            vref.grantUrl = QStringLiteral("https://") + next.cubiDomain + QStringLiteral("/v1/vault/bundles/") + vref.bundleId + QStringLiteral("/grants");
            vref.manifestSha256 = sha;
            vref.ciphertextMerkleSha256 = sha;
            vref.chunkSizeBytes = 524288;
            vref.totalChunks = 1;
            vref.totalCiphertextBytes = qMax<qint64>(1024, fi.size() + 16);
            vref.epochWrappedItemDekB64 = *epochWrapped;
            if (fi.size() > 0) {
                vref.plaintextTotalBytes = fi.size();
                vref.payloadOffsetBytes = 0;
                vref.payloadLengthBytes = fi.size();
            }
            vref.mimeType = QString::fromLatin1(mimeTypeForFileName(fi.fileName()));
        }

        LinkedPlaylistItemV1 item;
        item.itemId = itemId;
        item.orderKey = QStringLiteral("a%1").arg(next.items.size(), 4, 10, QLatin1Char('0'));
        item.addedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        item.addedByKid = m_deviceKid;
        item.kind = QStringLiteral("vault_blob");
        item.title = entry.value(QStringLiteral("title")).toString(fi.completeBaseName()).left(256);
        item.durationMs = qRound(entry.value(QStringLiteral("durationSec")).toDouble(0.0) * 1000.0);
        item.sha256 = sha;
        const QString tg = entry.value(QStringLiteral("takeGroupId")).toString().trimmed();
        if (!tg.isEmpty())
            item.takeGroupId = tg;
        const int tn = entry.value(QStringLiteral("takeNumber")).toInt(0);
        if (tn > 0)
            item.takeNumber = tn;
        item.workflowStatus = QStringLiteral("approved");
        item.vaultRef = vref;

        next.items.append(item);
        existingShas.insert(sha);
        ++addedCount;
    }

    if (addedCount > 0) {
        next.revision += 1;
        next.parentRevisionSha256 = prevSha;
        next.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        next.authorKid = m_deviceKid;
        QString saveErr;
        if (!saveManifestAtomic(next, &saveErr))
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), saveErr}};
        reload();
        syncSmartChannelForPlaylist(next);
    }

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("playlistId"), pid},
        {QStringLiteral("addedCount"), addedCount},
        {QStringLiteral("epoch"), next.epoch},
        {QStringLiteral("revision"), next.revision},
        {QStringLiteral("signedManifest"), m_signedEnvelopes.value(pid)},
    };
}

QVariantMap LinkedPlaylistManager::acceptOrSyncSignedManifest(const QJsonObject &signedEnvelope,
                                                              const QString &pinnedAuthorPubB64,
                                                              const QString &vaultUrl,
                                                              const QString &vaultScope,
                                                              bool allowLoopback,
                                                              bool pullBlobsNow) {
    if (isPrivacyShieldBlockingEgress())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("privacy_shield_egress_blocked")}};
    if (!ensureDeviceIdentityReady())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("device_identity_unavailable")}};

    const QString pid = signedEnvelope.value(QStringLiteral("manifest")).toObject().value(QStringLiteral("playlist_id")).toString();
    const LinkedPlaylistV1 *prevPtr = nullptr;
    for (const auto &existing : m_playlists) {
        if (existing.playlistId == pid) {
            prevPtr = &existing;
            break;
        }
    }
    const QString effectivePin = prevPtr ? m_pinnedAuthorPubs.value(pid, pinnedAuthorPubB64) : pinnedAuthorPubB64;

    LinkedPlaylistV1 verified;
    QString manifestSha;
    QString verifyErr;
    if (!verifySignedManifestEnvelope(signedEnvelope, effectivePin, prevPtr, &verified, &manifestSha, &verifyErr, allowLoopback)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), verifyErr}};
    }

    QString dekErr;
    auto epochDekOpt = unwrapLocalEpochDek(verified, &dekErr);
    if (!epochDekOpt.has_value())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), dekErr}};
    QByteArray epochDek32 = *epochDekOpt;
    SecretByteArrayGuard dekGuard(epochDek32);

    PlaylistSyncSettingsV1 settings = m_syncSettings.contains(pid)
                                          ? m_syncSettings.value(pid)
                                          : PlaylistSyncSettingsV1::defaultForPlaylist(pid);
    if (!persistPlaylistRecord(signedEnvelope, effectivePin, settings))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("failed_to_persist_linked_playlist")}};

    QSet<QString> localShas;
    if (m_vault) {
        for (const QString &s : m_vault->allKnownSha256s())
            localShas.insert(s.toLower());
    }

    int pulledCount = 0;
    int skippedDedup = 0;
    QStringList pulledFiles;

    if (pullBlobsNow && !vaultUrl.trimmed().isEmpty()) {
        if (!isSafeCliUrl(vaultUrl))
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unsafe_vault_url")}};
        const QString cli = resolveVaultCliPath();
        if (cli.isEmpty())
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("vault_cli_unavailable")}};

        const QString vaultRoot = m_vault ? m_vault->vaultRootPath() : (QDir::homePath() + QStringLiteral("/Media/omarchy-vault"));
        const QString destRoot = vaultRoot + QStringLiteral("/incoming/") + pid;
        OmarchyKit::Core::FsUtil::ensurePrivateDir0700(destRoot);

        for (const auto &item : verified.items) {
            if (isPrivacyShieldBlockingEgress())
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("privacy_shield_egress_blocked")}};
            if (item.kind != QLatin1String("vault_blob") || !item.vaultRef.has_value())
                continue;
            const QString itemSha = item.sha256.has_value() ? item.sha256->toLower() : QString();
            if (!itemSha.isEmpty() && localShas.contains(itemSha)) {
                ++skippedDedup;
                continue;
            }
            const auto itemDekOpt = MediaCompanionCrypto::unwrapItemDekWithEpochDek(
                epochDek32,
                item.vaultRef->epochWrappedItemDekB64,
                verified.playlistId,
                verified.epoch,
                item.itemId);
            if (!itemDekOpt.has_value())
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("epoch_item_unwrap_failed")}};
            QByteArray itemDek32 = *itemDekOpt;
            SecretByteArrayGuard itemGuard(itemDek32);

            const auto localWrapped = VaultBundleCrypto::wrapDekForRecipientXWing(
                itemDek32, m_xwingKeys.publicKey1216(), item.vaultRef->bundleId, item.vaultRef->manifestSha256);
            if (!localWrapped.has_value())
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("local_dek_rewrap_failed")}};

            QTemporaryDir ptrTmp;
            if (!ptrTmp.isValid())
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("staging_failed")}};
            const QString ptrPath = ptrTmp.filePath(QStringLiteral("ptr.json"));
            const QJsonObject ptrJson{
                {QStringLiteral("schema"), QStringLiteral("omarchy.vault-pointer/v1")},
                {QStringLiteral("bundle_id"), item.vaultRef->bundleId},
                {QStringLiteral("cubi_domain"), verified.cubiDomain},
                {QStringLiteral("vault_scope"), vaultScope.trimmed().isEmpty() ? QStringLiteral("op:local") : vaultScope.trimmed()},
                {QStringLiteral("grant_url"), item.vaultRef->grantUrl},
                {QStringLiteral("cipher_suite"), QStringLiteral("hkdf-sha256+aes-256-gcm-512k")},
                {QStringLiteral("manifest_sha256"), item.vaultRef->manifestSha256},
                {QStringLiteral("ciphertext_merkle_sha256"), item.vaultRef->ciphertextMerkleSha256},
                {QStringLiteral("chunk_size_bytes"), item.vaultRef->chunkSizeBytes},
                {QStringLiteral("total_chunks"), item.vaultRef->totalChunks},
                {QStringLiteral("total_ciphertext_bytes"), item.vaultRef->totalCiphertextBytes},
                {QStringLiteral("wrapped_dek_b64"), *localWrapped},
                {QStringLiteral("item_count"), 1},
                {QStringLiteral("summary_label"), item.title.left(160)},
                {QStringLiteral("expires_at"), QDateTime::currentDateTimeUtc().addDays(1).toString(Qt::ISODate)},
                {QStringLiteral("ocme_private_ref"), QJsonValue(QJsonValue::Null)},
            };
            if (!OmarchyKit::Core::FsUtil::writeAtomicFile(ptrPath, QJsonDocument(ptrJson).toJson(QJsonDocument::Compact), /*ownerOnly=*/true))
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("pointer_write_failed")}};

            if (!isSafeItemId(item.itemId)) {
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_item_id")}};
            }
            const QString safeScope = vaultScope.trimmed().isEmpty() ? QStringLiteral("op:local") : vaultScope.trimmed();
            if (!isSafeVaultScope(safeScope)) {
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_vault_scope")}};
            }
            const QString itemDest = destRoot + QLatin1Char('/') + item.itemId;
            OmarchyKit::Core::FsUtil::ensurePrivateDir0700(itemDest);

            QProcess proc;
            QStringList args{
                QStringLiteral("vault-pull"),
                QStringLiteral("--vault-url"), vaultUrl.trimmed(),
                QStringLiteral("--vault-scope"), safeScope,
                QStringLiteral("--key"), m_deviceKeyPath,
                QStringLiteral("--pointer"), ptrPath,
                QStringLiteral("--dest"), itemDest,
            };
            if (!m_privacyLockDir.isEmpty())
                args << QStringLiteral("--privacy-lock-dir") << m_privacyLockDir;
            if (allowLoopback)
                args << QStringLiteral("--allow-loopback");
            proc.start(cli, args);
            if (!proc.waitForFinished(120000) || proc.exitCode() != 0) {
                return {
                    {QStringLiteral("ok"), false},
                    {QStringLiteral("error"), QString::fromUtf8(proc.readAllStandardError()).trimmed()},
                };
            }
            const QJsonObject pullOut = QJsonDocument::fromJson(proc.readAllStandardOutput()).object();
            for (const QJsonValue &fnVal : pullOut.value(QStringLiteral("extractedFiles")).toArray()) {
                QString fullFile;
                if (!isSafeExtractedPath(itemDest, fnVal.toString(), &fullFile)) {
                    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unsafe_extracted_path_rejected")}};
                }
                pulledFiles.append(fullFile);
                if (m_vault) {
                    m_vault->registerPulledMediaFile(
                        fullFile,
                        itemSha,
                        item.title,
                        QStringLiteral("linked-") + pid,
                        static_cast<double>(item.durationMs) / 1000.0);
                }
            }
            if (!itemSha.isEmpty())
                localShas.insert(itemSha);
            ++pulledCount;
        }
    }

    reload();
    syncSmartChannelForPlaylist(verified);

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("playlistId"), pid},
        {QStringLiteral("smartChannelId"), QString::fromLatin1(kSmartLinkedPrefix) + pid},
        {QStringLiteral("syncMode"), verified.syncMode},
        {QStringLiteral("epoch"), verified.epoch},
        {QStringLiteral("revision"), verified.revision},
        {QStringLiteral("manifestSha256"), manifestSha},
        {QStringLiteral("pulledCount"), pulledCount},
        {QStringLiteral("skippedDedup"), skippedDedup},
        {QStringLiteral("pulledFiles"), QJsonArray::fromStringList(pulledFiles)},
    };
}

QVariantMap LinkedPlaylistManager::acceptLinkedPlaylist(const QString &playlistId,
                                                        const QString &manifestBundleId,
                                                        const QString &cubiDomainId,
                                                        const QString &grantUrl) {
    if (isPrivacyShieldBlockingEgress())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("privacy_shield_egress_blocked")}};
    const QString pid = playlistId.trimmed();
    const QString bid = manifestBundleId.trimmed();
    const QString dom = cubiDomainId.trimmed();
    if (!isSafePlaylistId(pid) || !isSafeCliId(bid) || !isSafeCliId(dom))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_linked_playlist_parameters")}};
    if (!grantUrl.trimmed().isEmpty() && !isSafeCliUrl(grantUrl))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unsafe_grant_url_rejected")}};

    if (!ensureDeviceIdentityReady())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("device_identity_unavailable")}};

    // Record metadata-only sync preference without forging a fake local owner manifest
    // or pinning our own key as author_pubkey (which would reject the real owner's signed manifest later).
    PlaylistSyncSettingsV1 settings = PlaylistSyncSettingsV1::defaultForPlaylist(pid);
    QString saveErr;
    if (!saveSyncSettingsAtomic(settings, &saveErr))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), saveErr}};
    (void)saveMemberPubkeysAtomic();
    reload();
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("playlistId"), pid},
        {QStringLiteral("manifestBundleId"), bid},
        {QStringLiteral("syncMode"), QStringLiteral("metadata_only")},
        {QStringLiteral("pendingManifest"), true},
    };
}

QVariantMap LinkedPlaylistManager::syncLinkedPlaylist(const QString &playlistId) {
    if (isPrivacyShieldBlockingEgress())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("privacy_shield_egress_blocked")}};
    const QString pid = playlistId.trimmed();
    if (!isSafePlaylistId(pid))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_playlist_id")}};

    for (const auto &lp : m_playlists) {
        if (lp.playlistId == pid) {
            syncSmartChannelForPlaylist(lp);
            return {
                {QStringLiteral("ok"), true},
                {QStringLiteral("playlistId"), pid},
                {QStringLiteral("epoch"), lp.epoch},
                {QStringLiteral("revision"), lp.revision},
                {QStringLiteral("smartChannelId"), QString::fromLatin1(kSmartLinkedPrefix) + pid},
            };
        }
    }
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("playlist_not_found")}};
}

QVariantMap LinkedPlaylistManager::revokeMember(const QString &playlistId, const QString &memberKid) {
    if (isPrivacyShieldBlockingEgress())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("privacy_shield_egress_blocked")}};
    const QString pid = playlistId.trimmed();
    const QString targetKid = memberKid.trimmed();
    if (!isSafePlaylistId(pid) || !isSafeCliId(targetKid))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_revoke_parameters")}};

    for (const auto &existing : m_playlists) {
        if (existing.playlistId != pid)
            continue;
        bool isOwner = false;
        for (const auto &m : existing.members) {
            if (m.kid == m_deviceKid && m.role == QLatin1String("owner")) {
                isOwner = true;
                break;
            }
        }
        if (existing.syncMode == QLatin1String("single_owner") && !isOwner)
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("one_way_read_only_subscriber")}};

        LinkedPlaylistV1 next = existing;
        bool removed = false;
        QVector<LinkedPlaylistMemberV1> kept;
        for (const auto &m : next.members) {
            if (m.kid == targetKid) {
                if (m.role == QLatin1String("owner"))
                    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("cannot_revoke_owner")}};
                removed = true;
            } else {
                kept.append(m);
            }
        }
        if (!removed)
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("member_not_found")}};

        next.epoch += 1;
        next.revision += 1;
        next.parentRevisionSha256 = existing.sha256Hex();
        next.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        next.authorKid = m_deviceKid;
        next.members = kept;

        // Unwrap existing epoch DEK so pre-existing vault_blob items can be re-wrapped onto next.epoch.
        QString unwrapErr;
        auto oldEpochDekOpt = unwrapLocalEpochDek(existing, &unwrapErr);
        if (!oldEpochDekOpt.has_value())
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), unwrapErr.isEmpty() ? QStringLiteral("epoch_dek_unwrap_failed") : unwrapErr}};
        QByteArray oldEpochDek = *oldEpochDekOpt;
        SecretByteArrayGuard oldGuard(oldEpochDek);

        QByteArray newEpochDek = randomBytes(32);
        SecretByteArrayGuard guard(newEpochDek);

        // Re-wrap every existing vault_blob item's item_dek onto newEpochDek at next.epoch so
        // remaining members can still decrypt pre-existing items cleanly.
        for (auto &it : next.items) {
            if (it.kind != QLatin1String("vault_blob") || !it.vaultRef.has_value())
                continue;
            QString itemErr;
            auto itemDekOpt = MediaCompanionCrypto::unwrapItemDekWithEpochDek(
                oldEpochDek, it.vaultRef->epochWrappedItemDekB64, pid, existing.epoch, it.itemId, &itemErr);
            if (!itemDekOpt.has_value()) {
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), itemErr.isEmpty() ? QStringLiteral("item_dek_unwrap_failed") : itemErr}};
            }
            QByteArray itemDek = *itemDekOpt;
            SecretByteArrayGuard itemGuard(itemDek);
            const auto rewrappedItem = MediaCompanionCrypto::wrapItemDekWithEpochDek(
                newEpochDek, itemDek, pid, next.epoch, it.itemId, {}, &itemErr);
            if (!rewrappedItem.has_value()) {
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), itemErr.isEmpty() ? QStringLiteral("item_dek_rewrap_failed") : itemErr}};
            }
            it.vaultRef->epochWrappedItemDekB64 = *rewrappedItem;
        }

        const QString ctxSha = epochContextManifestSha(pid, next.epoch);
        for (auto &m : next.members) {
            if (m.kid == m_deviceKid && m_xwingKeys.isValid()) {
                const auto wrapped = VaultBundleCrypto::wrapDekForRecipientXWing(
                    newEpochDek, m_xwingKeys.publicKey1216(), epochWrapBundleId(pid), ctxSha);
                if (!wrapped.has_value())
                    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("owner_epoch_dek_wrap_failed")}};
                m.wrappedEpochDekB64 = *wrapped;
            } else {
                if (!m_memberXWingPubs.contains(m.kid))
                    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("missing_member_xwing_pubkey")}};
                const QByteArray pub1216 = QByteArray::fromBase64(m_memberXWingPubs.value(m.kid).toLatin1());
                if (pub1216.size() != XWingKem::kPublicKeyBytes)
                    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_member_xwing_pubkey")}};
                const auto wrapped = VaultBundleCrypto::wrapDekForRecipientXWing(
                    newEpochDek, pub1216, epochWrapBundleId(pid), ctxSha);
                if (!wrapped.has_value())
                    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("member_epoch_dek_wrap_failed")}};
                m.wrappedEpochDekB64 = *wrapped;
            }
        }

        QString saveErr;
        if (!saveManifestAtomic(next, &saveErr))
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), saveErr}};
        reload();
        return {
            {QStringLiteral("ok"), true},
            {QStringLiteral("playlistId"), pid},
            {QStringLiteral("revokedKid"), targetKid},
            {QStringLiteral("newEpoch"), next.epoch},
            {QStringLiteral("revision"), next.revision},
        };
    }
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("playlist_not_found")}};
}

bool LinkedPlaylistManager::downloadAll(const QString &playlistId) {
    if (isPrivacyShieldBlockingEgress()) {
        abortAllForPrivacyShield();
        return false;
    }
    for (const auto &lp : m_playlists) {
        if (lp.playlistId != playlistId)
            continue;
        bool startedAny = false;
        for (const auto &item : lp.items) {
            if (item.kind != QLatin1String("vault_blob") || !item.vaultRef.has_value())
                continue;
            const QString sha = item.sha256.value_or(QString()).toLower();
            if (m_transferStates.value(playlistId).value(sha).state == QLatin1String("local"))
                continue;
            if (startSyncPullProcess(playlistId, item, QStringLiteral("playlist_batch")))
                startedAny = true;
        }
        rebuildViewModel();
        emit playlistsChanged();
        emit transfersChanged();
        return startedAny;
    }
    return false;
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
            if (item.itemId == itemId && item.kind == QLatin1String("vault_blob") && item.vaultRef.has_value()) {
                const bool ok = startSyncPullProcess(playlistId, item, QStringLiteral("interactive"));
                rebuildViewModel();
                emit playlistsChanged();
                emit transfersChanged();
                return ok;
            }
        }
    }
    return false;
}

void LinkedPlaylistManager::pauseTransfers(const QString &playlistId) {
    QList<QString> keysToKill;
    for (auto it = m_activeProcesses.begin(); it != m_activeProcesses.end(); ++it) {
        if (playlistId.isEmpty() || it.key().startsWith(playlistId + QLatin1Char(':')))
            keysToKill.append(it.key());
    }
    for (const QString &k : keysToKill) {
        QPointer<QProcess> p = m_activeProcesses.take(k);
        if (p) {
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
    const QString pid = playlistId.trimmed();
    if (!isSafePlaylistId(pid))
        return 0;
    pauseTransfers(pid);
    const QString vaultRoot = m_vault ? m_vault->vaultRootPath() : (QDir::homePath() + QStringLiteral("/Media/omarchy-vault"));
    const QString incomingRoot = vaultRoot + QStringLiteral("/incoming");
    const QString incomingDir = incomingRoot + QLatin1Char('/') + pid;
    int removed = 0;
    const QFileInfo rootFi(incomingRoot);
    const QFileInfo dirFi(incomingDir);
    if (rootFi.exists() && !rootFi.isSymLink() && dirFi.exists() && dirFi.isDir() && !dirFi.isSymLink()) {
        const QString canonRoot = rootFi.canonicalFilePath();
        const QString canonDir = dirFi.canonicalFilePath();
        if (!canonRoot.isEmpty() && canonDir.startsWith(canonRoot + QLatin1Char('/'))) {
            QDir dir(canonDir);
            removed = dir.entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot).size();
            dir.removeRecursively();
        }
    }
    refreshHydrationFromLocalVault();
    rebuildViewModel();
    emit playlistsChanged();
    emit transfersChanged();
    return removed;
}

bool LinkedPlaylistManager::updateSyncSettings(const QString &playlistId, const QVariantMap &patch) {
    const QString pid = playlistId.trimmed();
    if (!isSafePlaylistId(pid))
        return false;
    PlaylistSyncSettingsV1 s = m_syncSettings.contains(pid)
                                   ? m_syncSettings.value(pid)
                                   : PlaylistSyncSettingsV1::defaultForPlaylist(pid);
    if (patch.contains(QStringLiteral("mode")))
        s.mode = patch.value(QStringLiteral("mode")).toString().trimmed();
    if (patch.contains(QStringLiteral("bandwidthProfile")))
        s.expandedRules.bandwidthProfile = patch.value(QStringLiteral("bandwidthProfile")).toString().trimmed();
    if (patch.contains(QStringLiteral("maxParallelChunks"))) {
        bool ok = false;
        const int maxP = patch.value(QStringLiteral("maxParallelChunks")).toInt(&ok);
        s.expandedRules.maxParallelChunks = ok ? qBound(1, maxP, 16) : 4;
    }
    if (patch.contains(QStringLiteral("latestTakeOnly")))
        s.expandedRules.autoSyncFilters.latestTakeOnly = patch.value(QStringLiteral("latestTakeOnly")).toBool();
    if (patch.contains(QStringLiteral("meteredNetwork")))
        s.expandedRules.meteredNetwork = patch.value(QStringLiteral("meteredNetwork")).toString().trimmed();
    if (patch.contains(QStringLiteral("evictionPolicy")))
        s.expandedRules.evictionPolicy = patch.value(QStringLiteral("evictionPolicy")).toString().trimmed();

    QString err;
    if (!PlaylistSyncSettingsV1::fromJson(s.toJson(), &err).has_value()) {
        m_errorText = err;
        emit statusChanged();
        return false;
    }
    if (!saveSyncSettingsAtomic(s, &err)) {
        m_errorText = err;
        emit statusChanged();
        return false;
    }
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

QString LinkedPlaylistManager::resolveVaultCliPath() const {
    const QString envPath = qEnvironmentVariable("OMARCHY_VAULT_CLI").trimmed();
    if (!envPath.isEmpty() && QFileInfo::exists(envPath))
        return envPath;
    const QString localBin = QDir::homePath() + QStringLiteral("/.local/bin/omarchy-vault");
    if (QFileInfo::exists(localBin))
        return localBin;
    return QStandardPaths::findExecutable(QStringLiteral("omarchy-vault"));
}

void LinkedPlaylistManager::refreshHydrationFromLocalVault() {
    QSet<QString> localShas;
    if (m_vault) {
        for (const QString &s : m_vault->allKnownSha256s())
            localShas.insert(s.toLower());
    }
    for (const auto &lp : m_playlists) {
        auto &map = m_transferStates[lp.playlistId];
        for (const auto &item : lp.items) {
            if (!item.sha256.has_value())
                continue;
            const QString sha = item.sha256->toLower();
            auto &rt = map[sha];
            if (localShas.contains(sha)) {
                rt.state = QStringLiteral("local");
                if (item.vaultRef.has_value()) {
                    rt.totalChunks = item.vaultRef->totalChunks;
                    rt.completedChunks = item.vaultRef->totalChunks;
                    rt.bytesTotal = item.vaultRef->totalCiphertextBytes;
                    rt.bytesDownloaded = item.vaultRef->totalCiphertextBytes;
                }
            } else if (rt.state.isEmpty() || rt.state == QLatin1String("local")) {
                rt.state = QStringLiteral("cloud");
                if (item.vaultRef.has_value()) {
                    rt.totalChunks = item.vaultRef->totalChunks;
                    rt.bytesTotal = item.vaultRef->totalCiphertextBytes;
                    rt.bytesDownloaded = 0;
                    rt.completedChunks = 0;
                }
            }
        }
    }
}

TransferProgressV1 LinkedPlaylistManager::buildProgressForPlaylist(const LinkedPlaylistV1 &lp) const {
    TransferProgressV1 tp;
    tp.playlistId = lp.playlistId;
    tp.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    tp.privacyShieldPaused = isPrivacyShieldBlockingEgress();
    tp.speedBytesPerSec = m_playlistSpeedBps.value(lp.playlistId, 0);

    const auto &map = m_transferStates.value(lp.playlistId);
    for (const auto &it : lp.items) {
        if (!it.sha256.has_value())
            continue;
        const QString sha = it.sha256->toLower();
        const ItemTransferRuntime rt = map.value(sha);
        TransferProgressItemV1 pi;
        pi.sha256 = sha;
        if (it.vaultRef.has_value())
            pi.bundleId = it.vaultRef->bundleId;
        pi.state = rt.state;
        pi.completedChunks = rt.completedChunks;
        pi.totalChunks = rt.totalChunks > 0 ? rt.totalChunks : (it.vaultRef.has_value() ? it.vaultRef->totalChunks : 1);
        pi.bytesDownloaded = rt.bytesDownloaded;
        pi.bytesTotal = rt.bytesTotal > 0 ? rt.bytesTotal : (it.vaultRef.has_value() ? it.vaultRef->totalCiphertextBytes : 0);
        pi.priority = rt.priority;
        if (!rt.errorMessage.isEmpty())
            pi.errorMessage = rt.errorMessage;
        tp.items.append(pi);

        ++tp.totalItems;
        if (pi.state == QLatin1String("local"))
            ++tp.localItems;
        else
            ++tp.cloudItems;
        if (pi.state == QLatin1String("downloading"))
            ++tp.activeDownloads;
        tp.aggregateBytesDownloaded += pi.bytesDownloaded;
        tp.aggregateBytesTotal += pi.bytesTotal;
    }
    return tp;
}

bool LinkedPlaylistManager::startSyncPullProcess(const QString &playlistId,
                                                 const LinkedPlaylistItemV1 &item,
                                                 const QString &priority) {
    if (!item.vaultRef.has_value() || isPrivacyShieldBlockingEgress())
        return false;
    if (!isSafePlaylistId(playlistId) || !isSafeItemId(item.itemId))
        return false;
    const QString cli = resolveVaultCliPath();
    if (cli.isEmpty())
        return false;

    const QString grantUrlStr = item.vaultRef->grantUrl.trimmed();
    const QUrl parsedGrant(grantUrlStr);
    if (!isSafeCliUrl(grantUrlStr) || !ensureDeviceIdentityReady())
        return false;
    const QUrl baseOrigin = parsedGrant.adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment);
    const QString vaultBaseUrl = baseOrigin.toString();

    const LinkedPlaylistV1 *parentPl = nullptr;
    for (const auto &cand : m_playlists) {
        if (cand.playlistId == playlistId) {
            parentPl = &cand;
            break;
        }
    }
    if (!parentPl)
        return false;
    const auto epochDekOpt = unwrapLocalEpochDek(*parentPl);
    if (!epochDekOpt.has_value())
        return false;
    QByteArray epochDek32 = *epochDekOpt;
    SecretByteArrayGuard epochGuard(epochDek32);
    const auto itemDekOpt = MediaCompanionCrypto::unwrapItemDekWithEpochDek(
        epochDek32, item.vaultRef->epochWrappedItemDekB64, playlistId, parentPl->epoch, item.itemId);
    if (!itemDekOpt.has_value())
        return false;
    QByteArray itemDek32 = *itemDekOpt;
    SecretByteArrayGuard itemGuard(itemDek32);
    const auto localWrapped = VaultBundleCrypto::wrapDekForRecipientXWing(
        itemDek32, m_xwingKeys.publicKey1216(), item.vaultRef->bundleId, item.vaultRef->manifestSha256);
    if (!localWrapped.has_value())
        return false;

    const QString key = playlistId + QLatin1Char(':') + item.itemId;
    if (m_activeProcesses.contains(key))
        return true;

    const QString sha = item.sha256.value_or(QString()).toLower();
    auto &rt = m_transferStates[playlistId][sha];
    rt.state = QStringLiteral("downloading");
    rt.priority = priority;
    rt.errorMessage.clear();

    const QString vaultRoot = m_vault ? m_vault->vaultRootPath() : (QDir::homePath() + QStringLiteral("/Media/omarchy-vault"));
    const QString itemDest = vaultRoot + QStringLiteral("/incoming/") + playlistId + QLatin1Char('/') + item.itemId;
    OmarchyKit::Core::FsUtil::ensurePrivateDir0700(itemDest);

    const QString ptrPath = m_stateDir + QLatin1Char('/') + item.vaultRef->bundleId + QStringLiteral(".ptr.json");
    const QJsonObject ptrJson{
        {QStringLiteral("schema"), QStringLiteral("omarchy.vault-pointer/v1")},
        {QStringLiteral("bundle_id"), item.vaultRef->bundleId},
        {QStringLiteral("cubi_domain"), parentPl->cubiDomain},
        {QStringLiteral("vault_scope"), QStringLiteral("op:local")},
        {QStringLiteral("grant_url"), grantUrlStr},
        {QStringLiteral("cipher_suite"), QStringLiteral("hkdf-sha256+aes-256-gcm-512k")},
        {QStringLiteral("manifest_sha256"), item.vaultRef->manifestSha256},
        {QStringLiteral("ciphertext_merkle_sha256"), item.vaultRef->ciphertextMerkleSha256},
        {QStringLiteral("chunk_size_bytes"), item.vaultRef->chunkSizeBytes},
        {QStringLiteral("total_chunks"), item.vaultRef->totalChunks},
        {QStringLiteral("total_ciphertext_bytes"), item.vaultRef->totalCiphertextBytes},
        {QStringLiteral("wrapped_dek_b64"), *localWrapped},
        {QStringLiteral("item_count"), 1},
        {QStringLiteral("summary_label"), item.title.left(160)},
        {QStringLiteral("expires_at"), QDateTime::currentDateTimeUtc().addDays(1).toString(Qt::ISODate)},
        {QStringLiteral("ocme_private_ref"), QJsonValue(QJsonValue::Null)},
    };
    if (!OmarchyKit::Core::FsUtil::writeAtomicFile(ptrPath, QJsonDocument(ptrJson).toJson(QJsonDocument::Compact), /*ownerOnly=*/true)) {
        return false;
    }

    auto *proc = new QProcess(this);
    m_activeProcesses.insert(key, proc);
    connect(proc, &QProcess::errorOccurred, this, [this, proc, key, playlistId, sha](QProcess::ProcessError) {
        if (proc->state() != QProcess::NotRunning)
            return;
        m_activeProcesses.remove(key);
        proc->deleteLater();
        auto &entry = m_transferStates[playlistId][sha];
        entry.state = QStringLiteral("error");
        entry.errorMessage = QStringLiteral("Failed to launch omarchy-vault");
        rebuildViewModel();
        emit transfersChanged();
        emit playlistsChanged();
    });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc, key, playlistId, sha, ptrPath](int exitCode, QProcess::ExitStatus exitStatus) {
                QFile::remove(ptrPath);
                m_activeProcesses.remove(key);
                const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();
                auto &entry = m_transferStates[playlistId][sha];
                if (exitStatus == QProcess::NormalExit && exitCode == 0) {
                    entry.state = QStringLiteral("local");
                    entry.errorMessage.clear();
                    if (m_vault)
                        m_vault->rescanProjects();
                } else {
                    entry.state = QStringLiteral("error");
                    entry.errorMessage = err.isEmpty() ? QStringLiteral("Sync transfer failed") : err.left(180);
                }
                rebuildViewModel();
                emit transfersChanged();
                emit playlistsChanged();
            });

    QStringList args{
        QStringLiteral("vault-pull"),
        QStringLiteral("--vault-url"), vaultBaseUrl,
        QStringLiteral("--vault-scope"), QStringLiteral("op:local"),
        QStringLiteral("--key"), m_deviceKeyPath,
        QStringLiteral("--pointer"), ptrPath,
        QStringLiteral("--dest"), itemDest,
    };
    if (!m_privacyLockDir.isEmpty())
        args << QStringLiteral("--privacy-lock-dir") << m_privacyLockDir;
    if (vaultBaseUrl.startsWith(QLatin1String("http://")))
        args << QStringLiteral("--allow-loopback");
    proc->start(cli, args);
    return true;
}

void LinkedPlaylistManager::rebuildViewModel() {
    QVariantList out;
    for (const auto &lp : m_playlists) {
        const PlaylistSyncSettingsV1 s = m_syncSettings.contains(lp.playlistId)
                                             ? m_syncSettings.value(lp.playlistId)
                                             : PlaylistSyncSettingsV1::defaultForPlaylist(lp.playlistId);
        const TransferProgressV1 tp = buildProgressForPlaylist(lp);

        QVariantList itemList;
        for (const auto &it : lp.items) {
            const QString sha = it.sha256.value_or(QString()).toLower();
            const ItemTransferRuntime rt = m_transferStates.value(lp.playlistId).value(sha);
            itemList.append(QVariantMap{
                {QStringLiteral("itemId"), it.itemId},
                {QStringLiteral("title"), it.title},
                {QStringLiteral("sha256"), sha},
                {QStringLiteral("durationLabel"), formatDurationMs(it.durationMs)},
                {QStringLiteral("workflowStatus"), it.workflowStatus},
                {QStringLiteral("state"), rt.state},
                {QStringLiteral("sizeLabel"), it.vaultRef.has_value() ? formatBytesHuman(it.vaultRef->totalCiphertextBytes) : QString()},
            });
        }

        out.append(QVariantMap{
            {QStringLiteral("playlistId"), lp.playlistId},
            {QStringLiteral("title"), lp.title},
            {QStringLiteral("syncMode"), lp.syncMode},
            {QStringLiteral("epoch"), lp.epoch},
            {QStringLiteral("revision"), lp.revision},
            {QStringLiteral("memberCount"), lp.members.size()},
            {QStringLiteral("policyMode"), s.mode},
            {QStringLiteral("bandwidthProfile"), s.expandedRules.bandwidthProfile},
            {QStringLiteral("maxParallelChunks"), s.expandedRules.maxParallelChunks},
            {QStringLiteral("latestTakeOnly"), s.expandedRules.autoSyncFilters.latestTakeOnly},
            {QStringLiteral("meteredNetwork"), s.expandedRules.meteredNetwork},
            {QStringLiteral("totalItems"), tp.totalItems},
            {QStringLiteral("localItems"), tp.localItems},
            {QStringLiteral("cloudItems"), tp.cloudItems},
            {QStringLiteral("activeDownloads"), tp.activeDownloads},
            {QStringLiteral("aggregateBytesDownloaded"), tp.aggregateBytesDownloaded},
            {QStringLiteral("aggregateBytesTotal"), tp.aggregateBytesTotal},
            {QStringLiteral("expanded"), m_expandedPlaylists.contains(lp.playlistId)},
            {QStringLiteral("syncSettingsExpanded"), m_expandedSyncSettings.contains(lp.playlistId)},
            {QStringLiteral("items"), itemList},
        });
    }
    m_playlistsView = out;
}

QJsonObject LinkedPlaylistManager::transferProgressSnapshot(const QString &playlistId) const {
    const QString target = playlistId.trimmed();
    QJsonArray arr;
    for (const auto &lp : m_playlists) {
        if (!target.isEmpty() && lp.playlistId != target)
            continue;
        arr.append(buildProgressForPlaylist(lp).toJson());
    }
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("count"), static_cast<int>(arr.size())},
        {QStringLiteral("privacyShieldPaused"), isPrivacyShieldBlockingEgress()},
        {QStringLiteral("transfers"), arr},
    };
}

QJsonObject LinkedPlaylistManager::playlistStatusForMcp(const QString &playlistId) const {
    const QString target = playlistId.trimmed();
    QJsonArray arr;
    for (const auto &lp : m_playlists) {
        if (!target.isEmpty() && lp.playlistId != target)
            continue;
        const PlaylistSyncSettingsV1 s = m_syncSettings.contains(lp.playlistId)
                                             ? m_syncSettings.value(lp.playlistId)
                                             : PlaylistSyncSettingsV1::defaultForPlaylist(lp.playlistId);
        const TransferProgressV1 tp = buildProgressForPlaylist(lp);
        arr.append(QJsonObject{
            {QStringLiteral("playlistId"), lp.playlistId},
            {QStringLiteral("title"), lp.title},
            {QStringLiteral("syncMode"), lp.syncMode},
            {QStringLiteral("epoch"), lp.epoch},
            {QStringLiteral("revision"), lp.revision},
            {QStringLiteral("memberCount"), static_cast<int>(lp.members.size())},
            {QStringLiteral("smartChannelId"), QString::fromLatin1(kSmartLinkedPrefix) + lp.playlistId},
            {QStringLiteral("syncSettings"), s.toJson()},
            {QStringLiteral("progress"), tp.toJson()},
        });
    }
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("deviceKid"), m_deviceKid},
        {QStringLiteral("ed25519PubB64"), m_edPubB64},
        {QStringLiteral("xwingPub1216B64"), localXWingPubB64()},
        {QStringLiteral("count"), static_cast<int>(arr.size())},
        {QStringLiteral("playlists"), arr},
    };
}

QString LinkedPlaylistManager::itemIdAt(const QString &playlistId, int index) const {
    const QString pid = playlistId.trimmed();
    if (index < 0)
        return {};
    for (const auto &lp : m_playlists) {
        if (lp.playlistId == pid) {
            if (index >= 0 && index < lp.items.size())
                return lp.items.at(index).itemId;
            return {};
        }
    }
    return {};
}

QVariantMap LinkedPlaylistManager::streamItemViaVaultProxy(const QString &playlistId,
                                                           const QString &itemId,
                                                           const QString &vaultUrl,
                                                           const QString &vaultScope,
                                                           bool allowLoopback) {
    if (isPrivacyShieldBlockingEgress()) {
        abortAllForPrivacyShield();
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("privacy_shield_egress_blocked")}};
    }
    if (!m_backend || !m_backend->vaultStreamProxy())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("backend_proxy_unavailable")}};
    if (!ensureDeviceIdentityReady())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("device_identity_unavailable")}};

    const QString pid = playlistId.trimmed();
    const QString iid = itemId.trimmed();
    if (!isSafePlaylistId(pid) || !isSafeItemId(iid))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_playlist_or_item_id")}};

    const LinkedPlaylistV1 *foundPl = nullptr;
    const LinkedPlaylistItemV1 *foundItem = nullptr;
    for (const auto &lp : m_playlists) {
        if (lp.playlistId != pid)
            continue;
        foundPl = &lp;
        for (const auto &it : lp.items) {
            if (it.itemId == iid) {
                foundItem = &it;
                break;
            }
        }
        break;
    }
    if (!foundPl || !foundItem)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("playlist_or_item_not_found")}};
    if (!foundItem->vaultRef.has_value())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("item_missing_vault_ref")}};

    const LinkedPlaylistVaultRefV1 &vref = *foundItem->vaultRef;
    if (!vref.plaintextTotalBytes.has_value() || *vref.plaintextTotalBytes <= 0
        || !vref.payloadLengthBytes.has_value() || *vref.payloadLengthBytes <= 0) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("item_missing_ram_stream_byterange")}};
    }
    const qint64 offsetBytes = vref.payloadOffsetBytes.value_or(0);
    if (offsetBytes < 0 || offsetBytes >= *vref.plaintextTotalBytes
        || *vref.payloadLengthBytes > (*vref.plaintextTotalBytes - offsetBytes)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_ram_stream_byterange")}};
    }
    if (!VaultBundleCrypto::isValidBundleId(vref.bundleId))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_bundle_id")}};

    QString baseUrl = vaultUrl.trimmed();
    if (baseUrl.isEmpty()) {
        const QUrl parsedGrant(vref.grantUrl.trimmed());
        if (parsedGrant.isValid()) {
            baseUrl = parsedGrant.adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment).toString();
        }
    }
    if (!isSafeCliUrl(baseUrl))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unsafe_vault_url")}};
    const QUrl baseParsed(baseUrl);
    if (baseParsed.scheme().toLower() == QLatin1String("http") && !allowLoopback)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("loopback_http_disabled")}};

    const QString scope = vaultScope.trimmed().isEmpty() ? QStringLiteral("op:local") : vaultScope.trimmed();
    if (!isSafeVaultScope(scope))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_vault_scope")}};

    const QString cli = resolveVaultCliPath();
    if (cli.isEmpty())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("vault_cli_unavailable")}};

    QString dekErr;
    const auto epochDekOpt = unwrapLocalEpochDek(*foundPl, &dekErr);
    if (!epochDekOpt.has_value())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), dekErr.isEmpty() ? QStringLiteral("epoch_dek_unwrap_failed") : dekErr}};
    QByteArray epochDek32 = *epochDekOpt;
    SecretByteArrayGuard epochGuard(epochDek32);

    const auto itemDekOpt = MediaCompanionCrypto::unwrapItemDekWithEpochDek(
        epochDek32, vref.epochWrappedItemDekB64, foundPl->playlistId, foundPl->epoch, foundItem->itemId);
    if (!itemDekOpt.has_value())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("item_dek_unwrap_failed")}};
    QByteArray itemDek32 = *itemDekOpt;
    SecretByteArrayGuard itemGuard(itemDek32);

    QProcess proc;
    QStringList args{
        QStringLiteral("vault-grant"),
        QStringLiteral("--vault-url"), baseUrl,
        QStringLiteral("--vault-scope"), scope,
        QStringLiteral("--key"), m_deviceKeyPath,
        QStringLiteral("--bundle-id"), vref.bundleId,
    };
    if (!m_privacyLockDir.isEmpty())
        args << QStringLiteral("--privacy-lock-dir") << m_privacyLockDir;
    if (allowLoopback)
        args << QStringLiteral("--allow-loopback");

    proc.start(cli, args);
    if (!proc.waitForFinished(30000) || proc.exitCode() != 0) {
        const QString errMsg = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), errMsg.isEmpty() ? QStringLiteral("vault_grant_failed") : errMsg}};
    }

    const QJsonObject grantObj = QJsonDocument::fromJson(proc.readAllStandardOutput()).object();
    QString grantToken = grantObj.value(QStringLiteral("vault_grant")).toString().trimmed();
    if (grantToken.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("vault_grant_missing_token")}};
    }

    m_backend->vaultStreamProxy()->setPrivacyLockDir(m_privacyLockDir);

    VaultStreamProxy::StreamSpec spec;
    spec.slotId = buildVaultStreamSlotId(pid, iid);
    spec.bundleBaseUrl = QUrl(baseUrl + QStringLiteral("/v1/vault/bundles/") + vref.bundleId);
    spec.bundleId = vref.bundleId;
    spec.domainId = scope;
    spec.vaultGrant = grantToken;
    spec.dek32 = itemDek32;
    spec.manifestSha256 = vref.manifestSha256;
    spec.ciphertextMerkleSha256 = vref.ciphertextMerkleSha256;
    spec.chunkSizeBytes = vref.chunkSizeBytes;
    spec.totalChunks = vref.totalChunks;
    spec.plaintextTotalBytes = *vref.plaintextTotalBytes;
    spec.payloadOffsetBytes = offsetBytes;
    spec.payloadLengthBytes = *vref.payloadLengthBytes;
    spec.mimeType = vref.mimeType.trimmed().isEmpty()
                        ? QByteArrayLiteral("video/mp4")
                        : vref.mimeType.trimmed().toLatin1();
    spec.allowLoopback = allowLoopback;

    QString specErr;
    const bool ok = VaultStreamProxy::isValidSpec(spec, &specErr)
                    && m_backend->playVaultStream(spec, foundItem->title, foundPl->title);
    if (!spec.dek32.isEmpty()) {
        OPENSSL_cleanse(spec.dek32.data(), static_cast<size_t>(spec.dek32.size()));
        spec.dek32.clear();
    }
    if (!spec.vaultGrant.isEmpty()) {
        OPENSSL_cleanse(spec.vaultGrant.data(), static_cast<size_t>(spec.vaultGrant.size()) * sizeof(QChar));
        spec.vaultGrant.clear();
    }
    if (!grantToken.isEmpty()) {
        OPENSSL_cleanse(grantToken.data(), static_cast<size_t>(grantToken.size()) * sizeof(QChar));
        grantToken.clear();
    }
    if (!ok) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), specErr.isEmpty() ? QStringLiteral("vault_stream_register_failed") : specErr}};
    }
    const QString streamUrl = m_backend->activeStreamUrl().toString();
    if (streamUrl.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("vault_stream_url_empty")}};
    }
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("ramOnly"), true},
        {QStringLiteral("playlistId"), pid},
        {QStringLiteral("itemId"), iid},
        {QStringLiteral("bundleId"), vref.bundleId},
        {QStringLiteral("slotId"), spec.slotId},
        {QStringLiteral("streamUrl"), streamUrl},
        {QStringLiteral("mimeType"), QString::fromLatin1(spec.mimeType)},
        {QStringLiteral("payloadLengthBytes"), spec.payloadLengthBytes},
    };
}

QJsonObject LinkedPlaylistManager::signedManifestEnvelopeFor(const QString &playlistId) const {
    return m_signedEnvelopes.value(playlistId.trimmed());
}

QJsonObject LinkedPlaylistManager::publishSignedManifestToVault(const QString &playlistId,
                                                                const QString &recipientXWingPubB64,
                                                                const QString &vaultUrl,
                                                                const QString &vaultScope,
                                                                bool allowLoopback,
                                                                QString *errorOut) {
    auto setErr = [&](const QString &msg) -> QJsonObject {
        if (errorOut) *errorOut = msg;
        return {};
    };
    if (isPrivacyShieldBlockingEgress())
        return setErr(QStringLiteral("privacy_shield_egress_blocked"));
    if (!ensureDeviceIdentityReady())
        return setErr(QStringLiteral("device_identity_unavailable"));

    const QString pid = playlistId.trimmed();
    if (!isSafePlaylistId(pid) || !m_signedEnvelopes.contains(pid))
        return setErr(QStringLiteral("playlist_not_found"));

    const QString cli = resolveVaultCliPath();
    if (!isSafeCliUrl(vaultUrl) || cli.isEmpty())
        return setErr(QStringLiteral("vault_cli_or_url_unavailable"));

    const LinkedPlaylistV1 *found = nullptr;
    for (const auto &lp : m_playlists) {
        if (lp.playlistId == pid) {
            found = &lp;
            break;
        }
    }
    if (!found)
        return setErr(QStringLiteral("playlist_not_found"));

    QStringList aclKids;
    QString firstMemberPub;
    for (const auto &m : found->members) {
        aclKids.append(m.kid);
        if (firstMemberPub.isEmpty() && m.kid != m_deviceKid && m_memberXWingPubs.contains(m.kid))
            firstMemberPub = m_memberXWingPubs.value(m.kid);
    }
    const QString targetPub = !recipientXWingPubB64.trimmed().isEmpty()
                                  ? recipientXWingPubB64.trimmed()
                                  : (!firstMemberPub.isEmpty() ? firstMemberPub : localXWingPubB64());
    if (QByteArray::fromBase64(targetPub.toLatin1()).size() != XWingKem::kPublicKeyBytes)
        return setErr(QStringLiteral("member_missing_valid_1216B_xwing_pubkey"));

    QTemporaryDir tmp;
    if (!tmp.isValid())
        return setErr(QStringLiteral("temp_dir_unavailable"));
    const QString manPath = tmp.filePath(QStringLiteral("signed-manifest.json"));
    const QByteArray manBytes = QJsonDocument(m_signedEnvelopes.value(pid)).toJson(QJsonDocument::Compact);
    QString writeErr;
    if (!OmarchyKit::Core::FsUtil::writeAtomicFile(manPath, manBytes, /*ownerOnly=*/true, &writeErr))
        return setErr(writeErr.isEmpty() ? QStringLiteral("manifest_stage_write_failed") : writeErr);

    const QString bundleId = QStringLiteral("vb_") + QUuid::createUuid().toString(QUuid::Id128).left(20);
    const QString scope = vaultScope.trimmed().isEmpty() ? QStringLiteral("op:local") : vaultScope.trimmed();
    QProcess proc;
    QStringList args{
        QStringLiteral("vault-send"),
        QStringLiteral("--vault-url"), vaultUrl.trimmed(),
        QStringLiteral("--vault-scope"), scope,
        QStringLiteral("--key"), m_deviceKeyPath,
        QStringLiteral("--recipient-pub-b64"), targetPub,
        QStringLiteral("--acl-kids"), aclKids.join(QLatin1Char(',')),
        QStringLiteral("--bundle-id"), bundleId,
        QStringLiteral("--label"), (QStringLiteral("Manifest: ") + found->title).left(120),
    };
    if (!m_privacyLockDir.isEmpty())
        args << QStringLiteral("--privacy-lock-dir") << m_privacyLockDir;
    if (allowLoopback)
        args << QStringLiteral("--allow-loopback");
    args << QStringLiteral("--") << manPath;

    proc.start(cli, args);
    if (!proc.waitForFinished(120000) || proc.exitCode() != 0)
        return setErr(QString::fromUtf8(proc.readAllStandardError()).trimmed());

    const QJsonObject outObj = QJsonDocument::fromJson(proc.readAllStandardOutput()).object();
    const QJsonObject ptrObj = outObj.value(QStringLiteral("pointer")).toObject();
    if (ptrObj.isEmpty())
        return setErr(QStringLiteral("manifest_upload_missing_pointer"));
    return ptrObj;
}

QVariantMap LinkedPlaylistManager::pullAndAcceptManifestPointer(const QJsonObject &manifestPointer,
                                                                const QString &pinnedAuthorPubB64,
                                                                const QString &vaultUrl,
                                                                const QString &vaultScope,
                                                                bool allowLoopback,
                                                                bool pullBlobsNow) {
    if (isPrivacyShieldBlockingEgress())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("privacy_shield_egress_blocked")}};
    if (!ensureDeviceIdentityReady())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("device_identity_unavailable")}};

    const QString cli = resolveVaultCliPath();
    if (!isSafeCliUrl(vaultUrl) || cli.isEmpty())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("vault_cli_or_url_unavailable")}};

    const QString bundleId = manifestPointer.value(QStringLiteral("bundle_id")).toString().trimmed();
    if (!VaultBundleCrypto::isValidBundleId(bundleId))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_manifest_bundle_id")}};

    QTemporaryDir tmp;
    if (!tmp.isValid())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("temp_dir_unavailable")}};

    const QString ptrPath = tmp.filePath(QStringLiteral("manifest-pointer.json"));
    const QString extractDir = tmp.filePath(QStringLiteral("extracted"));
    OmarchyKit::Core::FsUtil::ensurePrivateDir0700(extractDir);
    if (!OmarchyKit::Core::FsUtil::writeAtomicFile(
            ptrPath, QJsonDocument(manifestPointer).toJson(QJsonDocument::Compact), /*ownerOnly=*/true)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("manifest_pointer_write_failed")}};
    }

    const QString scope = vaultScope.trimmed().isEmpty() ? QStringLiteral("op:local") : vaultScope.trimmed();
    QProcess proc;
    QStringList args{
        QStringLiteral("vault-pull"),
        QStringLiteral("--vault-url"), vaultUrl.trimmed(),
        QStringLiteral("--vault-scope"), scope,
        QStringLiteral("--key"), m_deviceKeyPath,
        QStringLiteral("--pointer"), ptrPath,
        QStringLiteral("--dest"), extractDir,
    };
    if (!m_privacyLockDir.isEmpty())
        args << QStringLiteral("--privacy-lock-dir") << m_privacyLockDir;
    if (allowLoopback)
        args << QStringLiteral("--allow-loopback");

    proc.start(cli, args);
    if (!proc.waitForFinished(120000) || proc.exitCode() != 0) {
        const QString errMsg = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), errMsg.isEmpty() ? QStringLiteral("manifest_vault_pull_failed") : errMsg}};
    }

    const QJsonObject pullOut = QJsonDocument::fromJson(proc.readAllStandardOutput()).object();
    QString manFilePath;
    for (const QJsonValue &fv : pullOut.value(QStringLiteral("extractedFiles")).toArray()) {
        if (isSafeExtractedPath(extractDir, fv.toString(), &manFilePath)) {
            break;
        }
    }
    if (manFilePath.isEmpty() && !isSafeExtractedPath(extractDir, QStringLiteral("signed-manifest.json"), &manFilePath))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("extracted_manifest_unreadable")}};

    QFile mf(manFilePath);
    if (!mf.open(QIODevice::ReadOnly))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("extracted_manifest_unreadable")}};
    const QJsonDocument envDoc = QJsonDocument::fromJson(mf.readAll());
    if (!envDoc.isObject())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid_extracted_manifest_json")}};

    return acceptOrSyncSignedManifest(
        envDoc.object(), pinnedAuthorPubB64, vaultUrl, vaultScope, allowLoopback, pullBlobsNow);
}

QJsonObject LinkedPlaylistManager::buildPingFor(const QString &playlistId,
                                                const QString &manifestBundleId,
                                                const QString &grantUrl) const {
    const QString pid = playlistId.trimmed();
    for (const auto &lp : m_playlists) {
        if (lp.playlistId != pid)
            continue;
        const QString bid = manifestBundleId.trimmed().isEmpty()
                                ? (QStringLiteral("vb_") + lp.sha256Hex().left(20))
                                : manifestBundleId.trimmed();
        const QString gUrl = grantUrl.trimmed().isEmpty()
                                 ? (QStringLiteral("https://") + lp.cubiDomain + QStringLiteral("/v1/vault/bundles/") + bid + QStringLiteral("/grants"))
                                 : grantUrl.trimmed();
        LinkedPlaylistPingV1 ping;
        ping.playlistId = lp.playlistId;
        ping.epoch = lp.epoch;
        ping.revision = lp.revision;
        ping.manifestBundleId = bid;
        ping.grantUrl = gUrl;
        ping.manifestSha256 = lp.sha256Hex();
        ping.updatedAt = lp.updatedAt;
        ping.authorKid = lp.authorKid;
        return ping.toJson();
    }
    return {};
}
