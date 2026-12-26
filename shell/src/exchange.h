// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QStringList>
#include <QTemporaryDir>
#include <memory>

class QProcess;

// Files over Wi-Fi, while a page of Files is open: starts the web server for it (exchange/exchange.cpp) in its sandbox, and
// moves what arrives into Downloads.
class Exchange : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool open READ open NOTIFY changed)
    Q_PROPERTY(QString address READ address NOTIFY changed) // "192.168.1.20:8080"; empty: there is no network
    Q_PROPERTY(QString code READ code NOTIFY changed)
    Q_PROPERTY(QString picture READ picture NOTIFY changed) // the whole address as a QR code
    Q_PROPERTY(QString state READ state NOTIFY changed)     // what happens or happened last
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
public:
    explicit Exchange(QObject *parent = nullptr);
    ~Exchange() override;
    bool open() const { return m_process; }
    QString address() const { return m_address; }
    QString code() const { return m_code; }
    QString picture() const { return m_picture; }
    QString state() const { return m_state; }
    QString problem() const { return m_problem; }
    Q_INVOKABLE void start(const QStringList &files); // folders can't be offered
    Q_INVOKABLE void stop();
    static QString cleaned(const QString &name); // a name that a stranger gave a file
signals:
    void changed();
    void arrived(const QString &path);
private:
    void hear(const QByteArray &line);
    void look(); // which address the iPad has now
    QProcess *m_process = nullptr;
    std::unique_ptr<QTemporaryDir> m_inbox;
    QString m_address, m_code, m_picture, m_state, m_problem;
    int m_port = 0;
};
