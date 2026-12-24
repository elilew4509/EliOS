// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QSocketNotifier>
typedef struct _snd_mixer snd_mixer_t;
typedef struct _snd_mixer_elem snd_mixer_elem_t;

// The volume of what plays: the speakers, or Bluetooth headphones while they are connected.
// The speakers' goes through ALSA's mixer. Never louder than the level Orchard sets for the
// board: -6 dB on the iPad Air, whose small speakers may distort above it.
class Audio : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool headphones READ headphones NOTIFY changed)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY changed) // 0 to 1
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY changed)
public:
    explicit Audio(QObject *parent = nullptr);
    ~Audio() override;
    bool available() const { return m_elem || m_headphones; }
    bool headphones() const { return m_headphones; }
    double volume() const;
    void setVolume(double v);
    bool muted() const;
    void setMuted(bool on);
    Q_INVOKABLE void restore(); // the speakers' volume of last time
    Q_INVOKABLE void alarm(bool on); // the speakers loud enough to be heard, and back
    // Hundredths of a dB for a slider position, and back. 50 dB of range below the cap.
    static long levelFor(double volume, long min, long cap);
    static double volumeFor(long level, long min, long cap);

signals:
    void changed();

private:
    void open();
    void read();
    snd_mixer_t *m_mixer = nullptr;
    snd_mixer_elem_t *m_elem = nullptr;
    long m_min = 0, m_cap = 0;
    double m_volume = 0;
    bool m_muted = false, m_headphones = false, m_quietBefore = false;
    int m_tries = 0;
    QFileSystemWatcher m_watcher;
};
