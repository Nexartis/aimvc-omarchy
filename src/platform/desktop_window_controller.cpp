#include "platform/desktop_window_controller.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QScreen>
#include <QTimer>
#include <QtMath>

namespace {

constexpr int kMinCompactW = 260;
constexpr int kMinCompactH = 146;
constexpr int kMinExpandedW = 680;
constexpr int kMinExpandedH = 560;
constexpr int kMonitorMargin = 12;

} // namespace

DesktopWindowController::DesktopWindowController(QObject *parent) : QObject(parent) {}

QString DesktopWindowController::hyprSocketPath() const {
    const QString sig = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE").trimmed();
    if (sig.isEmpty())
        return {};
    const QString runtimeDir = qEnvironmentVariable("XDG_RUNTIME_DIR").trimmed();
    if (runtimeDir.isEmpty())
        return {};
    const QString path = runtimeDir + QStringLiteral("/hypr/") + sig + QStringLiteral("/.socket.sock");
    return QFileInfo::exists(path) ? path : QString();
}

bool DesktopWindowController::hyprlandAvailable() const {
    return !hyprSocketPath().isEmpty();
}

QByteArray DesktopWindowController::queryHyprland(const QByteArray &command) const {
    const QString path = hyprSocketPath();
    if (path.isEmpty())
        return {};
    QLocalSocket sock;
    sock.connectToServer(path);
    if (!sock.waitForConnected(200))
        return {};
    sock.write(command);
    sock.flush();
    QByteArray out;
    while (sock.waitForReadyRead(300))
        out.append(sock.readAll());
    sock.close();
    return out;
}

DesktopWindowController::HyprClientInfo DesktopWindowController::querySelfClient() const {
    HyprClientInfo info;
    const QByteArray raw = queryHyprland(QByteArrayLiteral("j/clients"));
    if (raw.isEmpty())
        return info;
    const QJsonDocument doc = QJsonDocument::fromJson(raw);
    if (!doc.isArray())
        return info;

    const qint64 myPid = QCoreApplication::applicationPid();
    for (const QJsonValue &v : doc.array()) {
        const QJsonObject obj = v.toObject();
        if (obj.value(QStringLiteral("pid")).toInteger() != myPid)
            continue;
        const QJsonArray at = obj.value(QStringLiteral("at")).toArray();
        const QJsonArray sz = obj.value(QStringLiteral("size")).toArray();
        if (at.size() < 2 || sz.size() < 2)
            continue;
        info.valid = true;
        info.address = obj.value(QStringLiteral("address")).toString();
        info.desktopRect = QRect(at.at(0).toInt(), at.at(1).toInt(), sz.at(0).toInt(), sz.at(1).toInt());
        info.floating = obj.value(QStringLiteral("floating")).toBool();
        info.monitorId = obj.value(QStringLiteral("monitor")).toInt(0);
        return info;
    }
    return info;
}

QRect DesktopWindowController::queryMonitorWorkArea(int monitorId) const {
    const QByteArray raw = queryHyprland(QByteArrayLiteral("j/monitors"));
    if (!raw.isEmpty()) {
        const QJsonDocument doc = QJsonDocument::fromJson(raw);
        if (doc.isArray()) {
            const QJsonArray mons = doc.array();
            QJsonObject chosen;
            for (const QJsonValue &v : mons) {
                const QJsonObject m = v.toObject();
                if (m.value(QStringLiteral("id")).toInt(-1) == monitorId) {
                    chosen = m;
                    break;
                }
            }
            if (chosen.isEmpty() && !mons.isEmpty())
                chosen = mons.first().toObject();
            if (!chosen.isEmpty()) {
                const double scale = qMax(0.5, chosen.value(QStringLiteral("scale")).toDouble(1.0));
                const int mx = chosen.value(QStringLiteral("x")).toInt(0);
                const int my = chosen.value(QStringLiteral("y")).toInt(0);
                const int mw = qRound(chosen.value(QStringLiteral("width")).toDouble(1920.0) / scale);
                const int mh = qRound(chosen.value(QStringLiteral("height")).toDouble(1080.0) / scale);
                const QJsonArray res = chosen.value(QStringLiteral("reserved")).toArray();
                const int rL = res.size() > 0 ? res.at(0).toInt(0) : 0;
                const int rT = res.size() > 1 ? res.at(1).toInt(0) : 0;
                const int rR = res.size() > 2 ? res.at(2).toInt(0) : 0;
                const int rB = res.size() > 3 ? res.at(3).toInt(0) : 0;
                return QRect(mx + rL, my + rT, qMax(640, mw - rL - rR), qMax(480, mh - rT - rB));
            }
        }
    }
    return m_lastMonitorWorkArea;
}

QSize DesktopWindowController::computeContextualShellSize(const QSize &savedShell, const QSize &playerSize,
                                                          const QRect &monitorWorkArea) {
    const int maxW = qMax(kMinExpandedW, monitorWorkArea.width() - kMonitorMargin * 2);
    const int maxH = qMax(kMinExpandedH, monitorWorkArea.height() - kMonitorMargin * 2);

    // Base contextual size starts from the pre-collapse shell, expanding gracefully
    // if the operator resized the compact player larger while detached.
    const int desiredW = qMax(savedShell.width(), qMax(kMinExpandedW, qRound(playerSize.width() * 1.72)));
    const int desiredH = qMax(savedShell.height(), qMax(kMinExpandedH, playerSize.height() + 340));

    return QSize(qBound(kMinExpandedW, desiredW, maxW), qBound(kMinExpandedH, desiredH, maxH));
}

QRect DesktopWindowController::computeExpandedWindowRect(const QRect &playerDesktopRect,
                                                         const QSize &expandedShellSize,
                                                         const QPoint &localTvOffset,
                                                         const QRect &monitorWorkArea) {
    // Anchor the expanded outer shell so the floating player stays at its exact
    // desktop coordinates (playerDesktopRect.topLeft()).
    int x = playerDesktopRect.x() - localTvOffset.x();
    int y = playerDesktopRect.y() - localTvOffset.y();

    const int minX = monitorWorkArea.x() + kMonitorMargin;
    const int minY = monitorWorkArea.y() + kMonitorMargin;
    const int maxX = qMax(minX, monitorWorkArea.x() + monitorWorkArea.width() - expandedShellSize.width() - kMonitorMargin);
    const int maxY = qMax(minY, monitorWorkArea.y() + monitorWorkArea.height() - expandedShellSize.height() - kMonitorMargin);

    x = qBound(minX, x, maxX);
    y = qBound(minY, y, maxY);
    return QRect(x, y, expandedShellSize.width(), expandedShellSize.height());
}

QSize DesktopWindowController::contextualExpandedSize(qreal currentPlayerW, qreal currentPlayerH) const {
    QRect mon = m_lastMonitorWorkArea;
    const HyprClientInfo client = querySelfClient();
    if (client.valid)
        mon = queryMonitorWorkArea(client.monitorId);
    const QSize pSz(qMax(kMinCompactW, qRound(currentPlayerW)), qMax(kMinCompactH, qRound(currentPlayerH)));
    return computeContextualShellSize(m_savedShellSize, pSz, mon);
}

bool DesktopWindowController::collapseToPlayer(QWindow *window, qreal localTvX, qreal localTvY,
                                               qreal localTvW, qreal localTvH) {
    if (m_compactShell)
        return true;

    const int pw = qMax(kMinCompactW, qRound(localTvW));
    const int ph = qMax(kMinCompactH, qRound(localTvH));
    const int lx = qMax(0, qRound(localTvX));
    const int ly = qMax(0, qRound(localTvY));

    const HyprClientInfo client = querySelfClient();
    if (client.valid) {
        m_savedShellSize = client.desktopRect.size();
        m_savedLocalTvOffset = QPoint(lx, ly);
        m_lastMonitorWorkArea = queryMonitorWorkArea(client.monitorId);

        const int targetX = client.desktopRect.x() + lx;
        const int targetY = client.desktopRect.y() + ly;

        // Flip compactShell BEFORE dispatching resize so Qt lowers minimumWidth/Height first.
        m_compactShell = true;
        emit compactShellChanged();

        if (window) {
            window->setMinimumSize(QSize(kMinCompactW, kMinCompactH));
            window->resize(pw, ph);
        }

        const QString addr = client.address;
        const bool needsFloat = !client.floating;
        // Dispatch after one event-loop turn so Wayland xdg_toplevel.set_min_size is committed
        // before Hyprland executes the exact pixel resize + move!
        QTimer::singleShot(16, this, [this, addr, needsFloat, pw, ph, targetX, targetY] {
            QString batch = QStringLiteral("[[BATCH]]");
            if (needsFloat) {
                batch += QStringLiteral("dispatch hl.dsp.window.float({ action = \"toggle\", window = \"address:%1\" });")
                             .arg(addr);
            }
            batch += QStringLiteral(
                         "dispatch hl.dsp.window.resize({ x = %2, y = %3, relative = false, window = \"address:%1\" });"
                         "dispatch hl.dsp.window.move({ x = %4, y = %5, relative = false, window = \"address:%1\" })")
                         .arg(addr)
                         .arg(pw)
                         .arg(ph)
                         .arg(targetX)
                         .arg(targetY);
            queryHyprland(batch.toUtf8());
        });
        return true;
    }

    // Graceful non-Hyprland / offscreen fallback.
    if (window) {
        m_savedShellSize = window->size();
        m_savedLocalTvOffset = QPoint(lx, ly);
        if (QScreen *scr = window->screen())
            m_lastMonitorWorkArea = scr->availableGeometry();
        m_compactShell = true;
        emit compactShellChanged();
        window->setMinimumSize(QSize(kMinCompactW, kMinCompactH));
        window->setGeometry(window->x() + lx, window->y() + ly, pw, ph);
        return true;
    }

    m_compactShell = true;
    emit compactShellChanged();
    return true;
}

bool DesktopWindowController::expandFromPlayer(QWindow *window, qreal expectedLocalTvX, qreal expectedLocalTvY) {
    if (!m_compactShell)
        return true;

    const QPoint localOffset(qRound(expectedLocalTvX), qRound(expectedLocalTvY));
    const HyprClientInfo client = querySelfClient();
    if (client.valid) {
        const QRect mon = queryMonitorWorkArea(client.monitorId);
        m_lastMonitorWorkArea = mon;
        const QSize expSize = computeContextualShellSize(m_savedShellSize, client.desktopRect.size(), mon);
        const QRect targetRect = computeExpandedWindowRect(client.desktopRect, expSize, localOffset, mon);

        m_compactShell = false;
        emit compactShellChanged();

        if (window)
            window->resize(targetRect.size());

        const QString addr = client.address;
        const bool needsFloat = !client.floating;
        QTimer::singleShot(16, this, [this, addr, needsFloat, targetRect] {
            QString batch = QStringLiteral("[[BATCH]]");
            if (needsFloat) {
                batch += QStringLiteral("dispatch hl.dsp.window.float({ action = \"toggle\", window = \"address:%1\" });")
                             .arg(addr);
            }
            batch += QStringLiteral(
                         "dispatch hl.dsp.window.resize({ x = %2, y = %3, relative = false, window = \"address:%1\" });"
                         "dispatch hl.dsp.window.move({ x = %4, y = %5, relative = false, window = \"address:%1\" })")
                         .arg(addr)
                         .arg(targetRect.width())
                         .arg(targetRect.height())
                         .arg(targetRect.x())
                         .arg(targetRect.y());
            queryHyprland(batch.toUtf8());
        });
        return true;
    }

    // Graceful non-Hyprland / offscreen fallback.
    if (window) {
        const QRect mon = window->screen() ? window->screen()->availableGeometry() : m_lastMonitorWorkArea;
        const QSize expSize = computeContextualShellSize(m_savedShellSize, window->size(), mon);
        const QRect targetRect = computeExpandedWindowRect(window->geometry(), expSize, localOffset, mon);
        m_compactShell = false;
        emit compactShellChanged();
        window->setMinimumSize(QSize(440, 340));
        window->setGeometry(targetRect);
        return true;
    }

    m_compactShell = false;
    emit compactShellChanged();
    return true;
}
