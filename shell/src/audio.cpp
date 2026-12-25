// SPDX-License-Identifier: GPL-2.0-or-later
#include "audio.h"
#include "config.h"
#include "headphones.h"
#include <QDir>
#include <QFileInfo>
#include <QTimer>
#include <algorithm>
#include <alsa/asoundlib.h>
#include <cmath>

static constexpr long RANGE = 5000;      // 50 dB, as orchard-buttons steps it
static constexpr long SAFE_MAX = -600;   // -6 dB

long Audio::levelFor(double volume, long min, long cap)
{
    const long floor = std::max(min, cap - RANGE);
    if (!(volume > 0))
        return min;
    return std::lround(floor + (cap - floor) * std::min(volume, 1.0));
}

double Audio::volumeFor(long level, long min, long cap)
{
    const long floor = std::max(min, cap - RANGE);
    return cap > floor ? std::clamp(double(level - floor) / (cap - floor), 0.0, 1.0) : 0;
}

Audio::Audio(QObject *parent) : QObject(parent)
{
    // The headphones' volume is a setting; the shell passes it on (headphones.h).
    const QString folder = QFileInfo(Headphones::routeFile()).path();
    QDir().mkpath(folder);
    m_watcher.addPath(folder);
    m_headphones = Headphones::routed();
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        if (m_headphones != Headphones::routed()) {
            m_headphones = !m_headphones;
            emit changed();
        }
    });
    connect(Config::shared(), &Config::updated, this, [this](const QString &key) {
        if (m_headphones && key.startsWith("headphone"))
            emit changed();
    });
    open();
}

double Audio::volume() const { return m_headphones ? Config::shared()->value("headphoneVolume").toDouble() : m_volume; }
bool Audio::muted() const { return m_headphones ? Config::shared()->value("headphoneMuted").toBool() : m_muted; }

void Audio::restore()
{
    if (m_elem)
        snd_mixer_selem_set_playback_dB_all(m_elem, levelFor(Config::shared()->value("volume").toDouble(), m_min, m_cap), -1);
}

void Audio::alarm(bool on)
{
    // Below the cap like everything else. The user's own volume stays in the settings.
    if (!m_elem)
        return;
    const bool hasSwitch = snd_mixer_selem_has_playback_switch(m_elem);
    if (on) {
        m_quietBefore = m_muted;
        if (hasSwitch)
            snd_mixer_selem_set_playback_switch_all(m_elem, 1);
        snd_mixer_selem_set_playback_dB_all(m_elem, levelFor(std::max(0.7, Config::shared()->value("volume").toDouble()), m_min, m_cap), -1);
    } else {
        restore();
        if (hasSwitch && m_quietBefore)
            snd_mixer_selem_set_playback_switch_all(m_elem, 0);
    }
    read();
}

void Audio::open()
{
    const QByteArray card = qEnvironmentVariable("ELIOS_ALSA_CARD", "hw:0").toUtf8();
    // The card may come after the session.
    const auto later = [this] {
        if (m_mixer)
            snd_mixer_close(m_mixer);
        m_mixer = nullptr;
        if (++m_tries < 10)
            QTimer::singleShot(3000, this, &Audio::open);
    };
    if (snd_mixer_open(&m_mixer, 0) < 0)
        return later();
    if (snd_mixer_attach(m_mixer, card.constData()) < 0 || snd_mixer_selem_register(m_mixer, nullptr, nullptr) < 0 ||
        snd_mixer_load(m_mixer) < 0)
        return later();
    // ALSA's simple mixer drops "Playback Volume" from the control's name.
    for (const char *name : {"Speaker", "Speaker Software", "Master", "PCM"}) {
        snd_mixer_selem_id_t *id;
        snd_mixer_selem_id_alloca(&id);
        snd_mixer_selem_id_set_name(id, name);
        snd_mixer_elem_t *e = snd_mixer_find_selem(m_mixer, id);
        long max;
        if (e && snd_mixer_selem_has_playback_volume(e) &&
            snd_mixer_selem_get_playback_dB_range(e, &m_min, &max) == 0) {
            m_elem = e;
            m_cap = std::min(max, SAFE_MAX);
            break;
        }
    }
    if (!m_elem)
        return;
    read();
    emit changed();
    const int count = snd_mixer_poll_descriptors_count(m_mixer);
    QList<pollfd> fds(count);
    snd_mixer_poll_descriptors(m_mixer, fds.data(), count);
    for (const pollfd &fd : std::as_const(fds)) {
        auto *n = new QSocketNotifier(fd.fd, QSocketNotifier::Read, this);
        connect(n, &QSocketNotifier::activated, this, [this, n] {
            if (snd_mixer_handle_events(m_mixer) < 0) { // the card is gone, and would say so for ever
                n->setEnabled(false);
                return;
            }
            read();
        });
    }
}

Audio::~Audio()
{
    if (m_mixer)
        snd_mixer_close(m_mixer);
}

void Audio::read()
{
    long level = m_min;
    int on = 1;
    snd_mixer_selem_get_playback_dB(m_elem, SND_MIXER_SCHN_FRONT_LEFT, &level);
    if (snd_mixer_selem_has_playback_switch(m_elem))
        snd_mixer_selem_get_playback_switch(m_elem, SND_MIXER_SCHN_FRONT_LEFT, &on);
    // Another program set it louder than is safe: bring it back.
    if (level > m_cap)
        snd_mixer_selem_set_playback_dB_all(m_elem, level = m_cap, -1);
    const double v = volumeFor(level, m_min, m_cap);
    if (std::abs(v - m_volume) > 0.004 || m_muted != !on) {
        m_volume = v;
        m_muted = !on;
        emit changed();
    }
}

void Audio::setVolume(double v)
{
    if (!std::isfinite(v))
        return;
    v = std::clamp(v, 0.0, 1.0);
    Config::shared()->set(m_headphones ? "headphoneVolume" : "volume", v);
    if (m_headphones || !m_elem)
        return;
    m_volume = v;
    // Round down (-1), so that a coarse hardware step never lands above the cap.
    snd_mixer_selem_set_playback_dB_all(m_elem, levelFor(m_volume, m_min, m_cap), -1);
    emit changed();
}

void Audio::setMuted(bool on)
{
    if (m_headphones) {
        if (on != muted())
            Config::shared()->set("headphoneMuted", on);
        return;
    }
    if (!m_elem || !snd_mixer_selem_has_playback_switch(m_elem))
        return;
    snd_mixer_selem_set_playback_switch_all(m_elem, !on);
    m_muted = on;
    emit changed();
}
