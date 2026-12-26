// SPDX-License-Identifier: GPL-2.0-or-later
#include "screenshot.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>

void Screenshot::take()
{
    if (m_busy)
        return;
    m_busy = true;
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/Screenshots";
    QDir().mkpath(folder);
    const QString name = folder + "/Screenshot " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH.mm.ss");
    QString path = name + ".png";
    for (int n = 2; QFile::exists(path); n++)
        path = name + QString(" (%1).png").arg(n);
    auto *grim = new QProcess(this);
    grim->setProcessChannelMode(QProcess::ForwardedChannels);
    const auto end = [this, grim, path](bool good) {
        grim->deleteLater();
        m_busy = false;
        if (!good)
            QFile::remove(path); // half a picture, on a full disk
        emit taken(good ? path : QString());
    };
    connect(grim, &QProcess::finished, this, [end](int code, QProcess::ExitStatus status) { end(status == QProcess::NormalExit && code == 0); });
    connect(grim, &QProcess::errorOccurred, this, [end](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) end(false); });
    grim->start("grim", {"-l", "3", path});
}
