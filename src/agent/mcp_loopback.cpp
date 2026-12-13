#include "agent/mcp_loopback.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRandomGenerator>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <iostream>
#include <memory>
#include <string>

#include "platform/fs_util.h"

namespace {

constexpr int kMaxHttpBodyBytes = 2 * 1024 * 1024;
constexpr int kMaxHttpHeaderBytes = 64 * 1024;
constexpr int kMaxConcurrentMcpSockets = 16;
constexpr int kSocketIdleTimeoutMs = 5000;
constexpr int kAsyncCallTimeoutMs = 30000;

bool isLoopbackUrl(const QUrl &u) {
    if (!u.isValid() || u.scheme().toLower() != QStringLiteral("http"))
        return false;
    const QString h = u.host().toLower();
    return (h == QStringLiteral("127.0.0.1") || h == QStringLiteral("localhost") || h == QStringLiteral("::1"))
           && u.port() > 0 && u.port() < 65536;
}

QString generateTokenHex() {
    QByteArray bytes(32, Qt::Uninitialized);
    for (int i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>(QRandomGenerator::system()->generate() & 0xff);
    return QString::fromLatin1(bytes.toHex());
}

} // namespace

McpLoopbackServer::McpLoopbackServer(const AppIdentity &identity, const QString &stateDir, const QString &dataDir,
                                     QObject *parent)
    : QObject(parent),
      m_identity(identity),
      m_stateDir(stateDir.isEmpty() ? omarchy::fs::xdgStateDir(identity.appId) : stateDir),
      m_dataDir(dataDir.isEmpty() ? omarchy::fs::xdgDataDir(identity.appId) : dataDir) {
    connect(&m_server, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *sock = m_server.nextPendingConnection())
            handleConnection(sock);
    });
}

McpLoopbackServer::~McpLoopbackServer() {
    stop();
}

void McpLoopbackServer::setTools(const QJsonArray &toolSpecs) {
    m_tools = toolSpecs;
}

void McpLoopbackServer::setAsyncToolHandler(AsyncToolHandler handler) {
    m_handler = std::move(handler);
}

QString McpLoopbackServer::origin() const {
    return m_server.isListening() ? QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort()) : QString();
}

bool McpLoopbackServer::isLoopbackHostHeader(const QByteArray &hostHeader, quint16 expectedPort) {
    const QByteArray h = hostHeader.trimmed().toLower();
    if (h.isEmpty())
        return false;
    const QByteArray portStr = QByteArray::number(expectedPort);
    return h == ("127.0.0.1:" + portStr)
           || h == ("localhost:" + portStr)
           || h == ("[::1]:" + portStr)
           || h == "127.0.0.1"
           || h == "localhost";
}

bool McpLoopbackServer::start() {
    if (m_server.isListening())
        return true;
    m_token = loadOrCreateToken();
    if (!m_server.listen(QHostAddress::LocalHost, 0))
        return false;
    writeRuntimeJson();
    return true;
}

void McpLoopbackServer::stop() {
    if (m_server.isListening()) {
        m_server.close();
        removeRuntimeJson();
    }
}

QString McpLoopbackServer::loadOrCreateToken() const {
    const QString envTok = m_identity.readEnvVar(m_identity.envTokenVar);
    if (!envTok.isEmpty())
        return envTok;

    const QString path = m_dataDir + QStringLiteral("/agent-os-token");
    QFile in(path);
    if (in.open(QIODevice::ReadOnly)) {
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        const QString existing = QString::fromUtf8(in.readAll()).trimmed();
        if (existing.size() >= 32)
            return existing;
    }

    const QString created = generateTokenHex();
    omarchy::fs::writeAtomicFile(path, created.toUtf8() + '\n', /*ownerOnly=*/true);
    return created;
}

void McpLoopbackServer::writeRuntimeJson() const {
    QJsonObject obj;
    obj.insert(QStringLiteral("port"), static_cast<int>(m_server.serverPort()));
    obj.insert(QStringLiteral("origin"), origin());
    obj.insert(QStringLiteral("pid"), static_cast<qint64>(QCoreApplication::applicationPid()));
    omarchy::fs::writeAtomicFile(m_stateDir + QStringLiteral("/runtime.json"),
                                 QJsonDocument(obj).toJson(QJsonDocument::Compact),
                                 /*ownerOnly=*/true);
}

void McpLoopbackServer::removeRuntimeJson() const {
    QFile::remove(m_stateDir + QStringLiteral("/runtime.json"));
}

void McpLoopbackServer::handleConnection(QTcpSocket *socket) {
    if (m_server.findChildren<QTcpSocket *>().size() > kMaxConcurrentMcpSockets) {
        socket->disconnectFromHost();
        socket->deleteLater();
        return;
    }
    auto buf = std::make_shared<QByteArray>();
    auto *idleTimer = new QTimer(socket);
    idleTimer->setSingleShot(true);
    idleTimer->setInterval(kSocketIdleTimeoutMs);
    connect(idleTimer, &QTimer::timeout, socket, [socket] {
        socket->disconnectFromHost();
    });
    idleTimer->start();

    connect(socket, &QTcpSocket::readyRead, this, [this, socket, buf, idleTimer] {
        idleTimer->start();
        const qsizetype maxAllowed = kMaxHttpHeaderBytes + kMaxHttpBodyBytes + 16;
        const qsizetype remaining = maxAllowed - buf->size();
        if (remaining > 0)
            buf->append(socket->read(remaining));
        const qsizetype headerEnd = buf->indexOf("\r\n\r\n");
        if (headerEnd < 0) {
            if (buf->size() > kMaxHttpHeaderBytes) {
                disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
                sendHttpJson(socket, 431, "Request Header Fields Too Large", R"({"error":"headers_too_large"})");
                socket->disconnectFromHost();
            }
            return;
        }

        const QByteArray head = buf->left(headerEnd);
        int contentLength = 0;
        bool seenContentLength = false;
        for (const QByteArray &rawLine : head.split('\n')) {
            const QByteArray line = rawLine.trimmed();
            const QByteArray low = line.toLower();
            if (low.startsWith("transfer-encoding:")) {
                disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
                sendHttpJson(socket, 400, "Bad Request", R"({"error":"transfer_encoding_unsupported"})");
                return;
            }
            if (low.startsWith("content-length:")) {
                if (seenContentLength) {
                    disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
                    sendHttpJson(socket, 400, "Bad Request", R"({"error":"duplicate_content_length"})");
                    return;
                }
                seenContentLength = true;
                bool okLen = false;
                const qint64 parsed = line.mid(15).trimmed().toLongLong(&okLen);
                if (!okLen || parsed < 0 || parsed > kMaxHttpBodyBytes) {
                    disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
                    sendHttpJson(socket, 413, "Payload Too Large", R"({"error":"payload_too_large"})");
                    return;
                }
                contentLength = static_cast<int>(parsed);
            }
        }
        if (buf->size() < headerEnd + 4 + contentLength)
            return;

        // One request per connection (responses send Connection: close).
        disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
        idleTimer->setInterval(kAsyncCallTimeoutMs);
        idleTimer->start();
        const QByteArray rawReq = buf->left(headerEnd + 4 + contentLength);
        buf->clear();
        processHttpRequest(socket, rawReq);
    });
    connect(socket, &QTcpSocket::disconnected, socket, [socket] {
        socket->deleteLater();
    });
}

void McpLoopbackServer::processHttpRequest(QTcpSocket *socket, const QByteArray &rawRequest) {
    const qsizetype headerEnd = rawRequest.indexOf("\r\n\r\n");
    const QList<QByteArray> headerLines = rawRequest.left(headerEnd).split('\n');
    const QByteArray body = rawRequest.mid(headerEnd + 4);

    const QList<QByteArray> reqLine = headerLines.isEmpty() ? QList<QByteArray>{} : headerLines.first().trimmed().split(' ');
    const QByteArray method = reqLine.size() > 0 ? reqLine[0] : QByteArray();
    const QByteArray path = reqLine.size() > 1 ? reqLine[1] : QByteArray();

    QByteArray authHeader;
    QByteArray hostHeader;
    bool seenHost = false;
    bool seenOrigin = false;
    for (int i = 1; i < headerLines.size(); ++i) {
        const QByteArray line = headerLines[i].trimmed();
        const QByteArray low = line.toLower();
        if (low.startsWith("authorization:")) {
            authHeader = line.mid(14).trimmed();
        } else if (low.startsWith("host:")) {
            if (seenHost) {
                sendHttpJson(socket, 400, "Bad Request", R"({"error":"duplicate_host"})");
                return;
            }
            seenHost = true;
            hostHeader = line.mid(5).trimmed();
        } else if (low.startsWith("origin:")) {
            seenOrigin = true;
        }
    }

    // Anti-DNS-rebinding & anti-browser-CSRF defense-in-depth.
    if (!isLoopbackHostHeader(hostHeader, m_server.serverPort())) {
        sendHttpJson(socket, 403, "Forbidden", R"({"error":"invalid_host"})");
        return;
    }
    if (seenOrigin) {
        sendHttpJson(socket, 403, "Forbidden", R"({"error":"browser_origin_forbidden"})");
        return;
    }

    if (method == "GET" && path == "/health") {
        const QJsonObject ok{{QStringLiteral("ok"), true}, {QStringLiteral("service"), m_identity.mcpServerName}};
        sendHttpJson(socket, 200, "OK", QJsonDocument(ok).toJson(QJsonDocument::Compact));
        return;
    }

    const QByteArray expectedAuth = QByteArray("Bearer ") + m_token.toUtf8();
    if (!omarchy::fs::constantTimeEquals(authHeader, expectedAuth)) {
        sendHttpJson(socket, 401, "Unauthorized", R"({"error":"unauthorized"})");
        return;
    }

    if (method != "POST" || (path != "/mcp" && path != "/api/mcp")) {
        sendHttpJson(socket, 404, "Not Found", R"({"error":"not_found"})");
        return;
    }

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        sendHttpJson(socket, 400, "Bad Request",
                     R"({"jsonrpc":"2.0","id":null,"error":{"code":-32700,"message":"parse_error"}})");
        return;
    }

    const QJsonObject req = doc.object();
    if (!req.contains(QStringLiteral("id"))) {
        sendHttpJson(socket, 202, "Accepted", "");
        return;
    }

    dispatchJsonRpc(socket, req);
}

void McpLoopbackServer::dispatchJsonRpc(QTcpSocket *socket, const QJsonObject &req) {
    const QJsonValue id = req.value(QStringLiteral("id"));
    const QString method = req.value(QStringLiteral("method")).toString();
    const QJsonObject params = req.value(QStringLiteral("params")).toObject();

    if (method == QStringLiteral("initialize")) {
        const QJsonObject resp{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), id},
            {QStringLiteral("result"),
             QJsonObject{
                 {QStringLiteral("protocolVersion"), QStringLiteral("2025-03-26")},
                 {QStringLiteral("capabilities"), QJsonObject{{QStringLiteral("tools"), QJsonObject{}}}},
                 {QStringLiteral("serverInfo"),
                  QJsonObject{
                      {QStringLiteral("name"), m_identity.mcpServerName},
                      {QStringLiteral("version"), m_identity.version},
                  }},
             }},
        };
        sendHttpJson(socket, 200, "OK", QJsonDocument(resp).toJson(QJsonDocument::Compact));
        return;
    }

    if (method == QStringLiteral("tools/list")) {
        const QJsonObject resp{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), id},
            {QStringLiteral("result"), QJsonObject{{QStringLiteral("tools"), m_tools}}},
        };
        sendHttpJson(socket, 200, "OK", QJsonDocument(resp).toJson(QJsonDocument::Compact));
        return;
    }

    if (method == QStringLiteral("tools/call")) {
        const QString toolName = params.value(QStringLiteral("name")).toString();
        const QJsonObject args = params.value(QStringLiteral("arguments")).toObject();
        QPointer<QTcpSocket> safeSock(socket);
        QPointer<McpLoopbackServer> self(this);

        auto respond = [self, safeSock, id](const QJsonObject &toolResult) {
            if (!self || !safeSock || safeSock->state() != QAbstractSocket::ConnectedState)
                return;
            const QString text = QString::fromUtf8(QJsonDocument(toolResult).toJson(QJsonDocument::Compact));
            const QJsonObject resp{
                {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                {QStringLiteral("id"), id},
                {QStringLiteral("result"),
                 QJsonObject{
                     {QStringLiteral("content"),
                      QJsonArray{QJsonObject{
                          {QStringLiteral("type"), QStringLiteral("text")},
                          {QStringLiteral("text"), text},
                      }}},
                     {QStringLiteral("isError"), !toolResult.value(QStringLiteral("ok")).toBool(true)},
                 }},
            };
            self->sendHttpJson(safeSock, 200, "OK", QJsonDocument(resp).toJson(QJsonDocument::Compact));
        };

        if (m_handler) {
            m_handler(toolName, args, std::move(respond));
        } else {
            respond({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no_tool_handler")}});
        }
        return;
    }

    const QJsonObject resp{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("error"),
         QJsonObject{
             {QStringLiteral("code"), -32601},
             {QStringLiteral("message"), QStringLiteral("method_not_found: ") + method},
         }},
    };
    sendHttpJson(socket, 200, "OK", QJsonDocument(resp).toJson(QJsonDocument::Compact));
}

void McpLoopbackServer::sendHttpJson(QTcpSocket *socket, int statusCode, const QByteArray &statusText,
                                     const QByteArray &body) {
    QByteArray resp;
    resp += "HTTP/1.1 " + QByteArray::number(statusCode) + " " + statusText + "\r\n";
    resp += "Content-Type: application/json; charset=utf-8\r\n";
    resp += "Cache-Control: no-store\r\n";
    resp += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    resp += "Connection: close\r\n\r\n";
    resp += body;
    socket->write(resp);
    socket->flush();
    socket->disconnectFromHost();
}

int McpLoopbackServer::runStdioBridge(const AppIdentity &identity) {
    QStringList probeIds{identity.appId};
    for (const QString &leg : identity.legacyAppIds) {
        if (!leg.isEmpty() && !probeIds.contains(leg))
            probeIds.append(leg);
    }

    auto resolveOrigin = [&identity, &probeIds](QString *matchedAppIdOut) -> QString {
        if (matchedAppIdOut)
            matchedAppIdOut->clear();
        const QString envUrl = identity.readEnvVar(identity.envLiveUrlVar);
        if (!envUrl.isEmpty() && isLoopbackUrl(QUrl(envUrl)))
            return envUrl;
        for (const QString &appId : probeIds) {
            QFile f(omarchy::fs::xdgStateDir(appId) + QStringLiteral("/runtime.json"));
            if (f.open(QIODevice::ReadOnly)) {
                const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
                const int port = obj.value(QStringLiteral("port")).toInt();
                if (port > 0 && port < 65536) {
                    if (matchedAppIdOut)
                        *matchedAppIdOut = appId;
                    return QStringLiteral("http://127.0.0.1:%1").arg(port);
                }
            }
        }
        return QString();
    };

    auto resolveToken = [&identity, &probeIds](const QString &preferredAppId) -> QString {
        const QString envTok = identity.readEnvVar(identity.envTokenVar);
        if (!envTok.isEmpty())
            return envTok;
        QStringList order;
        if (!preferredAppId.isEmpty())
            order.append(preferredAppId);
        for (const QString &appId : probeIds) {
            if (!order.contains(appId))
                order.append(appId);
        }
        for (const QString &appId : order) {
            QFile f(omarchy::fs::xdgDataDir(appId) + QStringLiteral("/agent-os-token"));
            if (f.open(QIODevice::ReadOnly)) {
                const QString tok = QString::fromUtf8(f.readAll()).trimmed();
                if (!tok.isEmpty())
                    return tok;
            }
        }
        return QString();
    };

    QNetworkAccessManager nam;
    std::string line;
    while (std::getline(std::cin, line)) {
        const QByteArray trimmed = QByteArray::fromStdString(line).trimmed();
        if (trimmed.isEmpty())
            continue;
        const QJsonDocument reqDoc = QJsonDocument::fromJson(trimmed);
        if (!reqDoc.isObject())
            continue;
        const QJsonObject reqObj = reqDoc.object();
        const bool isNotification = !reqObj.contains(QStringLiteral("id"));

        QString matchedAppId;
        const QString liveOrigin = resolveOrigin(&matchedAppId);
        const QString token = resolveToken(matchedAppId);
        if (liveOrigin.isEmpty()) {
            if (!isNotification) {
                const QJsonObject errObj{
                    {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                    {QStringLiteral("id"), reqObj.value(QStringLiteral("id"))},
                    {QStringLiteral("error"),
                     QJsonObject{
                         {QStringLiteral("code"), -32000},
                         {QStringLiteral("message"), identity.appId + QStringLiteral("_not_running")},
                     }},
                };
                std::cout << QJsonDocument(errObj).toJson(QJsonDocument::Compact).toStdString() << '\n' << std::flush;
            }
            continue;
        }

        QNetworkRequest req{QUrl(liveOrigin + QStringLiteral("/mcp"))};
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        if (!token.isEmpty())
            req.setRawHeader("Authorization", QByteArray("Bearer ") + token.toUtf8());
        req.setTransferTimeout(20000);

        QEventLoop loop;
        QNetworkReply *reply = nam.post(req, trimmed);
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray respBody = reply->readAll().trimmed();
        const QString netErr = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        reply->deleteLater();

        if (isNotification || status == 202)
            continue;

        if (!netErr.isEmpty() && respBody.isEmpty()) {
            const QJsonObject errObj{
                {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                {QStringLiteral("id"), reqObj.value(QStringLiteral("id"))},
                {QStringLiteral("error"),
                 QJsonObject{
                     {QStringLiteral("code"), -32000},
                     {QStringLiteral("message"), identity.appId + QStringLiteral("_unreachable: ") + netErr},
                 }},
            };
            std::cout << QJsonDocument(errObj).toJson(QJsonDocument::Compact).toStdString() << '\n' << std::flush;
        } else if (!respBody.isEmpty()) {
            std::cout << respBody.toStdString() << '\n' << std::flush;
        }
    }
    return 0;
}
