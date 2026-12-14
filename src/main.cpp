// omarchy-rocks — Omarchy Rocks
// Native Linux cinema, 24/7 AI Music Video Channel broadcast + Bezz personal VoD & open-stream archive.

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
#include "daemon/rocks_cli.h"
#include "platform/app_identity.h"
#include "platform/desktop_window_controller.h"
#include "platform/fractal_backdrop.h"
#include "platform/fs_util.h"
#include "platform/waving_flag.h"
#include "platform/idle_inhibitor.h"
#include "platform/mpris_service.h"
#include "platform/single_instance.h"
#include "platform/skin_manager.h"
#include "platform/theme.h"
#include "platform/translator.h"
#include "linked_playlist_manager.h"
#include "local_vault_manager.h"
#include "upload/creator_upload_manager.h"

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

} // namespace

int main(int argc, char *argv[]) {
    const AppIdentity identity;

    bool isHelpOrVersion = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0
            || std::strcmp(argv[i], "--version") == 0 || std::strcmp(argv[i], "-v") == 0) {
            isHelpOrVersion = true;
            break;
        }
    }

    // Headless pure-QCoreApplication entrypoints (zero Wayland/GUI required):
    //   omarchy-rocks --daemon
    //   omarchy-rocks acp
    //   omarchy-rocks --mcp-bridge
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--daemon") == 0) {
            // Run non-destructive legacy `aimvc` XDG migration BEFORE daemon startup
            // (identical to GUI first launch; fails closed if device.key migration fails).
            if (!isHelpOrVersion && !omarchy::fs::migrateLegacyAimvcData(identity))
                return 1;
            return omarchy::daemon::runDaemonCli(argc, argv);
        }
        if ((i == 1 && std::strcmp(argv[i], "acp") == 0) || std::strcmp(argv[i], "--acp") == 0)
            return omarchy::daemon::runAcpBridgeCli(argc, argv);
        if (std::strcmp(argv[i], "--mcp-bridge") == 0)
            return omarchy::daemon::runMcpBridgeCli(argc, argv);
        // Allow `--help` / `--version` in headless SSH/CI shells with no display.
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0
            || std::strcmp(argv[i], "--version") == 0 || std::strcmp(argv[i], "-v") == 0) {
            qputenv("QT_QPA_PLATFORM", "offscreen");
        }
    }

    // Default to QtMultimedia's FFmpeg backend for consistent HLS + VA-API/V4L2 HW decode.
    if (qEnvironmentVariableIsEmpty("QT_MEDIA_BACKEND"))
        qputenv("QT_MEDIA_BACKEND", "ffmpeg");

    // PipeWire / PulseAudio video media role so WirePlumber routes audio & call ducking cleanly.
    if (qEnvironmentVariableIsEmpty("PULSE_PROP_media.role"))
        qputenv("PULSE_PROP_media.role", "video");
    if (qEnvironmentVariableIsEmpty("PULSE_PROP_application.icon_name"))
        qputenv("PULSE_PROP_application.icon_name", identity.appId.toUtf8());

    QGuiApplication app(argc, argv);
    app.setApplicationName(identity.appId);
    app.setApplicationDisplayName(identity.displayName);
    app.setApplicationVersion(identity.version);
    app.setDesktopFileName(identity.appId);
    app.setWindowIcon(QIcon::fromTheme(identity.appId, QIcon(QStringLiteral(":/omarchy-rocks.svg"))));

    registerBundledFonts();
    app.setFont(QFont(QStringLiteral("Poppins"), 10));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Omarchy Rocks — Native Linux cinema, 24/7 AI Music Video Channel & Bezz personal VoD archive"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption channelOpt({QStringLiteral("c"), QStringLiteral("channel")},
                                  QStringLiteral("Tune directly to a channel ID (e.g. mvc-live)."),
                                  QStringLiteral("id"));
    QCommandLineOption bridgeOpt(QStringLiteral("mcp-bridge"),
                                 QStringLiteral("Run stdio <-> MCP bridge for Omarchy OS agents."));
    QCommandLineOption daemonOpt(QStringLiteral("daemon"),
                                 QStringLiteral("Run single-owner headless daemon (acp.sock, mcp.sock, control.sock)."));
    QCommandLineOption vaultOpt(QStringLiteral("vault"),
                                QStringLiteral("Open the Local Video Vault & OCME Upload Tracker panel."));
    QCommandLineOption vaultPlayOpt(QStringLiteral("vault-play-latest"),
                                    QStringLiteral("Open the Local Video Vault and immediately play the newest video."));
    parser.addOption(channelOpt);
    parser.addOption(bridgeOpt);
    parser.addOption(daemonOpt);
    parser.addOption(vaultOpt);
    parser.addOption(vaultPlayOpt);
    parser.addPositionalArgument(
        QStringLiteral("uri"),
        QStringLiteral("Optional omarchy-rocks:// or aimvc:// playlist link or local .m3u8 / .aimvc.json file."));
    parser.process(app);

    // Non-destructive one-time per-file XDG migration from legacy `aimvc` directories
    // BEFORE loading config, enrollment, device keys, consent, skins, or preroll clips.
    if (!omarchy::fs::migrateLegacyAimvcData(identity))
        return 1;

    const bool lookMode = !qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT").isEmpty();
    const bool allowMulti = lookMode || !identity.readEnv(QStringLiteral("ALLOW_MULTI")).isEmpty();
    const QString initialChannel = parser.value(channelOpt).trimmed();
    const bool openVault = parser.isSet(vaultOpt) || parser.isSet(vaultPlayOpt);
    const bool playVaultLatest = parser.isSet(vaultPlayOpt);
    const QStringList posArgs = parser.positionalArguments();
    const QString initialImport = posArgs.isEmpty() ? QString() : posArgs.first().trimmed();

    SingleInstance singleInstance;
    if (!allowMulti) {
        QString cmd = QStringLiteral("activate");
        if (!initialImport.isEmpty())
            cmd = QStringLiteral("import:") + initialImport;
        else if (playVaultLatest)
            cmd = QStringLiteral("vault-play");
        else if (openVault)
            cmd = QStringLiteral("vault");
        else if (!initialChannel.isEmpty())
            cmd = QStringLiteral("tune:") + initialChannel;
        if (singleInstance.tryNotifyExisting(cmd))
            return 0;
        singleInstance.listen();
    }

    QQuickStyle::setStyle("Basic");
    qmlRegisterType<FractalBackdrop>("OmarchyUI", 1, 0, "FractalBackdrop");
    qmlRegisterType<WavingFlag>("OmarchyUI", 1, 0, "WavingFlag");

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;
    backend.seedDefaultSmartChannelsIfMissing();
    backend.syncLocalStudioPlaylists(/*silent=*/true);
    SkinManager skin;

    // Activate persisted skin (falling back to default `aimvc-lunar` if removed).
    if (!skin.setActiveSkinId(backend.activeSkinId()))
        backend.setActiveSkinId(skin.activeSkinId());

    // Default to the active skin palette unless operator switched to
    // "Follow Omarchy desktop theme" or look mode is auditing a light Omarchy theme.
    const bool forceOmarchyTheme = identity.readEnv(QStringLiteral("FOLLOW_OMARCHY_THEME")) == QStringLiteral("1")
                                   || (lookMode && theme.light());
    auto syncSkinToRuntime = [&theme, &backend, &skin, forceOmarchyTheme] {
        theme.setBrandPalette(skin.activePalette(), backend.aimvcBrandTheme() && !forceOmarchyTheme);
        backend.setPrerollSkinDir(skin.activePrerollDir());
    };
    syncSkinToRuntime();

    QObject::connect(&backend, &Backend::settingsChanged, &skin, [&skin, &backend, syncSkinToRuntime] {
        if (skin.activeSkinId() != backend.activeSkinId())
            skin.setActiveSkinId(backend.activeSkinId());
        syncSkinToRuntime();
    });
    QObject::connect(&skin, &SkinManager::activeSkinChanged, &backend, [&skin, &backend, syncSkinToRuntime] {
        if (backend.activeSkinId() != skin.activeSkinId())
            backend.setActiveSkinId(skin.activeSkinId());
        syncSkinToRuntime();
    });

    BezzController bezz(&backend, {}, {}, lookMode, !lookMode);
    CastManager castManager(&backend, !lookMode);
    CreatorUploadManager uploader(&backend);
    LocalVaultManager vault(&backend);
    LinkedPlaylistManager linkedPlaylists(&backend, &vault);
    bezz.setVaultManager(&vault);
    bezz.setLinkedPlaylistManager(&linkedPlaylists);
    backend.setLinkedPlaylistManager(&linkedPlaylists);

    // Automatically record OCME uploads & duplicate-DID detections into the Local Video Vault.
    QObject::connect(&uploader, &CreatorUploadManager::publishResultChanged, &vault, [&uploader, &vault] {
        if (uploader.publishedContentDid().isEmpty())
            return;
        QStringList channels;
        for (const QVariant &v : uploader.sharedShowrunnerResults()) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("ok")).toBool()) {
                const QString name = m.value(QStringLiteral("name")).toString().trimmed();
                if (!name.isEmpty())
                    channels.append(name);
            }
        }
        vault.recordOcmeUploadByFileOrHash(uploader.fileHash(), uploader.filePath(),
                                           uploader.publishedContentDid(), uploader.publishedMediaDid(),
                                           uploader.publishedSplitSheetDid(), channels);
    });
    QObject::connect(&uploader, &CreatorUploadManager::fileChanged, &vault, [&uploader, &vault] {
        if (uploader.duplicateDetected() && !uploader.duplicateContentDid().isEmpty()) {
            vault.recordOcmeUploadByFileOrHash(uploader.fileHash(), uploader.filePath(),
                                               uploader.duplicateContentDid());
        }
    });
    bezz.setCastManager(&castManager);
    bezz.setSkinManager(&skin);
    IdleInhibitor idleInhibitor(identity.displayName, QStringLiteral("Watching live video"));
    MprisService mpris(identity);
    DesktopWindowController desktopWin;

    if (!lookMode)
        mpris.registerOnSessionBus();

    auto syncPrivacyRedaction = [&mpris, &bezz, &backend] {
        const bool shieldOn = bezz.privacyShieldActive();
        if (shieldOn)
            backend.vaultStreamProxy()->purgeAllSensitiveState();
        mpris.setPrivacyRedacted(shieldOn || backend.currentIsPrivateVaultStream());
    };
    QObject::connect(&bezz, &BezzController::privacyShieldActiveChanged, &mpris, syncPrivacyRedaction);
    QObject::connect(&backend, &Backend::localPlaybackUrlChanged, &mpris, syncPrivacyRedaction);
    syncPrivacyRedaction();

    auto syncIdle = [&idleInhibitor, &backend] {
        idleInhibitor.setActive(backend.playing());
    };
    auto syncMpris = [&mpris, &backend] {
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

    QObject::connect(&backend, &Backend::playbackStateChanged, &idleInhibitor, syncIdle);
    QObject::connect(&backend, &Backend::playbackStateChanged, &mpris, syncMpris);
    QObject::connect(&backend, &Backend::currentChannelChanged, &mpris, syncMpris);
    QObject::connect(&backend, &Backend::smartTrackChanged, &mpris, syncMpris);
    QObject::connect(&backend, &Backend::channelsChanged, &mpris, syncMpris);
    QObject::connect(&backend, &Backend::timelineChanged, &mpris, syncMpris);
    QObject::connect(&backend, &Backend::positionSynced, &mpris, [&mpris](qint64 posMs, bool wasSeeked) {
        mpris.setPositionUs(posMs * 1000, wasSeeked);
    });
    QObject::connect(&backend, &Backend::playbackRateChanged, &mpris, [&mpris, &backend] {
        mpris.setPlaybackRate(backend.playbackRate());
    });
    QObject::connect(&backend, &Backend::audioChanged, &mpris, [&mpris, &backend] {
        mpris.setVolume(backend.muted() ? 0.0 : backend.volume());
    });

    QObject::connect(&mpris, &MprisService::playPauseRequested, &backend, &Backend::externalPlayPauseRequested);
    QObject::connect(&mpris, &MprisService::playRequested, &backend, &Backend::externalPlayRequested);
    QObject::connect(&mpris, &MprisService::pauseRequested, &backend, &Backend::externalPauseRequested);
    QObject::connect(&mpris, &MprisService::nextRequested, &backend, &Backend::nextChannel);
    QObject::connect(&mpris, &MprisService::previousRequested, &backend, &Backend::previousChannel);
    QObject::connect(&mpris, &MprisService::stopRequested, &backend, &Backend::stopPlayback);
    QObject::connect(&mpris, &MprisService::volumeChangeRequested, &backend, [&backend](double v) {
        if (v > 0.0 && backend.muted())
            backend.setMuted(false);
        backend.setVolume(v);
    });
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
    engine.addImportPath(QStringLiteral("qrc:/qt/qml"));
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("skin", &skin);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("bezz", &bezz);
    engine.rootContext()->setContextProperty("castManager", &castManager);
    engine.rootContext()->setContextProperty("uploader", &uploader);
    engine.rootContext()->setContextProperty("vault", &vault);
    engine.rootContext()->setContextProperty("linkedPlaylists", &linkedPlaylists);
    engine.rootContext()->setContextProperty("desktopWin", &desktopWin);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
        bezz.setTrustedUiWindow(window);
        QObject::connect(&backend, &Backend::raiseWindowRequested, window, [window, &desktopWin] {
            window->show();
            window->raise();
            window->requestActivate();
            desktopWin.focusWindow();
        });
    }

    backend.startBroadcastGuidePolling();

    if (!initialImport.isEmpty())
        backend.handleIpcCommand(QStringLiteral("import:") + initialImport);
    else if (openVault) {
        QTimer::singleShot(120, &app, [&backend, playVaultLatest] {
            emit backend.openVaultRequested(playVaultLatest);
        });
    } else if (!initialChannel.isEmpty())
        backend.handleIpcCommand(QStringLiteral("tune:") + initialChannel);
    else if (!lookMode && backend.autoTuneOnLaunch())
        // Default launch autoplay: DHH × Lex Fridman Podcast #501 (toggleable off via Settings -> autoTuneOnLaunch).
        backend.tuneSkinDefault(
            QStringLiteral("smart-best-of-dhh-unfiltered-interviews"),
            QStringLiteral("yt-NYFGCESmikA"),
            QStringLiteral("DHH: Future of Programming, AI, Agentic Engineering, Vibe Coding & Linux | Lex Fridman Podcast #501"),
            QStringLiteral("Lex Fridman"),
            QStringLiteral("https://www.youtube.com/watch?v=NYFGCESmikA"),
            QStringLiteral("youtube"),
            18951,
            /*isAutoLaunch=*/true);

    syncIdle();
    syncMpris();
    mpris.setVolume(backend.muted() ? 0.0 : backend.volume());
    mpris.setPlaybackRate(backend.playbackRate());

    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2) {
            bool okW = false, okH = false;
            const int w = size[0].toInt(&okW);
            const int h = size[1].toInt(&okH);
            if (okW && okH && w > 0 && h > 0)
                window->resize(w, h);
        }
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
