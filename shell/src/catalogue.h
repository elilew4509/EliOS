// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QFileSystemWatcher>
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QVariantList>

// Apps that can be installed (system/overlay/usr/share/elios/catalogue), by the root helper "apps".
class Catalogue : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    Q_PROPERTY(QString busy READ busy NOTIFY changed)         // key of the app being installed or removed
    Q_PROPERTY(double progress READ progress NOTIFY changed)  // 0 to 1
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit Catalogue(QObject *parent = nullptr);
    QVariantList list() const { return m_list; }
    QString busy() const { return m_busy; }
    double progress() const { return m_progress; }
    QString error() const { return m_error; }
    Q_INVOKABLE void install(const QString &key) { run("install", key); }
    Q_INVOKABLE void remove(const QString &key) { run("remove", key); }
    static QVariantList entries(); // what is on the disk now
    static QVariantList parse(const QString &text, const QStringList &world);
    static double progressIn(const QString &line); // "(3/40) Installing x"; below 0 if there is none

signals:
    void changed();

private:
    void load();
    void run(const QString &what, const QString &key);
    QString m_root, m_busy, m_error, m_last;
    double m_progress = 0;
    QVariantList m_list;
    QProcess m_process;
    QLocalSocket m_awake; // open while busy: the screen, and with it the network, stays on
    QFileSystemWatcher m_watcher;
};
