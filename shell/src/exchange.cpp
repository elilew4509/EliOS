// SPDX-License-Identifier: GPL-2.0-or-later
#include "exchange.h"
#include "filework.h"
#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QNetworkInterface>
#include <QProcess>
#include <QRandomGenerator>
#include <QTimer>
#include <qrencode.h>

Exchange::Exchange(QObject *parent) : QObject(parent)
{
    auto *timer = new QTimer(this);
    timer->setInterval(3000);
    connect(timer, &QTimer::timeout, this, &Exchange::look);
    connect(this, &Exchange::changed, timer, [this, timer] { if (open() != timer->isActive()) open() ? timer->start() : timer->stop(); });
}

Exchange::~Exchange() { stop(); }

QString Exchange::cleaned(const QString &name)
{
    QString s = name.sliced(qMax(name.lastIndexOf('/'), name.lastIndexOf('\\')) + 1);
    s.removeIf([](QChar c) { return !c.isPrint() && !c.isSurrogate(); }); // also marks that turn the direction of writing around
    s = s.trimmed();
    while (s.startsWith('.'))
        s.removeFirst();
    while (s.toUtf8().size() > 200)
        s.remove(qMax<qsizetype>(0, s.size() - 12), 1); // not the ending
    return s.isEmpty() ? "file" : s;
}

void Exchange::start(const QStringList &files)
{
    stop();
    const QString downloads = QDir::homePath() + "/Downloads";
    QDir().mkpath(downloads);
    for (const QString &old : QDir(downloads).entryList({".elios-arriving-*"}, QDir::Dirs | QDir::Hidden)) // of an app that was ended by force
        QDir(downloads + '/' + old).removeRecursively();
    m_inbox = std::make_unique<QTemporaryDir>(downloads + "/.elios-arriving-XXXXXX"); // where a finished file only gets another name
    if (!m_inbox->isValid()) {
        m_problem = tr("Nothing can be written in Downloads.");
        emit changed();
        return;
    }
    static const char letters[] = "abcdefghijkmnpqrstuvwxyz23456789"; // 32 that can't be mistaken for each other
    for (int i = 0; i < 8; i++)
        m_code += letters[QRandomGenerator::system()->bounded(32)];
    QStringList a{"--unshare-user", "--unshare-pid", "--unshare-ipc", "--unshare-uts", "--unshare-cgroup-try", "--new-session", "--die-with-parent",
        "--ro-bind", "/usr", "/usr", "--symlink", "usr/bin", "/bin", "--symlink", "usr/lib", "/lib", "--proc", "/proc", "--dev", "/dev", "--tmpfs", "/tmp",
        "--bind", m_inbox->path(), "/inbox"}, inside;
    for (const QString &f : files)
        if (const QFileInfo i(f); i.isFile() && !inside.contains("/offered/" + i.fileName())) {
            inside << "/offered/" + i.fileName();
            a << "--ro-bind" << i.absoluteFilePath() << inside.last();
        }
    a << "--clearenv" << "--setenv" << "LANG" << "C.UTF-8" << "--" << qEnvironmentVariable("ELIOS_SYSROOT") + "/usr/libexec/elios/exchange" << m_code << "/inbox";
    auto *process = m_process = new QProcess(this);
    process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    process->setStandardInputFile(QProcess::nullDevice());
    connect(process, &QProcess::readyReadStandardOutput, this, [this, process] {
        while (process == m_process && process->canReadLine())
            hear(process->readLine().trimmed());
    });
    connect(process, &QProcess::finished, this, [this, process] {
        if (process != m_process)
            return;
        const QString why = m_problem.isEmpty() ? tr("It ended unexpectedly.") : m_problem;
        stop();
        m_problem = why;
        emit changed();
    });
    process->start("bwrap", a + inside);
    emit changed();
}

void Exchange::stop()
{
    if (auto *process = std::exchange(m_process, nullptr)) {
        process->disconnect(this);
        process->kill();
        process->waitForFinished(2000);
        process->deleteLater();
    }
    m_inbox.reset(); // with what was only half there
    m_address = m_code = m_picture = m_state = m_problem = QString();
    m_port = 0;
    emit changed();
}

void Exchange::look()
{
    QString best;
    int rank = 0;
    for (const QNetworkInterface &n : QNetworkInterface::allInterfaces()) {
        if (!n.flags().testFlags(QNetworkInterface::IsUp | QNetworkInterface::IsRunning) || n.flags().testFlag(QNetworkInterface::IsLoopBack))
            continue;
        const int r = n.name().startsWith("wl") ? 3 : n.name().startsWith("usb") ? 1 : 2; // the cable works, too
        for (const QNetworkAddressEntry &e : n.addressEntries())
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol && r > rank) {
                best = e.ip().toString() + ':' + QString::number(m_port);
                rank = r;
            }
    }
    if (!m_port || best == m_address)
        return;
    m_address = best;
    m_picture.clear();
    if (QRcode *q = best.isEmpty() ? nullptr : QRcode_encodeString8bit(("http://" + best + '/' + m_code).toLatin1(), 0, QR_ECLEVEL_M)) {
        QImage image(q->width + 8, q->width + 8, QImage::Format_RGB32); // the light edge belongs to it
        image.fill(Qt::white);
        for (int y = 0; y < q->width; y++)
            for (int x = 0; x < q->width; x++)
                if (q->data[y * q->width + x] & 1)
                    image.setPixel(x + 4, y + 4, 0xff000000);
        QRcode_free(q);
        QByteArray png;
        QBuffer buffer(&png);
        image.save(&buffer, "PNG");
        m_picture = "data:image/png;base64," + QString::fromLatin1(png.toBase64());
    }
    emit changed();
}

void Exchange::hear(const QByteArray &line)
{
    const QByteArray what = line.first(qMax<qsizetype>(0, line.indexOf(' ') < 0 ? line.size() : line.indexOf(' ')));
    const QString rest = QString::fromUtf8(line.sliced(qMin(line.size(), what.size() + 1)));
    if (what == "port") {
        m_port = rest.toInt();
        look();
    } else if (what == "at") {
        m_state = tr("%1 arrives: %2%").arg(cleaned(rest.section(' ', 1))).arg(rest.section(' ', 0, 0).toInt());
    } else if (what == "got") {
        // The program may have been taken over: what is there must be a file, and gets its name here.
        const QString from = m_inbox->filePath(QString::number(rest.section(' ', 0, 0).toInt())), name = cleaned(rest.section(' ', 1));
        const QFileInfo i(from);
        const QString to = i.isFile() && !i.isSymLink() ? FileWork::place(from, QDir::homePath() + "/Downloads", name) : QString();
        m_state = to.isEmpty() ? tr("%1 could not be kept.").arg(name) : tr("%1 is in Downloads.").arg(QFileInfo(to).fileName());
        if (!to.isEmpty())
            emit arrived(to);
    } else if (what == "taken") {
        m_state = tr("%1 was taken.").arg(cleaned(rest));
    } else if (what == "lost") {
        m_state = tr("The last file did not arrive completely.");
    } else if (what == "guessed") {
        m_problem = tr("Somebody tried many wrong codes, so it was stopped. Open it again for a new code.");
    }
    emit changed();
}
