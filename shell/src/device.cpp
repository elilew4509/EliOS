// SPDX-License-Identifier: GPL-2.0-or-later
#include "device.h"
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QStorageInfo>
#include <cmath>
#include <csignal>
#include <unistd.h>

Device::Device(QObject *parent) : QObject(parent), m_root(qEnvironmentVariable("ELIOS_SYSROOT"))
{
    const QString supplies = m_root + "/sys/class/power_supply/";
    for (const QString &name : QDir(supplies).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        // "scope Device" is the battery of a Bluetooth keyboard or pencil, not ours.
        if (m_batteryPath.isEmpty() && read(supplies + name + "/type") == "Battery" &&
            read(supplies + name + "/scope") != "Device")
            m_batteryPath = supplies + name + '/';
    const QString lights = m_root + "/sys/class/backlight/";
    const QStringList found = QDir(lights).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (!found.isEmpty())
        m_backlightPath = lights + found.first() + '/';
    const QString sensors = m_root + "/sys/bus/iio/devices/";
    for (const QString &name : QDir(sensors).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (m_accelPath.isEmpty() && QFile::exists(sensors + name + "/in_accel_x_raw"))
            m_accelPath = sensors + name + '/';

    connect(&m_batteryTimer, &QTimer::timeout, this, &Device::readBattery);
    connect(&m_rotationTimer, &QTimer::timeout, this, &Device::readRotation);
    m_rotationTimer.setInterval(150); // a reading takes the iPad 1 ms
    if (hasBattery()) {
        readBattery();
        m_batteryTimer.start(qEnvironmentVariableIntValue("ELIOS_POLL_MS") ?: 20000);
    }
}

QString Device::read(const QString &path) const
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

void Device::readBattery()
{
    const int level = std::clamp(read(m_batteryPath + "capacity").toInt(), 0, 100);
    const QString status = read(m_batteryPath + "status");
    const bool charging = status == "Charging" || status == "Full";
    QVariantMap d{{"status", status}};
    const auto scaled = [&](const char *file, const char *key, double divisor) {
        bool ok;
        const double v = read(m_batteryPath + file).toDouble(&ok);
        if (ok)
            d[key] = v / divisor;
    };
    scaled("voltage_now", "volts", 1e6);
    scaled("current_now", "amps", 1e6);
    scaled("temp", "celsius", 10);
    scaled("cycle_count", "cycles", 1);
    scaled("charge_full", "fullMah", 1000);
    scaled("charge_full_design", "designMah", 1000);
    if (level != m_battery || charging != m_charging || d != m_details) {
        m_battery = level;
        m_charging = charging;
        m_details = d;
        emit batteryChanged();
    }
}

void Device::setBrightness(double level)
{
    if (!hasBacklight() || !std::isfinite(level))
        return;
    const int max = read(m_backlightPath + "max_brightness").toInt();
    // Eyes judge light by ratio, so the slider is squared. The floor keeps the screen readable:
    // a slider must never lock the user out.
    const double l = std::clamp(level, 0.0, 1.0);
    const int raw = qRound(max * (0.03 + 0.97 * l * l));
    QFile f(m_backlightPath + "brightness");
    if (f.open(QIODevice::WriteOnly))
        f.write(QByteArray::number(raw));
}

void Device::setScreen(bool on)
{
    QFile f(m_backlightPath + "bl_power");
    if (hasBacklight() && f.open(QIODevice::WriteOnly))
        f.write(on ? "0" : "4"); // FB_BLANK_UNBLANK, FB_BLANK_POWERDOWN
}

void Device::setWatchRotation(bool on)
{
    on = on && hasRotationSensor();
    if (on == m_rotationTimer.isActive())
        return;
    if (on) {
        m_rotationTimer.start();
        readRotation();
    } else {
        m_rotationTimer.stop();
    }
    emit watchRotationChanged();
}

// Which way up, from gravity along the panel's x and y (portrait, y up). Empty: no clear answer
// (lying flat, or between two sides). The side already shown keeps an advantage so that a tablet
// held at 45 degrees doesn't flicker between two.
QString Device::transformFor(double x, double y, const QString &current)
{
    const double g = std::hypot(x, y);
    if (g < 4.5) // m/s^2: less than about 27 degrees from flat
        return {};
    const struct { const char *name; double along; } sides[] = {
        {"normal", -y}, {"90", x}, {"180", y}, {"270", -x}};
    for (const auto &side : sides)
        if (side.along / g > (current == side.name ? 0.6 : 0.8))
            return side.name;
    return {};
}

void Device::readRotation()
{
    const auto axis = [&](char a) {
        double scale = read(m_accelPath + "in_accel_scale").toDouble();
        if (scale == 0)
            scale = read(m_accelPath + "in_accel_" + a + "_scale").toDouble();
        return read(m_accelPath + "in_accel_" + a + "_raw").toDouble() * (scale ? scale : 1);
    };
    const QString now = transformFor(axis('x'), axis('y'), m_orientation);
    // Two readings in a row must agree: a bump is not a turn.
    if (!now.isEmpty() && now != m_orientation && now == m_candidate) {
        m_orientation = now;
        emit orientationChanged();
    }
    m_candidate = now;
}

QVariantMap Device::facts() const
{
    QVariantMap out;
    QHash<QString, qint64> mem;
    for (const QString &line : read(m_root + "/proc/meminfo").split('\n'))
        mem[line.section(':', 0, 0)] = line.section(':', 1).trimmed().section(' ', 0, 0).toLongLong() * 1024;
    out["memTotal"] = mem["MemTotal"];
    out["memUsed"] = mem["MemTotal"] - mem["MemAvailable"];
    out["swapTotal"] = mem["SwapTotal"];
    out["swapUsed"] = mem["SwapTotal"] - mem["SwapFree"];
    out["load"] = read(m_root + "/proc/loadavg").section(' ', 0, 0).toDouble();
    out["uptime"] = read(m_root + "/proc/uptime").section(' ', 0, 0).toDouble();
    out["kernel"] = read(m_root + "/proc/sys/kernel/osrelease");
    QString model = read(m_root + "/proc/device-tree/model");
    model.remove(QChar(0));
    out["model"] = model.isEmpty() ? read(m_root + "/sys/class/dmi/id/product_name") : model;
    for (const QString &line : read("/etc/os-release").split('\n'))
        if (line.startsWith("PRETTY_NAME="))
            out["os"] = line.sliced(12).remove('"');
    // "0.1.0_p202612251315": which version, and from when (tools/package).
    const QString version = read(m_root + "/usr/share/elios/version");
    out["version"] = version.section("_p", 0, 0);
    out["versionDate"] = QDateTime::fromString(version.section("_p", 1), "yyyyMMddHHmm").date();
    const QStorageInfo disk(QDir::homePath());
    out["diskTotal"] = disk.bytesTotal();
    out["diskUsed"] = disk.bytesTotal() - disk.bytesAvailable();
    out["cpus"] = int(sysconf(_SC_NPROCESSORS_ONLN));
    return out;
}

QVariantList Device::processes()
{
    const QStringList cpu = read(m_root + "/proc/stat").section('\n', 0, 0).split(' ', Qt::SkipEmptyParts);
    quint64 total = 0;
    for (int i = 1; i < cpu.size() && i < 9; i++)
        total += cpu[i].toULongLong();
    const quint64 elapsed = m_cpuTotal ? total - m_cpuTotal : 0;
    m_cpuTotal = total;
    QHash<int, quint64> seen;
    QVariantList list;
    const qint64 page = sysconf(_SC_PAGESIZE);
    for (const QString &name : QDir(m_root + "/proc").entryList(QDir::Dirs)) {
        bool ok;
        const int pid = name.toInt(&ok);
        const QString stat = ok ? read(m_root + "/proc/" + name + "/stat") : QString();
        const qsizetype end = stat.lastIndexOf(')'); // the name itself may hold spaces and brackets
        const QStringList f = end > 0 ? stat.sliced(end + 2).split(' ') : QStringList();
        if (f.size() < 22 || f[21].toLongLong() <= 0)
            continue;
        const quint64 ticks = f[11].toULongLong() + f[12].toULongLong();
        seen[pid] = ticks;
        const quint64 used = m_cpu.contains(pid) && ticks >= m_cpu[pid] ? ticks - m_cpu[pid] : 0;
        list << QVariantMap{{"pid", pid}, {"name", stat.sliced(stat.indexOf('(') + 1, end - stat.indexOf('(') - 1)},
            {"memory", f[21].toLongLong() * page},
            {"cpu", elapsed ? 100.0 * used / elapsed : 0.0},
            {"mine", QFileInfo(m_root + "/proc/" + name).ownerId() == getuid()}};
    }
    m_cpu = seen;
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["memory"].toLongLong() > b.toMap()["memory"].toLongLong();
    });
    return list.first(std::min<qsizetype>(list.size(), 40));
}

bool Device::endProcess(int pid)
{
    return pid > 1 && pid != getpid() && ::kill(pid, SIGTERM) == 0;
}

bool Device::power(const QString &what)
{
    if (what != "suspend" && what != "restart" && what != "reboot" && what != "poweroff")
        return false;
    // The one thing the session may do as root; see system/overlay/etc/doas.d/elios.conf.
    const QStringList command{"-n", "/usr/libexec/elios/power", what};
    if (what != "restart")
        return QProcess::startDetached("doas", command);
    auto *process = new QProcess(this); // it says why, if it can't
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::finished, this, [this, process](int code) {
        if (code)
            emit noRestart(QString::fromUtf8(process->readAll()).trimmed().section('\n', -1));
        process->deleteLater();
    });
    process->start("doas", command);
    return process->waitForStarted(1000);
}
