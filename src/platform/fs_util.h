#pragma once

#include <QByteArray>
#include <QString>

// Shared XDG path resolution and atomic file persistence helpers for
// Omarchy desktop apps. Ensures owner-only 0600 files (tokens, consent,
// device IDs) never briefly exist world-readable during writes.
namespace omarchy::fs {

QString xdgConfigDir(const QString &appFolder);
QString xdgDataDir(const QString &appId);
QString xdgStateDir(const QString &appId);

// Atomically writes `data` to `filePath`, creating parent directories.
// When `ownerOnly` is true, sets mode 0600 on the temporary file before commit.
bool writeAtomicFile(const QString &filePath, const QByteArray &data, bool ownerOnly = false);

// Constant-time byte comparison for bearer tokens and secrets.
bool constantTimeEquals(const QByteArray &a, const QByteArray &b);

} // namespace omarchy::fs
