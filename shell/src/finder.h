// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <atomic>
#include <memory>

// What the search on the home screen finds beside the apps: notes by their text, and files by their name.
// A thread of its own reads the disk, so that typing never waits. Nothing is indexed: that would cost memory and battery all day.
class Finder : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged) // what is found may not belong to this text yet
    Q_PROPERTY(QVariantList found READ found NOTIFY foundChanged) // {kind: "note" or "file", title, detail, path}
public:
    explicit Finder(QObject *parent = nullptr);
    ~Finder() override;
    QString text() const { return m_text; }
    void setText(const QString &text);
    bool busy() const { return m_busy; }
    Q_INVOKABLE bool ask(const QString &app, const QString &what) const; // see Asked
    QVariantList found() const { return m_found; }
    static QVariantList search(const QString &home, const QString &text, const std::atomic_bool &stop);

signals:
    void textChanged();
    void foundChanged();
    void busyChanged();

private:
    void begin();
    void end();
    void setBusy(bool on);
    bool m_busy = false;
    QString m_text;
    QVariantList m_found;
    QTimer m_wait;
    std::shared_ptr<std::atomic_bool> m_stop; // of the search that runs
};

// A word from the shell to an app about what to show: a page, a day, a note. The app may be open already, and then
// arguments don't reach it. It lies in the runtime folder, which apps in the sandbox can't see, until the app is in front.
class Asked : public QObject {
    Q_OBJECT
public:
    explicit Asked(QObject *parent = nullptr);
    static bool leave(const QString &app, const QString &what);
    static QString take(const QString &app); // "" if there is nothing, or it is old

signals:
    void came(const QString &what);
};
