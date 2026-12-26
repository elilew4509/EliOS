// SPDX-License-Identifier: GPL-2.0-or-later
#include "compositor.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

Compositor::Compositor(QObject *parent) : QObject(parent)
{
    connect(&m_socket, &QLocalSocket::readyRead, this, &Compositor::read);
    connect(&m_socket, &QLocalSocket::disconnected, qApp, [] { QCoreApplication::exit(1); });
    m_socket.connectToServer(qEnvironmentVariable("ELIOS_SOCKET"));
    if (!m_socket.waitForConnected(2000))
        qWarning("elios: no compositor socket; window control is off");
}

void Compositor::send(const QString &command)
{
    if (m_socket.state() == QLocalSocket::ConnectedState)
        m_socket.write(command.toUtf8() + '\n');
}

void Compositor::read()
{
    while (m_socket.canReadLine()) {
        const QJsonObject o = QJsonDocument::fromJson(m_socket.readLine()).object();
        const QString event = o["event"].toString(), value = o["value"].toString();
        if (event == "apps") {
            m_windows = o["apps"].toArray().toVariantList();
            m_active = o["active"].toInt();
            m_beside = o["beside"].toInt();
            emit windowsChanged();
        } else if (event == "action") {
            emit action(value);
        } else if (event == "key") {
            emit key(value);
        } else if (event == "locked") {
            if (value != "off" && m_pinNeeded != (value != "swipe")) { // first, so that the lock screen appears as the right one
                m_pinNeeded = !m_pinNeeded;
                emit pinNeededChanged();
            }
            if (m_locked != (value != "off")) {
                m_locked = !m_locked;
                emit lockedChanged();
            }
        } else if (event == "unlock") {
            emit unlockFailed(value);
        } else if (event == "typing") {
            emit typing(value == "on");
        } else if (event == "keyboard") {
            m_keyboard = value == "on";
            emit keyboardChanged();
        } else if (event == "text") {
            emit text(value);
        } else if (event == "words") {
            emit words(o.toVariantMap());
        } else if (event == "stats") {
            emit stats(o["frames"].toInt(), o["ms"].toDouble(), o["max_ms"].toDouble());
        } else if (event == "idle") {
            emit idle();
        } else if (event == "wake") {
            emit wake();
        }
    }
}
