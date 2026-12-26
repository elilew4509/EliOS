// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "websound.h"
#include <QDBusServiceWatcher>
#include <QMap>
#include <QObject>
#include <QVariantMap>

// The shell's view of whatever plays: Music, or another player of EliOS's own (MPRIS on the session bus, to which
// sandboxed apps have no way), and the browsers (websound.h). One at a time: who begins to play silences the others.
class NowPlaying : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString artist READ artist NOTIFY changed)
    Q_PROPERTY(QString app READ app NOTIFY changed) // its desktop file
    Q_PROPERTY(bool list READ list NOTIFY changed) // it knows a next and a previous one
    Q_PROPERTY(QStringList browsers READ browsers WRITE setBrowsers NOTIFY changed) // those that are open
public:
    explicit NowPlaying(QObject *parent = nullptr);
    bool available() const { return !now().state.isEmpty(); }
    bool playing() const { return now().state == "Playing"; }
    QString title() const { return now().title; }
    QString artist() const { return now().artist; }
    QString app() const { return m_now.isEmpty() ? now().app : m_now; }
    bool list() const { return m_now.isEmpty(); }
    QStringList browsers() const { return m_browsers; }
    void setBrowsers(const QStringList &ids);
    Q_INVOKABLE void send(const QString &command); // PlayPause, Play, Pause, Next, Previous

signals:
    void changed();

private slots:
    void propertiesChanged(const QString &interface, const QVariantMap &values, const QStringList &invalidated);

private:
    struct Source { QString state, title, artist, app; };
    Source now() const { return m_sources.value(m_now); }
    void follow(const QString &service);
    void take(const QVariantMap &values);
    void set(const QString &id, const Source &s); // id: "" for the bus, or the browser's
    void send(const QString &id, const QString &command);
    QDBusServiceWatcher m_watcher;
    WebSound m_web;
    QString m_service, m_now;
    Source m_bus;                    // all that the bus said, playing or not
    QMap<QString, Source> m_sources; // those that play or are paused
    QStringList m_browsers;
};
