// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QObject>
#include <QStandardPaths>

// One browser per app: two engines on the same cookies would harm them. Started again with an address, the second one
// hands it to the first and ends. The socket lies in the app's own home, where no other app can reach it.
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
            connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
            connect(s, &QLocalSocket::readyRead, this, [this, s] {
                if (s->canReadLine())
                    if (const QString address = QString::fromUtf8(s->readLine(8192)).trimmed(); address.startsWith("https://") || address.startsWith("http://"))
                        emit visited(address);
            });
        });
        m_server.listen(m_path);
    }
signals:
    void visited(const QString &address);
private:
    QString m_path;
    QLocalServer m_server;
};
