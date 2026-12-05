#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QWindow>
#include <functional>

// Native desktop window geometry controller for smooth, desktop-anchored
// shell collapse ("Minimize UI" -> floating player at exact screen coordinates)
// and contextual re-expansion around wherever the operator dragged the player.
//
// On Hyprland 0.57+ (Omarchy), communicates directly over Hyprland's native
// `.socket.sock` IPC using atomic `[[BATCH]]` Lua dispatchers (`hl.dsp.window.*`)
// while respecting Omarchy's workspace-modes.lua tiling/floating tags (`pip`,
// `omarchy-floating-workspace`, `omarchy-mode-floated`). Falls back cleanly to
// standard QWindow geometry on other compositors / offscreen tests.
class DesktopWindowController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool compactShell READ compactShell NOTIFY compactShellChanged)
    Q_PROPERTY(bool hyprlandAvailable READ hyprlandAvailable CONSTANT)

public:
    explicit DesktopWindowController(QObject *parent = nullptr);

    bool compactShell() const { return m_compactShell; }
    bool hyprlandAvailable() const;

    // Collapse the outer app shell down to JUST the floating player at its exact
    // desktop screen position (winX + localTvX, winY + localTvY, localTvW x localTvH).
    Q_INVOKABLE bool collapseToPlayer(QWindow *window, qreal localTvX, qreal localTvY,
                                      qreal localTvW, qreal localTvH);

    // Expand the app shell back around the player's CURRENT desktop coordinates
    // (after any dragging/resizing by the operator), restoring tiling when the
    // window was originally tiled on a tiled workspace, or re-anchoring floating
    // geometry when originally floating / on a floating workspace.
    Q_INVOKABLE bool expandFromPlayer(QWindow *window, qreal expectedLocalTvX, qreal expectedLocalTvY);

    // Cancel any queued post-collapse/expand Hyprland batch dispatch (e.g., before
    // transitioning directly into Fullscreen) and drop compact state cleanly.
    Q_INVOKABLE void cancelPendingDispatch();
    Q_INVOKABLE void exitCompactForFullscreen(QWindow *window);

    // Focus the live window via Hyprland IPC (for Wayland Raise / SingleInstance).
    Q_INVOKABLE bool focusWindow();

    // Compute the contextual expanded shell size for a given player size & monitor work area.
    Q_INVOKABLE QSize contextualExpandedSize(qreal currentPlayerW, qreal currentPlayerH) const;

    // Pure geometry & state-transition helpers exposed for unit testing.
    struct ExpandPlan {
        bool shouldFloat = false;
        bool shouldTile = false;
        bool claimOmarchyModeFloat = false;
        bool applyFloatingRect = false;
    };

    static QSize computeContextualShellSize(const QSize &savedShell, const QSize &playerSize,
                                            const QRect &monitorWorkArea);
    static QRect computeExpandedWindowRect(const QRect &playerDesktopRect, const QSize &expandedShellSize,
                                           const QPoint &localTvOffset, const QRect &monitorWorkArea);
    static QRect clampCompactPlayerRect(const QRect &desiredRect, const QRect &monitorWorkArea);
    static QRect computeMonitorWorkAreaFromJson(const QJsonObject &monitorObj);
    static ExpandPlan planExpandTransition(bool wasFloatingBeforeCollapse, bool currentlyFloating,
                                           bool onFloatingWorkspace);
    static bool isSafeHyprAddress(const QString &address);

signals:
    void compactShellChanged();

private:
    struct HyprClientInfo {
        bool valid = false;
        QString address;
        QRect desktopRect;
        bool floating = false;
        bool mapped = false;
        int monitorId = 0;
        QStringList tags;
    };

    QString hyprSocketPath() const;
    QByteArray queryHyprland(const QByteArray &command) const;
    HyprClientInfo querySelfClient() const;
    QRect queryMonitorWorkArea(int monitorId) const;
    void scheduleDispatch(std::function<void()> fn);

    bool m_compactShell = false;
    bool m_wasFloatingBeforeCollapse = false;
    bool m_hadOmarchyClaimBeforeCollapse = false;
    QSize m_savedShellSize{1180, 700};
    QPoint m_savedLocalTvOffset{40, 260};
    QRect m_lastMonitorWorkArea{0, 32, 1512, 950};
    QTimer m_dispatchTimer;
    std::function<void()> m_pendingDispatch;
    quint64 m_opGen = 0;
};
