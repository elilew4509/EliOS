// SPDX-License-Identifier: GPL-2.0-or-later
#include "websound.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

int WebSound::reach(const QString &home, const QString &id)
{
    if (id.isEmpty() || id.contains('/') || id.startsWith('.'))
        return -1;
    int at = open(QFile::encodeName(home + "/.local/share/elios/apps").constData(), O_PATH | O_DIRECTORY | O_CLOEXEC);
    for (const QString &part : {id, QString(".local"), QString("share"), QString("elios"), QString("elios-web")}) {
        if (at < 0)
            return -1;
        const int next = openat(at, QFile::encodeName(part).constData(), O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        close(at);
        at = next;
    }
    struct stat s;
    if (at >= 0 && (fstatat(at, QFile::encodeName(id + ".sock").constData(), &s, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISSOCK(s.st_mode))) {
        close(at);
        return -1;
    }
    return at;
}

void WebSound::watch(const QStringList &ids)
{
    m_ids = ids;
    for (const QString &id : m_open.keys())
        if (!ids.contains(id))
            m_open.take(id)->deleteLater(), emit told(id, {}, {}, {});
    for (const QString &id : ids)
        if (!m_open.contains(id))
            call(id, 5);
}

void WebSound::call(const QString &id, int tries)
{
    auto *s = new QLocalSocket(this);
    m_open[id] = s;
    // It ends, or isn't ready yet: some more tries as long as its window is there.
    const auto again = [this, id, s, tries] {
        if (m_open.value(id) != s)
            return;
        m_open.remove(id);
        s->deleteLater();
        emit told(id, {}, {}, {});
        if (tries > 0)
            QTimer::singleShot(2000, this, [=, this] { if (m_ids.contains(id) && !m_open.contains(id)) call(id, tries - 1); });
    };
    connect(s, &QLocalSocket::connected, s, [s] { s->write("sound?\n"); });
    connect(s, &QLocalSocket::disconnected, this, again, Qt::QueuedConnection);
    connect(s, &QLocalSocket::errorOccurred, this, again, Qt::QueuedConnection);
    connect(s, &QLocalSocket::readyRead, this, [this, id, s] {
        while (s->canReadLine()) {
            const QJsonObject o = QJsonDocument::fromJson(s->readLine(8192)).object();
            const QString state = o["state"].toString();
            emit told(id, state == "Playing" || state == "Paused" ? state : QString(), o["title"].toString().simplified().left(200), o["from"].toString().simplified().left(200));
        }
        if (s->bytesAvailable() > 8192) // no line is that long
            s->abort();
    });
    const int folder = reach(QDir::homePath(), id);
    if (folder < 0) {
        QTimer::singleShot(0, this, again);
        return;
    }
    // By the descriptor: the whole path would be too long for the address of a socket.
    s->connectToServer(QString("/proc/self/fd/%1/%2.sock").arg(folder).arg(id));
    close(folder); // a local socket connects at once
}

void WebSound::send(const QString &id, const QString &command)
{
    if (QLocalSocket *s = m_open.value(id); s && s->state() == QLocalSocket::ConnectedState)
        s->write(command.toUtf8() + '\n');
}
