#include "platform/fs_util.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <openssl/crypto.h>
#include <sys/stat.h>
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

    if (ownerOnly) {
        // Use mkostemp so the staging file is created atomically with 0600 permissions
        // (zero pre-fchmod umask window) and renamed over the target after fsync.
        const QByteArray dstEncoded = QFile::encodeName(filePath);
        QByteArray tmpl = dstEncoded + ".tmp.XXXXXX";
        const int fd = ::mkostemp(tmpl.data(), O_CLOEXEC);
        if (fd < 0)
            return false;
        ::fchmod(fd, S_IRUSR | S_IWUSR);

        const char *ptr = data.constData();
        qsizetype remaining = data.size();
        bool writeOk = true;
        while (remaining > 0) {
            const ssize_t n = ::write(fd, ptr, static_cast<size_t>(remaining));
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                writeOk = false;
                break;
            }
            if (n == 0) {
                writeOk = false;
                break;
            }
            ptr += n;
            remaining -= n;
        }

        if (!writeOk || ::fsync(fd) != 0) {
            ::close(fd);
            ::unlink(tmpl.constData());
            return false;
        }
        if (::close(fd) != 0) {
            ::unlink(tmpl.constData());
            return false;
        }
        if (::rename(tmpl.constData(), dstEncoded.constData()) != 0) {
            ::unlink(tmpl.constData());
            return false;
        }
        const int dirFd = ::open(QFile::encodeName(dirPath).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (dirFd >= 0) {
            ::fsync(dirFd);
            ::close(dirFd);
        }
        return true;
    }

    QSaveFile out(filePath);
    out.setDirectWriteFallback(false);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    if (out.write(data) != data.size() || !out.flush()) {
        out.cancelWriting();
        return false;
    }
    const int fd = out.handle();
    if (fd >= 0)
        ::fsync(fd);
    return out.commit();
}

bool constantTimeEquals(const QByteArray &a, const QByteArray &b) {
    if (a.size() != b.size())
        return false;
    if (a.isEmpty())
        return true;
    return CRYPTO_memcmp(a.constData(), b.constData(), static_cast<size_t>(a.size())) == 0;
}

} // namespace omarchy::fs
