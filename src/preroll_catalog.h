#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

struct PrerollClip {
    QString id;
    QString title;
    QString caption;
    QString filePath;
    QUrl fileUrl;
    QStringList moods;
    bool custom = false;

    QVariantMap toVariantMap() const;
};

// Local Pre-Roll & Bezz Broadcast Bumper Catalog.
// Loads bundled Bezz loop clips (installed alongside the app in share/aimvc/preroll/)
// plus any operator-added custom `.mp4`/`.webm`/`.mov` files dropped into
// `~/.local/share/aimvc/preroll/` (with optional `preroll-catalog.json` metadata).
// Guarantees an instant local video is always ready for connecting, buffering,
// channel switching, or retry states — zero spinning loaders!
class PrerollCatalog {
public:
    explicit PrerollCatalog(const QString &userDir = {}, const QString &bundledDir = {});

    void reload();
    void setSkinPrerollDir(const QString &dirPath);

    QString userDirectory() const { return m_userDir; }
    int count() const { return static_cast<int>(m_clips.size()); }
    bool isEmpty() const { return m_clips.isEmpty(); }
    const QList<PrerollClip> &clips() const { return m_clips; }
    QVariantList toVariantList() const;

    // Pick the next clip matching `mood` (e.g. "connecting", "buffering", "retry", "switching", "idle")
    // while avoiding repeating the same clip twice in a row when >= 2 candidates exist.
    PrerollClip pickNext(const QString &mood = {});
    PrerollClip current() const;

    static QString defaultUserPrerollDir();
    static QStringList defaultSearchDirs(const QString &bundledOverride = {});

private:
    void loadDirectory(const QString &dirPath, bool markCustom);

    QString m_userDir;
    QString m_bundledDir;
    QString m_skinPrerollDir;
    QList<PrerollClip> m_clips;
    int m_currentIndex = -1;
    int m_rotationCursor = 0;
};
