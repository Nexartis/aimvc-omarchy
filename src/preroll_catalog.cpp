#include "preroll_catalog.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include "platform/app_identity.h"
#include "platform/fs_util.h"

namespace {

bool isSupportedVideoExt(const QString &suffix) {
    const QString s = suffix.toLower();
    return s == QStringLiteral("mp4") || s == QStringLiteral("webm") || s == QStringLiteral("mov")
           || s == QStringLiteral("mkv") || s == QStringLiteral("m4v");
}

QString humanizeStem(const QString &stem) {
    QString out = stem;
    out.replace(QLatin1Char('-'), QLatin1Char(' '));
    out.replace(QLatin1Char('_'), QLatin1Char(' '));
    QStringList parts = out.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (QString &p : parts) {
        if (!p.isEmpty())
            p[0] = p[0].toUpper();
    }
    return parts.isEmpty() ? QStringLiteral("Bezz Bumper") : parts.join(QLatin1Char(' '));
}

} // namespace

QVariantMap PrerollClip::toVariantMap() const {
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("title"), title},
        {QStringLiteral("caption"), caption},
        {QStringLiteral("filePath"), filePath},
        {QStringLiteral("fileUrl"), fileUrl.toString()},
        {QStringLiteral("moods"), moods},
        {QStringLiteral("custom"), custom},
    };
}

QString PrerollCatalog::defaultUserPrerollDir() {
    return omarchy::fs::xdgDataDir(AppIdentity{}.appId) + QStringLiteral("/preroll");
}

QStringList PrerollCatalog::defaultSearchDirs(const QString &bundledOverride) {
    if (!bundledOverride.isEmpty())
        return {bundledOverride};

    QStringList dirs;
    const QString appDir = QCoreApplication::applicationDirPath();
    if (!appDir.isEmpty()) {
        // Installed prefix layout: <prefix>/bin/omarchy-rocks -> <prefix>/share/omarchy-rocks/preroll
        dirs << QDir::cleanPath(appDir + QStringLiteral("/../share/omarchy-rocks/preroll"));
        dirs << QDir::cleanPath(appDir + QStringLiteral("/../share/aimvc/preroll"));
        // Dev build layout: <repo>/build/omarchy-rocks -> <repo>/assets/preroll
        dirs << QDir::cleanPath(appDir + QStringLiteral("/../assets/preroll"));
    }
    dirs << QStringLiteral("/usr/share/omarchy-rocks/preroll");
    dirs << QStringLiteral("/usr/local/share/omarchy-rocks/preroll");
    dirs << QStringLiteral("/usr/share/aimvc/preroll");
    dirs << QStringLiteral("/usr/local/share/aimvc/preroll");
    dirs.removeDuplicates();
    return dirs;
}

PrerollCatalog::PrerollCatalog(const QString &userDir, const QString &bundledDir)
    : m_userDir(userDir.isEmpty() ? defaultUserPrerollDir() : userDir),
      m_bundledDir(bundledDir) {
    reload();
}

void PrerollCatalog::setSkinPrerollDir(const QString &dirPath) {
    if (m_skinPrerollDir == dirPath)
        return;
    m_skinPrerollDir = dirPath;
    reload();
}

void PrerollCatalog::reload() {
    const QString previousId = (m_currentIndex >= 0 && m_currentIndex < m_clips.size())
                                   ? m_clips.at(m_currentIndex).id
                                   : QString();
    m_clips.clear();

    // Detect `~/.local` local-prefix installs where `m_userDir` (`~/.local/share/aimvc/preroll`)
    // also holds the CMake-installed default `preroll-catalog.json`. In that case, an active
    // skin's own bumper pack (e.g. `skins/solunaria/preroll/`) MUST take precedence over the
    // installed default fallback pack, while still respecting any custom clips the user dropped in!
    const QStringList searchDirs = defaultSearchDirs(m_bundledDir);
    const QString cleanUser = QDir::cleanPath(m_userDir);
    bool userDirIsInstalledDefault = false;
    for (const QString &d : searchDirs) {
        if (QDir::cleanPath(d) == cleanUser) {
            userDirIsInstalledDefault = true;
            break;
        }
    }

    // 1. User custom drop-in directory takes top priority when distinct from installed defaults.
    QDir().mkpath(m_userDir);
    if (!userDirIsInstalledDefault)
        loadDirectory(m_userDir, /*markCustom=*/true);

    // 2. Active skin's bespoke bumper pack (e.g. skins/solunaria/preroll/).
    const int beforeSkin = static_cast<int>(m_clips.size());
    if (!m_skinPrerollDir.isEmpty() && QFileInfo::exists(m_skinPrerollDir))
        loadDirectory(m_skinPrerollDir, /*markCustom=*/false);

    // 3. Shared bundled fallback bumper pack (used when the active skin has no own preroll pack).
    if (static_cast<int>(m_clips.size()) == beforeSkin) {
        for (const QString &dir : searchDirs) {
            if (!userDirIsInstalledDefault && QDir::cleanPath(dir) == cleanUser)
                continue;
            if (QFileInfo::exists(dir))
                loadDirectory(dir, /*markCustom=*/false);
        }
    }

    m_currentIndex = -1;
    if (!previousId.isEmpty()) {
        for (int i = 0; i < m_clips.size(); ++i) {
            if (m_clips.at(i).id == previousId) {
                m_currentIndex = i;
                break;
            }
        }
    }
    if (m_currentIndex < 0 && !m_clips.isEmpty())
        m_currentIndex = 0;
}

void PrerollCatalog::loadDirectory(const QString &dirPath, bool markCustom) {
    QDir dir(dirPath);
    if (!dir.exists())
        return;

    QSet<QString> seenIds;
    QSet<QString> seenPaths;
    for (const PrerollClip &c : m_clips) {
        seenIds.insert(c.id);
        seenPaths.insert(QFileInfo(c.filePath).canonicalFilePath());
    }

    // Load structured preroll-catalog.json entries first if present.
    const QString manifestPath = dir.filePath(QStringLiteral("preroll-catalog.json"));
    if (QFileInfo::exists(manifestPath)) {
        QFile mf(manifestPath);
        if (mf.open(QIODevice::ReadOnly)) {
            const QJsonObject root = QJsonDocument::fromJson(mf.readAll()).object();
            const QJsonArray arr = root.value(QStringLiteral("clips")).toArray();
            const QString rootCanon = QFileInfo(dir.absolutePath()).canonicalFilePath();
            for (const QJsonValue &v : arr) {
                const QJsonObject obj = v.toObject();
                const QString rel = obj.value(QStringLiteral("file")).toString().trimmed();
                if (rel.isEmpty() || rel.contains(QStringLiteral("..")) || QDir::isAbsolutePath(rel))
                    continue;
                const QFileInfo fi(dir.filePath(rel));
                if (!fi.exists() || !fi.isFile() || !isSupportedVideoExt(fi.suffix()))
                    continue;
                const QString canon = fi.canonicalFilePath();
                if (rootCanon.isEmpty() || canon.isEmpty() || !canon.startsWith(rootCanon + QLatin1Char('/')))
                    continue;
                const QString id = obj.value(QStringLiteral("id")).toString().trimmed().isEmpty()
                                       ? fi.completeBaseName().toLower()
                                       : obj.value(QStringLiteral("id")).toString().trimmed();
                if (seenIds.contains(id) || seenPaths.contains(canon))
                    continue;

                PrerollClip clip;
                clip.id = id;
                clip.title = obj.value(QStringLiteral("title")).toString().trimmed();
                if (clip.title.isEmpty())
                    clip.title = humanizeStem(fi.completeBaseName());
                clip.caption = obj.value(QStringLiteral("caption")).toString().trimmed();
                if (clip.caption.isEmpty())
                    clip.caption = QStringLiteral("Bezz is cueing up the stream...");
                clip.filePath = fi.absoluteFilePath();
                clip.fileUrl = QUrl::fromLocalFile(clip.filePath);
                for (const QJsonValue &mv : obj.value(QStringLiteral("moods")).toArray()) {
                    const QString m = mv.toString().trimmed().toLower();
                    if (!m.isEmpty())
                        clip.moods.append(m);
                }
                if (clip.moods.isEmpty())
                    clip.moods = {QStringLiteral("loading"), QStringLiteral("connecting"), QStringLiteral("buffering")};
                clip.custom = markCustom;

                m_clips.append(clip);
                seenIds.insert(clip.id);
                seenPaths.insert(canon);
            }
        }
    }

    // Auto-discover any extra loose `.mp4`/`.webm`/`.mov` files dropped directly into the folder!
    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Readable, QDir::Name);
    for (const QFileInfo &fi : entries) {
        if (!isSupportedVideoExt(fi.suffix()))
            continue;
        const QString canon = fi.canonicalFilePath();
        const QString id = fi.completeBaseName().toLower();
        if (seenIds.contains(id) || seenPaths.contains(canon))
            continue;

        PrerollClip clip;
        clip.id = id;
        clip.title = humanizeStem(fi.completeBaseName());
        clip.caption = clip.title + QStringLiteral("...");
        clip.filePath = fi.absoluteFilePath();
        clip.fileUrl = QUrl::fromLocalFile(clip.filePath);
        clip.moods = {QStringLiteral("loading"), QStringLiteral("connecting"), QStringLiteral("buffering"),
                      QStringLiteral("switching"), QStringLiteral("retry")};
        clip.custom = markCustom;

        m_clips.append(clip);
        seenIds.insert(clip.id);
        seenPaths.insert(canon);
    }
}

QVariantList PrerollCatalog::toVariantList() const {
    QVariantList out;
    out.reserve(m_clips.size());
    for (const PrerollClip &c : m_clips)
        out.append(c.toVariantMap());
    return out;
}

PrerollClip PrerollCatalog::current() const {
    if (m_currentIndex >= 0 && m_currentIndex < m_clips.size())
        return m_clips.at(m_currentIndex);
    return {};
}

PrerollClip PrerollCatalog::pickNext(const QString &mood) {
    if (m_clips.isEmpty())
        return {};

    const QString m = mood.trimmed().toLower();
    QList<int> candidates;
    if (!m.isEmpty()) {
        for (int i = 0; i < m_clips.size(); ++i) {
            if (m_clips.at(i).moods.contains(m))
                candidates.append(i);
        }
    }
    if (candidates.isEmpty()) {
        for (int i = 0; i < m_clips.size(); ++i)
            candidates.append(i);
    }

    int chosen = candidates.at(m_rotationCursor % candidates.size());
    if (candidates.size() > 1 && chosen == m_currentIndex) {
        ++m_rotationCursor;
        chosen = candidates.at(m_rotationCursor % candidates.size());
    }
    ++m_rotationCursor;
    m_currentIndex = chosen;
    return m_clips.at(m_currentIndex);
}
