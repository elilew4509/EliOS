// SPDX-License-Identifier: GPL-2.0-or-later
#include "storage.h"
#include <QDir>
#include <QFile>
#include <QHash>
#include <QStorageInfo>
#include <QThread>
#include <algorithm>
#include <filesystem>
#include <sys/stat.h>

namespace fs = std::filesystem;

static const char *const Folders[] = {"Documents", "Music", "Pictures", "Downloads"};
static const QString Apps = QStringLiteral(".local/share/elios/apps/"), Trash = QStringLiteral(".local/share/Trash/");

Storage::Storage(QObject *parent) : QObject(parent), m_home(QDir::homePath()), m_root(qEnvironmentVariable("ELIOS_SYSROOT")) {}

Storage::~Storage()
{
    m_stop = true;
    if (m_thread) {
        m_thread->wait();
        delete m_thread;
    }
}

Storage::Sizes Storage::measure(const QString &home, const std::atomic<bool> &stop)
{
    Sizes s;
    QHash<QString, qint64> folders, apps;
    struct stat top;
    if (stat(QFile::encodeName(home).constData(), &top) != 0)
        return s;
    std::error_code e;
    // Links are counted as links and never followed: nothing twice, nothing from outside.
    for (fs::recursive_directory_iterator it(fs::path(QFile::encodeName(home).toStdString()), fs::directory_options::skip_permission_denied, e), end; it != end; it.increment(e)) {
        if (e || stop)
            break;
        struct stat st;
        if (lstat(it->path().c_str(), &st) != 0)
            continue;
        if (st.st_dev != top.st_dev) { // something mounted there
            if (S_ISDIR(st.st_mode))
                it.disable_recursion_pending();
            continue;
        }
        // Blocks, as "du" counts. A file with several names counts for each of them only its share.
        const qint64 bytes = qint64(st.st_blocks) * 512 / (S_ISDIR(st.st_mode) ? 1 : qMax<qint64>(1, st.st_nlink));
        const QString path = QFile::decodeName(it->path().c_str()), rest = path.mid(home.size() + 1);
        s.all += bytes;
        if (rest.startsWith(Trash)) {
            s.trash += bytes;
            continue;
        }
        if (rest.startsWith(Apps)) {
            apps[rest.mid(Apps.size()).section('/', 0, 0)] += bytes;
            continue;
        }
        const QString first = rest.section('/', 0, 0);
        const bool known = std::any_of(std::begin(Folders), std::end(Folders), [&](const char *f) { return first == QLatin1String(f); });
        folders[known ? first : QString()] += bytes;
        if (S_ISREG(st.st_mode) && bytes >= 1 << 20 && !rest.startsWith('.') && !rest.contains("/.")) {
            s.largest << qMakePair(path, bytes);
            if (s.largest.size() > 200) {
                std::nth_element(s.largest.begin(), s.largest.begin() + 8, s.largest.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
                s.largest.resize(8);
            }
        }
    }
    const auto bySize = [](const auto &a, const auto &b) { return a.second != b.second ? a.second > b.second : a.first < b.first; };
    std::sort(s.largest.begin(), s.largest.end(), bySize);
    s.largest.resize(qMin<qsizetype>(8, s.largest.size()));
    for (const char *f : Folders)
        s.folders << qMakePair(QString::fromLatin1(f), folders.value(QString::fromLatin1(f)));
    s.folders << qMakePair(QString(), folders.value(QString()));
    for (auto it = apps.cbegin(); it != apps.cend(); ++it)
        s.apps << qMakePair(it.key(), it.value());
    std::sort(s.apps.begin(), s.apps.end(), bySize);
    return s;
}

bool Storage::emptyFolder(const QString &path)
{
    struct stat st;
    const QByteArray name = QFile::encodeName(path);
    if (lstat(name.constData(), &st) != 0)
        return true; // nothing there
    if (!S_ISDIR(st.st_mode))
        return false; // a link in its place leads elsewhere
    bool all = true;
    std::error_code e;
    QList<fs::path> inside;
    for (fs::directory_iterator it(fs::path(name.toStdString()), e), end; !e && it != end; it.increment(e))
        inside << it->path();
    for (const fs::path &p : std::as_const(inside)) {
        std::error_code error;
        fs::remove_all(p, error); // removes links, doesn't follow them
        all = all && !error;
    }
    return all && !e;
}

void Storage::start(std::function<QString()> first)
{
    if (m_thread)
        return;
    m_error.clear();
    m_thread = QThread::create([this, first, home = m_home] {
        const QString error = first ? first() : QString();
        const Sizes sizes = measure(home, m_stop);
        const QStorageInfo disk(home);
        QMetaObject::invokeMethod(this, [=, this] {
            m_thread->wait();
            m_thread->deleteLater();
            m_thread = nullptr;
            m_sizes = sizes;
            m_total = disk.bytesTotal();
            m_free = disk.bytesAvailable();
            m_error = error;
            m_known = true;
            emit changed();
        }, Qt::QueuedConnection);
    });
    m_thread->start(QThread::LowPriority);
    emit changed();
}

void Storage::refresh() { start({}); }

void Storage::emptyTrash()
{
    start([path = m_home + '/' + Trash] {
        const bool files = emptyFolder(path + "files"), info = emptyFolder(path + "info");
        QFile::remove(path + "directorysizes");
        return files && info ? QString() : tr("Not everything in the trash could be deleted.");
    });
}

void Storage::clearApp(const QString &id)
{
    if (id.isEmpty() || id.contains('/') || id.startsWith('.'))
        return;
    QFile group(m_root + "/sys/fs/cgroup/elios/apps/" + id + "/cgroup.events");
    if (group.open(QIODevice::ReadOnly) && group.readAll().contains("populated 1")) {
        m_error = tr("The app is running. Close it first.");
        emit changed();
        return;
    }
    start([path = m_home + '/' + Apps + id] {
        // The folder itself goes, too: Applications makes it again at the app's next start.
        return emptyFolder(path) && QDir().rmdir(path) ? QString() : tr("Not everything of this app could be deleted.");
    });
}

QVariantList Storage::folders() const
{
    QVariantList out;
    for (const auto &[name, bytes] : m_sizes.folders)
        out << QVariantMap{{"name", name}, {"path", name.isEmpty() ? QString() : m_home + '/' + name}, {"bytes", double(bytes)}};
    return out;
}

QVariantList Storage::apps() const
{
    QVariantList out;
    for (const auto &[id, bytes] : m_sizes.apps)
        out << QVariantMap{{"id", id}, {"bytes", double(bytes)}};
    return out;
}

QVariantList Storage::largest() const
{
    QVariantList out;
    for (const auto &[path, bytes] : m_sizes.largest)
        out << QVariantMap{{"path", path}, {"name", path.section('/', -1)}, {"bytes", double(bytes)}};
    return out;
}
