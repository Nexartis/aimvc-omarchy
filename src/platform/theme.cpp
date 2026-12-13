// Theme watching follows Omacut (MIT, David Heinemeier Hansson).
#include "theme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <cmath>

namespace {

const QHash<QString, QColor> &fallbackColors() {
    static const QHash<QString, QColor> colors{
        {"accent", QColor("#FFD60A")},    {"background", QColor("#0e0e10")}, {"foreground", QColor("#e6e6e9")},
        {"selection", QColor("#3a3a40")}, {"muted", QColor("#5c5c66")},      {"red", QColor("#f7768e")},
        {"green", QColor("#9ece6a")},     {"yellow", QColor("#e0af68")},     {"orange", QColor("#ff9e64")},
        {"blue", QColor("#7aa2f7")},      {"magenta", QColor("#bb9af7")},    {"cyan", QColor("#7dcfff")},
    };
    return colors;
}

const QList<QStringList> &aliases() {
    static const QList<QStringList> aliases{
        {"background", "bg", "color0"}, {"foreground", "fg", "color7"}, {"red", "color1"},
        {"green", "color2"}, {"yellow", "color3"}, {"blue", "color4"}, {"magenta", "color5", "purple"},
        {"cyan", "color6"}, {"muted", "color8", "dark_foreground"},
        {"selection", "selection_background", "color8", "background"}, {"orange", "yellow"},
    };
    return aliases;
}

double luminance(const QColor &c) {
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    return .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
}

QColor mix(const QColor &base, const QColor &tint, qreal weight) {
    const qreal w = qBound(0.0, weight, 1.0);
    return QColor::fromRgbF(base.redF() * (1.0 - w) + tint.redF() * w,
                            base.greenF() * (1.0 - w) + tint.greenF() * w,
                            base.blueF() * (1.0 - w) + tint.blueF() * w,
                            1.0);
}

QColor withAlpha(QColor c, qreal alpha) {
    c.setAlphaF(qBound(0.0, alpha, 1.0));
    return c;
}

} // namespace

Theme::Theme(const QString &directory, QObject *parent, const QString &hyprctl, const QString &hyprlandEvents)
    : QObject(parent),
      m_directory(directory.isEmpty() ? QDir::homePath() + "/.local/state/omarchy/current" : directory) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    const QString hyprSig = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    static const QRegularExpression kValidHyprSig(QStringLiteral("\\A[A-Za-z0-9._-]+\\z"));
    const bool validHyprSig = !hyprSig.isEmpty() && !hyprSig.contains(QStringLiteral("..")) && kValidHyprSig.match(hyprSig).hasMatch();
    const bool hyprland = directory.isEmpty() && validHyprSig;
    m_hyprctl = !hyprctl.isEmpty() ? hyprctl : hyprland ? QStandardPaths::findExecutable("hyprctl") : QString();
    m_roundingTimeout.setSingleShot(true);
    m_roundingTimeout.setInterval(500);
    connect(&m_roundingTimeout, &QTimer::timeout, &m_roundingProcess, &QProcess::kill);
    connect(&m_roundingProcess, &QProcess::errorOccurred, this, [this] { m_roundingTimeout.stop(); });
    connect(&m_roundingProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_roundingTimeout.stop();
        const auto value = QJsonDocument::fromJson(m_roundingProcess.readAllStandardOutput()).object().value("int");
        if (code == 0 && status == QProcess::NormalExit && value.isDouble() && value.toInt(-1) >= 0
            && value.toInt() != m_radius) {
            m_radius = value.toInt();
            emit changed();
        }
        if (m_roundingAgain) {
            m_roundingAgain = false;
            refreshRounding();
        }
    });

    const QString runtimeDir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    const QString events = !hyprlandEvents.isEmpty() ? hyprlandEvents
                         : (hyprland && !runtimeDir.isEmpty()) ? runtimeDir + "/hypr/"
                                          + hyprSig + "/.socket2.sock"
                                    : QString();
    connect(&m_events, &QLocalSocket::readyRead, this, [this] {
        while (m_events.canReadLine())
            if (m_events.readLine().startsWith("configreloaded>>"))
                refreshRounding();
    });
    connect(&m_events, &QLocalSocket::connected, this, [this] {
        m_reconnect.setInterval(1000);
        refreshRounding();
    });
    m_reconnect.setSingleShot(true);
    m_reconnect.setInterval(1000);
    connect(&m_events, &QLocalSocket::disconnected, &m_reconnect, qOverload<>(&QTimer::start));
    connect(&m_events, &QLocalSocket::errorOccurred, &m_reconnect, qOverload<>(&QTimer::start));
    connect(&m_reconnect, &QTimer::timeout, this, [this, events] {
        m_reconnect.setInterval(std::min(m_reconnect.interval() * 2, 60000));
        m_events.abort();
        m_events.connectToServer(events, QIODevice::ReadOnly);
    });
    if (!events.isEmpty())
        m_events.connectToServer(events, QIODevice::ReadOnly);
    refreshRounding();
    reload();
}

Theme::~Theme() {
    m_events.disconnect();
    m_roundingProcess.disconnect();
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingProcess.kill();
        m_roundingProcess.waitForFinished(1000);
    }
}

void Theme::refreshRounding() {
    if (m_hyprctl.isEmpty())
        return;
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingAgain = true;
        return;
    }
    m_roundingProcess.start(m_hyprctl, {"-j", "getoption", "decoration:rounding"});
    m_roundingTimeout.start();
}

Theme::Palette Theme::readThemeColors(const QString &path) {
    Palette palette;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return palette;
    constexpr qint64 kMaxColorsBytes = 256 * 1024;
    if (file.size() > kMaxColorsBytes)
        return palette;
    const QByteArray raw = file.read(kMaxColorsBytes + 1);
    if (raw.size() > kMaxColorsBytes)
        return palette;
    static const QRegularExpression entry(R"re(^\s*([a-z0-9_]+)\s*=\s*(["']?)(#[0-9a-fA-F]{6}|light|dark)\2\s*(#.*)?$)re");
    QHash<QString, QString> modes;
    for (const QByteArray &lineBytes : raw.split('\n')) {
        const auto match = entry.match(QString::fromUtf8(lineBytes).trimmed());
        if (!match.hasMatch())
            continue;
        const QString key = match.captured(1), value = match.captured(3);
        if (value.startsWith('#'))
            palette.colors.insert(key, QColor(value));
        else
            modes.insert(key, value);
    }
    for (const QStringList &names : aliases())
        for (const QString &name : names.mid(1))
            if (!palette.colors.contains(names.first()) && palette.colors.contains(name))
                palette.colors.insert(names.first(), palette.colors.value(name));

    QString mode = modes.value("mode", modes.value("theme_type"));
    if (mode.isEmpty() && QFileInfo::exists(QFileInfo(path).absolutePath() + "/light.mode"))
        mode = "light";
    if (mode.isEmpty() && palette.colors.contains("background")) {
        const QColor background = palette.colors.value("background");
        mode = background.red() + background.green() + background.blue() > 382 ? "light" : "dark";
    }
    palette.light = mode == "light";
    return palette;
}

void Theme::setBrandPalette(const Palette &palette, bool enabled) {
    m_brandPalette = palette;
    m_brandPaletteEnabled = enabled;
    emit changed();
}

void Theme::setBrandPaletteEnabled(bool enabled) {
    if (m_brandPaletteEnabled == enabled)
        return;
    m_brandPaletteEnabled = enabled;
    emit changed();
}

QColor Theme::color(const QString &key) const {
    if (m_brandPaletteEnabled && !m_brandPalette.colors.isEmpty()) {
        if (const auto it = m_brandPalette.colors.constFind(key); it != m_brandPalette.colors.constEnd())
            return *it;
    }
    if (const auto it = m_colors.constFind(key); it != m_colors.constEnd())
        return *it;
    return fallbackColors().value(key, fallbackColors().value("foreground"));
}

QVariantMap Theme::colors() const {
    QVariantMap colors;
    for (auto it = fallbackColors().begin(); it != fallbackColors().end(); ++it)
        colors.insert(it.key(), it.value());
    const auto &active = (m_brandPaletteEnabled && !m_brandPalette.colors.isEmpty()) ? m_brandPalette.colors : m_colors;
    for (auto it = active.begin(); it != active.end(); ++it)
        colors.insert(it.key(), it.value());
    return colors;
}

QColor Theme::accentForeground() const {
    return luminance(accent()) > .179 ? QColor("black") : QColor("white");
}

QColor Theme::accentSoft() const {
    return withAlpha(accent(), light() ? 0.14 : 0.18);
}

QColor Theme::accentGlow() const {
    return withAlpha(accent(), light() ? 0.24 : 0.34);
}

QColor Theme::secondaryText() const {
    return withAlpha(foreground(), light() ? 0.72 : 0.74);
}

QColor Theme::mutedText() const {
    return withAlpha(foreground(), light() ? 0.65 : 0.64);
}

QColor Theme::canvas() const {
    return light() ? mix(background(), QColor("#000000"), 0.04) : mix(background(), QColor("#000000"), 0.42);
}

QColor Theme::surface1() const {
    return light() ? mix(background(), QColor("#ffffff"), 0.45) : mix(background(), foreground(), 0.045);
}

QColor Theme::surface2() const {
    return light() ? mix(background(), QColor("#000000"), 0.04) : mix(background(), foreground(), 0.085);
}

QColor Theme::surfaceRaised() const {
    return light() ? mix(background(), QColor("#000000"), 0.08) : mix(background(), foreground(), 0.13);
}

QColor Theme::glassFill() const {
    const QColor base = light() ? mix(background(), QColor("#ffffff"), 0.72) : surface1();
    return withAlpha(base, light() ? 0.86 : 0.78);
}

QColor Theme::glassFillStrong() const {
    const QColor base = light() ? mix(background(), QColor("#ffffff"), 0.80) : surface1();
    return withAlpha(base, light() ? 0.94 : 0.90);
}

QColor Theme::glassBorder() const {
    return withAlpha(foreground(), light() ? 0.10 : 0.14);
}

QColor Theme::hairline() const {
    return withAlpha(foreground(), light() ? 0.10 : 0.09);
}

QColor Theme::hairlineStrong() const {
    return withAlpha(foreground(), light() ? 0.22 : 0.22);
}

QColor Theme::chassis() const {
    if (m_brandPaletteEnabled && m_brandPalette.colors.contains(QStringLiteral("chassis")))
        return m_brandPalette.colors.value(QStringLiteral("chassis"));
    return light() ? mix(background(), QColor("#000000"), 0.03) : background();
}

QColor Theme::railBg() const {
    if (m_brandPaletteEnabled && m_brandPalette.colors.contains(QStringLiteral("railBg")))
        return m_brandPalette.colors.value(QStringLiteral("railBg"));
    return light() ? mix(background(), QColor("#000000"), 0.05) : mix(chassis(), foreground(), 0.015);
}

QColor Theme::panelBg() const {
    if (m_brandPaletteEnabled && m_brandPalette.colors.contains(QStringLiteral("panelBg")))
        return m_brandPalette.colors.value(QStringLiteral("panelBg"));
    return light() ? mix(background(), QColor("#ffffff"), 0.55) : mix(chassis(), foreground(), 0.03);
}

QColor Theme::surfaceHover() const {
    if (m_brandPaletteEnabled && m_brandPalette.colors.contains(QStringLiteral("surfaceHover")))
        return m_brandPalette.colors.value(QStringLiteral("surfaceHover"));
    return surface1();
}

QColor Theme::surfacePressed() const {
    if (m_brandPaletteEnabled && m_brandPalette.colors.contains(QStringLiteral("surfacePressed")))
        return m_brandPalette.colors.value(QStringLiteral("surfacePressed"));
    return surface2();
}

QColor Theme::borderPanel() const {
    if (m_brandPaletteEnabled && m_brandPalette.colors.contains(QStringLiteral("borderPanel")))
        return m_brandPalette.colors.value(QStringLiteral("borderPanel"));
    return hairline();
}

QColor Theme::borderIdle() const {
    if (m_brandPaletteEnabled && m_brandPalette.colors.contains(QStringLiteral("borderIdle")))
        return m_brandPalette.colors.value(QStringLiteral("borderIdle"));
    return hairlineStrong();
}

QColor Theme::inkTitle() const {
    if (m_brandPaletteEnabled && m_brandPalette.colors.contains(QStringLiteral("inkTitle")))
        return m_brandPalette.colors.value(QStringLiteral("inkTitle"));
    return mix(foreground(), background(), 0.05);
}

QColor Theme::inkMeta() const {
    if (m_brandPaletteEnabled && m_brandPalette.colors.contains(QStringLiteral("inkMeta")))
        return m_brandPalette.colors.value(QStringLiteral("inkMeta"));
    return withAlpha(foreground(), light() ? 0.52 : 0.44);
}

QColor Theme::inkDomain() const {
    if (m_brandPaletteEnabled && m_brandPalette.colors.contains(QStringLiteral("inkDomain")))
        return m_brandPalette.colors.value(QStringLiteral("inkDomain"));
    return withAlpha(foreground(), light() ? 0.46 : 0.38);
}

QColor Theme::accentBright() const {
    if (m_brandPaletteEnabled && m_brandPalette.colors.contains(QStringLiteral("accentBright")))
        return m_brandPalette.colors.value(QStringLiteral("accentBright"));
    return color("cyan");
}

QColor Theme::accentDeep() const {
    if (m_brandPaletteEnabled && m_brandPalette.colors.contains(QStringLiteral("accentDeep")))
        return m_brandPalette.colors.value(QStringLiteral("accentDeep"));
    return mix(accent(), QColor("#000000"), 0.16);
}

void Theme::reload() {
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);

    QString ancestor = m_directory;
    while (!QFileInfo::exists(ancestor) && ancestor != "/")
        ancestor = QFileInfo(ancestor).absolutePath();
    QStringList candidates{ancestor, QFileInfo(ancestor).absolutePath(), m_directory,
                           m_directory + "/theme", m_directory + "/theme/colors.toml"};
    candidates.removeDuplicates();
    for (const auto &path : candidates)
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);

    const Palette palette = readThemeColors(m_directory + "/theme/colors.toml");
    const bool light = palette.colors.isEmpty() ? false : palette.light;
    if (palette.colors != m_colors || light != m_light) {
        m_colors = palette.colors;
        m_light = light;
        emit changed();
    }
}
