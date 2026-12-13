#include "platform/fs_util.h"

#include "omarchy_kit/core/fs_util.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocalSocket>
#include <QRandomGenerator>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <iostream>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

namespace omarchy::fs {

namespace {

enum class CopyStatus {
    Missing,
    SkippedExisting,
    Copied,
    Error,
};

struct FdGuard {
    int fd = -1;
    ~FdGuard() {
        if (fd >= 0)
            ::close(fd);
    }
    int release() {
        const int out = fd;
        fd = -1;
        return out;
    }
};

struct DirGuard {
    DIR *dir = nullptr;
    ~DirGuard() {
        if (dir)
            ::closedir(dir);
    }
};

bool isSafeRelativeMigrationPath(const QString &rel) {
    if (rel.isEmpty() || QDir::isAbsolutePath(rel) || rel.contains(QLatin1Char('\\')) || rel.contains(QLatin1Char('\0')))
        return false;
    const QStringList parts = rel.split(QLatin1Char('/'), Qt::KeepEmptyParts);
    for (const QString &part : parts) {
        if (part.isEmpty() || part == QStringLiteral(".") || part == QStringLiteral(".."))
            return false;
    }
    return true;
}

void tightenOwnedDirIfSafe(int dirFd) {
    struct stat st {};
    if (::fstat(dirFd, &st) != 0)
        return;
    // Tighten app-owned directories to 0700 without touching sticky shared dirs like /tmp.
    if (st.st_uid == ::geteuid() && (st.st_mode & S_ISVTX) == 0)
        ::fchmod(dirFd, 0700);
}

int openUniqueTempFileAt(int dirFd, bool ownerOnly, QByteArray *tmpNameOut) {
    const qint64 pid = static_cast<qint64>(::getpid());
    const mode_t mode = ownerOnly ? 0600 : 0644;
    for (int attempt = 0; attempt < 16; ++attempt) {
        const quint64 rnd = QRandomGenerator::system()->generate64();
        const QByteArray name = QStringLiteral(".tmp-%1-%2")
                                    .arg(pid)
                                    .arg(rnd, 16, 16, QLatin1Char('0'))
                                    .toUtf8();
        const int fd = ::openat(dirFd, name.constData(),
                                O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, mode);
        if (fd >= 0) {
            if (ownerOnly && ::fchmod(fd, 0600) != 0) {
                ::close(fd);
                ::unlinkat(dirFd, name.constData(), 0);
                return -1;
            }
            if (tmpNameOut)
                *tmpNameOut = name;
            return fd;
        }
        if (errno != EEXIST)
            return -1;
    }
    return -1;
}

bool writeAllFd(int fd, const char *data, size_t len) {
    size_t written = 0;
    while (written < len) {
        const ssize_t n = ::write(fd, data + written, len - written);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        written += static_cast<size_t>(n);
    }
    return true;
}

CopyStatus copyFileAtomic(const QString &srcPath, const QString &dstPath, bool ownerOnly) {
    const QByteArray srcBytes = QFile::encodeName(srcPath);
    const int rawSrcFd = ::open(srcBytes.constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (rawSrcFd < 0) {
        if (errno == ENOENT)
            return CopyStatus::Missing;
        // ELOOP (symlink), EACCES, etc. fail closed as Error.
        return CopyStatus::Error;
    }
    FdGuard srcFd{rawSrcFd};

    struct stat srcSt {};
    if (::fstat(srcFd.fd, &srcSt) != 0 || !S_ISREG(srcSt.st_mode))
        return CopyStatus::Error;

    const QFileInfo dstInfo(dstPath);
    const QString dstDirPath = dstInfo.absolutePath();
    const QByteArray baseBytes = QFile::encodeName(dstInfo.fileName());
    if (dstDirPath.isEmpty() || baseBytes.isEmpty() || baseBytes == "." || baseBytes == "..")
        return CopyStatus::Error;

    if (!QDir().mkpath(dstDirPath))
        return CopyStatus::Error;

    const QByteArray dstDirBytes = QFile::encodeName(dstDirPath);
    const int rawDirFd = ::open(dstDirBytes.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (rawDirFd < 0)
        return CopyStatus::Error;
    FdGuard dirFd{rawDirFd};

    const bool strictOwnerOnly = ownerOnly || ((srcSt.st_mode & 0077) == 0);
    if (strictOwnerOnly)
        tightenOwnedDirIfSafe(dirFd.fd);

    struct stat dstSt {};
    if (::fstatat(dirFd.fd, baseBytes.constData(), &dstSt, AT_SYMLINK_NOFOLLOW) == 0) {
        if (S_ISLNK(dstSt.st_mode))
            return CopyStatus::Error;
        return CopyStatus::SkippedExisting;
    } else if (errno != ENOENT) {
        return CopyStatus::Error;
    }

    QByteArray tmpName;
    const int rawTmpFd = openUniqueTempFileAt(dirFd.fd, strictOwnerOnly, &tmpName);
    if (rawTmpFd < 0)
        return CopyStatus::Error;
    FdGuard tmpFd{rawTmpFd};

    auto cleanupTmp = [&]() {
        if (tmpFd.fd >= 0) {
            ::close(tmpFd.release());
        }
        ::unlinkat(dirFd.fd, tmpName.constData(), 0);
    };

    char buf[65536];
    for (;;) {
        const ssize_t n = ::read(srcFd.fd, buf, sizeof(buf));
        if (n < 0) {
            if (errno == EINTR)
                continue;
            cleanupTmp();
            return CopyStatus::Error;
        }
        if (n == 0)
            break;
        if (!writeAllFd(tmpFd.fd, buf, static_cast<size_t>(n))) {
            cleanupTmp();
            return CopyStatus::Error;
        }
    }

    if (::fsync(tmpFd.fd) != 0) {
        cleanupTmp();
        return CopyStatus::Error;
    }
    if (::close(tmpFd.release()) != 0) {
        ::unlinkat(dirFd.fd, tmpName.constData(), 0);
        return CopyStatus::Error;
    }

#if defined(__linux__) && defined(RENAME_NOREPLACE)
    int renRes = ::renameat2(dirFd.fd, tmpName.constData(), dirFd.fd, baseBytes.constData(), RENAME_NOREPLACE);
    if (renRes != 0 && (errno == ENOSYS || errno == EINVAL))
        renRes = ::renameat(dirFd.fd, tmpName.constData(), dirFd.fd, baseBytes.constData());
    if (renRes != 0) {
        const int savedErr = errno;
        ::unlinkat(dirFd.fd, tmpName.constData(), 0);
        if (savedErr == EEXIST)
            return CopyStatus::SkippedExisting;
        return CopyStatus::Error;
    }
#else
    if (::renameat(dirFd.fd, tmpName.constData(), dirFd.fd, baseBytes.constData()) != 0) {
        ::unlinkat(dirFd.fd, tmpName.constData(), 0);
        return CopyStatus::Error;
    }
#endif

    ::fsync(dirFd.fd);
    return CopyStatus::Copied;
}

void copyDirRecursiveAtomic(const QString &srcRoot, const QString &dstRoot, bool ownerOnly, int depth,
                            LegacyMigrationReport &report) {
    if (depth > 16) {
        ++report.errors;
        return;
    }

    const QByteArray srcBytes = QFile::encodeName(srcRoot);
    const int rawSrcDirFd = ::open(srcBytes.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (rawSrcDirFd < 0) {
        if (errno == ENOENT)
            return;
        ++report.errors;
        return;
    }
    DIR *rawDir = ::fdopendir(rawSrcDirFd);
    if (!rawDir) {
        ::close(rawSrcDirFd);
        ++report.errors;
        return;
    }
    DirGuard srcDir{rawDir};

    const QByteArray dstBytes = QFile::encodeName(dstRoot);
    struct stat dstSt {};
    if (::lstat(dstBytes.constData(), &dstSt) == 0) {
        if (S_ISLNK(dstSt.st_mode) || !S_ISDIR(dstSt.st_mode)) {
            ++report.errors;
            return;
        }
    } else if (errno == ENOENT) {
        if (!QDir().mkpath(dstRoot)) {
            ++report.errors;
            return;
        }
    } else {
        ++report.errors;
        return;
    }

    if (ownerOnly) {
        const int rawDstDirFd = ::open(dstBytes.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (rawDstDirFd < 0) {
            ++report.errors;
            return;
        }
        FdGuard dstDirFd{rawDstDirFd};
        tightenOwnedDirIfSafe(dstDirFd.fd);
    }

    const int srcDirFd = ::dirfd(srcDir.dir);
    for (;;) {
        errno = 0;
        const struct dirent *ent = ::readdir(srcDir.dir);
        if (!ent) {
            if (errno != 0)
                ++report.errors;
            break;
        }
        if (std::strcmp(ent->d_name, ".") == 0 || std::strcmp(ent->d_name, "..") == 0)
            continue;

        struct stat childSt {};
        if (::fstatat(srcDirFd, ent->d_name, &childSt, AT_SYMLINK_NOFOLLOW) != 0) {
            ++report.errors;
            continue;
        }
        if (S_ISLNK(childSt.st_mode))
            continue; // Never follow symlinks inside subdirectories.

        const QString childName = QFile::decodeName(ent->d_name);
        const QString srcChild = srcRoot + QLatin1Char('/') + childName;
        const QString dstChild = dstRoot + QLatin1Char('/') + childName;
        if (S_ISDIR(childSt.st_mode)) {
            copyDirRecursiveAtomic(srcChild, dstChild, ownerOnly, depth + 1, report);
        } else {
            const CopyStatus st = copyFileAtomic(srcChild, dstChild, ownerOnly);
            if (st == CopyStatus::Copied)
                ++report.copiedFiles;
            else if (st == CopyStatus::SkippedExisting)
                ++report.skippedExisting;
            else if (st == CopyStatus::Error)
                ++report.errors;
        }
    }
}

} // namespace

QString xdgConfigDir(const QString &appFolder) {
    return OmarchyKit::Core::FsUtil::xdgConfigDir(appFolder);
}

QString xdgDataDir(const QString &appId) {
    return OmarchyKit::Core::FsUtil::xdgDataDir(appId);
}

QString xdgStateDir(const QString &appId) {
    return OmarchyKit::Core::FsUtil::xdgStateDir(appId);
}

QString xdgCacheDir(const QString &appId) {
    const QString env = qEnvironmentVariable("XDG_CACHE_HOME").trimmed();
    const QString base = env.isEmpty() ? (QDir::homePath() + QStringLiteral("/.cache")) : env;
    return base + QLatin1Char('/') + appId;
}

bool writeAtomicFile(const QString &filePath, const QByteArray &data, bool ownerOnly) {
    if (ownerOnly) {
        const QString dirPath = QFileInfo(QDir::cleanPath(filePath.trimmed())).absolutePath();
        if (!dirPath.isEmpty()) {
            const QByteArray dirBytes = QFile::encodeName(dirPath);
            struct stat st {};
            if (::lstat(dirBytes.constData(), &st) != 0) {
                if (!OmarchyKit::Core::FsUtil::ensurePrivateDir0700(dirPath))
                    return false;
            } else if (S_ISLNK(st.st_mode) || !S_ISDIR(st.st_mode)) {
                return false;
            } else if (st.st_uid == ::geteuid() && (st.st_mode & S_ISVTX) == 0) {
                if (!OmarchyKit::Core::FsUtil::ensurePrivateDir0700(dirPath))
                    return false;
            }
        }
    }
    return OmarchyKit::Core::FsUtil::writeAtomicFile(filePath, data, ownerOnly);
}

bool constantTimeEquals(const QByteArray &a, const QByteArray &b) {
    return OmarchyKit::Core::FsUtil::constantTimeEquals(a, b);
}

bool connectVerifiedLocalSocket(QLocalSocket &sock,
                                const QString &sockPath,
                                int timeoutMs,
                                bool *existsOut,
                                QString *errorOut) {
    if (errorOut)
        errorOut->clear();
    if (existsOut)
        *existsOut = false;

    const QString cleanPath = QDir::cleanPath(sockPath.trimmed());
    if (cleanPath.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("socket path is empty");
        return false;
    }

    const QByteArray raw = QFile::encodeName(cleanPath);
    struct stat st {};
    if (::lstat(raw.constData(), &st) != 0) {
        if (errno == ENOENT) {
            if (errorOut)
                *errorOut = QStringLiteral("socket does not exist: %1").arg(cleanPath);
            return false;
        }
        if (existsOut)
            *existsOut = true;
        if (errorOut)
            *errorOut = QStringLiteral("lstat failed on socket %1: %2")
                            .arg(cleanPath, QString::fromLocal8Bit(std::strerror(errno)));
        return false;
    }

    if (existsOut)
        *existsOut = true;
    if (S_ISLNK(st.st_mode) || !S_ISSOCK(st.st_mode)) {
        if (errorOut)
            *errorOut = QStringLiteral("refusing symlink or non-socket path: %1").arg(cleanPath);
        return false;
    }
    if (st.st_uid != ::geteuid()) {
        if (errorOut)
            *errorOut = QStringLiteral("socket owner mismatch: %1").arg(cleanPath);
        return false;
    }
    if ((st.st_mode & 0777) != 0600) {
        if (errorOut)
            *errorOut = QStringLiteral("socket permissions must be 0600: %1").arg(cleanPath);
        return false;
    }

    sock.connectToServer(cleanPath);
    if (!sock.waitForConnected(timeoutMs > 0 ? timeoutMs : 1500)) {
        if (errorOut)
            *errorOut = QStringLiteral("connect failed (%1): %2").arg(cleanPath, sock.errorString());
        return false;
    }

    struct ucred cred {};
    socklen_t credLen = sizeof(cred);
    const int fd = static_cast<int>(sock.socketDescriptor());
    if (fd < 0 || ::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &credLen) != 0
        || credLen != sizeof(cred) || cred.uid != ::geteuid()) {
        sock.abort();
        if (errorOut)
            *errorOut = QStringLiteral("SO_PEERCRED uid mismatch on socket: %1").arg(cleanPath);
        return false;
    }
    return true;
}

LegacyMigrationReport migrateLegacyFiles(const QString &oldDir,
                                         const QString &newDir,
                                         const QList<LegacyMigrationEntry> &entries,
                                         const QString &markerPath) {
    LegacyMigrationReport report;
    if (!markerPath.isEmpty()) {
        struct stat mSt {};
        const QByteArray mBytes = QFile::encodeName(markerPath);
        if (::lstat(mBytes.constData(), &mSt) == 0) {
            if (S_ISLNK(mSt.st_mode) || !S_ISREG(mSt.st_mode)) {
                ++report.errors;
                return report;
            }
            report.skippedByMarker = true;
            return report;
        } else if (errno != ENOENT) {
            ++report.errors;
            return report;
        }
    }

    const QString cleanOld = QDir::cleanPath(oldDir);
    const QString cleanNew = QDir::cleanPath(newDir);
    if (cleanOld.isEmpty() || cleanNew.isEmpty() || cleanOld == cleanNew) {
        ++report.errors;
        return report;
    }

    const QByteArray newBytes = QFile::encodeName(cleanNew);
    struct stat newSt {};
    const bool newExists = (::lstat(newBytes.constData(), &newSt) == 0);
    if (newExists) {
        if (S_ISLNK(newSt.st_mode) || !S_ISDIR(newSt.st_mode)) {
            ++report.errors;
            return report;
        }
    } else if (errno != ENOENT) {
        ++report.errors;
        return report;
    }

    const QByteArray oldBytes = QFile::encodeName(cleanOld);
    struct stat oldSt {};
    const bool oldExists = (::lstat(oldBytes.constData(), &oldSt) == 0);
    if (oldExists) {
        if (S_ISLNK(oldSt.st_mode) || !S_ISDIR(oldSt.st_mode)) {
            ++report.errors;
            return report;
        }
        if (newExists) {
            const QString canonOld = QFileInfo(cleanOld).canonicalFilePath();
            const QString canonNew = QFileInfo(cleanNew).canonicalFilePath();
            if (!canonOld.isEmpty() && canonOld == canonNew) {
                ++report.errors;
                return report;
            }
        }
        const int probeOldFd = ::open(oldBytes.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (probeOldFd < 0) {
            ++report.errors;
            return report;
        }
        ::close(probeOldFd);

        for (const LegacyMigrationEntry &entry : entries) {
            QString rel = entry.relativePath.trimmed();
            while (rel.endsWith(QLatin1Char('/')))
                rel.chop(1);
            if (!isSafeRelativeMigrationPath(rel)) {
                ++report.errors;
                continue;
            }
            const QString src = cleanOld + QLatin1Char('/') + rel;
            const QString dst = cleanNew + QLatin1Char('/') + rel;
            if (entry.isDirectory) {
                copyDirRecursiveAtomic(src, dst, entry.ownerOnly, 0, report);
            } else {
                const CopyStatus st = copyFileAtomic(src, dst, entry.ownerOnly);
                if (st == CopyStatus::Copied)
                    ++report.copiedFiles;
                else if (st == CopyStatus::SkippedExisting)
                    ++report.skippedExisting;
                else if (st == CopyStatus::Error)
                    ++report.errors;
            }
        }
    } else if (errno != ENOENT) {
        ++report.errors;
        return report;
    }

    if (!markerPath.isEmpty() && report.errors == 0) {
        const QByteArray markerBody =
            QStringLiteral("migratedAt=%1\n").arg(QDateTime::currentDateTimeUtc().toString(Qt::ISODate)).toUtf8();
        report.markerWritten = writeAtomicFile(markerPath, markerBody, /*ownerOnly=*/true);
        if (!report.markerWritten)
            ++report.errors;
    }
    return report;
}

bool removeStaleLegacyDesktopEntry() {
    const QString appsDir = xdgDataDir(QStringLiteral("applications"));
    if (appsDir.isEmpty())
        return false;

    const QByteArray dirBytes = QFile::encodeName(appsDir);
    struct stat dirSt {};
    if (::lstat(dirBytes.constData(), &dirSt) != 0 || S_ISLNK(dirSt.st_mode) || !S_ISDIR(dirSt.st_mode)
        || dirSt.st_uid != ::geteuid()) {
        return false;
    }

    const int rawDirFd = ::open(dirBytes.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (rawDirFd < 0)
        return false;
    FdGuard dirFd{rawDirFd};

    struct stat entrySt {};
    if (::fstatat(dirFd.fd, "aimvc.desktop", &entrySt, AT_SYMLINK_NOFOLLOW) != 0)
        return false;
    if (S_ISLNK(entrySt.st_mode) || !S_ISREG(entrySt.st_mode) || entrySt.st_uid != ::geteuid())
        return false;

    return ::unlinkat(dirFd.fd, "aimvc.desktop", 0) == 0;
}

bool migrateLegacyAimvcData(const AppIdentity &identity) {
    const QString newConfigDir = xdgConfigDir(identity.configFolder);
    const QString markerPath = newConfigDir + QStringLiteral("/.migrated-from-aimvc");
    {
        struct stat mSt {};
        const QByteArray mBytes = QFile::encodeName(markerPath);
        if (::lstat(mBytes.constData(), &mSt) == 0) {
            if (S_ISLNK(mSt.st_mode) || !S_ISREG(mSt.st_mode)) {
                std::cerr << "omarchy-rocks: refusing to start — migration marker is not a regular file: "
                          << markerPath.toStdString() << '\n';
                return false;
            }
            (void)removeStaleLegacyDesktopEntry();
            return true;
        }
        if (errno != ENOENT) {
            std::cerr << "omarchy-rocks: refusing to start — unable to stat migration marker: "
                      << markerPath.toStdString() << '\n';
            return false;
        }
    }

    const QList<LegacyMigrationEntry> configEntries{
        {QStringLiteral("config.json"), false, false},
        {QStringLiteral("smart-channels.json"), false, false},
        {QStringLiteral("watch-history.json"), false, false},
        {QStringLiteral("enrollment.json"), false, true},
        {QStringLiteral("device.json"), false, true},
        {QStringLiteral("agent-os-consent.json"), false, true},
    };
    const QList<LegacyMigrationEntry> dataEntries{
        {QStringLiteral("device.key"), false, true},
        {QStringLiteral("agent-os-token"), false, true},
        {QStringLiteral("agent-workspace"), true, false},
        {QStringLiteral("skins"), true, false},
        {QStringLiteral("preroll"), true, false},
    };
    const QList<LegacyMigrationEntry> stateEntries{
        {QStringLiteral("runtime.json"), false, true},
    };

    const QString oldDataDir = xdgDataDir(QStringLiteral("aimvc"));
    const QString newDataDir = xdgDataDir(identity.appId);

    const auto cfgRep = migrateLegacyFiles(
        xdgConfigDir(QStringLiteral("aimvc")), newConfigDir, configEntries);
    const auto dataRep = migrateLegacyFiles(oldDataDir, newDataDir, dataEntries);
    const auto stateRep = migrateLegacyFiles(
        xdgStateDir(QStringLiteral("aimvc")), xdgStateDir(identity.appId), stateEntries);

    // Fail closed before DeviceIdentity/Backend startup if legacy device.key migration failed
    // or left old device.key unmigrated, so a fresh Ed25519 key never strands enrollment.json.
    struct stat oldKeySt {};
    struct stat newKeySt {};
    const QByteArray oldKeyBytes = QFile::encodeName(oldDataDir + QStringLiteral("/device.key"));
    const QByteArray newKeyBytes = QFile::encodeName(newDataDir + QStringLiteral("/device.key"));
    const bool oldKeyPresent = (::lstat(oldKeyBytes.constData(), &oldKeySt) == 0) || (errno != ENOENT);
    const bool newKeyRegular = (::lstat(newKeyBytes.constData(), &newKeySt) == 0 && S_ISREG(newKeySt.st_mode));
    if (dataRep.errors > 0 || (oldKeyPresent && !newKeyRegular)) {
        std::cerr << "omarchy-rocks: refusing to start — legacy device.key/data migration failed ("
                  << dataRep.errors << " error(s)). Fix permissions or symlinks in "
                  << oldDataDir.toStdString() << " and retry.\n";
        return false;
    }

    (void)removeStaleLegacyDesktopEntry();

    if (cfgRep.errors == 0 && dataRep.errors == 0 && stateRep.errors == 0) {
        const QByteArray markerBody =
            QStringLiteral("migratedAt=%1\ncopied=%2\n")
                .arg(QDateTime::currentDateTimeUtc().toString(Qt::ISODate))
                .arg(cfgRep.copiedFiles + dataRep.copiedFiles + stateRep.copiedFiles)
                .toUtf8();
        writeAtomicFile(markerPath, markerBody, /*ownerOnly=*/true);
    }
    return true;
}

} // namespace omarchy::fs
