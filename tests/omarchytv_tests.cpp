#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "agent/acp_client.h"
#include "agent/bezz_controller.h"
#include "agent/cli_agent_client.h"
#include "agent/consent_store.h"
#include "agent/mcp_loopback.h"
#include "agent/omarchy_host_probe.h"
#include "backend.h"
#include "connectors/content_connector.h"
#include "platform/fs_util.h"
#include "platform/idle_inhibitor.h"
#include "platform/mpris_service.h"
#include "platform/single_instance.h"
#include "platform/theme.h"
#include "platform/translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    QDirIterator it(folder, {"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo info(it.next());
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

QPair<int, QByteArray> postJsonSync(QNetworkAccessManager &nam, const QString &url, const QByteArray &body,
                                    const QString &bearerToken = {}) {
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (!bearerToken.isEmpty())
        req.setRawHeader("Authorization", QByteArray("Bearer ") + bearerToken.toUtf8());
    req.setTransferTimeout(5000);
    QEventLoop loop;
    QNetworkReply *reply = nam.post(req, body);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray resp = reply->readAll();
    reply->deleteLater();
    return {status, resp};
}

} // namespace

class OmarchyTVTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Basic"); }

    void originResolutionAndSessionParsing() {
        QCOMPARE(Backend::resolveOrigin(""), QString("https://www.musicvideochannel.ai"));
        QCOMPARE(Backend::resolveOrigin("http://evil.example"), QString("https://www.musicvideochannel.ai"));
        QCOMPARE(Backend::resolveOrigin("https://dev.musicvideochannel.ai/"), QString("https://dev.musicvideochannel.ai"));
        QCOMPARE(Backend::resolveOrigin("http://127.0.0.1:8787/"), QString("http://127.0.0.1:8787"));

        const QByteArray okJson = R"({"mode":"hls","channel":{"name":"The AI Music Video Channel"},"streamUrl":"https://dev.musicvideochannel.ai/api/hls/partner/omarchytv/playlist.m3u8?sid=a.b"})";
        const SessionResult ok = Backend::parseSessionResponse(okJson);
        QVERIFY(ok.ok);
        QCOMPARE(ok.mode, QString("hls"));
        QCOMPARE(ok.channelName, QString("The AI Music Video Channel"));

        const QByteArray badJson = R"({"mode":"hls","streamUrl":"http://insecure.example/live.m3u8"})";
        const SessionResult bad = Backend::parseSessionResponse(badJson);
        QVERIFY(!bad.ok);
    }

    void m3uParserAndChannelModelFiltering() {
        const QString m3u = "#EXTM3U\n"
                            "#EXTINF:-1 group-title=\"Music\" tvg-logo=\"https://cdn.example/1.png\",Channel One\n"
                            "https://stream.example/one.m3u8\n"
                            "#EXTINF:-1,Bad Link\n"
                            "javascript:alert(1)\n"
                            "#EXTINF:-1 tvg-name=\"Fallback Name\",\n"
                            "http://127.0.0.1:8790/test.mp4\n";
        const QList<ChannelEntry> parsed = Backend::parseM3u(m3u);
        QCOMPARE(parsed.size(), 2);
        QCOMPARE(parsed[0].title, QString("Channel One"));
        QCOMPARE(parsed[0].category, QString("Music"));
        QCOMPARE(parsed[0].logoUrl, QString("https://cdn.example/1.png"));
        QCOMPARE(parsed[1].title, QString("Fallback Name"));

        QTemporaryDir dir;
        Backend backend(dir.path());
        QVERIFY(backend.musicVideoChannelEnabled());
        QCOMPARE(backend.channels().size(), 3);
        QCOMPARE(backend.channelModel()->rowCount(), 3);
        QCOMPARE(backend.filteredChannels()->rowCount(), 3);

        backend.filteredChannels()->setCategoryFilter("live");
        QCOMPARE(backend.filteredChannels()->rowCount(), 1);
        backend.filteredChannels()->setCategoryFilter("all");
        backend.filteredChannels()->setSearchQuery("bunny");
        QCOMPARE(backend.filteredChannels()->rowCount(), 1);
        QCOMPARE(backend.filteredChannels()->sourceIndexForRow(0), 1);
        backend.filteredChannels()->setSearchQuery("");

        QVERIFY(!backend.isFavorite("mvc-live"));
        backend.toggleFavorite("mvc-live");
        QVERIFY(backend.isFavorite("mvc-live"));
        backend.filteredChannels()->setCategoryFilter("favorites");
        QCOMPARE(backend.filteredChannels()->rowCount(), 1);

        Backend reloaded(dir.path());
        QVERIFY(reloaded.isFavorite("mvc-live"));
    }

    void connectorParsersAndSmartChannels() {
        const QByteArray ytLines =
            R"({"id":"abc123","title":"Modular Synth Jam","channel":"SynthLab","duration":420,"webpage_url":"https://www.youtube.com/watch?v=abc123"})" "\n"
            R"({"id":"live99","title":"24/7 Chill Stream","uploader":"LoFi","live_status":"is_live"})" "\n";
        const QList<MediaItem> yt = ConnectorManager::parseYtDlpFlatJsonLines(ytLines);
        QCOMPARE(yt.size(), 2);
        QCOMPARE(yt[0].id, QString("yt-abc123"));
        QCOMPARE(yt[0].durationSec, 420);
        QVERIFY(!yt[0].live);
        QVERIFY(yt[1].live);
        QCOMPARE(yt[1].sourceUri, QString("https://www.youtube.com/watch?v=live99"));

        const QByteArray iaSearch = R"({"response":{"docs":[{"identifier":"night_of_the_living_dead","title":"Night of the Living Dead","creator":"George Romero","runtime":"1:36:00"}]}})";
        const QList<MediaItem> ia = ConnectorManager::parseArchiveSearchJson(iaSearch);
        QCOMPARE(ia.size(), 1);
        QCOMPARE(ia[0].id, QString("ia-night_of_the_living_dead"));
        QCOMPARE(ia[0].durationSec, 5760);

        const QByteArray iaMeta = R"({"files":[{"name":"movie_512kb.mp4","format":"512Kb MPEG4","size":"1000000"},{"name":"movie_720p.mp4","format":"h.264","size":"90000000"}]})";
        QCOMPARE(ConnectorManager::pickArchiveMp4FromMetadata("classic1", iaMeta),
                 QString("https://archive.org/download/classic1/movie_720p.mp4"));

        QTemporaryDir mediaDir;
        QVERIFY(write(mediaDir.filePath("Synth_Live_Set.mp4"), "fake"));
        const QList<MediaItem> local = ConnectorManager::scanLocalFolder(mediaDir.path(), "synth");
        QCOMPARE(local.size(), 1);
        QCOMPARE(local[0].connector, QString("local"));

        // Smart channel persistence, filtering, and track skip wrap-around.
        QTemporaryDir cfgDir;
        Backend backend(cfgDir.path());
        SmartChannel sc;
        sc.title = QStringLiteral("Late Night Synth");
        sc.query = QStringLiteral("synthwave");
        MediaItem m1;
        m1.id = "local-1";
        m1.connector = "local";
        m1.title = "Track One";
        m1.sourceUri = "file:///tmp/1.mp4";
        m1.playableUrl = "file:///tmp/1.mp4";
        MediaItem m2 = m1;
        m2.id = "local-2";
        m2.title = "Track Two";
        sc.items = {m1, m2};

        const QString scId = backend.saveSmartChannel(sc);
        QCOMPARE(backend.smartChannelCount(), 1);
        backend.filteredChannels()->setCategoryFilter("smart");
        QCOMPARE(backend.filteredChannels()->rowCount(), 1);
        backend.filteredChannels()->setCategoryFilter("all");

        QVERIFY(backend.tuneChannelById(scId));
        QVERIFY(backend.currentIsSmart());
        QCOMPARE(backend.currentSmartTrackTitle(), QString("Track One"));
        QCOMPARE(backend.currentSmartTrackPosition(), QString("1/2"));
        backend.handleMediaEnded();
        QCOMPARE(backend.currentSmartTrackTitle(), QString("Track Two"));
        QCOMPARE(backend.currentSmartTrackPosition(), QString("2/2"));

        Backend reloaded(cfgDir.path());
        QCOMPARE(reloaded.smartChannelCount(), 1);
        QVERIFY(reloaded.removeSmartChannel(scId));
        QCOMPARE(reloaded.smartChannelCount(), 0);
    }

    void bezzConsentAcpSecurityAndMcpLoopback() {
        // ACP permission gate strictly inspects structured tool names — even adversarial
        // shell/file calls whose arguments mention `omarchytv` or `bezz_` MUST be rejected!
        QVERIFY(AcpClient::isPermittedToolCall(QJsonObject{{"name", "bezz_search_sources"}}));
        QVERIFY(AcpClient::isPermittedToolCall(QJsonObject{{"name", "mcp__omarchytv__bezz_get_state"}}));
        QVERIFY(AcpClient::isPermittedToolCall(QJsonObject{
            {"name", "call_mcp_tool"},
            {"arguments", QJsonObject{{"ServerName", "omarchytv"}, {"ToolName", "bezz_get_state"}}},
        }));
        QVERIFY(AcpClient::isPermittedToolCall(QJsonObject{{"name", "read_file"}, {"path", "/mcp/omarchytv/bezz_get_state.json"}}));
        QVERIFY(!AcpClient::isPermittedToolCall(QJsonObject{{"name", "read_file"}, {"path", "/mcp/omarchytv/../../etc/passwd"}}));
        QVERIFY(!AcpClient::isPermittedToolCall(QJsonObject{{"name", "run_command"}, {"command", "echo omarchytv bezz_ && rm -rf /"}}));
        QVERIFY(!AcpClient::isPermittedToolCall(QJsonObject{{"name", "bash"}, {"command", "omarchytv"}}));
        QVERIFY(!AcpClient::isPermittedToolCall(QJsonObject{{"name", "write_file"}, {"path", "/tmp/omarchytv-evil"}}));
        QVERIFY(!AcpClient::isPermittedToolCall(QJsonObject{
            {"name", "call_mcp_tool"},
            {"arguments", QJsonObject{{"ServerName", "other-server"}, {"ToolName", "bezz_get_state"}}},
        }));

        // Constant-time comparison & loopback Host validation (anti DNS-rebinding).
        QVERIFY(omarchy::fs::constantTimeEquals("secret123", "secret123"));
        QVERIFY(!omarchy::fs::constantTimeEquals("secret123", "secret124"));
        QVERIFY(!omarchy::fs::constantTimeEquals("short", "longer"));
        QVERIFY(McpLoopbackServer::isLoopbackHostHeader("127.0.0.1:41257", 41257));
        QVERIFY(McpLoopbackServer::isLoopbackHostHeader("localhost:41257", 41257));
        QVERIFY(!McpLoopbackServer::isLoopbackHostHeader("evil.example:41257", 41257));
        QVERIFY(!McpLoopbackServer::isLoopbackHostHeader("", 41257));

        // ConsentStore 0600 grant -> local_only -> revoke lifecycle.
        QTemporaryDir dir;
        ConsentStore store(dir.path());
        QCOMPARE(store.read().decision, QString("pending"));
        const auto granted = store.grant("codrive", true, true, true, true, "agy", true);
        QVERIFY(granted.isGranted());
        QVERIFY(store.read().scopeOsAgentAcp);
        QCOMPARE(store.setLocalOnly().decision, QString("local_only"));
        QCOMPARE(store.revoke().decision, QString("revoked"));

        // Host probe mock mode & smart channel title derivation.
        const auto host = OmarchyHostProbe::probe(AppIdentity{}, true);
        QVERIFY(host.isOmarchy);
        QCOMPARE(host.defaultAgent, QString("agy"));
        QCOMPARE(BezzController::deriveSmartChannelTitle("Build me a synthwave visual channel"),
                 QString("Synthwave Visual"));

        // Live OS default agent watcher (~/.config/omarchy/defaults/agent).
        QTemporaryDir defaultsDir;
        QVERIFY(write(defaultsDir.filePath("agent"), "agy\n"));
        OmarchyAgentWatcher watcher(defaultsDir.path());
        QCOMPARE(watcher.defaultAgent(), QString("agy"));
        QVERIFY(write(defaultsDir.filePath("agent"), "claude\n"));
        QTRY_COMPARE(watcher.defaultAgent(), QString("claude"));

        // Headless CLI transport command-builder for non-ACP harnesses (with `--` safety).
        const auto claudeSpec = HeadlessCliClient::buildCommandSpec("claude", "sonnet", "/tmp/m.json", "sys", "--weird");
        QVERIFY(claudeSpec.valid);
        QCOMPARE(claudeSpec.program, QString("claude"));
        QVERIFY(claudeSpec.args.contains("--mcp-config"));
        QCOMPARE(claudeSpec.args.at(claudeSpec.args.size() - 2), QString("--"));
        QCOMPARE(claudeSpec.args.last(), QString("--weird"));

        const auto piSpec = HeadlessCliClient::buildCommandSpec("pi", "", "", "sys", "hello");
        QVERIFY(piSpec.valid);
        QCOMPARE(piSpec.program, QString("pi"));
        QVERIFY(piSpec.args.contains("-p"));

        const auto codexSpec = HeadlessCliClient::buildCommandSpec("codex", "o4", "", "sys", "hello");
        QVERIFY(codexSpec.valid);
        QCOMPARE(codexSpec.program, QString("codex"));
        QVERIFY(codexSpec.args.contains("exec"));

        // Real async loopback MCP HTTP JSON-RPC server + Bearer auth + CSRF Origin check + Bezz gates.
        QTemporaryDir cfgDir, stateDir, dataDir;
        Backend backend(cfgDir.path());
        BezzController bezz(&backend, stateDir.path(), dataDir.path(), true, true, defaultsDir.path());
        QVERIFY(bezz.mcpRunning());
        QVERIFY(!bezz.mcpOrigin().isEmpty());

        // Multi-harness & model selection persistence.
        QCOMPARE(bezz.preferredHarness(), QString("auto"));
        QVERIFY(bezz.availableHarnesses().size() >= 3);
        bezz.grantOsAgent("codrive", true, false, true, true, "agy", "gemini-pro");
        QVERIFY(bezz.acpConnected());
        QCOMPARE(bezz.effectiveHarness(), QString("agy"));
        QCOMPARE(bezz.activeModelId(), QString("gemini-pro"));
        QVERIFY(bezz.availableModels().size() >= 2);
        bezz.setPreferredModel("gemini-flash");
        QCOMPARE(bezz.activeModelId(), QString("gemini-flash"));
        bezz.setPreferredHarness("pi");
        QCOMPARE(bezz.effectiveHarness(), QString("pi"));
        QVERIFY(bezz.osAgentActive());
        bezz.setPreferredHarness("curator");
        QCOMPARE(bezz.effectiveHarness(), QString("curator"));
        QVERIFY(!bezz.osAgentActive());
        bezz.setPreferredHarness("auto");

        // Connector toggle persistence across restarts.
        QVERIFY(bezz.youtubeEnabled());
        bezz.setYoutubeEnabled(false);
        bezz.setLocalMediaEnabled(true);
        {
            Backend reloadedCfg(cfgDir.path());
            QVERIFY(!reloadedCfg.connectors()->youtubeEnabled());
            QVERIFY(reloadedCfg.connectors()->localMediaEnabled());
        }
        bezz.setYoutubeEnabled(true);
        bezz.setLocalMediaEnabled(false);

        QFile tokFile(dataDir.filePath("agent-os-token"));
        QVERIFY(tokFile.open(QIODevice::ReadOnly));
        const QString token = QString::fromUtf8(tokFile.readAll()).trimmed();
        QVERIFY(token.size() >= 32);

        QNetworkAccessManager nam;
        const QString mcpUrl = bezz.mcpOrigin() + "/mcp";

        // 1. Unauthorized call rejected with 401.
        const auto unauth = postJsonSync(nam, mcpUrl, R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
        QCOMPARE(unauth.first, 401);

        // 1b. Browser cross-origin request rejected with 403 even with valid Bearer token!
        {
            QNetworkRequest crossReq{QUrl(mcpUrl)};
            crossReq.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
            crossReq.setRawHeader("Authorization", QByteArray("Bearer ") + token.toUtf8());
            crossReq.setRawHeader("Origin", "https://evil.example");
            QEventLoop loop;
            QNetworkReply *reply = nam.post(crossReq, R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
            connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
            loop.exec();
            QCOMPARE(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 403);
            reply->deleteLater();
        }

        // 2. Authorized initialize & tools/list succeed.
        const auto initResp = postJsonSync(nam, mcpUrl, R"({"jsonrpc":"2.0","id":1,"method":"initialize"})", token);
        QCOMPARE(initResp.first, 200);
        const QJsonObject initJson = QJsonDocument::fromJson(initResp.second).object();
        QCOMPARE(initJson.value("result").toObject().value("serverInfo").toObject().value("name").toString(),
                 QString("omarchytv"));

        const auto listResp = postJsonSync(nam, mcpUrl, R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})", token);
        QCOMPARE(listResp.first, 200);
        const QJsonArray tools = QJsonDocument::fromJson(listResp.second).object().value("result").toObject().value("tools").toArray();
        QVERIFY(tools.size() >= 7);

        // 3. Authority gate: Observe refuses writes; Co-Drive allows smart channel creation.
        bezz.setDrivingMode("observe");
        const QJsonObject refused = bezz.invokeMcpTool("bezz_create_smart_channel", QJsonObject{
            {"title", "Blocked Mix"},
            {"items", QJsonArray{QJsonObject{{"id", "x1"}, {"title", "Clip"}, {"connector", "local"}, {"sourceUri", "file:///tmp/x.mp4"}}}},
        });
        QVERIFY(!refused.value("ok").toBool());
        QCOMPARE(backend.smartChannelCount(), 0);

        bezz.setDrivingMode("codrive");
        const QJsonObject created = bezz.invokeMcpTool("bezz_create_smart_channel", QJsonObject{
            {"title", "CoDrive Mix"},
            {"items", QJsonArray{QJsonObject{{"id", "x1"}, {"title", "Clip"}, {"connector", "local"}, {"sourceUri", "file:///tmp/x.mp4"}, {"playableUrl", "file:///tmp/x.mp4"}}}},
        });
        QVERIFY(created.value("ok").toBool());
        const QString createdId = created.value("channelId").toString();
        QCOMPARE(backend.smartChannelCount(), 1);

        // 4. Take the Wheel: operator manual tune pauses Bezz authority until resume.
        backend.tuneChannel(0, false);
        QVERIFY(bezz.wheelHeld());
        QVERIFY(!bezz.invokeMcpTool("bezz_tune_channel", QJsonObject{{"channelId", createdId}}).value("ok").toBool());
        bezz.resumeAgent();
        QVERIFY(!bezz.wheelHeld());

        // 5. Destructive delete requires confirmation in Co-Drive.
        QVERIFY(!bezz.invokeMcpTool("bezz_remove_channel", QJsonObject{{"channelId", createdId}}).value("ok").toBool());
        QVERIFY(bezz.invokeMcpTool("bezz_remove_channel", QJsonObject{{"channelId", createdId}, {"confirmed", true}}).value("ok").toBool());
        QCOMPARE(backend.smartChannelCount(), 0);
    }

    void platformSingleInstanceAndServices() {
        QTemporaryDir dir;
        const QString sockName = dir.filePath("ipc.sock");
        SingleInstance server(sockName);
        QVERIFY(server.listen());
        QSignalSpy spy(&server, &SingleInstance::commandReceived);

        SingleInstance client(sockName);
        QVERIFY(client.tryNotifyExisting("tune:mvc"));
        QTRY_COMPARE(spy.count(), 1);
        QCOMPARE(spy.first().first().toString(), QString("tune:mvc"));

        MprisService mpris;
        mpris.setPlaybackState("Playing", "mvc-live", "The AI Music Video Channel", "Live", true);
        QCOMPARE(mpris.playbackStatus(), QString("Playing"));
        QCOMPARE(mpris.metadata().value("xesam:title").toString(), QString("The AI Music Video Channel"));

        IdleInhibitor inhibitor;
        inhibitor.setActive(true);
        QVERIFY(inhibitor.isActive());
        inhibitor.setActive(false);
        QVERIFY(!inhibitor.isActive());
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
        QVERIFY(theme.surface1().isValid());
        QVERIFY(theme.surface2().isValid());
        QVERIFY(theme.glassFill().alphaF() > 0.5 && theme.glassFill().alphaF() < 1.0);
        QVERIFY(theme.canvas() != theme.surface2());
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
        QVERIFY(theme.glassFill().alphaF() > 0.7);
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        QTemporaryDir dir, cfgDir, stateDir, dataDir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(cfgDir.path());
        BezzController bezz(&backend, stateDir.path(), dataDir.path(), true, false);

        QQmlApplicationEngine engine;
        engine.addImportPath(QStringLiteral("qrc:/"));
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("bezz", &bezz);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *heroWatch = item(window->contentItem(), "heroWatchButton");
        QVERIFY(heroWatch);
        QCOMPARE(heroWatch->property("resolvedTextColor").value<QColor>(), theme.accentForeground());

        // Toggle Channel Guide (G).
        QVERIFY(!window->property("drawerOpen").toBool());
        QTest::keyClick(window, Qt::Key_G);
        QTRY_VERIFY(window->property("drawerOpen").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!window->property("drawerOpen").toBool());

        // Toggle Bezz Co-Drive Rail (J) and test local "What's live?" card generation!
        QVERIFY(!window->property("bezzOpen").toBool());
        QTest::keyClick(window, Qt::Key_J);
        QTRY_VERIFY(window->property("bezzOpen").toBool());
        bezz.sendMessage("What's live right now?");
        QVERIFY(bezz.chatEntries().size() >= 3);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!window->property("bezzOpen").toBool());

        // Toggle Stats for Nerds (I).
        QTest::keyClick(window, Qt::Key_I);
        QTRY_VERIFY(window->property("statsOpen").toBool());
        QTest::keyClick(window, Qt::Key_I);
        QTRY_VERIFY(!window->property("statsOpen").toBool());

        // Command palette (Ctrl+K), Settings (S), Shortcuts (?).
        auto *palette = window->findChild<QObject *>("commandPalette");
        QVERIFY(palette);
        QTest::keyClick(window, Qt::Key_K, Qt::ControlModifier);
        QTRY_VERIFY(palette->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!palette->property("visible").toBool());

        auto *settings = window->findChild<QObject *>("settingsDialog");
        QVERIFY(settings);
        QTest::keyClick(window, Qt::Key_S);
        QTRY_VERIFY(settings->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!settings->property("visible").toBool());

        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(OmarchyTVTests)
#include "omarchytv_tests.moc"
