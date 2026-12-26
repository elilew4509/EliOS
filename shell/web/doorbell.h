// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QFile>
#include <QList>
#include <QLocalServer>
#include <QLocalSocket>
#include <QObject>
#include <QStandardPaths>

// One browser per app: two engines on the same cookies would harm them. Started again with an address, the second one
// hands it to the first and ends. The socket lies in the app's own home, where no other app can reach it.
// The shell can: it asks "sound?" and is told from then on what plays here, and may say Play, Pause or PlayPause (src/websound.h).
class Doorbell : public QObject
{
    Q_OBJECT
public:
    explicit Doorbell(const QString &id) : m_path(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + '/' + id + ".sock") { }
    bool answered(const QString &address) // true if another one is there, and has it now
    {
        QLocalSocket other;
        other.connectToServer(m_path);
        if (!other.waitForConnected(500))
            return false;
        other.write(address.toUtf8() + '\n');
        other.waitForBytesWritten(1000);
        other.disconnectFromServer();
        return true;
    }
    void listen()
    {
        QFile::remove(m_path); // of one that crashed
        m_server.setSocketOptions(QLocalServer::UserAccessOption);
        connect(&m_server, &QLocalServer::newConnection, this, [this] {
            QLocalSocket *s = m_server.nextPendingConnection();
            connect(s, &QLocalSocket::disconnected, s, [this, s] { m_listeners.removeAll(s); s->deleteLater(); });
            connect(s, &QLocalSocket::readyRead, this, [this, s] {
                while (s->canReadLine()) {
                    const QString line = QString::fromUtf8(s->readLine(8192)).trimmed();
                    if (line.startsWith("https://") || line.startsWith("http://")) {
                        emit visited(line);
                    } else if (line == "sound?" && !m_listeners.contains(s)) {
                        m_listeners << s;
                        s->write(m_sound);
                    } else if (m_listeners.contains(s) && (line == "Play" || line == "Pause" || line == "PlayPause")) {
                        emit asked(line);
                    }
                }
            });
        });
        m_server.listen(m_path);
    }
    Q_INVOKABLE void tell(const QString &sound) // one line of JSON: {state, title, from}
    {
        m_sound = sound.toUtf8() + '\n';
        for (QLocalSocket *s : std::as_const(m_listeners))
            s->write(m_sound);
    }
    // Who goes first when memory is short. The compositor gives every app behind the home screen 800, and the one in front 200
    // (compositor/apps.c); one that is heard there gets 300, as Music does.
    Q_INVOKABLE void spare(bool seen, bool heard)
    {
        if (QFile f("/proc/self/oom_score_adj"); f.open(QIODevice::WriteOnly))
            f.write(seen ? "200" : heard ? "300" : "800");
    }
signals:
    void visited(const QString &address);
    void asked(const QString &command);
private:
    QString m_path;
    QLocalServer m_server;
    QList<QLocalSocket *> m_listeners;
    QByteArray m_sound;
};
