// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QFileSystemWatcher>
#include <QQmlPropertyMap>
#include <QTimer>

// The user's settings, as live QML properties shared by every EliOS process: writing one saves
// it, and the other processes see the change. File: ~/.config/elios/settings.conf
class Config : public QQmlPropertyMap {
    Q_OBJECT
public:
    explicit Config(QObject *parent = nullptr);
    static const QVariantMap &defaults();
    static Config *shared(); // the one that QML uses too
    void set(const QString &key, const QVariant &value); // for C++
    void look(const QString &how); // "green dark 24": from outside the sandbox, which hides the settings
    Q_INVOKABLE void reset(const QString &key);
    Q_INVOKABLE QStringList timeZones() const;
    Q_INVOKABLE QString currentZone() const; // the user's, or the one the installer set; "" if neither

signals:
    void updated(const QString &key); // by anyone: QML, C++ or another process

private:
    void load();
    void save();
    void applyTimeZone();
    QString m_path;
    QFileSystemWatcher m_watcher;
    QTimer m_saveTimer;
    QStringList m_dirty;
};
