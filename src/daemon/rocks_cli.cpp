#include "daemon/rocks_cli.h"

#include "agent/bezz_controller.h"
#include "agent/mcp_loopback.h"
#include "backend.h"
#include "daemon/rocks_daemon.h"
#include "omarchy_kit/agent_mesh/acp_server.hpp"
#include "omarchy_kit/core/fs_util.hpp"
#include "platform/app_identity.h"
#include "platform/fs_util.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QSocketNotifier>
#include <QThread>
#include <QTimer>

#include <csignal>
#include <iostream>
#include <memory>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

namespace omarchy::daemon {

namespace {

int g_sigPipe[2] = {-1, -1};

void onPosixShutdownSignal(int) {
    const char b = 1;
    if (g_sigPipe[0] >= 0) {
        const ssize_t ignored = ::write(g_sigPipe[0], &b, 1);
        (void)ignored;
    }
}

bool installShutdownPipe(QCoreApplication &app, std::function<void()> onShutdown) {
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, g_sigPipe) != 0)
        return false;

    auto *notifier = new QSocketNotifier(g_sigPipe[1], QSocketNotifier::Read, &app);
    QObject::connect(notifier, &QSocketNotifier::activated, &app, [notifier, &app, fn = std::move(onShutdown)](int) {
        notifier->setEnabled(false);
        char buf[32];
        while (::read(g_sigPipe[1], buf, sizeof(buf)) > 0) {
        }
        if (fn)
            fn();
        app.quit();
    });
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [] {
        if (g_sigPipe[0] >= 0) {
            ::close(g_sigPipe[0]);
            g_sigPipe[0] = -1;
        }
        if (g_sigPipe[1] >= 0) {
            ::close(g_sigPipe[1]);
            g_sigPipe[1] = -1;
        }
    });

    struct sigaction sa {};
    sa.sa_handler = onPosixShutdownSignal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    ::sigaction(SIGTERM, &sa, nullptr);
    ::sigaction(SIGINT, &sa, nullptr);
    return true;
}

QString resolveRuntimeSock(const QString &overrideArg, const QString &envSuffix, const QString &sockFileName) {
    if (!overrideArg.trimmed().isEmpty())
        return QDir::cleanPath(overrideArg.trimmed());
    const AppIdentity identity;
    const QString directEnv = identity.readEnv(envSuffix);
    if (!directEnv.isEmpty())
        return QDir::cleanPath(directEnv);
    const QString envRt = identity.readEnv(QStringLiteral("RUNTIME_DIR"));
    const QString rt = envRt.isEmpty() ? OmarchyKit::Core::FsUtil::xdgRuntimeDir(identity.appId) : envRt;
    return QDir::cleanPath(rt + QLatin1Char('/') + sockFileName);
}

QJsonObject enrichMcpLineWithGrant(const QJsonObject &reqObj) {
    const QString grantToken = qEnvironmentVariable("OMARCHY_RUNTIME_GRANT").trimmed();
    if (grantToken.isEmpty())
        return reqObj;

    QJsonObject out = reqObj;
    QJsonObject params = out.value(QStringLiteral("params")).toObject();
    QJsonObject meta = params.value(QStringLiteral("_meta")).toObject();
    const QJsonDocument gDoc = QJsonDocument::fromJson(grantToken.toUtf8());
    if (gDoc.isObject())
        meta.insert(QStringLiteral("omarchy.dev/runtimeGrant"), gDoc.object());
    else
        meta.insert(QStringLiteral("omarchy.dev/runtimeGrant"), grantToken);
    params.insert(QStringLiteral("_meta"), meta);
    out.insert(QStringLiteral("params"), params);
    return out;
}

bool hasRestrictedAttenuationEnv() {
    return !qEnvironmentVariable("OMARCHY_RUNTIME_GRANT").trimmed().isEmpty()
           || !qEnvironmentVariable("HERDR_PANE_ID").trimmed().isEmpty()
           || !qEnvironmentVariable("HERDR_SOCKET_PATH").trimmed().isEmpty();
}

class StdinLineReader : public QThread {
    Q_OBJECT

public:
    explicit StdinLineReader(QObject *parent = nullptr) : QThread(parent) {}

signals:
    void lineRead(const QByteArray &line);
    void eofReached();

protected:
    void run() override {
        std::string line;
        while (!isInterruptionRequested() && std::getline(std::cin, line)) {
            const QByteArray trimmed = QByteArray::fromStdString(line).trimmed();
            if (!trimmed.isEmpty())
                emit lineRead(trimmed);
        }
        emit eofReached();
    }
};

} // namespace

int runDaemonCli(int argc, char *argv[]) {
    const AppIdentity identity;
    QCoreApplication app(argc, argv);
    app.setApplicationName(identity.appId);
    app.setApplicationVersion(identity.version);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Omarchy Rocks single-owner headless daemon"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption daemonOpt(QStringLiteral("daemon"), QStringLiteral("Run headless single-owner daemon."));
    QCommandLineOption rtOpt(QStringLiteral("runtime-dir"), QStringLiteral("Runtime socket directory."), QStringLiteral("dir"));
    QCommandLineOption stOpt(QStringLiteral("state-dir"), QStringLiteral("State/DB directory."), QStringLiteral("dir"));
    QCommandLineOption dataOpt(QStringLiteral("data-dir"), QStringLiteral("Data/identity directory."), QStringLiteral("dir"));
    QCommandLineOption cfgOpt(QStringLiteral("config-dir"), QStringLiteral("Configuration directory."), QStringLiteral("dir"));
    QCommandLineOption agOpt(QStringLiteral("agents-dir"), QStringLiteral("agents.d output directory."), QStringLiteral("dir"));
    QCommandLineOption meshOpt(QStringLiteral("mesh-sock"), QStringLiteral("Optional Omarchy mesh socket override."), QStringLiteral("path"));
    QCommandLineOption lockOpt(QStringLiteral("lock-dir"), QStringLiteral("Optional PrivacyShieldLock directory override."), QStringLiteral("dir"));
    QCommandLineOption ctxOpt(QStringLiteral("context"), QStringLiteral("Active privacy context slug."), QStringLiteral("slug"));
    parser.addOptions({daemonOpt, rtOpt, stOpt, dataOpt, cfgOpt, agOpt, meshOpt, lockOpt, ctxOpt});
    parser.process(app);

    RocksDaemonOptions opts;
    opts.runtimeDir = parser.value(rtOpt).trimmed();
    if (opts.runtimeDir.isEmpty())
        opts.runtimeDir = identity.readEnv(QStringLiteral("RUNTIME_DIR"));
    opts.stateDir = parser.value(stOpt).trimmed();
    opts.dataDir = parser.value(dataOpt).trimmed();
    opts.configDir = parser.value(cfgOpt).trimmed();
    if (opts.configDir.isEmpty())
        opts.configDir = OmarchyKit::Core::FsUtil::xdgConfigDir(identity.configFolder);
    opts.agentsDir = parser.value(agOpt).trimmed();
    if (opts.agentsDir.isEmpty())
        opts.agentsDir = identity.readEnv(QStringLiteral("AGENTS_DIR"));
    opts.meshSocketPath = parser.value(meshOpt).trimmed();
    opts.lockDir = parser.value(lockOpt).trimmed();
    if (opts.lockDir.isEmpty())
        opts.lockDir = identity.readEnv(QStringLiteral("PRIVACY_LOCK_DIR"));
    if (!parser.value(ctxOpt).trimmed().isEmpty())
        opts.activeContextId = parser.value(ctxOpt).trimmed();
    if (!opts.extraTrustedUiBinaries.contains(identity.appId))
        opts.extraTrustedUiBinaries << identity.appId;
    opts.requireRuntimeGrant = (identity.readEnv(QStringLiteral("REQUIRE_RUNTIME_GRANT")) == QLatin1String("1"));

    RocksDaemon daemon;
    QString err;
    if (!daemon.start(opts, &err)) {
        std::cerr << "omarchy-rocks --daemon: failed to start: " << err.toStdString() << '\n';
        return 1;
    }

    Backend backend(opts.configDir);
    backend.seedDefaultSmartChannelsIfMissing();
    const bool mockMode = identity.readEnvVar(identity.envMockVar) == QLatin1String("1");
    BezzController bezz(&backend, opts.stateDir, opts.dataDir, mockMode, /*startServer=*/false);
    bezz.setRuntimeDir(daemon.runtimeDir());
    bezz.setAgentsDir(opts.agentsDir.isEmpty() ? OmarchyKit::AgentMesh::AgentsDirProjection::defaultAgentsDir() : opts.agentsDir);
    if (!opts.meshSocketPath.isEmpty())
        bezz.setMeshSocketPath(opts.meshSocketPath);
    if (!opts.lockDir.isEmpty())
        bezz.setPrivacyLockDir(opts.lockDir);

    bezz.registerToolsInto(daemon.mcpServer(), &daemon.actionGate());
    daemon.setAcpPromptHandler(bezz.createAcpPromptHandler());
    daemon.setDeferredToolExecutor([&bezz](const QString &t, const QJsonObject &a) {
        return bezz.executeDeferredGateTool(t, a);
    });

    (void)installShutdownPipe(app, [&daemon] { daemon.stop(); });
    QObject::connect(&daemon, &RocksDaemon::shutdownRequested, &app, [&daemon, &app] {
        daemon.stop();
        app.quit();
    });

    return app.exec();
}

int runAcpBridgeCli(int argc, char *argv[]) {
    const AppIdentity identity;
    QCoreApplication app(argc, argv);
    app.setApplicationName(identity.appId);
    app.setApplicationVersion(identity.version);

    QString sockOverride;
    for (int i = 1; i < argc - 1; ++i) {
        if (std::strcmp(argv[i], "--socket") == 0)
            sockOverride = QString::fromLocal8Bit(argv[i + 1]);
    }
    const QString acpSock = resolveRuntimeSock(sockOverride, QStringLiteral("ACP_SOCK"), QStringLiteral("acp.sock"));

    auto sock = std::make_unique<QLocalSocket>();
    bool sockExists = false;
    QString sockErr;
    if (omarchy::fs::connectVerifiedLocalSocket(*sock, acpSock, 1500, &sockExists, &sockErr)) {
        QByteArray readBuf;
        bool eof = false;
        QTimer drainTimer;
        drainTimer.setSingleShot(true);
        QObject::connect(&drainTimer, &QTimer::timeout, &app, &QCoreApplication::quit);

        QObject::connect(sock.get(), &QLocalSocket::readyRead, &app, [&sock, &readBuf, &drainTimer, &eof] {
            readBuf.append(sock->readAll());
            while (true) {
                const qsizetype nl = readBuf.indexOf('\n');
                if (nl < 0)
                    break;
                const QByteArray line = readBuf.left(nl).trimmed();
                readBuf.remove(0, nl + 1);
                if (!line.isEmpty())
                    std::cout << line.toStdString() << '\n' << std::flush;
            }
            if (eof)
                drainTimer.start(150);
        });
        QObject::connect(sock.get(), &QLocalSocket::disconnected, &app, &QCoreApplication::quit);

        auto *reader = new StdinLineReader(&app);
        QObject::connect(reader, &StdinLineReader::lineRead, &app, [&sock](const QByteArray &line) {
            if (sock->state() == QLocalSocket::ConnectedState) {
                sock->write(line + '\n');
                sock->flush();
            }
        }, Qt::QueuedConnection);
        QObject::connect(reader, &StdinLineReader::eofReached, &app, [&eof, &drainTimer] {
            eof = true;
            drainTimer.start(200);
        }, Qt::QueuedConnection);
        reader->start();
        const int rc = app.exec();
        reader->requestInterruption();
        reader->wait(1000);
        return rc;
    }
    if (sockExists || !sockOverride.trimmed().isEmpty()) {
        std::cerr << "omarchy-rocks acp: failed to verify/connect ACP socket: " << sockErr.toStdString() << '\n';
        return 1;
    }

    // Graceful in-process AcpServer fallback when --daemon is not running (zero Wayland required).
    const QString cfgDir = OmarchyKit::Core::FsUtil::xdgConfigDir(identity.configFolder);
    Backend backend(cfgDir);
    backend.seedDefaultSmartChannelsIfMissing();
    const bool mockMode = identity.readEnvVar(identity.envMockVar) == QLatin1String("1");
    BezzController bezz(&backend, {}, {}, mockMode, /*startServer=*/false);

    OmarchyKit::AgentMesh::AcpServerInfo info;
    info.name = QStringLiteral("bezz");
    info.title = QStringLiteral("Bezz — Omarchy Rocks Agent");
    info.version = identity.version;
    info.supportedModes = {QStringLiteral("observe"), QStringLiteral("codrive"), QStringLiteral("autopilot"), QStringLiteral("default")};
    info.availableModels = {QStringLiteral("curator-local"), QStringLiteral("default")};
    OmarchyKit::AgentMesh::AcpServer acp(info);
    acp.setOutboundSender([](const QJsonObject &obj) {
        std::cout << QJsonDocument(obj).toJson(QJsonDocument::Compact).toStdString() << '\n' << std::flush;
    });
    acp.setPromptHandler(bezz.createAcpPromptHandler());

    auto *reader = new StdinLineReader(&app);
    QObject::connect(reader, &StdinLineReader::lineRead, &app, [&acp](const QByteArray &line) {
        acp.feedLine(line);
    }, Qt::QueuedConnection);
    QObject::connect(reader, &StdinLineReader::eofReached, &app, &QCoreApplication::quit, Qt::QueuedConnection);
    reader->start();
    const int rc = app.exec();
    reader->requestInterruption();
    reader->wait(1000);
    return rc;
}

int runMcpBridgeCli(int argc, char *argv[]) {
    const AppIdentity identity;
    QCoreApplication app(argc, argv);
    app.setApplicationName(identity.appId);
    app.setApplicationVersion(identity.version);

    const QString mcpSock = resolveRuntimeSock({}, QStringLiteral("MCP_SOCK"), QStringLiteral("mcp.sock"));
    QLocalSocket sock;
    bool sockExists = false;
    QString sockErr;
    if (omarchy::fs::connectVerifiedLocalSocket(sock, mcpSock, 1500, &sockExists, &sockErr)) {
        std::string line;
        QByteArray readBuf;
        QString currentSessionId;
        QString currentProtocolVersion = qEnvironmentVariable("MCP_PROTOCOL_VERSION").trimmed();
        while (std::getline(std::cin, line)) {
            const QByteArray raw = QByteArray::fromStdString(line).trimmed();
            if (raw.isEmpty())
                continue;
            QJsonParseError err {};
            const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
            if (err.error != QJsonParseError::NoError || !doc.isObject())
                continue;

            QJsonObject reqObj = enrichMcpLineWithGrant(doc.object());
            if (!currentSessionId.isEmpty() || !currentProtocolVersion.isEmpty()) {
                QJsonObject params = reqObj.value(QStringLiteral("params")).toObject();
                QJsonObject meta = params.value(QStringLiteral("_meta")).toObject();
                if (!currentSessionId.isEmpty() && !meta.contains(QStringLiteral("sessionId")))
                    meta.insert(QStringLiteral("sessionId"), currentSessionId);
                if (!currentProtocolVersion.isEmpty()
                    && !meta.contains(QString::fromLatin1(OmarchyKit::AgentMesh::kMcpMetaProtocolVersion))
                    && !meta.contains(QStringLiteral("Mcp-Protocol-Version"))) {
                    meta.insert(QString::fromLatin1(OmarchyKit::AgentMesh::kMcpMetaProtocolVersion), currentProtocolVersion);
                }
                params.insert(QStringLiteral("_meta"), meta);
                reqObj.insert(QStringLiteral("params"), params);
            }
            const bool isNotification = !reqObj.contains(QStringLiteral("id"));
            sock.write(QJsonDocument(reqObj).toJson(QJsonDocument::Compact) + '\n');
            sock.flush();
            if (isNotification)
                continue;

            while (!readBuf.contains('\n')) {
                if (!sock.waitForReadyRead(20000))
                    break;
                readBuf.append(sock.readAll());
            }
            const qsizetype nl = readBuf.indexOf('\n');
            if (nl >= 0) {
                const QByteArray resp = readBuf.left(nl).trimmed();
                readBuf.remove(0, nl + 1);
                if (!resp.isEmpty()) {
                    const QJsonObject respObj = QJsonDocument::fromJson(resp).object();
                    const QJsonObject resObj = respObj.value(QStringLiteral("result")).toObject();
                    const QString newProto = resObj.value(QStringLiteral("protocolVersion")).toString().trimmed();
                    const QString newSid = resObj.value(QStringLiteral("sessionId")).toString().trimmed();
                    if (!newProto.isEmpty()) {
                        currentProtocolVersion = newProto;
                        if (currentProtocolVersion == QLatin1String(OmarchyKit::AgentMesh::kMcpVersion2026) && newSid.isEmpty())
                            currentSessionId.clear();
                    }
                    if (!newSid.isEmpty())
                        currentSessionId = newSid;
                    std::cout << resp.toStdString() << '\n' << std::flush;
                }
            }
        }
        return 0;
    }
    if (sockExists) {
        std::cerr << "omarchy-rocks --mcp-bridge: failed to verify/connect mcp socket: " << sockErr.toStdString() << '\n';
        return 1;
    }

    // Fail closed if caller requires RuntimeGrant attenuation or herdr pane scoping when daemon mcp.sock is absent!
    if (hasRestrictedAttenuationEnv()) {
        std::cerr << "omarchy-rocks --mcp-bridge: refusing unattenuated fallback while OMARCHY_RUNTIME_GRANT or HERDR_* is set\n";
        return 1;
    }

    // Check explicit live loopback HTTP bridge if opted-in/running, else headless in-process McpServer fallback.
    const QString liveUrl = identity.readEnvVar(identity.envLiveUrlVar);
    const QString runtimeJson = OmarchyKit::Core::FsUtil::xdgStateDir(identity.appId) + QStringLiteral("/runtime.json");
    if (!liveUrl.isEmpty() || QFileInfo::exists(runtimeJson))
        return McpLoopbackServer::runStdioBridge(identity);

    const QString cfgDir = OmarchyKit::Core::FsUtil::xdgConfigDir(identity.configFolder);
    Backend backend(cfgDir);
    backend.seedDefaultSmartChannelsIfMissing();
    const bool mockMode = identity.readEnvVar(identity.envMockVar) == QLatin1String("1");
    BezzController bezz(&backend, {}, {}, mockMode, /*startServer=*/false);

    std::string line;
    QByteArray currentSessionId;
    QString currentProtocolVersion = qEnvironmentVariable("MCP_PROTOCOL_VERSION").trimmed();
    while (std::getline(std::cin, line)) {
        const QByteArray raw = QByteArray::fromStdString(line).trimmed();
        if (raw.isEmpty())
            continue;
        QJsonParseError err {};
        const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject())
            continue;
        const QJsonObject reqObj = enrichMcpLineWithGrant(doc.object());
        const bool isNotification = !reqObj.contains(QStringLiteral("id"));

        OmarchyKit::AgentMesh::McpRequestContext ctx;
        ctx.sessionId = QString::fromUtf8(currentSessionId);
        ctx.protocolVersion = currentProtocolVersion;
        ctx.callerId = QStringLiteral("stdio-local");
        const QJsonObject resp = bezz.mcpServer().rawServer().handleJsonRpc(reqObj, ctx);
        const QJsonObject resObj = resp.value(QStringLiteral("result")).toObject();
        const QString newProto = resObj.value(QStringLiteral("protocolVersion")).toString().trimmed();
        const QString newSid = resObj.value(QStringLiteral("sessionId")).toString().trimmed();
        if (!newProto.isEmpty()) {
            currentProtocolVersion = newProto;
            if (currentProtocolVersion == QLatin1String(OmarchyKit::AgentMesh::kMcpVersion2026) && newSid.isEmpty())
                currentSessionId.clear();
        }
        if (!newSid.isEmpty())
            currentSessionId = newSid.toUtf8();
        if (!isNotification && !resp.isEmpty())
            std::cout << QJsonDocument(resp).toJson(QJsonDocument::Compact).toStdString() << '\n' << std::flush;
    }
    return 0;
}

} // namespace omarchy::daemon

#include "rocks_cli.moc"
