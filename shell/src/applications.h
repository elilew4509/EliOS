// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QUrl>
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
    // A website as an app of its own. Returns its id, or "" if the address is none of the web's.
    Q_INVOKABLE QString addSite(const QString &name, const QString &address);
    Q_INVOKABLE bool removeSite(const QString &id); // only what addSite() made
    static QString keepSite(const QString &name, const QString &address); // the same, before anybody looks at the list
    static QList<std::pair<QString, QString>> sites(); // name and address of those
    static QString siteEntry(const QString &id, const QString &name, const QUrl &address);
    Q_INVOKABLE bool launch(const QString &id, const QString &file = {});
    // Opens an address of the web with an app that takes one, and brings that app to the front if it is there already.
    Q_INVOKABLE bool visit(const QString &address, const QString &id = "web");
    Q_INVOKABLE QVariantList openers(const QString &file) const; // apps for this kind of file, best first
    Q_INVOKABLE void prefer(const QString &id, const QString &file); // from now on, first for this kind
    // file: one file the user opens with the app, which sees it read-only at inside(file).
    // look: for EliOS's own programs in the sandbox, the browser and Videos, which can't read the settings.
    // downloads: the browser and sites as apps may write there. films: Videos sees the folders with films, only to read.
    struct Limits { bool network = true, files = false; QString file = {}; bool light = false; QString css = {}; QString look = {}; bool downloads = false, films = false; };
    static QString inside(const QString &file);
    // Puts an app's command into a control group with limits for memory and processes, if the system has them.
    // large: for a browser, of which only one page at a time matters.
    static QStringList confine(const QString &id, const QStringList &command, bool large = false);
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
