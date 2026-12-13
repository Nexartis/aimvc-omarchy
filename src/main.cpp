// omarchy-rocks — Omarchy Rocks
// Native Linux cinema, 24/7 AI Music Video Channel broadcast + Bezz personal VoD & open-stream archive.

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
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
#include <cerrno>
#include <cstring>
#include <iostream>
#include <sys/stat.h>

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

bool migrateLegacyAimvcData(const AppIdentity &identity) {
    const QString newConfigDir = omarchy::fs::xdgConfigDir(identity.configFolder);
    const QString markerPath = newConfigDir + QStringLiteral("/.migrated-from-aimvc");
    {
        struct stat mSt {};
        const QByteArray mBytes = QFile::encodeName(markerPath);
        if (::lstat(mBytes.constData(), &mSt) == 0) {
            if (S_ISLNK(mSt.st_mode) || !S_ISREG(mSt.st_mode)) {
                std::cerr << "omarchy-rocks: refusing to start — migration marker is not a regular file: "
                          << markerPath.toStdString() << '\n';
                return false;
            }
            return true;
        }
        if (errno != ENOENT) {
            std::cerr << "omarchy-rocks: refusing to start — unable to stat migration marker: "
                      << markerPath.toStdString() << '\n';
            return false;
        }
    }

    const QList<omarchy::fs::LegacyMigrationEntry> configEntries{
        {QStringLiteral("config.json"), false, false},
        {QStringLiteral("smart-channels.json"), false, false},
        {QStringLiteral("watch-history.json"), false, false},
        {QStringLiteral("enrollment.json"), false, true},
        {QStringLiteral("device.json"), false, true},
        {QStringLiteral("agent-os-consent.json"), false, true},
    };
    const QList<omarchy::fs::LegacyMigrationEntry> dataEntries{
        {QStringLiteral("device.key"), false, true},
        {QStringLiteral("agent-os-token"), false, true},
        {QStringLiteral("agent-workspace"), true, false},
        {QStringLiteral("skins"), true, false},
        {QStringLiteral("preroll"), true, false},
    };
    const QList<omarchy::fs::LegacyMigrationEntry> stateEntries{
        {QStringLiteral("runtime.json"), false, true},
    };

    const QString oldDataDir = omarchy::fs::xdgDataDir(QStringLiteral("aimvc"));
    const QString newDataDir = omarchy::fs::xdgDataDir(identity.appId);

    const auto cfgRep = omarchy::fs::migrateLegacyFiles(
        omarchy::fs::xdgConfigDir(QStringLiteral("aimvc")), newConfigDir, configEntries);
    const auto dataRep = omarchy::fs::migrateLegacyFiles(oldDataDir, newDataDir, dataEntries);
    const auto stateRep = omarchy::fs::migrateLegacyFiles(
        omarchy::fs::xdgStateDir(QStringLiteral("aimvc")), omarchy::fs::xdgStateDir(identity.appId), stateEntries);

    // Fail closed before DeviceIdentity/Backend startup if legacy device.key migration failed
    // or left old device.key unmigrated, so a fresh Ed25519 key never strands enrollment.json.
    struct stat oldKeySt {};
    struct stat newKeySt {};
    const QByteArray oldKeyBytes = QFile::encodeName(oldDataDir + QStringLiteral("/device.key"));
    const QByteArray newKeyBytes = QFile::encodeName(newDataDir + QStringLiteral("/device.key"));
    const bool oldKeyPresent = (::lstat(oldKeyBytes.constData(), &oldKeySt) == 0) || (errno != ENOENT);
    const bool newKeyRegular = (::lstat(newKeyBytes.constData(), &newKeySt) == 0 && S_ISREG(newKeySt.st_mode));
    if (dataRep.errors > 0 || (oldKeyPresent && !newKeyRegular)) {
        std::cerr << "omarchy-rocks: refusing to start — legacy device.key/data migration failed ("
                  << dataRep.errors << " error(s)). Fix permissions or symlinks in "
                  << oldDataDir.toStdString() << " and retry.\n";
        return false;
    }

    if (cfgRep.errors == 0 && dataRep.errors == 0 && stateRep.errors == 0) {
        const QByteArray markerBody =
            QStringLiteral("migratedAt=%1\ncopied=%2\n")
                .arg(QDateTime::currentDateTimeUtc().toString(Qt::ISODate))
                .arg(cfgRep.copiedFiles + dataRep.copiedFiles + stateRep.copiedFiles)
                .toUtf8();
        omarchy::fs::writeAtomicFile(markerPath, markerBody, /*ownerOnly=*/true);
    }
    return true;
}

} // namespace

int main(int argc, char *argv[]) {
    const AppIdentity identity;

    // Headless pure-QCoreApplication entrypoints (zero Wayland/GUI required):
    //   omarchy-rocks --daemon
    //   omarchy-rocks acp
    //   omarchy-rocks --mcp-bridge
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--daemon") == 0)
            return omarchy::daemon::runDaemonCli(argc, argv);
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
    parser.addOption(channelOpt);
    parser.addOption(bridgeOpt);
    parser.addOption(daemonOpt);
    parser.addPositionalArgument(
        QStringLiteral("uri"),
        QStringLiteral("Optional omarchy-rocks:// or aimvc:// playlist link or local .m3u8 / .aimvc.json file."));
    parser.process(app);

    // Non-destructive one-time per-file XDG migration from legacy `aimvc` directories
    // BEFORE loading config, enrollment, device keys, consent, skins, or preroll clips.
    if (!migrateLegacyAimvcData(identity))
        return 1;

    const bool lookMode = !qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT").isEmpty();
    const bool allowMulti = lookMode || !identity.readEnv(QStringLiteral("ALLOW_MULTI")).isEmpty();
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
    bezz.setCastManager(&castManager);
    bezz.setSkinManager(&skin);
    IdleInhibitor idleInhibitor(identity.displayName, QStringLiteral("Watching live video"));
    MprisService mpris(identity);
    DesktopWindowController desktopWin;

    if (!lookMode)
        mpris.registerOnSessionBus();

    QObject::connect(&bezz, &BezzController::privacyShieldActiveChanged, &mpris, [&mpris, &bezz] {
        mpris.setPrivacyRedacted(bezz.privacyShieldActive());
    });
    mpris.setPrivacyRedacted(bezz.privacyShieldActive());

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
    else if (!initialChannel.isEmpty())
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
