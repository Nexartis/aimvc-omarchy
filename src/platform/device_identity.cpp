#include "platform/device_identity.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <openssl/crypto.h>
#include <openssl/evp.h>

#include "platform/app_identity.h"
#include "platform/fs_util.h"

DeviceIdentity::DeviceIdentity(const QString &storageDir) {
    const QString baseDir = storageDir.isEmpty() ? omarchy::fs::xdgDataDir(AppIdentity{}.appId) : storageDir;
    m_keyPath = baseDir + QStringLiteral("/device.key");
    if (!loadFromDisk()) {
        if (QFileInfo::exists(m_keyPath)) {
            QFile::rename(m_keyPath, m_keyPath + QStringLiteral(".corrupt-")
                                         + QString::number(QDateTime::currentSecsSinceEpoch()));
        }
        generateAndSave();
    }
}

DeviceIdentity::~DeviceIdentity() {
    if (!m_seed.isEmpty())
        OPENSSL_cleanse(m_seed.data(), static_cast<size_t>(m_seed.size()));
}

QString DeviceIdentity::toBase64Url(const QByteArray &bytes) {
    return QString::fromLatin1(bytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QByteArray DeviceIdentity::fromBase64Url(const QString &encoded) {
    if (encoded.isEmpty())
        return {};
    return QByteArray::fromBase64(encoded.toLatin1(), QByteArray::Base64UrlEncoding);
}

bool DeviceIdentity::loadFromDisk() {
    QFile f(m_keyPath);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    // Tighten pre-existing key permissions to owner-only (0600).
    QFile::setPermissions(m_keyPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    const QByteArray seed = fromBase64Url(QString::fromUtf8(f.readAll()).trimmed());
    if (seed.size() != 32)
        return false;
    m_seed = seed;
    return derivePublicKey();
}

bool DeviceIdentity::generateAndSave() {
    EVP_PKEY_CTX *pctx = EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519, nullptr);
    if (!pctx)
        return false;
    EVP_PKEY *pkey = nullptr;
    const bool ok = EVP_PKEY_keygen_init(pctx) == 1 && EVP_PKEY_keygen(pctx, &pkey) == 1 && pkey != nullptr;
    EVP_PKEY_CTX_free(pctx);
    if (!ok)
        return false;

    size_t privLen = 32;
    size_t pubLen = 32;
    QByteArray priv(32, Qt::Uninitialized);
    QByteArray pub(32, Qt::Uninitialized);
    const bool extracted =
        EVP_PKEY_get_raw_private_key(pkey, reinterpret_cast<unsigned char *>(priv.data()), &privLen) == 1
        && privLen == 32
        && EVP_PKEY_get_raw_public_key(pkey, reinterpret_cast<unsigned char *>(pub.data()), &pubLen) == 1
        && pubLen == 32;
    EVP_PKEY_free(pkey);
    if (!extracted)
        return false;

    m_seed = priv;
    m_pubKey = pub;
    OPENSSL_cleanse(priv.data(), static_cast<size_t>(priv.size()));
    return omarchy::fs::writeAtomicFile(m_keyPath, toBase64Url(m_seed).toUtf8() + '\n', /*ownerOnly=*/true);
}

bool DeviceIdentity::derivePublicKey() {
    if (m_seed.size() != 32)
        return false;
    EVP_PKEY *pkey = EVP_PKEY_new_raw_private_key(
        EVP_PKEY_ED25519, nullptr, reinterpret_cast<const unsigned char *>(m_seed.constData()), 32);
    if (!pkey)
        return false;
    size_t pubLen = 32;
    QByteArray pub(32, Qt::Uninitialized);
    const bool ok =
        EVP_PKEY_get_raw_public_key(pkey, reinterpret_cast<unsigned char *>(pub.data()), &pubLen) == 1
        && pubLen == 32;
    EVP_PKEY_free(pkey);
    if (!ok)
        return false;
    m_pubKey = pub;
    return true;
}

QString DeviceIdentity::publicKeyBase64Url() const {
    return m_pubKey.size() == 32 ? toBase64Url(m_pubKey) : QString();
}

QString DeviceIdentity::signBase64Url(const QByteArray &message) const {
    if (m_seed.size() != 32)
        return {};
    EVP_PKEY *pkey = EVP_PKEY_new_raw_private_key(
        EVP_PKEY_ED25519, nullptr, reinterpret_cast<const unsigned char *>(m_seed.constData()), 32);
    if (!pkey)
        return {};
    EVP_MD_CTX *mctx = EVP_MD_CTX_new();
    QByteArray sig(64, Qt::Uninitialized);
    size_t sigLen = 64;
    const bool ok = mctx != nullptr
        && EVP_DigestSignInit(mctx, nullptr, nullptr, nullptr, pkey) == 1
        && EVP_DigestSign(mctx, reinterpret_cast<unsigned char *>(sig.data()), &sigLen,
                          reinterpret_cast<const unsigned char *>(message.constData()),
                          static_cast<size_t>(message.size())) == 1
        && sigLen == 64;
    EVP_MD_CTX_free(mctx);
    EVP_PKEY_free(pkey);
    return ok ? toBase64Url(sig) : QString();
}

bool DeviceIdentity::verifyBase64Url(const QString &pubKeyB64Url, const QString &sigB64Url,
                                     const QByteArray &message) {
    const QByteArray pub = fromBase64Url(pubKeyB64Url);
    const QByteArray sig = fromBase64Url(sigB64Url);
    if (pub.size() != 32 || sig.size() != 64)
        return false;
    EVP_PKEY *pkey = EVP_PKEY_new_raw_public_key(
        EVP_PKEY_ED25519, nullptr, reinterpret_cast<const unsigned char *>(pub.constData()), 32);
    if (!pkey)
        return false;
    EVP_MD_CTX *mctx = EVP_MD_CTX_new();
    const bool ok = mctx != nullptr
        && EVP_DigestVerifyInit(mctx, nullptr, nullptr, nullptr, pkey) == 1
        && EVP_DigestVerify(mctx, reinterpret_cast<const unsigned char *>(sig.constData()), 64,
                            reinterpret_cast<const unsigned char *>(message.constData()),
                            static_cast<size_t>(message.size())) == 1;
    EVP_MD_CTX_free(mctx);
    EVP_PKEY_free(pkey);
    return ok;
}
