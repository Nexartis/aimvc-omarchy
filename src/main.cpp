// aimvc — AI Music Video Channel
// 24/7 AI Music Video Channel broadcast + Bezz personal VoD & open-stream archive.

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
#include <cstring>

#include "agent/bezz_controller.h"
#include "agent/mcp_loopback.h"
#include "backend.h"
#include "cast/cast_manager.h"
#include "platform/app_identity.h"
#include "platform/desktop_window_controller.h"
#include "platform/fractal_backdrop.h"
#include "platform/idle_inhibitor.h"
#include "platform/mpris_service.h"
#include "platform/single_instance.h"
#include "platform/theme.h"
#include "platform/translator.h"

namespace {

void registerBundledFonts() {
    static const char *kFonts[] = {
        ":/fonts/Poppins-Light.ttf",
        ":/fonts/Poppins-Regular.ttf",
        ":/fonts/Poppins-Medium.ttf",
        ":/fonts/Poppins-SemiBold.ttf",
        ":/fonts/Poppins-Bold.ttf",
        ":/fonts/Poppins-ExtraBold.ttf",
        ":/fonts/JetBrainsMono-Regular.ttf",
        ":/fonts/JetBrainsMono-Medium.ttf",
        ":/fonts/JetBrainsMono-Bold.ttf",
    };
    for (const char *path : kFonts)
        QFontDatabase::addApplicationFont(QString::fromLatin1(path));
}

Theme::Palette aimvcObsidianPalette() {
    Theme::Palette p;
    p.light = false;
    p.colors = {
        {QStringLiteral("background"), QColor(QStringLiteral("#09090B"))},
        {QStringLiteral("foreground"), QColor(QStringLiteral("#EDE7DF"))},
        {QStringLiteral("accent"), QColor(QStringLiteral("#7C5FB8"))},
        {QStringLiteral("selection"), QColor(QStringLiteral("#2D1E4A"))},
        {QStringLiteral("muted"), QColor(QStringLiteral("#8A858E"))},
        {QStringLiteral("red"), QColor(QStringLiteral("#EF4444"))},
        {QStringLiteral("green"), QColor(QStringLiteral("#10B981"))},
        {QStringLiteral("yellow"), QColor(QStringLiteral("#F59E0B"))},
        {QStringLiteral("orange"), QColor(QStringLiteral("#F97316"))},
        {QStringLiteral("blue"), QColor(QStringLiteral("#6366F1"))},
        {QStringLiteral("magenta"), QColor(QStringLiteral("#624B9B"))},
        {QStringLiteral("cyan"), QColor(QStringLiteral("#06B6D4"))},
    };
    return p;
}

} // namespace

int main(int argc, char *argv[]) {
    // Headless single-binary MCP stdio bridge (`agy mcp add aimvc aimvc --mcp-bridge`).
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--mcp-bridge") == 0) {
            QCoreApplication bridgeApp(argc, argv);
            bridgeApp.setApplicationName("aimvc");
            return McpLoopbackServer::runStdioBridge();
        }
        // Allow `--help` / `--version` in headless SSH/CI shells with no display.
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0
            || std::strcmp(argv[i], "--version") == 0 || std::strcmp(argv[i], "-v") == 0) {
            qputenv("QT_QPA_PLATFORM", "offscreen");
        }
    }

    // PipeWire / PulseAudio video media role so WirePlumber routes audio & call ducking cleanly.
    if (qEnvironmentVariableIsEmpty("PULSE_PROP_media.role"))
        qputenv("PULSE_PROP_media.role", "video");
    if (qEnvironmentVariableIsEmpty("PULSE_PROP_application.icon_name"))
        qputenv("PULSE_PROP_application.icon_name", "aimvc");

    QGuiApplication app(argc, argv);
    app.setApplicationName("aimvc");
    app.setApplicationDisplayName("AI Music Video Channel");
    app.setApplicationVersion("0.4.0");
    app.setDesktopFileName("aimvc");
    app.setWindowIcon(QIcon::fromTheme("aimvc", QIcon(":/aimvc.svg")));

    registerBundledFonts();
    app.setFont(QFont(QStringLiteral("Poppins"), 10));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("AI Music Video Channel (aimvc) — 24/7 live AI music videos & Bezz personal VoD archive"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption channelOpt({QStringLiteral("c"), QStringLiteral("channel")},
                                  QStringLiteral("Tune directly to a channel ID (e.g. mvc-live)."),
                                  QStringLiteral("id"));
    QCommandLineOption bridgeOpt(QStringLiteral("mcp-bridge"),
                                 QStringLiteral("Run stdio <-> loopback HTTP MCP bridge for Omarchy OS agents."));
    parser.addOption(channelOpt);
    parser.addOption(bridgeOpt);
    parser.addPositionalArgument(
        QStringLiteral("uri"),
        QStringLiteral("Optional aimvc:// playlist link or local .m3u8 / .aimvc.json file."));
    parser.process(app);

    const bool lookMode = !qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT").isEmpty();
    const bool allowMulti = lookMode || !qEnvironmentVariable("AIMVC_ALLOW_MULTI").isEmpty()
                            || !qEnvironmentVariable("OMARCHYTV_ALLOW_MULTI").isEmpty();
    const QString initialChannel = parser.value(channelOpt).trimmed();
    const QStringList posArgs = parser.positionalArguments();
    const QString initialImport = posArgs.isEmpty() ? QString() : posArgs.first().trimmed();

    SingleInstance singleInstance;
    if (!allowMulti) {
        QString cmd = QStringLiteral("activate");
        if (!initialImport.isEmpty())
            cmd = QStringLiteral("import:") + initialImport;
        else if (!initialChannel.isEmpty())
            cmd = QStringLiteral("tune:") + initialChannel;
        if (singleInstance.tryNotifyExisting(cmd))
            return 0;
        singleInstance.listen();
    }

    QQuickStyle::setStyle("Basic");
    qmlRegisterType<FractalBackdrop>("OmarchyUI", 1, 0, "FractalBackdrop");

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    // Default to AIMVC Studio Obsidian brand palette unless operator switched to
    // "Follow Omarchy desktop theme" or look mode is auditing a light Omarchy theme.
    const bool forceOmarchyTheme = qEnvironmentVariable("AIMVC_FOLLOW_OMARCHY_THEME") == QStringLiteral("1")
                                   || (lookMode && theme.light());
    theme.setBrandPalette(aimvcObsidianPalette(), backend.aimvcBrandTheme() && !forceOmarchyTheme);
    QObject::connect(&backend, &Backend::settingsChanged, &theme, [&theme, &backend, forceOmarchyTheme] {
        if (!forceOmarchyTheme)
            theme.setBrandPaletteEnabled(backend.aimvcBrandTheme());
    });

    BezzController bezz(&backend, {}, {}, lookMode, !lookMode);
    CastManager castManager(&backend, !lookMode);
    bezz.setCastManager(&castManager);
    AppIdentity identity;
    IdleInhibitor idleInhibitor(identity.displayName, QStringLiteral("Watching live video"));
    MprisService mpris(identity);
    DesktopWindowController desktopWin;

    if (!lookMode)
        mpris.registerOnSessionBus();

    auto syncPlatform = [&] {
        idleInhibitor.setActive(backend.playing());
        const QString status = backend.playing()
                                   ? QStringLiteral("Playing")
                                   : (backend.playbackRequested() ? QStringLiteral("Paused")
                                                                  : QStringLiteral("Stopped"));
        mpris.setPlaybackState(status, backend.currentChannelId(), backend.currentTitle(),
                               backend.currentSubtitle(), backend.totalChannelCount() > 1,
                               backend.currentArtworkUrl(),
                               backend.mediaDurationMs() > 0 ? backend.mediaDurationMs() * 1000 : 0,
                               backend.mediaSeekable() && !backend.currentLive());
    };

    QObject::connect(&backend, &Backend::playbackStateChanged, &app, syncPlatform);
    QObject::connect(&backend, &Backend::currentChannelChanged, &app, syncPlatform);
    QObject::connect(&backend, &Backend::smartTrackChanged, &app, syncPlatform);
    QObject::connect(&backend, &Backend::channelsChanged, &app, syncPlatform);
    QObject::connect(&backend, &Backend::timelineChanged, &app, syncPlatform);
    QObject::connect(&backend, &Backend::positionSynced, &mpris, [&mpris](qint64 posMs, bool wasSeeked) {
        mpris.setPositionUs(posMs * 1000, wasSeeked);
    });
    QObject::connect(&backend, &Backend::playbackRateChanged, &mpris, [&mpris, &backend] {
        mpris.setPlaybackRate(backend.playbackRate());
    });
    QObject::connect(&backend, &Backend::audioChanged, &app, [&] {
        mpris.setVolume(backend.muted() ? 0.0 : backend.volume());
    });

    QObject::connect(&mpris, &MprisService::playPauseRequested, &backend, &Backend::externalPlayPauseRequested);
    QObject::connect(&mpris, &MprisService::playRequested, &backend, &Backend::externalPlayRequested);
    QObject::connect(&mpris, &MprisService::pauseRequested, &backend, &Backend::externalPauseRequested);
    QObject::connect(&mpris, &MprisService::nextRequested, &backend, &Backend::nextChannel);
    QObject::connect(&mpris, &MprisService::previousRequested, &backend, &Backend::previousChannel);
    QObject::connect(&mpris, &MprisService::stopRequested, &backend, &Backend::stopPlayback);
    QObject::connect(&mpris, &MprisService::volumeChangeRequested, &backend, &Backend::setVolume);
    QObject::connect(&mpris, &MprisService::seekRequested, &backend, [&backend](qint64 offsetUs) {
        emit backend.externalSeekDeltaRequested(offsetUs / 1000);
    });
    QObject::connect(&mpris, &MprisService::setPositionRequested, &backend, [&backend](qint64 posUs) {
        emit backend.externalSeekRequested(posUs / 1000);
    });
    QObject::connect(&mpris, &MprisService::rateChangeRequested, &backend, &Backend::setPlaybackRate);
    QObject::connect(&mpris, &MprisService::raiseRequested, &backend, &Backend::raiseWindowRequested);
    QObject::connect(&mpris, &MprisService::quitRequested, &app, &QCoreApplication::quit);
    QObject::connect(&singleInstance, &SingleInstance::commandReceived, &backend, &Backend::handleIpcCommand);

    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/"));
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("bezz", &bezz);
    engine.rootContext()->setContextProperty("castManager", &castManager);
    engine.rootContext()->setContextProperty("desktopWin", &desktopWin);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
        QObject::connect(&backend, &Backend::raiseWindowRequested, window, [window] {
            window->show();
            window->raise();
            window->requestActivate();
        });
    }

    backend.startBroadcastGuidePolling();

    if (!initialImport.isEmpty())
        backend.handleIpcCommand(QStringLiteral("import:") + initialImport);
    else if (!initialChannel.isEmpty())
        backend.handleIpcCommand(QStringLiteral("tune:") + initialChannel);
    else if (!lookMode && backend.autoTuneOnLaunch() && backend.musicVideoChannelEnabled())
        backend.tuneChannelById(QStringLiteral("mvc-live"));

    syncPlatform();

    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 350, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS")
                              ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS")
                              : 1500;
        QTimer::singleShot(800 + keys.size() * 350 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
