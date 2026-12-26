// SPDX-License-Identifier: GPL-2.0-or-later
#include "arrivals.h"
#include <QDir>

static QString folder() { return QDir::homePath() + "/Downloads"; }

Arrivals::Arrivals(QObject *parent) : QObject(parent)
{
    m_calm.setSingleShot(true);
    m_calm.setInterval(400); // several at once make one message
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_calm, qOverload<>(&QTimer::start));
    connect(&m_calm, &QTimer::timeout, this, [this] {
        const QSet<QString> now = names(), fresh = now - m_known;
        m_known = now;
        QFileInfo newest;
        for (const QString &name : fresh)
            if (const QFileInfo i(folder() + '/' + name); !newest.exists() || i.lastModified() > newest.lastModified())
                newest = i;
        if (newest.exists())
            emit arrived(newest.filePath(), int(fresh.size()) - 1);
    });
}

// The engine writes to "name.download" and renames it once it is whole; Files does the same with ".elios-part".
QSet<QString> Arrivals::names() const
{
    QSet<QString> out;
    for (const QString &name : QDir(folder()).entryList(QDir::Files | QDir::NoSymLinks))
        if (!name.endsWith(".download") && !name.endsWith(".elios-part"))
            out << name;
    return out;
}

void Arrivals::setWatching(bool on)
{
    if (on == watching())
        return;
    m_calm.stop();
    if (on) {
        QDir().mkpath(folder());
        m_known = names();
        m_watcher.addPath(folder());
    } else {
        m_watcher.removePath(folder());
    }
    emit watchingChanged();
}
