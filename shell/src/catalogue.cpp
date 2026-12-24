// SPDX-License-Identifier: GPL-2.0-or-later
#include "catalogue.h"
#include <QFile>
#include <QRegularExpression>

static QString contents(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

QVariantList Catalogue::entries()
{
    const QString root = qEnvironmentVariable("ELIOS_SYSROOT");
    return parse(contents(root + "/usr/share/elios/catalogue"), contents(root + "/etc/apk/world").split('\n'));
}

Catalogue::Catalogue(QObject *parent) : QObject(parent), m_root(qEnvironmentVariable("ELIOS_SYSROOT"))
{
    m_process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_process, &QProcess::readyReadStandardOutput, this, [this] {
        while (m_process.canReadLine()) {
            const QString line = QString::fromUtf8(m_process.readLine()).trimmed();
            if (!line.isEmpty())
                m_last = line;
            if (const double p = progressIn(line); p >= 0) {
                m_progress = p;
                emit changed();
            }
        }
    });
    const auto done = [this](const QString &error) {
        m_busy.clear();
        m_awake.disconnectFromServer();
        m_error = error;
        load();
        emit changed();
    };
    connect(&m_process, &QProcess::finished, this, [=, this](int code, QProcess::ExitStatus status) {
        done(code == 0 && status == QProcess::NormalExit ? QString() : m_last.isEmpty() ? tr("It did not work.") : m_last);
    });
    connect(&m_process, &QProcess::errorOccurred, this, [=](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            done(tr("The installer is missing."));
    });
    connect(&m_awake, &QLocalSocket::readyRead, &m_awake, [this] { m_awake.readAll(); });
    // apk replaces the file, so watch its folder.
    m_watcher.addPath(m_root + "/etc/apk");
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { load(); emit changed(); });
    load();
}

QVariantList Catalogue::parse(const QString &text, const QStringList &world)
{
    QVariantList list;
    for (const QString &line : text.split('\n')) {
        const QStringList f = line.split('|');
        if (line.startsWith('#') || f.size() != 6)
            continue;
        list << QVariantMap{{"key", f[0]}, {"id", f[2]}, {"name", f[3]}, {"summary", f[4]}, {"types", f[5].split(';', Qt::SkipEmptyParts)},
            {"installed", world.contains(f[1].section(' ', 0, 0))}};
    }
    return list;
}

double Catalogue::progressIn(const QString &line)
{
    static const QRegularExpression pattern("^\\((\\d+)/(\\d+)\\) ");
    const auto m = pattern.match(line);
    return m.hasMatch() && m.captured(2).toInt() > 0 ? qBound(0.0, m.captured(1).toDouble() / m.captured(2).toDouble(), 1.0) : -1;
}

void Catalogue::load()
{
    m_list = entries();
}

void Catalogue::run(const QString &what, const QString &key)
{
    if (!m_busy.isEmpty())
        return;
    m_busy = key;
    m_error.clear();
    m_last.clear();
    m_progress = 0;
    m_awake.connectToServer(qEnvironmentVariable("ELIOS_SOCKET"));
    m_awake.write("awake on\n");
    m_process.start("doas", {"-n", "/usr/libexec/elios/apps", what, key});
    emit changed();
}
