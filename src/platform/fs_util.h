#pragma once

#include "platform/app_identity.h"

#include <QByteArray>
#include <QList>
#include <QString>

class QLocalSocket;

// Shared XDG path resolution and atomic file persistence helpers for
// Omarchy desktop apps. Ensures owner-only 0600 files (tokens, consent,
// device IDs) never briefly exist world-readable during writes.
namespace omarchy::fs {

QString xdgConfigDir(const QString &appFolder);
QString xdgDataDir(const QString &appId);
QString xdgStateDir(const QString &appId);
QString xdgCacheDir(const QString &appId);

// Atomically writes `data` to `filePath`, creating parent directories.
// When `ownerOnly` is true, sets mode 0600 on the temporary file before commit.
bool writeAtomicFile(const QString &filePath, const QByteArray &data, bool ownerOnly = false);

// Verifies an AF_UNIX socket via lstat (S_ISSOCK, !S_ISLNK, current UID, 0600),
// connects `sock`, and validates kernel SO_PEERCRED UID == geteuid().
// `*existsOut` is false only when lstat() returns ENOENT.
bool connectVerifiedLocalSocket(QLocalSocket &sock,
                                const QString &sockPath,
                                int timeoutMs = 1500,
                                bool *existsOut = nullptr,
                                QString *errorOut = nullptr);

// Constant-time byte comparison for bearer tokens and secrets.
bool constantTimeEquals(const QByteArray &a, const QByteArray &b);

// Parameterized non-destructive per-file/per-directory XDG migration entry.
struct LegacyMigrationEntry {
    QString relativePath;
    bool isDirectory = false;
    bool ownerOnly = false;
};

struct LegacyMigrationReport {
    bool skippedByMarker = false;
    bool markerWritten = false;
    int copiedFiles = 0;
    int skippedExisting = 0;
    int errors = 0;
};

// Copies missing files/subtrees from `oldDir` into `newDir` atomically without
// modifying `oldDir` and without skipping `newDir` if it already exists.
// Never follows symlinks and enforces 0600 on `ownerOnly` entries.
// When `markerPath` is non-empty, skips immediately if it already exists and
// writes it (0600) once migration completes with zero errors.
LegacyMigrationReport migrateLegacyFiles(const QString &oldDir,
                                         const QString &newDir,
                                         const QList<LegacyMigrationEntry> &entries,
                                         const QString &markerPath = {});

// Safely removes a stale user-owned legacy `$XDG_DATA_HOME/applications/aimvc.desktop`
// regular file (never following symlinks, verifying `!S_ISLNK && S_ISREG && st_uid == geteuid()`).
// Returns true if removed, false if absent or skipped.
bool removeStaleLegacyDesktopEntry();

// Non-destructive one-time per-file XDG migration from legacy `aimvc` directories
// (config, data, state) into `identity` directories, plus safe cleanup of stale
// user-owned `aimvc.desktop`. Fails closed (returns false) if the migration marker
// is invalid or if legacy `device.key` / data migration fails.
bool migrateLegacyAimvcData(const AppIdentity &identity);

} // namespace omarchy::fs
