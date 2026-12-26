// SPDX-License-Identifier: GPL-2.0-or-later
#include "filework.h"
#include "backup.h"
#include "letter.h"
#include "paper.h"
#include "pictures.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QPointer>
#include <QRegularExpression>
#include <QStorageInfo>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/stat.h>
#include <unistd.h>

static constexpr qint64 KEEP_FREE = 200 << 20; // a small file can unpack to more than any disk holds

static bool exists(const QString &path) { return QFileInfo::exists(path) || QFileInfo(path).isSymLink(); }

// Never over something that is there, not even if it has just appeared.
static bool renameTo(const QString &from, const QString &to)
{
    const QByteArray a = QFile::encodeName(from), b = QFile::encodeName(to);
    if (!renameat2(AT_FDCWD, a, AT_FDCWD, b, RENAME_NOREPLACE))
        return true;
    return errno == EINVAL && !exists(to) && !::rename(a, b); // FAT and others don't know the flag
}

static bool removeAll(const QString &path)
{
    const QFileInfo i(path);
    return i.isDir() && !i.isSymLink() ? QDir(path).removeRecursively() : QFile::remove(path);
}

FileWork::FileWork(QObject *parent) : QObject(parent)
{
    m_timer.setInterval(500);
    connect(&m_timer, &QTimer::timeout, this, &FileWork::look);
}

FileWork::~FileWork() { drop(); }

// Where the ending begins. ".tar.gz" stays together, and a hidden file's name is no ending.
static qsizetype stem(const QString &name)
{
    static const QRegularExpression ending(R"((\.tar)?\.[^. ]+$)", QRegularExpression::CaseInsensitiveOption);
    const qsizetype at = name.lastIndexOf(ending);
    return at > 0 ? at : name.size();
}

QString FileWork::freeName(const QString &folder, const QString &name, bool isFolder)
{
    QString path = folder + '/' + name;
    const qsizetype dot = isFolder ? name.size() : stem(name);
    for (int n = 2; exists(path); n++)
        path = folder + '/' + name.first(dot) + QString(" (%1)").arg(n) + name.sliced(dot);
    return path;
}

QString FileWork::place(const QString &from, const QString &folder, const QString &name)
{
    for (int tries = 0; tries < 5; tries++)
        if (const QString to = freeName(folder, name); renameTo(from, to))
            return to;
    return {};
}

qint64 FileWork::sizeOf(const QString &path)
{
    struct stat s;
    if (lstat(QFile::encodeName(path), &s))
        return 0;
    if (!S_ISDIR(s.st_mode))
        return s.st_size;
    qint64 sum = 0;
    QDirIterator it(path, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext())
        if (const QFileInfo i = it.nextFileInfo(); !i.isDir() && !i.isSymLink())
            sum += i.size();
    return sum;
}

bool FileWork::isArchive(const QString &path)
{
    static const QRegularExpression ending(R"(\.(zip|7z|rar|tar|tgz|tbz2?|txz|tzst|tar\.(gz|bz2|xz|zst|lz|lzma))$)", QRegularExpression::CaseInsensitiveOption);
    return ending.match(path).hasMatch();
}

// Returns the hidden name to write to; empty if that can't begin.
QString FileWork::begin(const QString &text, const QString &folder, const QString &name, bool isFolder)
{
    if (busy())
        return {};
    m_target = freeName(folder, name, isFolder);
    m_part = freeName(folder, ".elios-part");
    m_text = text;
    m_error.clear();
    m_backing = m_remove = m_unpacking = m_cancelled = false;
    m_total = 0;
    m_progress = -1;
    return m_part;
}

void FileWork::run(const QString &program, const QStringList &arguments)
{
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::ForwardedChannels);
    m_process->setStandardInputFile(QProcess::nullDevice()); // nobody could answer a question about a password
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) { end(status == QProcess::NormalExit && code == 0); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) end(false); });
    m_timer.start();
    emit changed();
    emit moved();
    m_process->start(program, arguments);
}

void FileWork::copy(const QString &path, const QString &folder)
{
    const QFileInfo from(path);
    if (busy())
        return;
    if (from.isDir() && (QDir(folder).canonicalPath() + '/').startsWith(from.canonicalFilePath() + '/')) {
        emit finished(tr("A folder can't be put into itself."), {});
        return;
    }
    const qint64 size = sizeOf(path);
    if (size > QStorageInfo(folder).bytesAvailable()) {
        emit finished(tr("There is not enough room for it."), {});
        return;
    }
    begin(tr("Copying %1").arg(from.fileName()), folder, from.fileName(), from.isDir());
    m_total = size;
    m_source = path;
    run("cp", {"-a", "--", path, m_part});
}

void FileWork::move(const QString &path, const QString &folder)
{
    const QFileInfo from(path);
    if (busy() || QDir(folder) == from.dir())
        return;
    if (from.isDir() && !from.isSymLink() && (QDir(folder).canonicalPath() + '/').startsWith(from.canonicalFilePath() + '/')) {
        emit finished(tr("A folder can't be put into itself."), {});
        return;
    }
    const QString to = freeName(folder, from.fileName(), from.isDir());
    if (renameTo(path, to)) {
        emit finished({}, to);
        return;
    }
    if (errno != EXDEV) {
        emit finished(tr("It could not be moved."), {});
        return;
    }
    copy(path, folder); // onto another disk
    if (busy()) {
        m_remove = true;
        m_text = tr("Moving %1").arg(from.fileName());
        emit changed();
    }
}

// Archives come from anywhere, and their readers have had many holes: bsdtar sees the archive and the new folder, and nothing else.
static QStringList confined(const QStringList &binds, const QStringList &command)
{
    return QStringList{"--unshare-user", "--unshare-pid", "--unshare-ipc", "--unshare-uts", "--unshare-net", "--unshare-cgroup-try", "--new-session", "--die-with-parent",
        "--ro-bind", "/usr", "/usr", "--symlink", "usr/bin", "/bin", "--symlink", "usr/lib", "/lib", "--proc", "/proc", "--dev", "/dev", "--tmpfs", "/tmp"} + binds +
        QStringList{"--clearenv", "--setenv", "PATH", "/usr/bin", "--setenv", "LANG", "C.UTF-8", "--"} + command;
}

void FileWork::unpack(const QString &path)
{
    const QFileInfo from(path);
    const QString name = from.fileName().first(stem(from.fileName()));
    if (begin(tr("Unpacking %1").arg(from.fileName()), from.absolutePath(), name, true).isEmpty())
        return;
    if (!QDir().mkdir(m_part)) {
        emit finished(tr("Nothing can be written in this folder."), {});
        return;
    }
    open(from.absoluteFilePath());
}

void FileWork::open(const QString &archive)
{
    m_unpacking = true;
    run("bwrap", confined({"--ro-bind", archive, "/archive", "--bind", m_part, "/new", "--chdir", "/new"},
        {"bsdtar", "-x", "--no-same-owner", "--no-same-permissions", "--no-xattrs", "--no-acls", "--no-fflags", "-f", "/archive"}));
}

void FileWork::bind(const QStringList &pictures)
{
    if (busy() || pictures.isEmpty())
        return;
    const QFileInfo first(pictures[0]);
    const QString folder = QFileInfo(first.path()).isWritable() ? first.path() : QDir::homePath() + "/Downloads";
    begin(tr("Making a PDF"), folder, (pictures.size() == 1 ? first.completeBaseName() : first.dir().dirName()) + ".pdf", false);
    m_binding = std::make_shared<std::atomic<bool>>(false);
    m_progress = 0;
    emit changed();
    emit moved();
    // Where pictures are decoded anyway, one after the other: this waits for no other thread.
    Pictures::shared()->later([self = QPointer<FileWork>(this), stop = m_binding, pictures, part = m_part] {
        const auto tell = [&](const std::function<void(FileWork *)> &what) {
            QMetaObject::invokeMethod(qApp, [self, stop, what] { if (self && self->m_binding == stop) what(self); });
        };
        QString error;
        const bool good = Paper::bind(int(pictures.size()), [&](int n, QSize box) {
            if (*stop)
                return QImage();
            tell([n, all = pictures.size()](FileWork *w) { w->m_progress = double(n) / double(all); emit w->moved(); });
            const int fd = ::open(QFile::encodeName(pictures[n]).constData(), O_RDONLY | O_CLOEXEC | O_NONBLOCK); // a pipe with that name would wait forever
            const QImage picture = fd < 0 ? QImage() : Pictures::shared()->decode(fd, box, false);
            if (picture.isNull()) // a page that is missing must not go unnoticed
                error = tr("%1 can't be read, so no PDF was made.").arg(QFileInfo(pictures[n]).fileName());
            return picture;
        }, part, letterPaper());
        if (*stop)
            QFile::remove(part);
        tell([good, error](FileWork *w) {
            w->m_binding.reset();
            w->m_error = error;
            w->close(good && !w->m_cancelled);
        });
    });
}

void FileWork::backUp()
{
    if (busy())
        return;
    const QString home = QDir::homePath(), downloads = home + "/Downloads";
    QDir().mkpath(downloads);
    m_small = std::make_unique<QTemporaryDir>();
    qint64 size = 0;
    QStringList what{"-C", m_small->path(), "EliOS", "-C", home};
    for (const QString &f : Backup::FOLDERS)
        if (QFileInfo(home + '/' + f).isDir()) {
            what << f;
            size += sizeOf(home + '/' + f);
        }
    if (!m_small->isValid() || !Backup::collect(m_small->path()) || size + KEEP_FREE > QStorageInfo(downloads).bytesAvailable()) {
        m_small.reset();
        emit finished(tr("There is not enough room for it."), {});
        return;
    }
    begin(tr("Backing up"), downloads, Backup::name(), false);
    m_total = size;
    // Links are left out when it is put back, so they need not be in it; what is behind them would be in it twice.
    run("bsdtar", QStringList{"-c", "--format", "zip", "--exclude", ".elios-*", "-f", m_part} + what);
}

void FileWork::putBack(const QString &path)
{
    if (busy())
        return;
    begin(tr("Putting back"), QDir::homePath(), "EliOS backup", true);
    if (!QDir().mkdir(m_part)) {
        emit finished(tr("Nothing can be written in this folder."), {});
        return;
    }
    m_backing = true;
    open(QFileInfo(path).absoluteFilePath());
}

QStringList FileWork::backups()
{
    QStringList out;
    for (const QFileInfo &i : QDir(QDir::homePath() + "/Downloads").entryInfoList({"EliOS backup*.zip"}, QDir::Files | QDir::Readable, QDir::Time))
        out << i.filePath();
    return out;
}

void FileWork::pack(const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    const QFileInfo from(paths.first());
    // Several are named after their folder.
    const QString name = paths.size() > 1 ? (QDir(from.absolutePath()) == QDir::home() ? tr("Files") : from.dir().dirName())
        : from.isDir() ? from.fileName() : from.fileName().first(stem(from.fileName()));
    if (begin(tr("Packing %1").arg(paths.size() > 1 ? tr("%n files", nullptr, int(paths.size())) : from.fileName()), from.absolutePath(), name + ".zip", false).isEmpty())
        return;
    QStringList names;
    for (const QString &p : paths)
        names << "./" + QFileInfo(p).fileName();
    // "./": a name that begins with @ or - would mean something else to bsdtar.
    run("bsdtar", QStringList{"-c", "--format", "zip", "-f", m_part, "-C", from.absolutePath()} + names);
}

void FileWork::look()
{
    if (m_total > 0) {
        m_progress = std::min(1.0, double(sizeOf(m_part)) / m_total);
        emit moved();
    }
    if (QStorageInfo(QFileInfo(m_part).absolutePath()).bytesAvailable() < KEEP_FREE && m_total == 0 && m_error.isEmpty()) {
        m_error = tr("There is not enough room for it.");
        m_process->kill();
    }
}

// Links that lead out of the new folder would show something else under an innocent name.
static void cutLinks(const QString &folder)
{
    const QString inside = QDir(folder).canonicalPath() + '/';
    QStringList bad;
    QDirIterator it(folder, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext())
        if (const QFileInfo i = it.nextFileInfo(); i.isSymLink() && !i.canonicalFilePath().startsWith(inside))
            bad << i.absoluteFilePath();
    for (const QString &path : std::as_const(bad))
        QFile::remove(path);
}

void FileWork::end(bool good)
{
    m_timer.stop();
    m_process->deleteLater();
    m_process = nullptr;
    m_small.reset();
    if (good && m_backing) {
        cutLinks(m_part);
        const QVariantMap what = Backup::takeIn(m_part, QDir::homePath());
        removeAll(m_part);
        m_part.clear();
        emit changed();
        emit isBack(what);
        return;
    }
    if (good && m_unpacking) {
        cutLinks(m_part);
        // A folder that holds nothing but a folder of the same name is one too many.
        const QStringList inside = QDir(m_part).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        if (inside == QStringList{QFileInfo(m_target).fileName()} && QFileInfo(m_part + '/' + inside[0]).isDir() && renameTo(m_part + '/' + inside[0], m_target)) {
            QDir().rmdir(m_part);
            m_part.clear();
        }
    }
    close(good);
}

void FileWork::close(bool good)
{
    if (good && !m_part.isEmpty())
        good = renameTo(m_part, m_target);
    if (good && m_remove && !removeAll(m_source))
        m_error = tr("It was copied, but the original could not be removed.");
    if (!good) {
        removeAll(m_part);
        if (m_error.isEmpty() && !m_cancelled)
            m_error = m_unpacking ? tr("This could not be unpacked. It is damaged, or needs a password.") : tr("That did not work. Is there room left?");
    }
    m_part.clear();
    emit changed();
    emit finished(m_error, good ? m_target : QString());
}

void FileWork::cancel()
{
    m_cancelled = true;
    if (m_binding)
        *m_binding = true;
    if (m_process)
        m_process->kill();
}

void FileWork::drop()
{
    if (m_binding) {
        *m_binding = true;
        removeAll(m_part);
    }
    if (!m_process)
        return;
    m_process->disconnect(this);
    m_process->kill();
    m_process->waitForFinished(2000);
    removeAll(m_part);
}
