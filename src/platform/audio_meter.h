#pragma once

#include <QAudioBuffer>
#include <QAudioBufferOutput>
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

// Lightweight real-time audio envelope meter using Qt 6.8+ QAudioBufferOutput.
// Exposes smoothed bass / mid / high / overall levels [0..1] to QML so the
// Cinema Stage EQ and Viewfinder telemetry react natively to live playback audio.
class AudioMeter : public QObject {
    Q_OBJECT
    Q_PROPERTY(double bassLevel READ bassLevel NOTIFY levelsChanged)
    Q_PROPERTY(double midLevel READ midLevel NOTIFY levelsChanged)
    Q_PROPERTY(double highLevel READ highLevel NOTIFY levelsChanged)
    Q_PROPERTY(double overallLevel READ overallLevel NOTIFY levelsChanged)
    Q_PROPERTY(bool active READ active NOTIFY levelsChanged)
    Q_PROPERTY(QAudioBufferOutput *audioOutput READ audioOutput CONSTANT)

public:
    explicit AudioMeter(QObject *parent = nullptr);

    double bassLevel() const { return m_bass; }
    double midLevel() const { return m_mid; }
    double highLevel() const { return m_high; }
    double overallLevel() const { return m_overall; }
    bool active() const { return m_active; }
    QAudioBufferOutput *audioOutput() { return &m_output; }

    Q_INVOKABLE void reset();

signals:
    void levelsChanged();

private slots:
    void onAudioBufferReceived(const QAudioBuffer &buffer);
    void onDecayTick();

private:
    QAudioBufferOutput m_output;
    QTimer m_decayTimer;
    QElapsedTimer m_lastSampleTimer;
    double m_bass = 0.0;
    double m_mid = 0.0;
    double m_high = 0.0;
    double m_overall = 0.0;
    bool m_active = false;
};
