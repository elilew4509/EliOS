// SPDX-License-Identifier: GPL-2.0-or-later
#include "pin.h"
#include <QFile>

Pin::Pin(QObject *parent) : QObject(parent), m_dir(qEnvironmentVariable("ELIOS_SYSROOT") + "/etc/elios")
{
    m_watcher.addPath(m_dir);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &Pin::look);
    connect(&m_process, &QProcess::finished, this, [this] {
        look();
        emit finished(QString::fromUtf8(m_process.readAllStandardOutput()).trimmed());
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            emit finished({});
    });
    look();
}

void Pin::look()
{
    const bool now = QFile::exists(m_dir + "/pin");
    if (now != m_set) {
        m_set = now;
        emit isSetChanged();
    }
}

void Pin::run(const QString &command, const QByteArray &input)
{
    if (m_process.state() != QProcess::NotRunning)
        return;
    m_process.start("doas", {"-n", "/usr/libexec/elios/pin", command});
    m_process.write(input);
    m_process.closeWriteChannel();
}

void Pin::set(const QString &present, const QString &next)
{
    run("set", (present + '\n' + next + '\n').toUtf8());
}

void Pin::clear(const QString &present)
{
    run("clear", (present + '\n').toUtf8());
}
