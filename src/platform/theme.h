#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QHash>
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantMap>

// Follows the Omarchy theme live: its full colors.toml palette, light/dark
// mode, Hyprland window rounding, and a derived tonal surface ladder so every
// Omarchy theme renders with balanced elevation, glass, and WCAG contrast.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QColor accentSoft READ accentSoft NOTIFY changed)
    Q_PROPERTY(QColor accentGlow READ accentGlow NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QColor secondaryText READ secondaryText NOTIFY changed)
    Q_PROPERTY(QColor mutedText READ mutedText NOTIFY changed)
    Q_PROPERTY(QColor canvas READ canvas NOTIFY changed)
    Q_PROPERTY(QColor surface1 READ surface1 NOTIFY changed)
    Q_PROPERTY(QColor surface2 READ surface2 NOTIFY changed)
    Q_PROPERTY(QColor surfaceRaised READ surfaceRaised NOTIFY changed)
    Q_PROPERTY(QColor glassFill READ glassFill NOTIFY changed)
    Q_PROPERTY(QColor glassFillStrong READ glassFillStrong NOTIFY changed)
    Q_PROPERTY(QColor glassBorder READ glassBorder NOTIFY changed)
    Q_PROPERTY(QColor hairline READ hairline NOTIFY changed)
    Q_PROPERTY(QColor hairlineStrong READ hairlineStrong NOTIFY changed)
    Q_PROPERTY(QColor chassis READ chassis NOTIFY changed)
    Q_PROPERTY(QColor railBg READ railBg NOTIFY changed)
    Q_PROPERTY(QColor panelBg READ panelBg NOTIFY changed)
    Q_PROPERTY(QColor surfaceHover READ surfaceHover NOTIFY changed)
    Q_PROPERTY(QColor surfacePressed READ surfacePressed NOTIFY changed)
    Q_PROPERTY(QColor borderPanel READ borderPanel NOTIFY changed)
    Q_PROPERTY(QColor borderIdle READ borderIdle NOTIFY changed)
    Q_PROPERTY(QColor inkTitle READ inkTitle NOTIFY changed)
    Q_PROPERTY(QColor inkMeta READ inkMeta NOTIFY changed)
    Q_PROPERTY(QColor inkDomain READ inkDomain NOTIFY changed)
    Q_PROPERTY(QColor accentBright READ accentBright NOTIFY changed)
    Q_PROPERTY(QColor accentDeep READ accentDeep NOTIFY changed)
    Q_PROPERTY(QColor liveColor READ liveColor NOTIFY changed)
    Q_PROPERTY(QColor successColor READ successColor NOTIFY changed)
    Q_PROPERTY(QColor warningColor READ warningColor NOTIFY changed)
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(int cardRadius READ cardRadius NOTIFY changed)
    Q_PROPERTY(int controlRadius READ controlRadius NOTIFY changed)
    Q_PROPERTY(bool brandPaletteEnabled READ brandPaletteEnabled NOTIFY changed)

public:
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {},
                   const QString &hyprlandEvents = {});
    ~Theme() override;

    QColor accent() const { return color("accent"); }
    QColor accentForeground() const;
    QColor accentSoft() const;
    QColor accentGlow() const;
    QColor background() const { return color("background"); }
    QColor foreground() const { return color("foreground"); }
    QColor secondaryText() const;
    QColor mutedText() const;
    QColor canvas() const;
    QColor surface1() const;
    QColor surface2() const;
    QColor surfaceRaised() const;
    QColor glassFill() const;
    QColor glassFillStrong() const;
    QColor glassBorder() const;
    QColor hairline() const;
    QColor hairlineStrong() const;
    QColor chassis() const;
    QColor railBg() const;
    QColor panelBg() const;
    QColor surfaceHover() const;
    QColor surfacePressed() const;
    QColor borderPanel() const;
    QColor borderIdle() const;
    QColor inkTitle() const;
    QColor inkMeta() const;
    QColor inkDomain() const;
    QColor accentBright() const;
    QColor accentDeep() const;
    QColor liveColor() const { return color("red"); }
    QColor successColor() const { return color("green"); }
    QColor warningColor() const { return color("yellow"); }
    QVariantMap colors() const;
    bool light() const { return m_brandPaletteEnabled && !m_brandPalette.colors.isEmpty() ? m_brandPalette.light : m_light; }
    int radius() const { return m_radius; }
    int cardRadius() const { return m_radius > 0 ? qMin(m_radius, 14) : 0; }
    int controlRadius() const { return m_radius > 0 ? qMin(m_radius, 8) : 0; }
    bool brandPaletteEnabled() const { return m_brandPaletteEnabled; }

    struct Palette {
        QHash<QString, QColor> colors;
        bool light = false;
    };
    void setBrandPalette(const Palette &palette, bool enabled);
    void setBrandPaletteEnabled(bool enabled);
    static Palette readThemeColors(const QString &path);

signals:
    void changed();

private:
    QColor color(const QString &key) const;
    void reload();
    void refreshRounding();

    QString m_directory;
    QHash<QString, QColor> m_colors;
    bool m_light = false;
    Palette m_brandPalette;
    bool m_brandPaletteEnabled = false;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    bool m_roundingAgain = false;
    QProcess m_roundingProcess;
    QTimer m_roundingTimeout;
    QLocalSocket m_events;
    QTimer m_reconnect;
};
