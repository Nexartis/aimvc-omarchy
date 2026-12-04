#include "agent/mcp_loopback.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QUrl>
#include <iostream>
#include <string>

namespace {

QString defaultStateDir() {
    const QString env = qEnvironmentVariable("XDG_STATE_HOME").trimmed();
    const QString base = env.isEmpty() ? (QDir::homePath() + QStringLiteral("/.local/state")) : env;
    return base + QStringLiteral("/omarchytv");
}

QString defaultDataDir() {
    const QString env = qEnvironmentVariable("XDG_DATA_HOME").trimmed();
    const QString base = env.isEmpty() ? (QDir::homePath() + QStringLiteral("/.local/share")) : env;
    return base + QStringLiteral("/omarchytv");
}

QString generateTokenHex() {
    QByteArray bytes(32, Qt::Uninitialized);
    for (int i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>(QRandomGenerator::system()->generate() & 0xff);
    return QString::fromLatin1(bytes.toHex());
}

} // namespace

McpLoopbackServer::McpLoopbackServer(const QString &stateDir, const QString &dataDir, QObject *parent)
    : QObject(parent),
      m_stateDir(stateDir.isEmpty() ? defaultStateDir() : stateDir),
      m_dataDir(dataDir.isEmpty() ? defaultDataDir() : dataDir) {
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

void McpLoopbackServer::setToolHandler(ToolHandler handler) {
    m_handler = std::move(handler);
}

QString McpLoopbackServer::origin() const {
    return m_server.isListening() ? QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort()) : QString();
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
    const QString envTok = qEnvironmentVariable("OMARCHYTV_AGENT_OS_TOKEN").trimmed();
    if (!envTok.isEmpty())
        return envTok;

    QDir().mkpath(m_dataDir);
    const QString path = m_dataDir + QStringLiteral("/agent-os-token");
    QFile in(path);
    if (in.open(QIODevice::ReadOnly)) {
        const QString existing = QString::fromUtf8(in.readAll()).trimmed();
        if (existing.size() >= 32)
            return existing;
    }

    const QString created = generateTokenHex();
    QSaveFile out(path);
    out.setDirectWriteFallback(false);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(created.toUtf8() + '\n');
        out.commit();
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    return created;
}

void McpLoopbackServer::writeRuntimeJson() const {
    QDir().mkpath(m_stateDir);
    const QString path = m_stateDir + QStringLiteral("/runtime.json");
    QJsonObject obj;
    obj.insert(QStringLiteral("port"), static_cast<int>(m_server.serverPort()));
    obj.insert(QStringLiteral("origin"), origin());
    obj.insert(QStringLiteral("pid"), static_cast<qint64>(QCoreApplication::applicationPid()));
    QSaveFile out(path);
    out.setDirectWriteFallback(false);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
        out.commit();
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
}

void McpLoopbackServer::removeRuntimeJson() const {
    QFile::remove(m_stateDir + QStringLiteral("/runtime.json"));
}

void McpLoopbackServer::handleConnection(QTcpSocket *socket) {
    auto *buf = new QByteArray();
    connect(socket, &QTcpSocket::readyRead, this, [this, socket, buf] {
        buf->append(socket->readAll());
        const qsizetype headerEnd = buf->indexOf("\r\n\r\n");
        if (headerEnd < 0)
            return;

        const QByteArray head = buf->left(headerEnd);
        int contentLength = 0;
        for (const QByteArray &line : head.split('\n')) {
            if (line.toLower().startsWith("content-length:")) {
                contentLength = line.mid(15).trimmed().toInt();
                break;
            }
        }
        if (contentLength > 2 * 1024 * 1024) {
            sendHttpJson(socket, 413, "Payload Too Large", R"({"error":"payload_too_large"})");
            socket->disconnectFromHost();
            return;
        }
        if (buf->size() < headerEnd + 4 + contentLength)
            return;

        processHttpRequest(socket, buf->left(headerEnd + 4 + contentLength));
        buf->clear();
    });
    connect(socket, &QTcpSocket::disconnected, socket, [socket, buf] {
        delete buf;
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
    for (int i = 1; i < headerLines.size(); ++i) {
        const QByteArray line = headerLines[i].trimmed();
        if (line.toLower().startsWith("authorization:"))
            authHeader = line.mid(14).trimmed();
    }

    if (method == "GET" && path == "/health") {
        sendHttpJson(socket, 200, "OK", R"({"ok":true,"service":"omarchytv-mcp"})");
        return;
    }

    const QByteArray expectedAuth = QByteArray("Bearer ") + m_token.toUtf8();
    if (authHeader != expectedAuth) {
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

    const QJsonObject resp = handleJsonRpc(req);
    sendHttpJson(socket, 200, "OK", QJsonDocument(resp).toJson(QJsonDocument::Compact));
}

QJsonObject McpLoopbackServer::handleJsonRpc(const QJsonObject &req) {
    const QJsonValue id = req.value(QStringLiteral("id"));
    const QString method = req.value(QStringLiteral("method")).toString();
    const QJsonObject params = req.value(QStringLiteral("params")).toObject();

    if (method == QStringLiteral("initialize")) {
        return QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), id},
            {QStringLiteral("result"),
             QJsonObject{
                 {QStringLiteral("protocolVersion"), QStringLiteral("2025-03-26")},
                 {QStringLiteral("capabilities"), QJsonObject{{QStringLiteral("tools"), QJsonObject{}}}},
                 {QStringLiteral("serverInfo"),
                  QJsonObject{
                      {QStringLiteral("name"), QStringLiteral("omarchytv")},
                      {QStringLiteral("version"), QStringLiteral("0.2.0")},
                  }},
             }},
        };
    }

    if (method == QStringLiteral("tools/list")) {
        return QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), id},
            {QStringLiteral("result"), QJsonObject{{QStringLiteral("tools"), m_tools}}},
        };
    }

    if (method == QStringLiteral("tools/call")) {
        const QString toolName = params.value(QStringLiteral("name")).toString();
        const QJsonObject args = params.value(QStringLiteral("arguments")).toObject();
        QJsonObject toolResult = m_handler ? m_handler(toolName, args)
                                           : QJsonObject{{QStringLiteral("ok"), false},
                                                         {QStringLiteral("error"), QStringLiteral("no_tool_handler")}};
        const QString text = QString::fromUtf8(QJsonDocument(toolResult).toJson(QJsonDocument::Compact));
        return QJsonObject{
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
    }

    return QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("error"),
         QJsonObject{
             {QStringLiteral("code"), -32601},
             {QStringLiteral("message"), QStringLiteral("method_not_found: ") + method},
         }},
    };
}

void McpLoopbackServer::sendHttpJson(QTcpSocket *socket, int statusCode, const QByteArray &statusText,
                                     const QByteArray &body) {
    QByteArray resp;
    resp += "HTTP/1.1 " + QByteArray::number(statusCode) + " " + statusText + "\r\n";
    resp += "Content-Type: application/json; charset=utf-8\r\n";
    resp += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    resp += "Connection: close\r\n\r\n";
    resp += body;
    socket->write(resp);
    socket->flush();
}

int McpLoopbackServer::runStdioBridge() {
    auto resolveOrigin = []() -> QString {
        const QString envUrl = qEnvironmentVariable("OMARCHYTV_LIVE_URL").trimmed();
        if (!envUrl.isEmpty())
            return envUrl;
        QFile f(defaultStateDir() + QStringLiteral("/runtime.json"));
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
            const int port = obj.value(QStringLiteral("port")).toInt();
            if (port > 0 && port < 65536)
                return QStringLiteral("http://127.0.0.1:%1").arg(port);
        }
        return QString();
    };

    auto resolveToken = []() -> QString {
        const QString envTok = qEnvironmentVariable("OMARCHYTV_AGENT_OS_TOKEN").trimmed();
        if (!envTok.isEmpty())
            return envTok;
        QFile f(defaultDataDir() + QStringLiteral("/agent-os-token"));
        if (f.open(QIODevice::ReadOnly))
            return QString::fromUtf8(f.readAll()).trimmed();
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

        const QString liveOrigin = resolveOrigin();
        const QString token = resolveToken();
        if (liveOrigin.isEmpty()) {
            if (!isNotification) {
                const QJsonObject errObj{
                    {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                    {QStringLiteral("id"), reqObj.value(QStringLiteral("id"))},
                    {QStringLiteral("error"),
                     QJsonObject{
                         {QStringLiteral("code"), -32000},
                         {QStringLiteral("message"), QStringLiteral("omarchytv_not_running")},
                     }},
                };
                std::cout << QJsonDocument(errObj).toJson(QJsonDocument::Compact).toStdString() << '\n' << std::flush;
            }
            continue;
        }

        QNetworkRequest req{QUrl(liveOrigin + QStringLiteral("/mcp"))};
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        if (!token.isEmpty())
            req.setRawHeader("Authorization", QByteArray("Bearer ") + token.toUtf8());
        req.setTransferTimeout(15000);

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
                     {QStringLiteral("message"), QStringLiteral("omarchytv_unreachable: ") + netErr},
                 }},
            };
            std::cout << QJsonDocument(errObj).toJson(QJsonDocument::Compact).toStdString() << '\n' << std::flush;
        } else if (!respBody.isEmpty()) {
            std::cout << respBody.toStdString() << '\n' << std::flush;
        }
    }
    return 0;
}
