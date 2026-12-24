// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>

// The screen lock's PIN. Only helpers/pin.c, as root, sees or changes it.
class Pin : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool isSet READ isSet NOTIFY isSetChanged)
public:
    explicit Pin(QObject *parent = nullptr);
    bool isSet() const { return m_set; }
    Q_INVOKABLE void set(const QString &present, const QString &next);
    Q_INVOKABLE void clear(const QString &present);

signals:
    void isSetChanged();
    void finished(const QString &answer); // ok, wrong, wait SECONDS, or anything else: failed

private:
    void run(const QString &command, const QByteArray &input);
    void look();
    QString m_dir;
    bool m_set = false;
    QFileSystemWatcher m_watcher;
    QProcess m_process;
};
