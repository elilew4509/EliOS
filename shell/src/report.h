// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QProcess>

// Saves what the root helper "report" collects in the user's Documents.
class Report : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit Report(QObject *parent = nullptr);
    bool busy() const { return m_process.state() != QProcess::NotRunning; }
    QString error() const { return m_error; }
    Q_INVOKABLE void save();

signals:
    void changed();
    void saved(const QString &path);

private:
    QString m_error;
    QProcess m_process;
};
