#include "platform/fs_util.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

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
    QDir().mkpath(QFileInfo(filePath).absolutePath());
    QSaveFile out(filePath);
    out.setDirectWriteFallback(false);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    if (ownerOnly)
        out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (out.write(data) != data.size()) {
        out.cancelWriting();
        return false;
    }
    if (!out.commit())
        return false;
    if (ownerOnly)
        QFile::setPermissions(filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

bool constantTimeEquals(const QByteArray &a, const QByteArray &b) {
    if (a.size() != b.size())
        return false;
    unsigned char diff = 0;
    for (qsizetype i = 0; i < a.size(); ++i)
        diff |= static_cast<unsigned char>(a.at(i) ^ b.at(i));
    return diff == 0;
}

} // namespace omarchy::fs
