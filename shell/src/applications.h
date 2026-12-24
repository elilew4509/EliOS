// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantList>

// Installed apps, from freedesktop .desktop files.
class Applications : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
public:
    explicit Applications(QObject *parent = nullptr);
    QVariantList list() const { return m_list; }
    Q_INVOKABLE QVariantMap find(const QString &id) const; // by desktop id or window app_id
    Q_INVOKABLE QVariantList search(const QString &text) const;
    Q_INVOKABLE bool launch(const QString &id, const QString &file = {});
    Q_INVOKABLE QVariantList openers(const QString &file) const; // apps for this kind of file, best first
    Q_INVOKABLE void prefer(const QString &id, const QString &file); // from now on, first for this kind
    // file: one file the user opens with the app, which sees it read-only at inside(file).
    struct Limits { bool network = true, files = false; QString file = {}; bool light = false; QString css = {}; };
    static QString inside(const QString &file);
    // Puts an app's command into a control group with limits for memory and processes, if the system has them.
    static QStringList confine(const QString &id, const QStringList &command);
    static QByteArray soundFilter(); // a seccomp program
    // The command that runs an app in its sandbox: a private home, a read-only system, the guests' display.
    static QStringList sandbox(const QString &id, const QStringList &command, Limits limits, const QString &home,
                               const QString &runtime, const QString &display);
    // Empty if malformed. Field codes for files and URLs stand for the file, the others for nothing.
    static QStringList parseExec(const QString &exec, const QString &file = {});

signals:
    void changed();
    // The last process of an app in the sandbox is gone. outOfMemory: the kernel ended it at its limit.
    void ended(const QString &id, bool outOfMemory);

private:
    void scan();
    void groupChanged(const QString &events);
    static int kills(const QString &group);
    QVariantList m_list;
    QFileSystemWatcher m_watcher, m_groups;
    QHash<QString, int> m_kills; // of each group when its app was started
    QTimer m_timer;
};
