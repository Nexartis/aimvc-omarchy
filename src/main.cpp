// omarchytv — Native Omarchy Linux live TV & Bezz AI curator showcase.

#include <QCommandLineParser>
#include <QCoreApplication>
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
#include "platform/app_identity.h"
#include "platform/idle_inhibitor.h"
#include "platform/mpris_service.h"
#include "platform/single_instance.h"
#include "platform/theme.h"
#include "platform/translator.h"

int main(int argc, char *argv[]) {
    // Headless single-binary MCP stdio bridge (`agy mcp add omarchytv omarchytv --mcp-bridge`).
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--mcp-bridge") == 0) {
            QCoreApplication bridgeApp(argc, argv);
            bridgeApp.setApplicationName("omarchytv");
            return McpLoopbackServer::runStdioBridge();
        }
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("omarchytv");
    app.setApplicationVersion("0.3.0");
    app.setDesktopFileName("omarchytv");
    app.setWindowIcon(QIcon::fromTheme("omarchytv", QIcon(":/omarchytv.svg")));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("OmarchyTV — Native live TV & Bezz AI channel curator"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption channelOpt({QStringLiteral("c"), QStringLiteral("channel")},
                                  QStringLiteral("Tune directly to a channel ID (e.g. mvc-live)."),
                                  QStringLiteral("id"));
    QCommandLineOption bridgeOpt(QStringLiteral("mcp-bridge"),
                                 QStringLiteral("Run stdio <-> loopback HTTP MCP bridge for Omarchy OS agents."));
    parser.addOption(channelOpt);
    parser.addOption(bridgeOpt);
    parser.addPositionalArgument(QStringLiteral("uri"),
                                 QStringLiteral("Optional omarchytv://playlist link or local .m3u8 / .omarchytv.json file."));
    parser.process(app);

    const bool lookMode = !qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT").isEmpty();
    const bool allowMulti = lookMode || !qEnvironmentVariable("OMARCHYTV_ALLOW_MULTI").isEmpty();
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

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;
    BezzController bezz(&backend, {}, {}, lookMode, !lookMode);
    AppIdentity identity;
    IdleInhibitor idleInhibitor(identity.displayName, QStringLiteral("Watching live video"));
    MprisService mpris(identity);

    if (!lookMode)
        mpris.registerOnSessionBus();

    auto syncPlatform = [&] {
        idleInhibitor.setActive(backend.playing());
        const QString status = backend.playing()
                                   ? QStringLiteral("Playing")
                                   : (backend.playbackRequested() ? QStringLiteral("Paused")
                                                                  : QStringLiteral("Stopped"));
        mpris.setPlaybackState(status, backend.currentChannelId(), backend.currentTitle(),
                               backend.currentSubtitle(), backend.totalChannelCount() > 1);
    };

    QObject::connect(&backend, &Backend::playbackStateChanged, &app, syncPlatform);
    QObject::connect(&backend, &Backend::currentChannelChanged, &app, syncPlatform);
    QObject::connect(&backend, &Backend::channelsChanged, &app, syncPlatform);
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

    if (!initialImport.isEmpty())
        backend.handleIpcCommand(QStringLiteral("import:") + initialImport);
    else if (!initialChannel.isEmpty())
        backend.handleIpcCommand(QStringLiteral("tune:") + initialChannel);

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
