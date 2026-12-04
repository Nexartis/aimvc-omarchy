#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include "agent/acp_client.h"
#include "agent/consent_store.h"
#include "agent/mcp_loopback.h"
#include "agent/omarchy_host_probe.h"
#include "connectors/content_connector.h"

class Backend;

// Bezz — Native OmarchyTV AI Curator & Co-Drive Agent Controller.
// Unifies Omarchy Agent OS (ACP + Loopback MCP + Scoped Consent + Co-Drive)
// with open/configurable content connectors (YouTube, Internet Archive, IPTV,
// Local Media) and a Smart Playlist / Virtual Linear Channel builder.
class BezzController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap hostInfo READ hostInfo NOTIFY hostChanged)
    Q_PROPERTY(QVariantMap consent READ consent NOTIFY consentChanged)
    Q_PROPERTY(bool consentGranted READ consentGranted NOTIFY consentChanged)
    Q_PROPERTY(bool acpConnected READ acpConnected NOTIFY statusChanged)
    Q_PROPERTY(bool mcpRunning READ mcpRunning NOTIFY statusChanged)
    Q_PROPERTY(QString mcpOrigin READ mcpOrigin NOTIFY statusChanged)
    Q_PROPERTY(QString drivingMode READ drivingMode WRITE setDrivingMode NOTIFY modeChanged)
    Q_PROPERTY(bool wheelHeld READ wheelHeld NOTIFY modeChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY chatChanged)
    Q_PROPERTY(QString streamingText READ streamingText NOTIFY chatChanged)
    Q_PROPERTY(QString activeToolLabel READ activeToolLabel NOTIFY chatChanged)
    Q_PROPERTY(QVariantList chatEntries READ chatEntries NOTIFY chatChanged)
    Q_PROPERTY(bool youtubeEnabled READ youtubeEnabled WRITE setYoutubeEnabled NOTIFY connectorsChanged)
    Q_PROPERTY(bool archiveEnabled READ archiveEnabled WRITE setArchiveEnabled NOTIFY connectorsChanged)
    Q_PROPERTY(bool localMediaEnabled READ localMediaEnabled WRITE setLocalMediaEnabled NOTIFY connectorsChanged)

public:
    explicit BezzController(Backend *backend, const QString &stateDir = {}, const QString &dataDir = {},
                            bool mockHost = false, bool startServer = true, QObject *parent = nullptr);

    QVariantMap hostInfo() const { return m_hostInfo.toVariantMap(); }
    QVariantMap consent() const { return m_consent.toVariantMap(); }
    bool consentGranted() const { return m_consent.isGranted(); }
    bool acpConnected() const { return m_acp.isConnected(); }
    bool mcpRunning() const { return m_mcp.isListening(); }
    QString mcpOrigin() const { return m_mcp.origin(); }
    QString drivingMode() const { return m_drivingMode; }
    bool wheelHeld() const { return m_wheelHeld; }
    bool busy() const { return m_busy; }
    QString streamingText() const { return m_streamingText; }
    QString activeToolLabel() const { return m_activeToolLabel; }
    QVariantList chatEntries() const { return m_chatEntries; }

    bool youtubeEnabled() const;
    bool archiveEnabled() const;
    bool localMediaEnabled() const;
    void setYoutubeEnabled(bool on);
    void setArchiveEnabled(bool on);
    void setLocalMediaEnabled(bool on);

    void setDrivingMode(const QString &mode);

    Q_INVOKABLE void refreshHost();
    Q_INVOKABLE void grantOsAgent(const QString &defaultMode, bool scopeAcp, bool scopeMcp,
                                  bool scopeTelemetry, bool scopeSafeWrites);
    Q_INVOKABLE void setLocalOnly();
    Q_INVOKABLE void revokeOsAgent();
    Q_INVOKABLE void takeWheel();
    Q_INVOKABLE void resumeAgent();
    Q_INVOKABLE void clearChat();

    Q_INVOKABLE void sendMessage(const QString &text);
    Q_INVOKABLE void playCardItem(const QVariantMap &itemMap);
    Q_INVOKABLE void saveSmartChannelFromCard(int chatSeq, const QString &title, const QString &query,
                                              const QVariantList &items, bool tuneImmediately = true);
    Q_INVOKABLE void tuneChannelId(const QString &channelId);
    Q_INVOKABLE void removeSmartChannel(const QString &channelId);

    // Direct MCP tool dispatchers (async for live server without nested event loops,
    // plus sync convenience wrapper for non-search unit tests).
    void invokeMcpToolAsync(const QString &toolName, const QJsonObject &args,
                            McpLoopbackServer::ToolResponder respond);
    QJsonObject invokeMcpTool(const QString &toolName, const QJsonObject &args);
    static QJsonArray mcpToolSpecs();

    // Pure intent helper exposed for tests.
    static QString deriveSmartChannelTitle(const QString &prompt);

signals:
    void hostChanged();
    void consentChanged();
    void statusChanged();
    void modeChanged();
    void chatChanged();
    void connectorsChanged();

private:
    void appendChat(const QString &sender, const QString &text, const QVariantMap &card = {});
    void runLocalCurator(const QString &prompt);
    void dispatchAcpTurn(const QString &prompt);
    QString buildSystemContext() const;
    bool allowSafeWrite() const;

    Backend *m_backend = nullptr;
    QString m_dataDir;
    bool m_mockHost = false;
    OmarchyHostInfo m_hostInfo;
    ConsentStore m_consentStore;
    AgentConsentRecord m_consent;
    McpLoopbackServer m_mcp;
    AcpClient m_acp;

    QString m_drivingMode = QStringLiteral("codrive");
    bool m_wheelHeld = false;
    bool m_agentActedRecently = false;
    bool m_busy = false;
    QString m_streamingText;
    QString m_activeToolLabel;
    QVariantList m_chatEntries;
    int m_nextChatSeq = 1;
};
