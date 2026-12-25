// SPDX-License-Identifier: GPL-2.0-or-later
#include "meters.h"
#include <QDir>
#include <QFile>

Meters::Meters(QObject *parent) : QObject(parent), m_root(qEnvironmentVariable("ELIOS_SYSROOT")),
    m_interval(qEnvironmentVariableIntValue("ELIOS_POLL_MS") ?: 2000)
{
    connect(&m_timer, &QTimer::timeout, this, &Meters::measure);
}

QString Meters::read(const QString &path) const
{
    QFile f(m_root + path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

void Meters::setRunning(bool on)
{
    if (on == running())
        return;
    if (on) {
        // What happened while nobody looked is not the present.
        m_ticks.clear();
        m_gpuActive = m_gpuSuspended = -1;
        measure();
        m_timer.start(std::min(m_interval, 500)); // the first numbers soon, then in the usual rhythm
    } else {
        m_timer.stop();
    }
    emit runningChanged();
}

void Meters::measure()
{
    const bool compared = readCpu();
    if (compared && m_timer.interval() != m_interval)
        m_timer.start(m_interval);
    readGpu();
    qint64 total = 0, available = 0;
    for (const QString &line : read("/proc/meminfo").split('\n')) {
        const qint64 value = line.section(':', 1).trimmed().section(' ', 0, 0).toLongLong();
        if (line.startsWith("MemTotal:"))
            total = value;
        else if (line.startsWith("MemAvailable:"))
            available = value;
    }
    m_memory = total ? 1 - double(available) / total : 0;
    emit changed();
}

bool Meters::readCpu()
{
    QList<Ticks> now;
    for (const QString &line : read("/proc/stat").split('\n')) {
        if (!line.startsWith("cpu"))
            break;
        // user nice system idle iowait irq softirq steal; guests are part of user
        const QStringList f = line.split(' ', Qt::SkipEmptyParts);
        Ticks t;
        for (int i = 1; i < f.size() && i < 9; i++) {
            t.all += f[i].toULongLong();
            if (i != 4 && i != 5)
                t.busy += f[i].toULongLong();
        }
        now << t;
    }
    // Rarely the kernel's counts go back a little.
    const auto part = [](const Ticks &a, const Ticks &b) { return b.all > a.all && b.busy > a.busy ? std::min(1.0, double(b.busy - a.busy) / (b.all - a.all)) : 0.0; };
    const bool compared = !now.isEmpty() && now.size() == m_ticks.size(); // unequal: a core came or went
    if (compared) {
        m_cpu = part(m_ticks[0], now[0]);
        m_cores.clear();
        for (int i = 1; i < now.size(); i++)
            m_cores << part(m_ticks[i], now[i]);
        m_history << m_cpu;
        if (m_history.size() > 128)
            m_history.removeFirst();
    }
    m_ticks = now;
    m_cpuMhz = read("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq").toInt() / 1000;
    m_cpuMaxMhz = read("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq").toInt() / 1000;
    return compared;
}

void Meters::readGpu()
{
    // Only a GPU has a render node, and only once a driver runs it. The A7's needs powervr.exp_hw_support=1. How busy it is
    // the driver tells root alone (debugfs), so this is how long it had power: it falls asleep 1 to 2 s after its last work.
    const QString drm = "/sys/class/drm/", device = "/device/";
    const QStringList nodes = QDir(m_root + drm).entryList({"renderD*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    m_gpuAwake = -1;
    m_gpuMhz = 0;
    if (nodes.isEmpty()) {
        m_gpu = "off";
        m_gpuActive = m_gpuSuspended = -1;
        return;
    }
    const QString path = drm + nodes.first() + device;
    m_gpu = read(path + "power/runtime_status") == "suspended" ? "asleep" : "awake";
    bool ok, ok2;
    const qint64 active = read(path + "power/runtime_active_time").toLongLong(&ok), suspended = read(path + "power/runtime_suspended_time").toLongLong(&ok2);
    if (ok && ok2) {
        const qint64 a = active - m_gpuActive, s = suspended - m_gpuSuspended;
        if (m_gpuActive >= 0 && a >= 0 && s >= 0 && a + s > 0)
            m_gpuAwake = double(a) / (a + s);
        m_gpuActive = active;
        m_gpuSuspended = suspended;
    }
    const QStringList clocks = QDir(m_root + path + "devfreq").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (!clocks.isEmpty())
        m_gpuMhz = read(path + "devfreq/" + clocks.first() + "/cur_freq").toLongLong() / 1000000;
}
