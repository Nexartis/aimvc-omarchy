#pragma once

#include <QByteArray>
#include <QString>

// Reusable app-agnostic Ed25519 machine identity for Omarchy desktop apps.
// Generates an Ed25519 keypair once, stores the 32-byte private seed with 0600
// permissions, and signs Proof-of-Possession headers verifiable by WebCrypto
// (`crypto.subtle.verify('Ed25519', ...)`) on Cloudflare Workers or Node.
class DeviceIdentity {
public:
    explicit DeviceIdentity(const QString &storageDir = {});
    ~DeviceIdentity();

    bool isValid() const { return m_seed.size() == 32 && m_pubKey.size() == 32; }
    QString publicKeyBase64Url() const;
    QString signBase64Url(const QByteArray &message) const;

    static bool verifyBase64Url(const QString &pubKeyB64Url, const QString &sigB64Url,
                                const QByteArray &message);
    static QString toBase64Url(const QByteArray &bytes);
    static QByteArray fromBase64Url(const QString &encoded);

private:
    bool loadFromDisk();
    bool generateAndSave();
    bool derivePublicKey();

    QString m_keyPath;
    QByteArray m_seed;
    QByteArray m_pubKey;
};
