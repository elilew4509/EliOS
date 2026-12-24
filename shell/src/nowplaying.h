// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QDBusServiceWatcher>
#include <QObject>
#include <QVariantMap>

// The shell's view of whatever plays (MPRIS on the session bus): Music, or another player of
// EliOS's own. Sandboxed apps have no way to that bus.
class NowPlaying : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString artist READ artist NOTIFY changed)
    Q_PROPERTY(QString app READ app NOTIFY changed) // its desktop file
public:
    explicit NowPlaying(QObject *parent = nullptr);
    bool available() const { return m_state == "Playing" || m_state == "Paused"; }
    bool playing() const { return m_state == "Playing"; }
    QString title() const { return m_title; }
    QString artist() const { return m_artist; }
    QString app() const { return m_app; }
    Q_INVOKABLE void send(const QString &command); // PlayPause, Play, Pause, Next, Previous

signals:
    void changed();

private slots:
    void propertiesChanged(const QString &interface, const QVariantMap &values, const QStringList &invalidated);

private:
    void follow(const QString &service);
    void take(const QVariantMap &values);
    QDBusServiceWatcher m_watcher;
    QString m_service, m_state, m_title, m_artist, m_app;
};
