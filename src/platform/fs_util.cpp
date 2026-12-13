#include "platform/fs_util.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <openssl/crypto.h>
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

QString xdgCacheDir(const QString &appId) {
    const QString env = qEnvironmentVariable("XDG_CACHE_HOME").trimmed();
    const QString base = env.isEmpty() ? (QDir::homePath() + QStringLiteral("/.cache")) : env;
    return base + QLatin1Char('/') + appId;
}

bool writeAtomicFile(const QString &filePath, const QByteArray &data, bool ownerOnly) {
    const QFileInfo fi(filePath);
    const QString dirPath = fi.absolutePath();
    const QByteArray baseBytes = QFile::encodeName(fi.fileName());
    if (dirPath.isEmpty() || baseBytes.isEmpty() || baseBytes == "." || baseBytes == "..")
        return false;

    if (!QDir().mkpath(dirPath))
        return false;

    const QByteArray dirBytes = QFile::encodeName(dirPath);
    const int rawDirFd = ::open(dirBytes.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (rawDirFd < 0)
        return false;
    FdGuard dirFd{rawDirFd};

    if (ownerOnly)
        tightenOwnedDirIfSafe(dirFd.fd);

    struct stat dstSt {};
    if (::fstatat(dirFd.fd, baseBytes.constData(), &dstSt, AT_SYMLINK_NOFOLLOW) == 0) {
        if (S_ISLNK(dstSt.st_mode) || S_ISDIR(dstSt.st_mode))
            return false;
    } else if (errno != ENOENT) {
        return false;
    }

    QByteArray tmpName;
    const int rawTmpFd = openUniqueTempFileAt(dirFd.fd, ownerOnly, &tmpName);
    if (rawTmpFd < 0)
        return false;
    FdGuard tmpFd{rawTmpFd};

    if (!writeAllFd(tmpFd.fd, data.constData(), static_cast<size_t>(data.size())) || ::fsync(tmpFd.fd) != 0) {
        ::close(tmpFd.release());
        ::unlinkat(dirFd.fd, tmpName.constData(), 0);
        return false;
    }
    if (::close(tmpFd.release()) != 0) {
        ::unlinkat(dirFd.fd, tmpName.constData(), 0);
        return false;
    }
    if (::renameat(dirFd.fd, tmpName.constData(), dirFd.fd, baseBytes.constData()) != 0) {
        ::unlinkat(dirFd.fd, tmpName.constData(), 0);
        return false;
    }
    ::fsync(dirFd.fd);
    return true;
}

bool constantTimeEquals(const QByteArray &a, const QByteArray &b) {
    if (a.size() != b.size())
        return false;
    if (a.isEmpty())
        return true;
    return CRYPTO_memcmp(a.constData(), b.constData(), static_cast<size_t>(a.size())) == 0;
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

} // namespace omarchy::fs
