#include "platform/waving_flag.h"

#include <QFileInfo>
#include <QImageReader>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace {

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

QImage loadFlagRaster(const QUrl &url) {
    if (!url.isValid() || url.isEmpty())
        return {};

    QString path;
    if (url.isLocalFile()) {
        path = url.toLocalFile();
    } else if (url.scheme() == QStringLiteral("qrc")) {
        path = QLatin1Char(':') + url.path();
    } else {
        path = url.toString();
    }

    if (path.isEmpty() || !QFileInfo::exists(path))
        return {};

    QImageReader reader(path);
    reader.setScaledSize(QSize(560, 340));
    QImage img = reader.read();
    if (img.isNull())
        return {};
    if (img.format() != QImage::Format_ARGB32_Premultiplied)
        img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    return img;
}

// Bilinear sample from premultiplied ARGB32 source image.
inline void sampleBilinear(const QImage &src, float sx, float sy,
                           float &outR, float &outG, float &outB, float &outA) {
    const int sw = src.width();
    const int sh = src.height();
    const float cx = clampf(sx, 0.0f, static_cast<float>(sw - 1));
    const float cy = clampf(sy, 0.0f, static_cast<float>(sh - 1));
    const int x0 = static_cast<int>(cx);
    const int y0 = static_cast<int>(cy);
    const int x1 = std::min(sw - 1, x0 + 1);
    const int y1 = std::min(sh - 1, y0 + 1);
    const float fx = cx - static_cast<float>(x0);
    const float fy = cy - static_cast<float>(y0);

    const auto *row0 = reinterpret_cast<const QRgb *>(src.constScanLine(y0));
    const auto *row1 = reinterpret_cast<const QRgb *>(src.constScanLine(y1));

    const QRgb c00 = row0[x0];
    const QRgb c10 = row0[x1];
    const QRgb c01 = row1[x0];
    const QRgb c11 = row1[x1];

    const float w00 = (1.0f - fx) * (1.0f - fy);
    const float w10 = fx * (1.0f - fy);
    const float w01 = (1.0f - fx) * fy;
    const float w11 = fx * fy;

    outR = (qRed(c00) * w00 + qRed(c10) * w10 + qRed(c01) * w01 + qRed(c11) * w11) * (1.0f / 255.0f);
    outG = (qGreen(c00) * w00 + qGreen(c10) * w10 + qGreen(c01) * w01 + qGreen(c11) * w11) * (1.0f / 255.0f);
    outB = (qBlue(c00) * w00 + qBlue(c10) * w10 + qBlue(c01) * w01 + qBlue(c11) * w11) * (1.0f / 255.0f);
    outA = (qAlpha(c00) * w00 + qAlpha(c10) * w10 + qAlpha(c01) * w01 + qAlpha(c11) * w11) * (1.0f / 255.0f);
}

void renderWavingFrame(QImage &out, int w, int h, const QImage &src, double phase, double amplitude) {
    if (out.width() != w || out.height() != h || out.format() != QImage::Format_ARGB32_Premultiplied)
        out = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);

    if (src.isNull() || w < 8 || h < 8)
        return;

    const int sw = src.width();
    const int sh = src.height();
    const float ph = static_cast<float>(phase);
    const float amp = clampf(static_cast<float>(amplitude), 0.0f, 0.14f);

    // Reserve gentle vertical & right-edge padding inside the texture so crests/troughs never clip!
    const float padTop = 0.10f;
    const float padBot = 0.10f;
    const float padRight = 0.045f;
    const float activeW = 1.0f - padRight;
    const float activeH = 1.0f - padTop - padBot;
    const float invW = 1.0f / static_cast<float>(w - 1);
    const float invH = 1.0f / static_cast<float>(h - 1);

    for (int y = 0; y < h; ++y) {
        auto *scan = reinterpret_cast<QRgb *>(out.scanLine(y));
        const float yn = static_cast<float>(y) * invH;

        for (int x = 0; x < w; ++x) {
            const float xn = static_cast<float>(x) * invW;
            const float uBase = xn / activeW;
            if (uBase > 1.04f)
                continue;

            const float uClamped = clampf(uBase, 0.0f, 1.0f);
            // Hoist-pinned envelope: 0 displacement at flagpole (u=0), full organic ripple at fly edge (u=1).
            const float env = std::pow(uClamped, 1.32f);

            // Multi-harmonic slow lunar wave + subtle diagonal wind bias.
            const float arg1 = uClamped * 6.4f - ph * 1.45f + yn * 1.05f;
            const float arg2 = uClamped * 12.2f - ph * 2.35f - yn * 0.75f;
            const float w1 = std::sin(arg1);
            const float w2 = std::sin(arg2);

            // Vertical cloth ripple + subtle gravity droop toward the fly tip.
            const float dy = env * amp * (0.72f * w1 + 0.28f * w2) + env * 0.022f;
            // Subtle perspective foreshortening along wave folds.
            const float dx = env * amp * 0.24f * (0.65f * std::cos(arg1) + 0.35f * std::cos(arg2));

            const float u = uBase + dx;
            const float v = (yn - padTop - dy) / activeH;

            // Smooth 1.5px subpixel anti-aliased clipping against the cloth rectangle [0..1]x[0..1].
            const float edgeU = std::min(u * static_cast<float>(w) * 0.85f,
                                         (1.0f - u) * static_cast<float>(w) * 0.85f);
            const float edgeV = std::min(v * static_cast<float>(h) * 0.85f,
                                         (1.0f - v) * static_cast<float>(h) * 0.85f);
            const float edgeMask = clampf(std::min(edgeU, edgeV), 0.0f, 1.0f);
            if (edgeMask <= 0.002f)
                continue;

            float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
            sampleBilinear(src, u * static_cast<float>(sw - 1), v * static_cast<float>(sh - 1), r, g, b, a);
            a *= edgeMask;
            if (a <= 0.002f)
                continue;

            // Physical fold slope derivative dz/du for realistic lunar cloth highlights & shadow troughs!
            const float slope = env * (0.72f * std::cos(arg1) + 0.42f * std::cos(arg2));
            const float shade = clampf(1.0f + slope * 0.30f, 0.68f, 1.38f);
            // Subtle cool lunar rim highlight on wave crests facing the upper-left key light.
            const float spec = std::max(0.0f, slope) * std::max(0.0f, slope) * 0.085f;
            // Gentle cylindrical shadow wrap right where the cloth sleeves onto the flagpole.
            const float hoistShade = 0.78f + 0.22f * clampf(u / 0.06f, 0.0f, 1.0f);

            const float finalR = clampf((r * shade * hoistShade + spec * 0.82f * a) * edgeMask, 0.0f, 1.0f);
            const float finalG = clampf((g * shade * hoistShade + spec * 0.90f * a) * edgeMask, 0.0f, 1.0f);
            const float finalB = clampf((b * shade * hoistShade + spec * 1.05f * a) * edgeMask, 0.0f, 1.0f);

            scan[x] = qRgba(static_cast<int>(finalR * 255.0f + 0.5f),
                            static_cast<int>(finalG * 255.0f + 0.5f),
                            static_cast<int>(finalB * 255.0f + 0.5f),
                            static_cast<int>(clampf(a, 0.0f, 1.0f) * 255.0f + 0.5f));
        }
    }
}

} // namespace

WavingFlag::WavingFlag(QQuickItem *parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents, true);

    m_tickTimer.setInterval(33); // ~30fps smooth zero-gravity wave
    connect(&m_tickTimer, &QTimer::timeout, this, [this] {
        if (!isVisible() || !m_running || m_sourceImg.isNull() || width() < 8.0 || height() < 8.0)
            return;
        m_phase += 0.036 * m_speed;
        if (m_phase > 628.31853)
            m_phase -= 628.31853;
        m_dirtyFrame = true;
        update();
    });
    connect(this, &QQuickItem::visibleChanged, this, &WavingFlag::updateTimerState);
    updateTimerState();
}

void WavingFlag::setSource(const QUrl &url) {
    if (m_source == url)
        return;
    m_source = url;
    loadSourceImage();
    m_dirtyFrame = true;
    emit appearanceChanged();
    update();
}

void WavingFlag::setRunning(bool on) {
    if (m_running == on)
        return;
    m_running = on;
    updateTimerState();
    emit runningChanged();
}

void WavingFlag::setAmplitude(double val) {
    const double clamped = qBound(0.0, val, 0.14);
    if (qFuzzyCompare(m_amplitude + 1.0, clamped + 1.0))
        return;
    m_amplitude = clamped;
    m_dirtyFrame = true;
    emit appearanceChanged();
    update();
}

void WavingFlag::setSpeed(double val) {
    const double clamped = qBound(0.05, val, 3.0);
    if (qFuzzyCompare(m_speed + 1.0, clamped + 1.0))
        return;
    m_speed = clamped;
    emit appearanceChanged();
}

void WavingFlag::loadSourceImage() {
    m_sourceImg = loadFlagRaster(m_source);
}

void WavingFlag::updateTimerState() {
    if (m_running && isVisible()) {
        if (!m_tickTimer.isActive())
            m_tickTimer.start();
    } else {
        m_tickTimer.stop();
    }
}

void WavingFlag::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        m_dirtyFrame = true;
        update();
    }
}

void WavingFlag::rebuildFrame() {
    const int targetW = qBound(160, static_cast<int>(std::round(width() * 1.25)), 480);
    const int targetH = qBound(96, static_cast<int>(std::round(height() * 1.25)), 320);
    renderWavingFrame(m_frame, targetW, targetH, m_sourceImg, m_phase, m_amplitude);
    m_dirtyFrame = false;
}

QImage WavingFlag::renderPreviewImage(int width, int height, double phase) const {
    const int w = std::max(16, width);
    const int h = std::max(16, height);
    QImage out;
    renderWavingFrame(out, w, h, m_sourceImg, phase, m_amplitude);
    return out;
}

QSGNode *WavingFlag::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    if (width() < 4.0 || height() < 4.0 || m_sourceImg.isNull() || !window()) {
        delete oldNode;
        return nullptr;
    }

    auto *node = static_cast<QSGSimpleTextureNode *>(oldNode);
    if (!node) {
        node = new QSGSimpleTextureNode();
        node->setFiltering(QSGTexture::Linear);
        node->setOwnsTexture(true);
        m_dirtyFrame = true;
    }

    if (m_dirtyFrame || m_frame.isNull() || !node->texture()) {
        rebuildFrame();
        if (!m_frame.isNull()) {
            if (QSGTexture *tex = window()->createTextureFromImage(m_frame))
                node->setTexture(tex);
        }
    }

    if (!node->texture()) {
        delete node;
        return nullptr;
    }

    node->setRect(boundingRect());
    return node;
}
