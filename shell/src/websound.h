// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QHash>
#include <QLocalSocket>
#include <QObject>
#include <QStringList>

// Browsers and websites as apps can't reach the session bus, so they can't say there what they play. But each listens in its
// own folder for addresses (web/doorbell.h), and there the shell asks. What comes back is from the sandbox: text to show, no more.
class WebSound : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    void watch(const QStringList &ids); // the browsers that are open now
    void send(const QString &id, const QString &command);
    static int reach(const QString &home, const QString &id); // a descriptor of the socket's folder; follows no links; -1 if it isn't there

signals:
    void told(const QString &id, const QString &state, const QString &title, const QString &from); // state: Playing, Paused or ""

private:
    void call(const QString &id, int tries);
    QHash<QString, QLocalSocket *> m_open;
    QStringList m_ids;
};
