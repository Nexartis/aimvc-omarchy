#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QThread>
#include <QVariantList>
#include <QVariantMap>
#include <memory>
#include <mutex>

#include "agent/acp_client.h"
#include "agent/cli_agent_client.h"
#include "agent/consent_store.h"
#include "agent/mcp_loopback.h"
#include "agent/omarchy_host_probe.h"
#include "connectors/content_connector.h"

class Backend;
class CastManager;
class SkinManager;

// Bezz — Native OmarchyTV AI Curator & Co-Drive Agent Controller.
// Supports "Follow Omarchy OS Default" (watching ~/.config/omarchy/defaults/agent
// live), explicit per-app harness override (agy, opencode, claude, codex, pi,
// local, or deterministic Local Curator), and live model selection.
class BezzController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap hostInfo READ hostInfo NOTIFY hostChanged)
    Q_PROPERTY(QVariantMap consent READ consent NOTIFY consentChanged)
    Q_PROPERTY(bool consentGranted READ consentGranted NOTIFY consentChanged)
    Q_PROPERTY(bool acpConnected READ acpConnected NOTIFY statusChanged)
    Q_PROPERTY(bool osAgentActive READ osAgentActive NOTIFY statusChanged)
    Q_PROPERTY(bool mcpRunning READ mcpRunning NOTIFY statusChanged)
    Q_PROPERTY(QString mcpOrigin READ mcpOrigin NOTIFY statusChanged)
    Q_PROPERTY(QString preferredHarness READ preferredHarness NOTIFY agentSelectionChanged)
    Q_PROPERTY(QString effectiveHarness READ effectiveHarness NOTIFY agentSelectionChanged)
    Q_PROPERTY(QString effectiveHarnessBadge READ effectiveHarnessBadge NOTIFY agentSelectionChanged)
    Q_PROPERTY(QVariantList availableHarnesses READ availableHarnesses NOTIFY hostChanged)
    Q_PROPERTY(QVariantList availableModels READ availableModels NOTIFY statusChanged)
    Q_PROPERTY(QString activeModelId READ activeModelId NOTIFY statusChanged)
    Q_PROPERTY(QString drivingMode READ drivingMode WRITE setDrivingMode NOTIFY modeChanged)
    Q_PROPERTY(bool wheelHeld READ wheelHeld NOTIFY modeChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY chatChanged)
    Q_PROPERTY(QString streamingText READ streamingText NOTIFY chatChanged)
    Q_PROPERTY(QString streamingRichText READ streamingRichText NOTIFY chatChanged)
    Q_PROPERTY(QString activeToolLabel READ activeToolLabel NOTIFY chatChanged)
    Q_PROPERTY(QVariantList chatEntries READ chatEntries NOTIFY chatChanged)
    Q_PROPERTY(bool youtubeEnabled READ youtubeEnabled WRITE setYoutubeEnabled NOTIFY connectorsChanged)
    Q_PROPERTY(bool peertubeEnabled READ peertubeEnabled WRITE setPeertubeEnabled NOTIFY connectorsChanged)
    Q_PROPERTY(bool archiveEnabled READ archiveEnabled WRITE setArchiveEnabled NOTIFY connectorsChanged)
    Q_PROPERTY(bool nasaEnabled READ nasaEnabled WRITE setNasaEnabled NOTIFY connectorsChanged)
    Q_PROPERTY(bool cccEnabled READ cccEnabled WRITE setCccEnabled NOTIFY connectorsChanged)
    Q_PROPERTY(bool iptvOrgEnabled READ iptvOrgEnabled WRITE setIptvOrgEnabled NOTIFY connectorsChanged)
    Q_PROPERTY(bool localMediaEnabled READ localMediaEnabled WRITE setLocalMediaEnabled NOTIFY connectorsChanged)

public:
    explicit BezzController(Backend *backend, const QString &stateDir = {}, const QString &dataDir = {},
                            bool mockHost = false, bool startServer = true, const QString &omarchyDefaultsDir = {},
                            QObject *parent = nullptr);
    ~BezzController() override;

    void setCastManager(CastManager *castManager);
    void setSkinManager(SkinManager *skinManager);

    QVariantMap hostInfo() const { return m_hostInfo.toVariantMap(); }
    QVariantMap consent() const { return m_consent.toVariantMap(); }
    bool consentGranted() const { return m_consent.isGranted(); }
    bool acpConnected() const { return m_acp.isConnected(); }
    bool osAgentActive() const;
    bool mcpRunning() const { return m_mcp.isListening(); }
    QString mcpOrigin() const { return m_mcp.origin(); }
    QString preferredHarness() const;
    QString effectiveHarness() const;
    QString effectiveHarnessBadge() const;
    QVariantList availableHarnesses() const;
    QVariantList availableModels() const;
    QString activeModelId() const;
    QString drivingMode() const { return m_drivingMode; }
    bool wheelHeld() const { return m_wheelHeld; }
    bool busy() const { return m_busy; }
    QString streamingText() const { return m_streamingText; }
    QString streamingRichText() const { return formatBezzRichText(m_streamingText); }
    QString activeToolLabel() const { return m_activeToolLabel; }
    QVariantList chatEntries() const { return m_chatEntries; }

    bool youtubeEnabled() const;
    bool peertubeEnabled() const;
    bool archiveEnabled() const;
    bool nasaEnabled() const;
    bool cccEnabled() const;
    bool iptvOrgEnabled() const;
    bool localMediaEnabled() const;
    void setYoutubeEnabled(bool on);
    void setPeertubeEnabled(bool on);
    void setArchiveEnabled(bool on);
    void setNasaEnabled(bool on);
    void setCccEnabled(bool on);
    void setIptvOrgEnabled(bool on);
    void setLocalMediaEnabled(bool on);

    void setDrivingMode(const QString &mode);

    Q_INVOKABLE void refreshHost();
    Q_INVOKABLE void ensureAgentReady();
    Q_INVOKABLE void setPreferredHarness(const QString &harnessId);
    Q_INVOKABLE void setPreferredModel(const QString &modelId);
    Q_INVOKABLE void grantOsAgent(const QString &defaultMode, bool scopeAcp, bool scopeMcp,
                                  bool scopeTelemetry, bool scopeSafeWrites,
                                  const QString &harnessChoice = {}, const QString &modelChoice = {});
    Q_INVOKABLE void setLocalOnly();
    Q_INVOKABLE void revokeOsAgent();
    Q_INVOKABLE void takeWheel();
    Q_INVOKABLE void resumeAgent();
    Q_INVOKABLE void clearChat();

    Q_INVOKABLE void sendMessage(const QString &text);
    Q_INVOKABLE void surpriseMe();
    Q_INVOKABLE void playCardItem(const QVariantMap &itemMap);
    Q_INVOKABLE QString saveSmartChannelFromCard(int chatSeq, const QString &title, const QString &query,
                                                 const QVariantList &items, bool tuneImmediately = true);
    Q_INVOKABLE void tuneChannelId(const QString &channelId);
    Q_INVOKABLE void removeSmartChannel(const QString &channelId);

    void invokeMcpToolAsync(const QString &toolName, const QJsonObject &args,
                            McpLoopbackServer::ToolResponder respond);
    QJsonObject invokeMcpTool(const QString &toolName, const QJsonObject &args);
    static QJsonArray mcpToolSpecs();

    static QString deriveSmartChannelTitle(const QString &prompt);
    static QString formatBezzRichText(const QString &raw);
    static QString formatTotalDuration(const QList<MediaItem> &items);

signals:
    void hostChanged();
    void consentChanged();
    void statusChanged();
    void agentSelectionChanged();
    void modeChanged();
    void chatChanged();
    void connectorsChanged();

private:
    void connectSelectedTransport();
    void appendChat(const QString &sender, const QString &text, const QVariantMap &card = {});
    QVariantMap buildSmartChannelCard(const SmartChannel &sc, const QString &sourceNote = {}) const;
    void runLocalCurator(const QString &prompt);
    void dispatchOsAgentTurn(const QString &prompt);
    QString buildSystemContext() const;
    bool allowSafeWrite() const;

    struct ProbeLifecycle {
        std::mutex mu;
        bool destroyed = false;
        BezzController *owner = nullptr;
    };

    AppIdentity m_identity;
    QPointer<Backend> m_backend;
    QPointer<CastManager> m_cast;
    QPointer<SkinManager> m_skin;
    QString m_dataDir;
    bool m_mockHost = false;
    bool m_startServer = true;
    int m_hostGen = 0;
    bool m_agentRequested = false;
    std::shared_ptr<ProbeLifecycle> m_probeLifecycle;
    QPointer<QThread> m_probeThread;
    OmarchyHostInfo m_hostInfo;
    OmarchyAgentWatcher m_osAgentWatcher;
    ConsentStore m_consentStore;
    AgentConsentRecord m_consent;
    McpLoopbackServer m_mcp;
    AcpClient m_acp;
    HeadlessCliClient m_cli;

    QString m_drivingMode = QStringLiteral("codrive");
    bool m_wheelHeld = false;
    bool m_agentActedRecently = false;
    bool m_busy = false;
    QString m_lastPrompt;
    QString m_streamingText;
    QString m_activeToolLabel;
    QVariantMap m_turnPendingCard;
    QVariantList m_chatEntries;
    int m_nextChatSeq = 1;
    int m_surpriseIndex = 0;
};
