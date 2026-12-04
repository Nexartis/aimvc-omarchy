#pragma once

#include <QColor>
#include <QImage>
#include <QQuickItem>
#include <QTimer>
#include <vector>

// GPU-textured procedural Studio Obsidian gradient swirl with Mandelbrot
// Seahorse-Valley micro-detail filaments. Pure C++17 + Qt6::Quick (zero extra
// shader-compiler build dependencies), aspect-invariant across vertical splits,
// quarter-tiles, desktop monitors, mobile portraits, and 4K TVs.
class FractalBackdrop : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QColor baseColor READ baseColor WRITE setBaseColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor accentColor READ accentColor WRITE setAccentColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor secondaryColor READ secondaryColor WRITE setSecondaryColor NOTIFY appearanceChanged)
    Q_PROPERTY(bool lightMode READ lightMode WRITE setLightMode NOTIFY appearanceChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(double intensity READ intensity WRITE setIntensity NOTIFY appearanceChanged)
    Q_PROPERTY(double centerX READ centerX WRITE setCenterX NOTIFY appearanceChanged)
    Q_PROPERTY(double centerY READ centerY WRITE setCenterY NOTIFY appearanceChanged)
    Q_PROPERTY(double zoomFactor READ zoomFactor WRITE setZoomFactor NOTIFY appearanceChanged)
    Q_PROPERTY(bool skyOverlayMode READ skyOverlayMode WRITE setSkyOverlayMode NOTIFY appearanceChanged)

public:
    explicit FractalBackdrop(QQuickItem *parent = nullptr);

    QColor baseColor() const { return m_baseColor; }
    QColor accentColor() const { return m_accentColor; }
    QColor secondaryColor() const { return m_secondaryColor; }
    bool lightMode() const { return m_lightMode; }
    bool running() const { return m_running; }
    double intensity() const { return m_intensity; }
    double centerX() const { return m_centerX; }
    double centerY() const { return m_centerY; }
    double zoomFactor() const { return m_zoomFactor; }
    bool skyOverlayMode() const { return m_skyOverlayMode; }

    void setBaseColor(const QColor &color);
    void setAccentColor(const QColor &color);
    void setSecondaryColor(const QColor &color);
    void setLightMode(bool light);
    void setRunning(bool on);
    void setIntensity(double val);
    void setCenterX(double val);
    void setCenterY(double val);
    void setZoomFactor(double val);
    void setSkyOverlayMode(bool on);

    // Pure helper exposed for unit tests (renders a frame at given dimensions).
    QImage renderPreviewImage(int width, int height, double phase = 0.0) const;

signals:
    void appearanceChanged();
    void runningChanged();

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;

private:
    void ensureFieldUpToDate(int targetW, int targetH);
    void rebuildFrameImage();
    void updateTimerState();

    QColor m_baseColor{QStringLiteral("#09090B")};
    QColor m_accentColor{QStringLiteral("#7C5FB8")};
    QColor m_secondaryColor{QStringLiteral("#06B6D4")};
    bool m_lightMode = false;
    bool m_running = true;
    double m_intensity = 1.0;
    double m_centerX = -0.743643887037151;
    double m_centerY = 0.131825904205330;
    double m_zoomFactor = 1.0;
    bool m_skyOverlayMode = false;
    double m_phase = 0.0;

    int m_fieldW = 0;
    int m_fieldH = 0;
    std::vector<float> m_nuField;     // Continuous Mandelbrot smooth escape value (-1 = interior)
    std::vector<float> m_swirlField;  // Domain-warped organic ribbon swirl field [0..1]
    std::vector<float> m_angleField;  // Swirl phase offset for flowing gradient drift
    std::vector<float> m_vignette;    // Subtle edge readability mask

    QImage m_frame;
    bool m_dirtyFrame = true;
    QTimer m_tickTimer;
};
