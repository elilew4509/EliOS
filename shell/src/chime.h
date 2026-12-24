// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QByteArray>
#include <atomic>
#include <thread>

// The sound of alarms and timers, made here rather than played from a file. It always goes to the
// speakers: headphones may lie in another room.
class Chime {
public:
    ~Chime() { stop(); }
    void start(bool again); // until stop(), or once
    void stop();
    static constexpr int RATE = 48000;
    static QByteArray samples(bool alarm); // one round, 16 bit stereo

private:
    std::thread m_thread;
    std::atomic<bool> m_stop{false};
};
