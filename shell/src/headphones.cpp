// SPDX-License-Identifier: GPL-2.0-or-later
#include "headphones.h"
#include "config.h"
#include <QDBusConnection>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>

static constexpr int RETRY = 700; // ms
static const QByteArray MARK = "# Written by EliOS while Bluetooth headphones are connected.\n";

QString Headphones::routeFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/alsa/asoundrc";
}

bool Headphones::routed()
{
    QFile f(routeFile());
    return f.open(QIODevice::ReadOnly) && f.readLine() == MARK;
}

void Headphones::setRoute(bool on)
{
    if (!on) {
        if (routed())
            QFile::remove(routeFile());
        return;
    }
    if (QFile::exists(routeFile()) && !routed())
        return; // the user's own file
    QDir().mkpath(QFileInfo(routeFile()).path());
    // Written beside it and renamed: an app must never read half of it.
    QFile f(routeFile() + ".new");
    if (f.open(QIODevice::WriteOnly) && f.write(MARK + "pcm.!default { type pipewire }\nctl.!default { type pipewire }\n") > 0) {
        f.close();
        QFile::remove(routeFile());
        f.rename(routeFile());
    }
}

double Headphones::parseVolume(const QString &answer)
{
    static const QRegularExpression pattern("^Volume: ([0-9.]+)");
    const auto m = pattern.match(answer);
    return m.hasMatch() ? qBound(0.0, m.captured(1).toDouble(), 1.0) : -1;
}

Headphones::Headphones(QObject *parent) : QObject(parent)
{
    setRoute(false); // left over from a shell that crashed
    m_server.setStandardOutputFile(QProcess::nullDevice());
    m_server.setStandardErrorFile(QProcess::nullDevice());
    m_restart.setSingleShot(true);
    connect(&m_restart, &QTimer::timeout, this, &Headphones::start);
    connect(&m_server, &QProcess::stateChanged, this, [this](QProcess::ProcessState s) {
        if (s != QProcess::NotRunning)
            return;
        setRoute(false);
        if (m_wanted) {
            m_restart.start(m_delay);
            m_delay = qMin(m_delay * 2, 60000);
        }
    });
    m_retry.setSingleShot(true);
    m_limit.setSingleShot(true); // for a wpctl that hangs with its server
    m_limit.setInterval(5000);
    connect(&m_limit, &QTimer::timeout, &m_control, &QProcess::kill);
    connect(&m_retry, &QTimer::timeout, this, &Headphones::applyVolume);
    m_check.setSingleShot(true);
    connect(&m_check, &QTimer::timeout, this, &Headphones::readVolume);
    connect(&m_control, &QProcess::finished, this, [this](int code) {
        m_limit.stop();
        if (!m_connected)
            return;
        const double volume = code == 0 && m_control.arguments().value(0) == "get-volume" ? parseVolume(QString::fromUtf8(m_control.readAllStandardOutput())) : -1;
        if (std::exchange(m_again, false)) {
            applyVolume();
        } else if (volume >= 0) {
            judge(volume);
        } else if (code == 0) {
            m_check.start(routed() ? 1100 : 400); // is it still so after a moment?
        } else if (!routed()) {
            // It never gives up while they are connected: a busy iPad may need long to start the server.
            if (++m_tries % 20 == 8)
                emit noSound();
            m_retry.start(m_tries < 20 ? RETRY : 5000);
        }
    });
    connect(Config::shared(), &Config::updated, this, [this](const QString &key) {
        if (m_connected && (key == "headphoneVolume" || key == "headphoneMuted"))
            applyVolume();
    });
    QDBusConnection::systemBus().connect("org.bluez", {}, "org.freedesktop.DBus.Properties", "PropertiesChanged", this,
                                         SLOT(transportChanged(QString, QVariantMap, QStringList)));
}

Headphones::~Headphones()
{
    m_wanted = false;
    setRoute(false);
    m_server.closeWriteChannel();
    m_server.waitForFinished(1000);
}

void Headphones::start()
{
    if (!m_wanted || m_server.state() != QProcess::NotRunning)
        return;
    m_server.start(qEnvironmentVariable("ELIOS_SYSROOT") + "/usr/libexec/elios/headphones", {});
    if (m_connected) { // it crashed while they were in use
        m_since.start();
        m_tries = m_corrections = 0;
        m_retry.start(RETRY);
    }
}

void Headphones::setWanted(bool on)
{
    if (on == m_wanted)
        return;
    m_wanted = on;
    m_delay = 1000;
    if (on)
        start();
    else
        m_server.closeWriteChannel(); // it ends by itself
    emit changed();
}

void Headphones::setConnected(bool on)
{
    if (on == m_connected)
        return;
    m_connected = on;
    m_since.start();
    m_tries = m_corrections = 0;
    m_retry.stop();
    m_check.stop();
    if (on)
        applyVolume();
    else
        setRoute(false);
    emit changed();
}

double Headphones::target() const
{
    return Config::shared()->value("headphoneMuted").toBool() ? 0 : Config::shared()->value("headphoneVolume").toDouble();
}

void Headphones::applyVolume()
{
    m_steady = 0;
    if (m_control.state() != QProcess::NotRunning) {
        m_again = true; // with the newest value, when this one is done
        return;
    }
    m_check.stop();
    m_control.start("wpctl", {"set-volume", "@DEFAULT_AUDIO_SINK@", QString::number(target(), 'f', 3)});
    m_limit.start();
}

void Headphones::transportChanged(const QString &interface, const QVariantMap &values, const QStringList &)
{
    if (interface != "org.bluez.MediaTransport1" || !values.contains("Volume") || !m_connected)
        return;
    // Too loud: at once, without asking the sound server first. This is what their wearer hears meanwhile.
    if (m_control.state() == QProcess::NotRunning && isLoud(values["Volume"].toUInt() / 127.0) && ++m_corrections <= 30)
        applyVolume();
    // Our own changes come back this way as well; those are the same by then.
    else
        m_check.start(m_check.isActive() ? qMax(200, m_check.remainingTime()) : 200);
}

void Headphones::readVolume()
{
    if (m_control.state() == QProcess::NotRunning) {
        m_control.start("wpctl", {"get-volume", "@DEFAULT_AUDIO_SINK@"});
        m_limit.start();
    } else {
        m_check.start(200);
    }
}

// Headphones announce a volume of their own when they connect, often the full one, and that may come
// after ours. So nothing is played to them until they have stayed quiet for a second. Later, a small
// change is a button on them; a leap upwards is not.
bool Headphones::isFresh() const { return m_since.isValid() && m_since.elapsed() < 5000; }

bool Headphones::isLoud(double volume) const
{
    // Some round it to one of sixteen steps.
    return volume > target() + (!routed() || isFresh() || target() == 0 ? 0.07 : 0.3);
}

void Headphones::judge(double volume)
{
    if (isLoud(volume)) {
        if (++m_corrections <= 30)
            applyVolume();
        else
            setRoute(false); // it does not obey: better the speakers
    } else if (!routed()) {
        if (!m_settled) { // they may still announce a volume of their own, and that would be loud for a moment
            m_steady = 0;
            m_check.start(400);
        } else if (++m_steady < 3) {
            m_check.start(400);
        } else {
            setRoute(true);
            m_since.start(); // however long it took until here
            m_tries = 0;
            m_delay = 1000;
            m_check.start(1000);
        }
    } else if (!isFresh() && target() > 0 && qAbs(volume - target()) > 0.015) {
        Config::shared()->set("headphoneVolume", volume);
    }
}
