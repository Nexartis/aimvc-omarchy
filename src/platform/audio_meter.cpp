#include "platform/audio_meter.h"

#include <QAudioFormat>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

double normalizeDb(double rms) {
    if (!std::isfinite(rms) || rms <= 1e-5)
        return 0.0;
    const double db = 20.0 * std::log10(rms);
    if (!std::isfinite(db))
        return 0.0;
    // Map [-48 dB, -6 dB] -> [0.0, 1.0]
    return std::clamp((db + 48.0) / 42.0, 0.0, 1.0);
}

} // namespace

AudioMeter::AudioMeter(QObject *parent) : QObject(parent) {
    connect(&m_output, &QAudioBufferOutput::audioBufferReceived, this, &AudioMeter::onAudioBufferReceived);
    m_decayTimer.setInterval(40);
    connect(&m_decayTimer, &QTimer::timeout, this, &AudioMeter::onDecayTick);
}

void AudioMeter::reset() {
    m_decayTimer.stop();
    const bool changed = m_active || m_bass > 0.0 || m_mid > 0.0 || m_high > 0.0 || m_overall > 0.0;
    m_bass = 0.0;
    m_mid = 0.0;
    m_high = 0.0;
    m_overall = 0.0;
    m_active = false;
    if (changed)
        emit levelsChanged();
}

void AudioMeter::onAudioBufferReceived(const QAudioBuffer &buffer) {
    if (!buffer.isValid() || buffer.frameCount() <= 0)
        return;

    // Throttle analysis to ~30 Hz to keep CPU negligible while QML SmoothedAnimation interpolates at 120 Hz.
    if (m_lastSampleTimer.isValid() && m_lastSampleTimer.elapsed() < 28)
        return;
    m_lastSampleTimer.restart();

    const QAudioFormat fmt = buffer.format();
    if (!fmt.isValid())
        return;
    const int channels = fmt.channelCount();
    if (channels < 1 || channels > 16)
        return;
    const int frames = qMin(buffer.frameCount(), 1024);
    if (frames <= 0)
        return;
    const qint64 requiredBytes = fmt.bytesForFrames(frames);
    if (requiredBytes <= 0 || buffer.byteCount() < requiredBytes)
        return;

    // Lightweight 1-pole low-pass + high-pass split for bass / mid / high energy without FFT overhead.
    double lp = 0.0;
    double prev = 0.0;
    double bassSum = 0.0;
    double midSum = 0.0;
    double highSum = 0.0;
    double totalSum = 0.0;

    auto processSample = [&](double s) {
        if (!std::isfinite(s))
            s = 0.0;
        s = std::clamp(s, -4.0, 4.0);
        lp = lp * 0.90 + s * 0.10;
        const double diff = s - prev;
        prev = s;
        const double mid = s - lp - diff * 0.45;
        bassSum += lp * lp;
        midSum += mid * mid;
        highSum += diff * diff;
        totalSum += s * s;
    };

    const auto sampleFmt = fmt.sampleFormat();
    if (sampleFmt == QAudioFormat::Float) {
        const auto *data = buffer.constData<float>();
        for (int i = 0; i < frames; ++i)
            processSample(static_cast<double>(data[static_cast<qint64>(i) * channels]));
    } else if (sampleFmt == QAudioFormat::Int16) {
        const auto *data = buffer.constData<int16_t>();
        for (int i = 0; i < frames; ++i)
            processSample(static_cast<double>(data[static_cast<qint64>(i) * channels]) / 32768.0);
    } else if (sampleFmt == QAudioFormat::Int32) {
        const auto *data = buffer.constData<int32_t>();
        for (int i = 0; i < frames; ++i)
            processSample(static_cast<double>(data[static_cast<qint64>(i) * channels]) / 2147483648.0);
    } else if (sampleFmt == QAudioFormat::UInt8) {
        const auto *data = buffer.constData<uint8_t>();
        for (int i = 0; i < frames; ++i)
            processSample((static_cast<double>(data[static_cast<qint64>(i) * channels]) - 128.0) / 128.0);
    } else {
        return;
    }

    const double invN = 1.0 / static_cast<double>(frames);
    const double rawBass = normalizeDb(std::sqrt(bassSum * invN) * 1.45);
    const double rawMid = normalizeDb(std::sqrt(midSum * invN) * 1.35);
    const double rawHigh = normalizeDb(std::sqrt(highSum * invN) * 1.60);
    const double rawOverall = normalizeDb(std::sqrt(totalSum * invN) * 1.25);

    auto smooth = [](double cur, double target) {
        const double alpha = target > cur ? 0.52 : 0.24;
        return cur + (target - cur) * alpha;
    };

    m_bass = smooth(m_bass, rawBass);
    m_mid = smooth(m_mid, rawMid);
    m_high = smooth(m_high, rawHigh);
    m_overall = smooth(m_overall, rawOverall);
    m_active = true;
    if (!m_decayTimer.isActive())
        m_decayTimer.start();
    emit levelsChanged();
}

void AudioMeter::onDecayTick() {
    if (m_lastSampleTimer.isValid() && m_lastSampleTimer.elapsed() < 120)
        return;
    m_bass *= 0.72;
    m_mid *= 0.72;
    m_high *= 0.72;
    m_overall *= 0.72;
    if (m_overall < 0.01 && m_bass < 0.01 && m_mid < 0.01 && m_high < 0.01) {
        reset();
        return;
    }
    emit levelsChanged();
}
