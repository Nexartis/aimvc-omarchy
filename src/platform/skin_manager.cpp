#include "platform/skin_manager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include "platform/app_identity.h"
#include "platform/fs_util.h"

namespace {

QColor parseColor(const QJsonObject &obj, const QString &key, const QColor &fallback) {
    const QString s = obj.value(key).toString().trimmed();
    if (!s.isEmpty() && QColor::isValidColorName(s))
        return QColor(s);
    return fallback;
}

QUrl resolveSafeAssetUrl(const QDir &skinDir, const QString &relPath, const QUrl &fallback) {
    const QString trimmed = relPath.trimmed();
    if (trimmed.isEmpty() || trimmed.contains(QStringLiteral("..")))
        return fallback;
    if (trimmed.startsWith(QStringLiteral("qrc:/")))
        return QUrl(trimmed);
    if (QDir::isAbsolutePath(trimmed))
        return fallback;
    const QString rootCanon = QFileInfo(skinDir.absolutePath()).canonicalFilePath();
    if (rootCanon.isEmpty())
        return fallback;
    const QFileInfo fi(skinDir.filePath(trimmed));
    if (!fi.exists() || !fi.isFile())
        return fallback;
    const QString fileCanon = fi.canonicalFilePath();
    if (fileCanon.isEmpty() || !fileCanon.startsWith(rootCanon + QLatin1Char('/')))
        return fallback;
    return QUrl::fromLocalFile(fileCanon);
}

} // namespace

QVariantMap SkinDescriptor::toVariantMap() const {
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("subtitle"), subtitle},
        {QStringLiteral("author"), author},
        {QStringLiteral("custom"), custom},
        {QStringLiteral("accent"), palette.colors.value(QStringLiteral("accent"), QColor(QStringLiteral("#7C5CF6"))).name()},
        {QStringLiteral("secondary"), secondaryColor.name()},
        {QStringLiteral("background"), palette.colors.value(QStringLiteral("background"), QColor(QStringLiteral("#09090F"))).name()},
        {QStringLiteral("backdropUrl"), backdropUrl.toString()},
        {QStringLiteral("brandMarkUrl"), brandMarkUrl.toString()},
        {QStringLiteral("defaultChannelId"), defaultChannelId},
        {QStringLiteral("defaultItemId"), defaultItemId},
        {QStringLiteral("defaultLabel"), defaultLabel},
    };
}

SkinDescriptor SkinManager::builtinFallbackSkin() {
    SkinDescriptor d;
    d.id = QStringLiteral("aimvc-lunar");
    d.name = QStringLiteral("AIMVC Lunar");
    d.subtitle = QStringLiteral("24/7 Orbital Broadcast · MusicVideoChannel Inspired");
    d.author = QStringLiteral("AIMVC");
    d.palette.light = false;
    d.palette.colors = {
        {QStringLiteral("background"), QColor(QStringLiteral("#09090F"))},
        {QStringLiteral("foreground"), QColor(QStringLiteral("#F4F4F8"))},
        {QStringLiteral("accent"), QColor(QStringLiteral("#7C5CF6"))},
        {QStringLiteral("red"), QColor(QStringLiteral("#F43F5E"))},
        {QStringLiteral("green"), QColor(QStringLiteral("#10B981"))},
        {QStringLiteral("yellow"), QColor(QStringLiteral("#F59E0B"))},
        {QStringLiteral("blue"), QColor(QStringLiteral("#6366F1"))},
        {QStringLiteral("magenta"), QColor(QStringLiteral("#EC4899"))},
        {QStringLiteral("cyan"), QColor(QStringLiteral("#26D9F2"))},
        {QStringLiteral("color0"), QColor(QStringLiteral("#09090F"))},
        {QStringLiteral("color7"), QColor(QStringLiteral("#E2E2EC"))},
        {QStringLiteral("color8"), QColor(QStringLiteral("#8E90A6"))},
    };
    d.secondaryColor = QColor(QStringLiteral("#26D9F2"));
    d.backdropUrl = QUrl(QStringLiteral("qrc:/brand/aimvc-moon-hero.jpg"));
    d.backdropWidth = 1920;
    d.backdropHeight = 1080;
    d.brandMarkUrl = QUrl(QStringLiteral("qrc:/brand/aimvc-horizontal.svg"));
    d.emblemUrl = QUrl(QStringLiteral("qrc:/aimvc.svg"));
    d.defaultChannelId = QStringLiteral("smart-best-of-dhh-unfiltered-interviews");
    d.defaultItemId = QStringLiteral("yt-NYFGCESmikA");
    d.defaultLabel = QStringLiteral("DHH × Lex Fridman #501 — Linux, AI & Agentic Engineering");
    d.defaultTitle = QStringLiteral("DHH: Future of Programming, AI, Agentic Engineering, Vibe Coding & Linux | Lex Fridman Podcast #501");
    d.defaultCreator = QStringLiteral("Lex Fridman");
    d.defaultSourceUri = QStringLiteral("https://www.youtube.com/watch?v=NYFGCESmikA");
    d.defaultConnector = QStringLiteral("youtube");
    d.defaultDurationSec = 18951;
    return d;
}

QString SkinManager::defaultUserSkinsDir() {
    return omarchy::fs::xdgDataDir(AppIdentity{}.appId) + QStringLiteral("/skins");
}

QStringList SkinManager::defaultSearchDirs(const QString &bundledOverride) {
    if (!bundledOverride.isEmpty())
        return {bundledOverride};

    QStringList dirs;
    const QString appDir = QCoreApplication::applicationDirPath();
    if (!appDir.isEmpty()) {
        dirs << QDir::cleanPath(appDir + QStringLiteral("/../share/omarchy-rocks/skins"));
        dirs << QDir::cleanPath(appDir + QStringLiteral("/../share/aimvc/skins"));
        dirs << QDir::cleanPath(appDir + QStringLiteral("/../assets/skins"));
    }
    dirs << QStringLiteral("/usr/share/omarchy-rocks/skins");
    dirs << QStringLiteral("/usr/local/share/omarchy-rocks/skins");
    dirs << QStringLiteral("/usr/share/aimvc/skins");
    dirs << QStringLiteral("/usr/local/share/aimvc/skins");
    dirs.removeDuplicates();
    return dirs;
}

SkinManager::SkinManager(const QString &userSkinsDir, const QString &bundledSkinsDir, QObject *parent)
    : QObject(parent),
      m_userDir(userSkinsDir.isEmpty() ? defaultUserSkinsDir() : userSkinsDir),
      m_bundledDir(bundledSkinsDir),
      m_active(builtinFallbackSkin()) {
    reload();
}

void SkinManager::reload() {
    const QString prevId = m_active.id;
    m_skins.clear();

    QDir().mkpath(m_userDir);
    // Scan bundled skins first for stable default ordering (`aimvc-lunar`, `solunaria`, ...),
    // then user custom drop-ins (which can override by ID or append new skins!).
    for (const QString &dir : defaultSearchDirs(m_bundledDir)) {
        if (QDir::cleanPath(dir) == QDir::cleanPath(m_userDir))
            continue;
        if (QFileInfo::exists(dir))
            scanDirectory(dir, /*markCustom=*/false);
    }
    scanDirectory(m_userDir, /*markCustom=*/true);

    if (m_skins.isEmpty())
        m_skins.append(builtinFallbackSkin());

    // Keep default `aimvc-lunar` first if present.
    for (int i = 1; i < m_skins.size(); ++i) {
        if (m_skins.at(i).id == QStringLiteral("aimvc-lunar")) {
            m_skins.move(i, 0);
            break;
        }
    }

    emit catalogChanged();

    if (!setActiveSkinId(prevId))
        setActiveSkinId(m_skins.first().id);
}

void SkinManager::scanDirectory(const QString &baseDir, bool markCustom) {
    QDir root(baseDir);
    if (!root.exists())
        return;

    const QFileInfoList subdirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &sub : subdirs) {
        SkinDescriptor desc;
        if (!loadSkinManifest(sub.absoluteFilePath(), markCustom, &desc))
            continue;

        bool replaced = false;
        for (int i = 0; i < m_skins.size(); ++i) {
            if (m_skins.at(i).id == desc.id) {
                if (markCustom) {
                    m_skins[i] = desc;
                }
                replaced = true;
                break;
            }
        }
        if (!replaced)
            m_skins.append(desc);
    }
}

bool SkinManager::loadSkinManifest(const QString &skinDir, bool markCustom, SkinDescriptor *out) const {
    QDir dir(skinDir);
    const QString manifestPath = dir.filePath(QStringLiteral("skin.json"));
    QFile f(manifestPath);
    if (!f.open(QIODevice::ReadOnly))
        return false;

    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    if (root.isEmpty())
        return false;

    SkinDescriptor d = builtinFallbackSkin();
    const QString id = root.value(QStringLiteral("id")).toString().trimmed().toLower();
    d.id = id.isEmpty() ? dir.dirName().toLower() : id;
    d.name = root.value(QStringLiteral("name")).toString(d.id).trimmed();
    d.subtitle = root.value(QStringLiteral("subtitle")).toString().trimmed();
    d.author = root.value(QStringLiteral("author")).toString(QStringLiteral("AIMVC")).trimmed();
    d.rootDir = dir.absolutePath();
    d.custom = markCustom;

    // Palette
    const QJsonObject pal = root.value(QStringLiteral("palette")).toObject();
    if (!pal.isEmpty()) {
        d.palette.light = pal.value(QStringLiteral("light")).toBool(false);
        const QColor bg = parseColor(pal, QStringLiteral("background"), QColor(QStringLiteral("#09090F")));
        const QColor fg = parseColor(pal, QStringLiteral("foreground"), QColor(QStringLiteral("#F4F4F8")));
        const QColor acc = parseColor(pal, QStringLiteral("accent"), QColor(QStringLiteral("#7C5CF6")));
        const QColor sec = parseColor(pal, QStringLiteral("secondary"), QColor(QStringLiteral("#26D9F2")));
        d.secondaryColor = sec;
        d.palette.colors = {
            {QStringLiteral("background"), bg},
            {QStringLiteral("foreground"), fg},
            {QStringLiteral("accent"), acc},
            {QStringLiteral("red"), parseColor(pal, QStringLiteral("red"), QColor(QStringLiteral("#F43F5E")))},
            {QStringLiteral("green"), parseColor(pal, QStringLiteral("green"), QColor(QStringLiteral("#10B981")))},
            {QStringLiteral("yellow"), parseColor(pal, QStringLiteral("yellow"), QColor(QStringLiteral("#F59E0B")))},
            {QStringLiteral("blue"), parseColor(pal, QStringLiteral("blue"), acc)},
            {QStringLiteral("magenta"), parseColor(pal, QStringLiteral("magenta"), QColor(QStringLiteral("#EC4899")))},
            {QStringLiteral("cyan"), parseColor(pal, QStringLiteral("cyan"), sec)},
            {QStringLiteral("color0"), bg},
            {QStringLiteral("color7"), fg},
            {QStringLiteral("color8"), parseColor(pal, QStringLiteral("muted"), QColor(QStringLiteral("#8E90A6")))},
        };
        static const QStringList kSurfaceKeys{
            QStringLiteral("chassis"),      QStringLiteral("railBg"),      QStringLiteral("panelBg"),
            QStringLiteral("surfaceHover"), QStringLiteral("surfacePressed"), QStringLiteral("borderPanel"),
            QStringLiteral("borderIdle"),   QStringLiteral("inkTitle"),    QStringLiteral("inkMeta"),
            QStringLiteral("inkDomain"),    QStringLiteral("accentBright"), QStringLiteral("accentDeep"),
        };
        for (const QString &key : kSurfaceKeys) {
            if (pal.contains(key)) {
                const QColor c(pal.value(key).toString().trimmed());
                if (c.isValid())
                    d.palette.colors.insert(key, c);
            }
        }
    }

    // Typography & Hero Copy
    const QJsonObject typo = root.value(QStringLiteral("typography")).toObject();
    if (!typo.isEmpty()) {
        d.displayFamily = typo.value(QStringLiteral("displayFamily")).toString(d.displayFamily);
        d.bodyFamily = typo.value(QStringLiteral("bodyFamily")).toString(d.bodyFamily);
        d.monoFamily = typo.value(QStringLiteral("monoFamily")).toString(d.monoFamily);
        d.heroHeadline = typo.value(QStringLiteral("heroHeadline")).toString(d.heroHeadline);
        d.heroTagline = typo.value(QStringLiteral("heroTagline")).toString(d.heroTagline);
    }

    // Stage Art, Brand Crest, TV Landmarks, Fractal
    const QJsonObject stage = root.value(QStringLiteral("stage")).toObject();
    if (!stage.isEmpty()) {
        d.backdropUrl = resolveSafeAssetUrl(dir, stage.value(QStringLiteral("backdrop")).toString(), d.backdropUrl);
        d.backdropWidth = qMax(320, stage.value(QStringLiteral("backdropWidth")).toInt(d.backdropWidth));
        d.backdropHeight = qMax(180, stage.value(QStringLiteral("backdropHeight")).toInt(d.backdropHeight));
        d.backdropOpacity = qBound(0.05, stage.value(QStringLiteral("backdropOpacity")).toDouble(d.backdropOpacity), 1.0);
        d.backdropBiasXLandscape = qBound(0.0, stage.value(QStringLiteral("backdropBiasXLandscape")).toDouble(d.backdropBiasXLandscape), 1.0);
        d.backdropBiasXPortrait = qBound(0.0, stage.value(QStringLiteral("backdropBiasXPortrait")).toDouble(d.backdropBiasXPortrait), 1.0);
        d.backdropBiasY = qBound(0.0, stage.value(QStringLiteral("backdropBiasY")).toDouble(d.backdropBiasY), 1.0);

        d.brandMarkUrl = resolveSafeAssetUrl(dir, stage.value(QStringLiteral("brandMark")).toString(), d.brandMarkUrl);
        d.emblemUrl = resolveSafeAssetUrl(dir, stage.value(QStringLiteral("emblem")).toString(), d.emblemUrl);

        const QJsonObject tv = stage.value(QStringLiteral("tvPlacement")).toObject();
        if (!tv.isEmpty()) {
            d.tvLeftLandmark = qBound(0.02, tv.value(QStringLiteral("leftLandmark")).toDouble(d.tvLeftLandmark), 0.50);
            d.tvRightLandmark = qBound(0.45, tv.value(QStringLiteral("rightLandmark")).toDouble(d.tvRightLandmark), 0.95);
            d.tvTopLandmark = qBound(0.08, tv.value(QStringLiteral("topLandmark")).toDouble(d.tvTopLandmark), 0.65);
            d.tvPerspectiveAngle = qBound(-18.0, tv.value(QStringLiteral("perspectiveAngle")).toDouble(d.tvPerspectiveAngle), 18.0);
            d.tvBezelRadius = qBound(0, tv.value(QStringLiteral("bezelRadius")).toInt(d.tvBezelRadius), 24);
            d.tvAmbientSpill = tv.value(QStringLiteral("ambientSpill")).toBool(d.tvAmbientSpill);
        }

        const QJsonObject fr = stage.value(QStringLiteral("fractal")).toObject();
        if (!fr.isEmpty()) {
            d.fractalEnabled = fr.value(QStringLiteral("enabled")).toBool(d.fractalEnabled);
            d.fractalCenterX = fr.value(QStringLiteral("centerX")).toDouble(d.fractalCenterX);
            d.fractalCenterY = fr.value(QStringLiteral("centerY")).toDouble(d.fractalCenterY);
            d.fractalZoom = qBound(0.2, fr.value(QStringLiteral("zoom")).toDouble(d.fractalZoom), 20.0);
            d.fractalIntensity = qBound(0.0, fr.value(QStringLiteral("intensity")).toDouble(d.fractalIntensity), 1.0);
        }

        const QJsonObject fl = stage.value(QStringLiteral("flag")).toObject();
        if (!fl.isEmpty()) {
            d.flagArtUrl = resolveSafeAssetUrl(dir, fl.value(QStringLiteral("art")).toString(), {});
            d.flagEnabled = fl.value(QStringLiteral("enabled")).toBool(!d.flagArtUrl.isEmpty()) && !d.flagArtUrl.isEmpty();
            d.flagX = qBound(0.0, fl.value(QStringLiteral("x")).toDouble(d.flagX), 0.95);
            d.flagY = qBound(0.0, fl.value(QStringLiteral("y")).toDouble(d.flagY), 0.95);
            d.flagWidth = qBound(0.04, fl.value(QStringLiteral("width")).toDouble(d.flagWidth), 0.60);
            d.flagHeight = qBound(0.04, fl.value(QStringLiteral("height")).toDouble(d.flagHeight), 0.60);
            d.flagAmplitude = qBound(0.0, fl.value(QStringLiteral("amplitude")).toDouble(d.flagAmplitude), 0.14);
            d.flagSpeed = qBound(0.05, fl.value(QStringLiteral("speed")).toDouble(d.flagSpeed), 3.0);
        }

        const QJsonObject cel = stage.value(QStringLiteral("celestial")).toObject();
        if (!cel.isEmpty()) {
            d.celestialArtUrl = resolveSafeAssetUrl(dir, cel.value(QStringLiteral("art")).toString(), {});
            d.celestialEnabled = cel.value(QStringLiteral("enabled")).toBool(!d.celestialArtUrl.isEmpty());
            d.celestialX = qBound(0.05, cel.value(QStringLiteral("x")).toDouble(d.celestialX), 0.95);
            d.celestialY = qBound(0.05, cel.value(QStringLiteral("y")).toDouble(d.celestialY), 0.90);
            d.celestialRingRadius = qBound(0.02, cel.value(QStringLiteral("ringRadius")).toDouble(d.celestialRingRadius), 0.35);
            d.celestialLogoWidth = qBound(0.04, cel.value(QStringLiteral("logoWidth")).toDouble(d.celestialLogoWidth), 0.45);
            d.celestialLogoHeight = qBound(0.02, cel.value(QStringLiteral("logoHeight")).toDouble(d.celestialLogoHeight), 0.30);
            d.celestialLogoOffsetY = qBound(-0.30, cel.value(QStringLiteral("logoOffsetY")).toDouble(d.celestialLogoOffsetY), 0.35);
            d.celestialStarX = qBound(0.05, cel.value(QStringLiteral("starX")).toDouble(d.celestialStarX), 0.95);
            d.celestialStarY = qBound(0.05, cel.value(QStringLiteral("starY")).toDouble(d.celestialStarY), 0.90);
            d.celestialStarRadius = qBound(0.02, cel.value(QStringLiteral("starRadius")).toDouble(d.celestialStarRadius), 0.35);
            d.celestialSpeed = qBound(0.1, cel.value(QStringLiteral("speed")).toDouble(d.celestialSpeed), 4.0);
        }
    }

    const QJsonObject defPlay = root.value(QStringLiteral("defaultPlayback")).toObject();
    if (!defPlay.isEmpty()) {
        d.defaultChannelId = defPlay.value(QStringLiteral("channelId")).toString(d.defaultChannelId).trimmed();
        d.defaultItemId = defPlay.value(QStringLiteral("itemId")).toString().trimmed();
        d.defaultLabel = defPlay.value(QStringLiteral("label")).toString(d.defaultLabel).trimmed();
        d.defaultTitle = defPlay.value(QStringLiteral("title")).toString().trimmed();
        d.defaultCreator = defPlay.value(QStringLiteral("creator")).toString().trimmed();
        d.defaultSourceUri = defPlay.value(QStringLiteral("sourceUri")).toString().trimmed();
        d.defaultConnector = defPlay.value(QStringLiteral("connector")).toString().trimmed();
        d.defaultDurationSec = qMax(0, defPlay.value(QStringLiteral("durationSec")).toInt(0));
    }

    const QString iconsSub = dir.filePath(QStringLiteral("icons"));
    if (QFileInfo::exists(iconsSub) && QFileInfo(iconsSub).isDir())
        d.iconsDir = iconsSub;

    const QString prerollSub = dir.filePath(QStringLiteral("preroll"));
    if (QFileInfo::exists(prerollSub) && QFileInfo(prerollSub).isDir())
        d.prerollDir = prerollSub;

    *out = d;
    return true;
}

bool SkinManager::setActiveSkinId(const QString &skinId) {
    const QString target = skinId.trimmed().toLower();
    for (const SkinDescriptor &s : m_skins) {
        if (s.id == target) {
            m_active = s;
            ++m_iconRevision;
            emit activeSkinChanged();
            return true;
        }
    }
    return false;
}

QString SkinManager::cycleNextSkin() {
    if (m_skins.isEmpty())
        return m_active.id;
    int idx = 0;
    for (int i = 0; i < m_skins.size(); ++i) {
        if (m_skins.at(i).id == m_active.id) {
            idx = (i + 1) % m_skins.size();
            break;
        }
    }
    setActiveSkinId(m_skins.at(idx).id);
    return m_active.id;
}

QVariantList SkinManager::availableSkins() const {
    QVariantList out;
    out.reserve(m_skins.size());
    for (const SkinDescriptor &s : m_skins)
        out.append(s.toVariantMap());
    return out;
}

QUrl SkinManager::resolveIconUrl(const QString &iconName) const {
    const QString clean = iconName.trimmed();
    if (clean.isEmpty() || clean.contains(QStringLiteral("..")) || clean.contains(QLatin1Char('/')))
        return {};

    if (!m_active.iconsDir.isEmpty()) {
        const QFileInfo customSvg(m_active.iconsDir + QLatin1Char('/') + clean + QStringLiteral(".svg"));
        if (customSvg.exists() && customSvg.isFile())
            return QUrl::fromLocalFile(customSvg.absoluteFilePath());
    }
    return QUrl(QStringLiteral("qrc:/icons/") + clean + QStringLiteral(".svg"));
}
