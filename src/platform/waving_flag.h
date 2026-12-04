#pragma once

#include <QImage>
#include <QQuickItem>
#include <QTimer>
#include <QUrl>

// Real-time GPU-textured waving cloth flag renderer (`QSGSimpleTextureNode`).
// Pins the hoist edge (`u = 0`) strictly to the flagpole while propagating a
// gentle multi-harmonic zero-gravity lunar wave across the fabric with physical
// fold lighting and subpixel-antialiased edges. Zero shader-compiler build deps.
class WavingFlag : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY appearanceChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(double amplitude READ amplitude WRITE setAmplitude NOTIFY appearanceChanged)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY appearanceChanged)

public:
    explicit WavingFlag(QQuickItem *parent = nullptr);

    QUrl source() const { return m_source; }
    bool running() const { return m_running; }
    double amplitude() const { return m_amplitude; }
    double speed() const { return m_speed; }

    void setSource(const QUrl &url);
    void setRunning(bool on);
    void setAmplitude(double val);
    void setSpeed(double val);

    // Pure helper for unit tests.
    QImage renderPreviewImage(int width, int height, double phase = 0.0) const;

signals:
    void appearanceChanged();
    void runningChanged();

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;

private:
    void loadSourceImage();
    void rebuildFrame();
    void updateTimerState();

    QUrl m_source;
    bool m_running = true;
    double m_amplitude = 0.044;
    double m_speed = 0.90;
    double m_phase = 0.35;

    QImage m_sourceImg; // High-res cached rasterization of the flag SVG/PNG (560x340)
    QImage m_frame;     // Premultiplied RGBA output frame with transparent wave padding
    bool m_dirtyFrame = true;
    QTimer m_tickTimer;
};
