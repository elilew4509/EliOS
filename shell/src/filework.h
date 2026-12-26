// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QProcess>
#include <QTimer>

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
    bool busy() const { return m_process != nullptr; }
    QString text() const { return m_text; }
    double progress() const { return m_progress; }
    Q_INVOKABLE static bool isArchive(const QString &path);
    Q_INVOKABLE void copy(const QString &path, const QString &folder);
    Q_INVOKABLE void move(const QString &path, const QString &folder);
    Q_INVOKABLE void unpack(const QString &path);
    Q_INVOKABLE void pack(const QStringList &paths); // of one folder, into a .zip beside them
    Q_INVOKABLE void cancel();
    static QString freeName(const QString &folder, const QString &name, bool isFolder = false); // name, or "name (2).ext"
    static QString place(const QString &from, const QString &folder, const QString &name); // moved there under a free name; empty: not possible
    static qint64 sizeOf(const QString &path);
signals:
    void changed();
    void moved();
    void finished(const QString &error, const QString &path); // the new file or folder

private:
    QString begin(const QString &text, const QString &folder, const QString &name, bool isFolder);
    void run(const QString &program, const QStringList &arguments);
    void end(bool good);
    void look();
    void drop();
    QProcess *m_process = nullptr;
    QTimer m_timer;
    QString m_text, m_part, m_target, m_source, m_error;
    bool m_remove = false, m_unpacking = false, m_cancelled = false;
    qint64 m_total = 0;
    double m_progress = -1;
};
