// SPDX-License-Identifier: GPL-2.0-or-later
#include "chime.h"
#include <QString>
#include <alsa/asoundlib.h>
#include <chrono>
#include <cmath>
#include <vector>

QByteArray Chime::samples(bool alarm)
{
    // Bells: a tone and two quieter, faster fading ones above it.
    struct Note { double at, frequency; };
    const std::vector<Note> notes = alarm
        ? std::vector<Note>{{0, 659.3}, {0.18, 880}, {0.36, 1108.7}, {0.9, 659.3}, {1.08, 880}, {1.26, 1108.7}}
        : std::vector<Note>{{0, 880}, {0.16, 1108.7}};
    const int frames = int(RATE * (alarm ? 2.4 : 1.2));
    std::vector<double> mix(frames);
    for (const Note &n : notes)
        for (int i = int(n.at * RATE); i < frames; i++) {
            const double t = double(i) / RATE - n.at, w = 2 * M_PI * n.frequency * t;
            mix[i] += std::min(1.0, t * 200) * (std::sin(w) * std::exp(-4 * t) + 0.4 * std::sin(2 * w) * std::exp(-7 * t) + 0.15 * std::sin(3 * w) * std::exp(-11 * t));
        }
    double peak = 0;
    for (const double v : mix)
        peak = std::max(peak, std::abs(v));
    QByteArray out(frames * 4, 0);
    auto *s = reinterpret_cast<qint16 *>(out.data());
    for (int i = 0; i < frames; i++) {
        const double end = std::min(1.0, double(frames - i) / (RATE * 0.05)); // no click at the end
        s[2 * i] = s[2 * i + 1] = qint16(std::lround(mix[i] / peak * end * 26000));
    }
    return out;
}

void Chime::start(bool again)
{
    stop();
    m_stop = false;
    m_thread = std::thread([this, again] {
        const QByteArray sound = samples(again), device = qEnvironmentVariable("ELIOS_CHIME_DEVICE", "plughw:0,0").toUtf8();
        const auto pause = [this](int ms) {
            for (; ms > 0 && !m_stop; ms -= 50)
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
        };
        snd_pcm_t *pcm = nullptr;
        // Another app may be playing; the speakers take one at a time. An alarm waits for its turn.
        while (!m_stop && (snd_pcm_open(&pcm, device.constData(), SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK) < 0 ||
                           snd_pcm_nonblock(pcm, 0) < 0 ||
                           snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED, 2, RATE, 1, 200000) < 0)) {
            if (pcm)
                snd_pcm_close(pcm);
            pcm = nullptr;
            if (!again)
                return;
            pause(1000);
        }
        if (!pcm)
            return;
        constexpr int CHUNK = RATE / 20;
        const int frames = int(sound.size() / 4);
        do {
            for (int at = 0; at < frames && !m_stop;) {
                const snd_pcm_sframes_t n = snd_pcm_writei(pcm, sound.constData() + at * 4, std::min(CHUNK, frames - at));
                if (n < 0 && snd_pcm_recover(pcm, int(n), 1) < 0)
                    pause(200);
                at += n > 0 ? int(n) : 0;
            }
        } while (again && !m_stop);
        if (m_stop)
            snd_pcm_drop(pcm);
        else
            snd_pcm_drain(pcm);
        snd_pcm_close(pcm);
    });
}

void Chime::stop()
{
    m_stop = true;
    if (m_thread.joinable())
        m_thread.join();
}
