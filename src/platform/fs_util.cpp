#include "platform/fs_util.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <fcntl.h>
#include <openssl/crypto.h>
#include <unistd.h>

namespace omarchy::fs {

QString xdgConfigDir(const QString &appFolder) {
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QLatin1Char('/') + appFolder;
}

QString xdgDataDir(const QString &appId) {
    const QString env = qEnvironmentVariable("XDG_DATA_HOME").trimmed();
    const QString base = env.isEmpty() ? (QDir::homePath() + QStringLiteral("/.local/share")) : env;
    return base + QLatin1Char('/') + appId;
}

QString xdgStateDir(const QString &appId) {
    const QString env = qEnvironmentVariable("XDG_STATE_HOME").trimmed();
    const QString base = env.isEmpty() ? (QDir::homePath() + QStringLiteral("/.local/state")) : env;
    return base + QLatin1Char('/') + appId;
}

bool writeAtomicFile(const QString &filePath, const QByteArray &data, bool ownerOnly) {
    const QString dirPath = QFileInfo(filePath).absolutePath();
    if (!QDir().mkpath(dirPath))
        return false;
    QSaveFile out(filePath);
    out.setDirectWriteFallback(false);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    if (ownerOnly && !out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        out.cancelWriting();
        return false;
    }
    if (out.write(data) != data.size() || !out.flush()) {
        out.cancelWriting();
        return false;
    }
    const int fd = out.handle();
    if (fd >= 0)
        ::fsync(fd);
    if (!out.commit())
        return false;
    if (ownerOnly) {
        if (!QFile::setPermissions(filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner))
            return false;
        const int dirFd = ::open(dirPath.toLocal8Bit().constData(), O_RDONLY | O_DIRECTORY);
        if (dirFd >= 0) {
            ::fsync(dirFd);
            ::close(dirFd);
        }
    }
    return true;
}

bool constantTimeEquals(const QByteArray &a, const QByteArray &b) {
    if (a.size() != b.size())
        return false;
    if (a.isEmpty())
        return true;
    return CRYPTO_memcmp(a.constData(), b.constData(), static_cast<size_t>(a.size())) == 0;
}

} // namespace omarchy::fs
