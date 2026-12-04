#pragma once

#include <QObject>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>
#include <QWindow>

// Native desktop window geometry controller for smooth, desktop-anchored
// shell collapse ("Minimize UI" -> floating player at exact screen coordinates)
// and contextual re-expansion around wherever the operator dragged the player.
//
// On Hyprland 0.57+ (Omarchy), communicates directly over Hyprland's native
// `.socket.sock` IPC using atomic `[[BATCH]]` Lua dispatchers (`hl.dsp.window.*`)
// so the video player stays locked to the exact pixel on screen. Falls back
// cleanly to standard QWindow geometry on other compositors / offscreen tests.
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
    // (after any dragging/resizing by the operator), choosing a contextual shell
    // size that fits the active monitor while keeping the player anchored in place.
    // `expectedLocalTvX/Y` is where the player sits inside the expanded shell.
    Q_INVOKABLE bool expandFromPlayer(QWindow *window, qreal expectedLocalTvX, qreal expectedLocalTvY);

    // Compute the contextual expanded shell size for a given player size & monitor work area.
    Q_INVOKABLE QSize contextualExpandedSize(qreal currentPlayerW, qreal currentPlayerH) const;

    // Pure geometry helpers exposed for unit testing.
    static QSize computeContextualShellSize(const QSize &savedShell, const QSize &playerSize,
                                            const QRect &monitorWorkArea);
    static QRect computeExpandedWindowRect(const QRect &playerDesktopRect, const QSize &expandedShellSize,
                                           const QPoint &localTvOffset, const QRect &monitorWorkArea);

signals:
    void compactShellChanged();

private:
    struct HyprClientInfo {
        bool valid = false;
        QString address;
        QRect desktopRect;
        bool floating = false;
        int monitorId = 0;
    };

    QString hyprSocketPath() const;
    QByteArray queryHyprland(const QByteArray &command) const;
    HyprClientInfo querySelfClient() const;
    QRect queryMonitorWorkArea(int monitorId) const;

    bool m_compactShell = false;
    QSize m_savedShellSize{1180, 760};
    QPoint m_savedLocalTvOffset{40, 260};
    QRect m_lastMonitorWorkArea{0, 32, 1512, 950};
};
