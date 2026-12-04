#pragma once

#include <QColor>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include "platform/theme.h"

struct SkinDescriptor {
    QString id;
    QString name;
    QString subtitle;
    QString author;
    QString rootDir;
    bool custom = false;

    Theme::Palette palette;
    QColor secondaryColor{QStringLiteral("#26d9f2")};

    QString displayFamily = QStringLiteral("Poppins");
    QString bodyFamily = QStringLiteral("Poppins");
    QString monoFamily = QStringLiteral("JetBrains Mono");
    QString heroHeadline = QStringLiteral("AI MUSIC\nVIDEO CHANNEL");
    QString heroTagline = QStringLiteral("24/7 independent AI music videos, curated live around the clock.");

    QUrl backdropUrl;
    int backdropWidth = 1920;
    int backdropHeight = 1080;
    double backdropOpacity = 0.76;
    double backdropBiasXLandscape = 0.50;
    double backdropBiasXPortrait = 0.62;
    double backdropBiasY = 0.42;

    QUrl brandMarkUrl;
    QUrl emblemUrl;

    double tvLeftLandmark = 0.16;
    double tvRightLandmark = 0.59;
    double tvTopLandmark = 0.37;
    double tvPerspectiveAngle = 8.0;
    int tvBezelRadius = 12;
    bool tvAmbientSpill = true;

    bool fractalEnabled = true;
    double fractalCenterX = -0.743643887;
    double fractalCenterY = 0.131825904;
    double fractalZoom = 1.0;
    double fractalIntensity = 0.90;

    bool flagEnabled = false;
    QUrl flagArtUrl;
    double flagX = 0.1322;
    double flagY = 0.088;
    double flagWidth = 0.222;
    double flagHeight = 0.256;
    double flagAmplitude = 0.044;
    double flagSpeed = 0.90;

    bool celestialEnabled = false;
    QUrl celestialArtUrl;
    double celestialX = 0.50;
    double celestialY = 0.145;
    double celestialRingRadius = 0.095;
    double celestialLogoWidth = 0.175;
    double celestialLogoHeight = 0.072;
    double celestialLogoOffsetY = 0.106;
    double celestialStarX = 0.252;
    double celestialStarY = 0.232;
    double celestialStarRadius = 0.128;
    double celestialSpeed = 1.0;

    QString iconsDir;
    QString prerollDir;

    QString defaultChannelId = QStringLiteral("mvc-live");
    QString defaultItemId;
    QString defaultLabel = QStringLiteral("The AI Music Video Channel (24/7 Live)");
    QString defaultTitle;
    QString defaultCreator;
    QString defaultSourceUri;
    QString defaultConnector;
    int defaultDurationSec = 0;

    QVariantMap toVariantMap() const;
};

// Declarative, hot-swappable Skin Package Manager for AIMVC.
// Discovers bundled skins (share/aimvc/skins/<id>/skin.json) plus operator/community
// drop-in skins in ~/.local/share/aimvc/skins/<id>/skin.json.
// Exposes reactive QML bindings for backdrop art, brand crest, TV sightline landmarks,
// Mandelbrot fractal parameters, typography, palette, per-skin icon overrides, and
// skin-scoped Bezz pre-roll bumper packs.
class SkinManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString activeSkinId READ activeSkinId WRITE setActiveSkinId NOTIFY activeSkinChanged)
    Q_PROPERTY(QString activeSkinName READ activeSkinName NOTIFY activeSkinChanged)
    Q_PROPERTY(QString activeSkinSubtitle READ activeSkinSubtitle NOTIFY activeSkinChanged)
    Q_PROPERTY(QVariantList availableSkins READ availableSkins NOTIFY catalogChanged)
    Q_PROPERTY(int skinCount READ skinCount NOTIFY catalogChanged)
    Q_PROPERTY(QString skinsDirectory READ skinsDirectory CONSTANT)

    Q_PROPERTY(QUrl backdropUrl READ backdropUrl NOTIFY activeSkinChanged)
    Q_PROPERTY(int backdropWidth READ backdropWidth NOTIFY activeSkinChanged)
    Q_PROPERTY(int backdropHeight READ backdropHeight NOTIFY activeSkinChanged)
    Q_PROPERTY(double backdropOpacity READ backdropOpacity NOTIFY activeSkinChanged)
    Q_PROPERTY(double backdropBiasXLandscape READ backdropBiasXLandscape NOTIFY activeSkinChanged)
    Q_PROPERTY(double backdropBiasXPortrait READ backdropBiasXPortrait NOTIFY activeSkinChanged)
    Q_PROPERTY(double backdropBiasY READ backdropBiasY NOTIFY activeSkinChanged)

    Q_PROPERTY(QUrl brandMarkUrl READ brandMarkUrl NOTIFY activeSkinChanged)
    Q_PROPERTY(QUrl emblemUrl READ emblemUrl NOTIFY activeSkinChanged)
    Q_PROPERTY(QColor secondaryColor READ secondaryColor NOTIFY activeSkinChanged)

    Q_PROPERTY(QString displayFamily READ displayFamily NOTIFY activeSkinChanged)
    Q_PROPERTY(QString bodyFamily READ bodyFamily NOTIFY activeSkinChanged)
    Q_PROPERTY(QString monoFamily READ monoFamily NOTIFY activeSkinChanged)
    Q_PROPERTY(QString heroHeadline READ heroHeadline NOTIFY activeSkinChanged)
    Q_PROPERTY(QString heroTagline READ heroTagline NOTIFY activeSkinChanged)

    Q_PROPERTY(double tvLeftLandmark READ tvLeftLandmark NOTIFY activeSkinChanged)
    Q_PROPERTY(double tvRightLandmark READ tvRightLandmark NOTIFY activeSkinChanged)
    Q_PROPERTY(double tvTopLandmark READ tvTopLandmark NOTIFY activeSkinChanged)
    Q_PROPERTY(double tvPerspectiveAngle READ tvPerspectiveAngle NOTIFY activeSkinChanged)
    Q_PROPERTY(int tvBezelRadius READ tvBezelRadius NOTIFY activeSkinChanged)
    Q_PROPERTY(bool tvAmbientSpill READ tvAmbientSpill NOTIFY activeSkinChanged)

    Q_PROPERTY(bool fractalEnabled READ fractalEnabled NOTIFY activeSkinChanged)
    Q_PROPERTY(double fractalCenterX READ fractalCenterX NOTIFY activeSkinChanged)
    Q_PROPERTY(double fractalCenterY READ fractalCenterY NOTIFY activeSkinChanged)
    Q_PROPERTY(double fractalZoom READ fractalZoom NOTIFY activeSkinChanged)
    Q_PROPERTY(double fractalIntensity READ fractalIntensity NOTIFY activeSkinChanged)

    Q_PROPERTY(bool flagEnabled READ flagEnabled NOTIFY activeSkinChanged)
    Q_PROPERTY(QUrl flagArtUrl READ flagArtUrl NOTIFY activeSkinChanged)
    Q_PROPERTY(double flagX READ flagX NOTIFY activeSkinChanged)
    Q_PROPERTY(double flagY READ flagY NOTIFY activeSkinChanged)
    Q_PROPERTY(double flagWidth READ flagWidth NOTIFY activeSkinChanged)
    Q_PROPERTY(double flagHeight READ flagHeight NOTIFY activeSkinChanged)
    Q_PROPERTY(double flagAmplitude READ flagAmplitude NOTIFY activeSkinChanged)
    Q_PROPERTY(double flagSpeed READ flagSpeed NOTIFY activeSkinChanged)

    Q_PROPERTY(bool celestialEnabled READ celestialEnabled NOTIFY activeSkinChanged)
    Q_PROPERTY(QUrl celestialArtUrl READ celestialArtUrl NOTIFY activeSkinChanged)
    Q_PROPERTY(double celestialX READ celestialX NOTIFY activeSkinChanged)
    Q_PROPERTY(double celestialY READ celestialY NOTIFY activeSkinChanged)
    Q_PROPERTY(double celestialRingRadius READ celestialRingRadius NOTIFY activeSkinChanged)
    Q_PROPERTY(double celestialLogoWidth READ celestialLogoWidth NOTIFY activeSkinChanged)
    Q_PROPERTY(double celestialLogoHeight READ celestialLogoHeight NOTIFY activeSkinChanged)
    Q_PROPERTY(double celestialLogoOffsetY READ celestialLogoOffsetY NOTIFY activeSkinChanged)
    Q_PROPERTY(double celestialStarX READ celestialStarX NOTIFY activeSkinChanged)
    Q_PROPERTY(double celestialStarY READ celestialStarY NOTIFY activeSkinChanged)
    Q_PROPERTY(double celestialStarRadius READ celestialStarRadius NOTIFY activeSkinChanged)
    Q_PROPERTY(double celestialSpeed READ celestialSpeed NOTIFY activeSkinChanged)

    Q_PROPERTY(QString defaultChannelId READ defaultChannelId NOTIFY activeSkinChanged)
    Q_PROPERTY(QString defaultItemId READ defaultItemId NOTIFY activeSkinChanged)
    Q_PROPERTY(QString defaultLabel READ defaultLabel NOTIFY activeSkinChanged)
    Q_PROPERTY(QString defaultTitle READ defaultTitle NOTIFY activeSkinChanged)
    Q_PROPERTY(QString defaultCreator READ defaultCreator NOTIFY activeSkinChanged)
    Q_PROPERTY(QString defaultSourceUri READ defaultSourceUri NOTIFY activeSkinChanged)
    Q_PROPERTY(QString defaultConnector READ defaultConnector NOTIFY activeSkinChanged)
    Q_PROPERTY(int defaultDurationSec READ defaultDurationSec NOTIFY activeSkinChanged)

    // Monotonic counter incremented on skin change so QML icon bindings re-evaluate cleanly.
    Q_PROPERTY(int iconRevision READ iconRevision NOTIFY activeSkinChanged)

public:
    explicit SkinManager(const QString &userSkinsDir = {}, const QString &bundledSkinsDir = {},
                         QObject *parent = nullptr);

    Q_INVOKABLE void reload();
    Q_INVOKABLE bool setActiveSkinId(const QString &skinId);
    Q_INVOKABLE QString cycleNextSkin();
    Q_INVOKABLE QUrl resolveIconUrl(const QString &iconName) const;

    QString activeSkinId() const { return m_active.id; }
    QString activeSkinName() const { return m_active.name; }
    QString activeSkinSubtitle() const { return m_active.subtitle; }
    QVariantList availableSkins() const;
    int skinCount() const { return static_cast<int>(m_skins.size()); }
    QString skinsDirectory() const { return m_userDir; }

    const SkinDescriptor &activeSkin() const { return m_active; }
    Theme::Palette activePalette() const { return m_active.palette; }
    QString activePrerollDir() const { return m_active.prerollDir; }

    QUrl backdropUrl() const { return m_active.backdropUrl; }
    int backdropWidth() const { return m_active.backdropWidth; }
    int backdropHeight() const { return m_active.backdropHeight; }
    double backdropOpacity() const { return m_active.backdropOpacity; }
    double backdropBiasXLandscape() const { return m_active.backdropBiasXLandscape; }
    double backdropBiasXPortrait() const { return m_active.backdropBiasXPortrait; }
    double backdropBiasY() const { return m_active.backdropBiasY; }

    QUrl brandMarkUrl() const { return m_active.brandMarkUrl; }
    QUrl emblemUrl() const { return m_active.emblemUrl; }
    QColor secondaryColor() const { return m_active.secondaryColor; }

    QString displayFamily() const { return m_active.displayFamily; }
    QString bodyFamily() const { return m_active.bodyFamily; }
    QString monoFamily() const { return m_active.monoFamily; }
    QString heroHeadline() const { return m_active.heroHeadline; }
    QString heroTagline() const { return m_active.heroTagline; }

    double tvLeftLandmark() const { return m_active.tvLeftLandmark; }
    double tvRightLandmark() const { return m_active.tvRightLandmark; }
    double tvTopLandmark() const { return m_active.tvTopLandmark; }
    double tvPerspectiveAngle() const { return m_active.tvPerspectiveAngle; }
    int tvBezelRadius() const { return m_active.tvBezelRadius; }
    bool tvAmbientSpill() const { return m_active.tvAmbientSpill; }

    bool fractalEnabled() const { return m_active.fractalEnabled; }
    double fractalCenterX() const { return m_active.fractalCenterX; }
    double fractalCenterY() const { return m_active.fractalCenterY; }
    double fractalZoom() const { return m_active.fractalZoom; }
    double fractalIntensity() const { return m_active.fractalIntensity; }
    bool flagEnabled() const { return m_active.flagEnabled; }
    QUrl flagArtUrl() const { return m_active.flagArtUrl; }
    double flagX() const { return m_active.flagX; }
    double flagY() const { return m_active.flagY; }
    double flagWidth() const { return m_active.flagWidth; }
    double flagHeight() const { return m_active.flagHeight; }
    double flagAmplitude() const { return m_active.flagAmplitude; }
    double flagSpeed() const { return m_active.flagSpeed; }
    bool celestialEnabled() const { return m_active.celestialEnabled; }
    QUrl celestialArtUrl() const { return m_active.celestialArtUrl; }
    double celestialX() const { return m_active.celestialX; }
    double celestialY() const { return m_active.celestialY; }
    double celestialRingRadius() const { return m_active.celestialRingRadius; }
    double celestialLogoWidth() const { return m_active.celestialLogoWidth; }
    double celestialLogoHeight() const { return m_active.celestialLogoHeight; }
    double celestialLogoOffsetY() const { return m_active.celestialLogoOffsetY; }
    double celestialStarX() const { return m_active.celestialStarX; }
    double celestialStarY() const { return m_active.celestialStarY; }
    double celestialStarRadius() const { return m_active.celestialStarRadius; }
    double celestialSpeed() const { return m_active.celestialSpeed; }
    QString defaultChannelId() const { return m_active.defaultChannelId; }
    QString defaultItemId() const { return m_active.defaultItemId; }
    QString defaultLabel() const { return m_active.defaultLabel; }
    QString defaultTitle() const { return m_active.defaultTitle; }
    QString defaultCreator() const { return m_active.defaultCreator; }
    QString defaultSourceUri() const { return m_active.defaultSourceUri; }
    QString defaultConnector() const { return m_active.defaultConnector; }
    int defaultDurationSec() const { return m_active.defaultDurationSec; }
    int iconRevision() const { return m_iconRevision; }

    static QString defaultUserSkinsDir();
    static QStringList defaultSearchDirs(const QString &bundledOverride = {});
    static SkinDescriptor builtinFallbackSkin();

signals:
    void activeSkinChanged();
    void catalogChanged();

private:
    void scanDirectory(const QString &baseDir, bool markCustom);
    bool loadSkinManifest(const QString &skinDir, bool markCustom, SkinDescriptor *out) const;

    QString m_userDir;
    QString m_bundledDir;
    QList<SkinDescriptor> m_skins;
    SkinDescriptor m_active;
    int m_iconRevision = 1;
};
