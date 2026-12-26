// SPDX-License-Identifier: GPL-2.0-or-later
#include "report.h"
#include <QDateTime>
#include <QDir>
#include <QSaveFile>

Report::Report(QObject *parent) : QObject(parent)
{
    connect(&m_process, &QProcess::stateChanged, this, &Report::changed);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            m_error = tr("The report could not be made.");
            emit changed();
        }
    });
    connect(&m_process, &QProcess::finished, this, [this](int code) {
        const QByteArray text = m_process.readAllStandardOutput();
        const QString folder = QDir::homePath() + "/Documents";
        const QString path = folder + "/EliOS report " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH.mm.ss") + ".txt";
        QDir().mkpath(folder);
        QSaveFile file(path);
        if (code != 0 || text.isEmpty())
            m_error = tr("The report could not be made.");
        else if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit())
            m_error = tr("The report could not be saved in Documents.");
        else
            emit saved(path);
        emit changed();
    });
}

void Report::save()
{
    if (busy())
        return;
    m_error.clear();
    m_process.start("doas", {"-n", "/usr/libexec/elios/report"});
}
