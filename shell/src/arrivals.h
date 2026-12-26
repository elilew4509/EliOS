// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QSet>
#include <QTimer>

// What arrives in ~/Downloads while a browser runs. The browser itself, in its sandbox, has no way to have a file opened
// or to say anything to the shell; the shell looks, and the user decides.
class Arrivals : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY watchingChanged)
public:
    explicit Arrivals(QObject *parent = nullptr);
    bool watching() const { return !m_watcher.directories().isEmpty(); }
    void setWatching(bool on);
signals:
    void watchingChanged();
    void arrived(const QString &path, int more); // the newest; more: how many others came with it
private:
    QSet<QString> names() const;
    QFileSystemWatcher m_watcher;
    QSet<QString> m_known;
    QTimer m_calm;
};
