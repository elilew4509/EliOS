// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QVariantMap>
#include <atomic>
#include <memory>

// What takes longer than a tap: copying, moving to another disk, unpacking, and packing. One at a time. The result grows under a
// hidden name beside its place and gets its own name when it is complete, so what is there under its name is never a half.
class FileWork : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY moved) // 0 to 1, or -1: unknown
public:
    explicit FileWork(QObject *parent = nullptr);
    ~FileWork() override;
    bool busy() const { return m_process || m_binding; }
    QString text() const { return m_text; }
    double progress() const { return m_progress; }
    Q_INVOKABLE static bool isArchive(const QString &path);
    Q_INVOKABLE void copy(const QString &path, const QString &folder);
    Q_INVOKABLE void move(const QString &path, const QString &folder);
    Q_INVOKABLE void unpack(const QString &path);
    Q_INVOKABLE void pack(const QStringList &paths); // of one folder, into a .zip beside them
    Q_INVOKABLE void bind(const QStringList &pictures); // a page each, into one PDF beside them
    // The user's own things (backup.h), into Downloads and from a file there.
    Q_INVOKABLE void backUp();
    Q_INVOKABLE void putBack(const QString &path);
    Q_INVOKABLE static QStringList backups(); // paths of those in Downloads, newest first
    Q_INVOKABLE void cancel();
    static QString freeName(const QString &folder, const QString &name, bool isFolder = false); // name, or "name (2).ext"
    static QString place(const QString &from, const QString &folder, const QString &name); // moved there under a free name; empty: not possible
    static qint64 sizeOf(const QString &path);
signals:
    void changed();
    void moved();
    void finished(const QString &error, const QString &path); // the new file or folder
    void isBack(const QVariantMap &what); // Backup::takeIn

private:
    QString begin(const QString &text, const QString &folder, const QString &name, bool isFolder);
    void open(const QString &archive);
    void run(const QString &program, const QStringList &arguments);
    void end(bool good);
    void look();
    void drop();
    void close(bool good); // the hidden file or folder gets its name, or goes
    std::shared_ptr<std::atomic<bool>> m_binding; // while a PDF is made in another thread; true: stop
    QProcess *m_process = nullptr;
    QTimer m_timer;
    QString m_text, m_part, m_target, m_source, m_error;
    std::unique_ptr<QTemporaryDir> m_small; // of a backup, while it is packed
    bool m_backing = false, m_remove = false, m_unpacking = false, m_cancelled = false;
    qint64 m_total = 0;
    double m_progress = -1;
};
