// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QVariantList>
#include <atomic>
#include <functional>

class QThread;

// Where the storage went, for Settings. It looks through the user's folders on a thread of its own.
class Storage : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool known READ known NOTIFY changed)       // looked at least once
    Q_PROPERTY(double total READ total NOTIFY changed)     // bytes
    Q_PROPERTY(double free READ free NOTIFY changed)
    Q_PROPERTY(double system READ system NOTIFY changed)   // EliOS and installed apps: all that isn't the user's
    Q_PROPERTY(double trash READ trash NOTIFY changed)
    Q_PROPERTY(QVariantList folders READ folders NOTIFY changed) // {name, path, bytes}; path "" is everything else
    Q_PROPERTY(QVariantList apps READ apps NOTIFY changed)       // {id, bytes}: what apps in the sandbox keep, largest first
    Q_PROPERTY(QVariantList largest READ largest NOTIFY changed) // {path, name, bytes}: files of 1 MB and more
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    struct Sizes { // in bytes on the disk
        qint64 all = 0, trash = 0;
        QList<QPair<QString, qint64>> folders; // by name; "" is what lies in none of them
        QList<QPair<QString, qint64>> apps, largest;
    };
    explicit Storage(QObject *parent = nullptr);
    ~Storage() override;
    bool busy() const { return m_thread; }
    bool known() const { return m_known; }
    double total() const { return m_total; }
    double free() const { return m_free; }
    double system() const { return qMax(0.0, m_total - m_free - m_sizes.all); }
    double trash() const { return m_sizes.trash; }
    QVariantList folders() const;
    QVariantList apps() const;
    QVariantList largest() const;
    QString error() const { return m_error; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void emptyTrash();              // for good
    Q_INVOKABLE void clearApp(const QString &id); // what this app keeps, for good. Not while it runs.
    static Sizes measure(const QString &home, const std::atomic<bool> &stop);
    static bool emptyFolder(const QString &path); // links in it go, what they lead to stays

signals:
    void changed();

private:
    void start(std::function<QString()> first); // on the thread, before measuring; returns an error text
    QString m_home, m_root, m_error;
    Sizes m_sizes;
    double m_total = 0, m_free = 0;
    bool m_known = false;
    QThread *m_thread = nullptr;
    std::atomic<bool> m_stop = false;
};
