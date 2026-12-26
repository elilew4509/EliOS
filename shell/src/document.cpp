// SPDX-License-Identifier: GPL-2.0-or-later
#include "document.h"
#include "config.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <fcntl.h>
#include <unistd.h>

constexpr qint64 MOST = 40'000'000; // pixels in one picture

static QString historyFile() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/elios/reader.json"; }

static QJsonObject history()
{
    QFile f(historyFile());
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

Document *Document::shared()
{
    static auto *one = new Document;
    return one;
}

Document::Document(QObject *parent) : QObject(parent)
{
    m_process.setStandardErrorFile(QProcess::nullDevice());
    m_patience.setSingleShot(true);
    m_patience.setInterval(30000);
    connect(&m_patience, &QTimer::timeout, &m_process, &QProcess::kill);
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &Document::read);
    connect(&m_process, &QProcess::finished, this, &Document::ended);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) ended(); });
}

Document::~Document()
{
    m_process.disconnect(this);
    m_process.kill();
    m_process.waitForFinished(1000);
}

bool Document::start(QProcess *process, const QString &file, const QStringList &arguments, const QString &program)
{
    const int fd = ::open(QFile::encodeName(file).constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    process->setProgram("bwrap");
    process->setArguments(confined(program) + arguments);
    process->setChildProcessModifier([fd] { fd == 3 ? fcntl(3, F_SETFD, 0) : dup2(fd, 3); });
    process->start();
    const bool started = process->waitForStarted(5000);
    ::close(fd);
    return started;
}

QStringList Document::confined(const QString &program)
{
    return {"--unshare-user", "--unshare-pid", "--unshare-ipc", "--unshare-uts", "--unshare-net", "--unshare-cgroup-try",
        "--new-session", "--die-with-parent", "--ro-bind", "/usr", "/usr", "--symlink", "usr/bin", "/bin", "--symlink", "usr/lib", "/lib",
        "--ro-bind-try", "/etc/fonts", "/etc/fonts", "--ro-bind-try", "/var/cache/fontconfig", "/var/cache/fontconfig", "--proc", "/proc", "--dev", "/dev",
        "--tmpfs", "/tmp", "--clearenv", "--setenv", "HOME", "/tmp", "--setenv", "LANG", "C.UTF-8", "--", qEnvironmentVariable("ELIOS_SYSROOT") + "/usr/libexec/elios/" + program};
}

void Document::setState(const QString &state)
{
    m_state = state;
    emit changed();
}

void Document::open(const QString &file)
{
    close();
    m_file = QFileInfo(file).absoluteFilePath();
    m_state = "opening";
    begin();
}

void Document::begin()
{
    m_busy = true; // it speaks first
    m_patience.start();
    if (!start(&m_process, m_file, {"--size", QString::number(Config::shared()->value("bookSize").toInt())})) {
        m_busy = false;
        m_patience.stop();
        setState("broken");
        return;
    }
    emit changed();
}

void Document::close()
{
    m_state.clear();
    m_patience.stop();
    m_process.blockSignals(true);
    m_process.kill();
    m_process.waitForFinished(1000);
    m_process.blockSignals(false);
    for (PageResponse *r : std::exchange(m_queue, {}))
        r->finish({});
    if (m_current)
        std::exchange(m_current, nullptr)->finish({});
    m_file.clear();
    m_title.clear();
    m_text.clear();
    m_password.clear();
    m_tried.clear();
    m_shapes.clear();
    m_outline.clear();
    m_found.clear();
    m_bad.clear();
    m_wrong = m_busy = m_book = m_sized = false;
    m_size = 0;
    m_next = m_links = m_asked = m_have = -1;
    m_word.clear();
    m_crashes = 0;
    emit changed();
    emit searched();
}

void Document::unlock(const QString &password)
{
    if (m_state != "locked" || m_busy)
        return;
    m_tried = password.toUtf8().replace('\n', "");
    m_busy = true;
    m_patience.start();
    m_process.write("password " + m_tried + '\n');
}

void Document::search(const QString &text)
{
    m_text = text.simplified().left(200);
    m_found.clear();
    m_next = m_text.isEmpty() || m_state != "open" ? -1 : 0;
    emit searched();
    next();
}

void Document::askLinks(int page)
{
    m_links = page;
    next();
}

void Document::askWord(int page, double x, double y)
{
    m_word = "word " + QByteArray::number(page) + ' ' + QByteArray::number(x) + ' ' + QByteArray::number(y) + '\n';
    next();
}

void Document::resize(int percent, int page)
{
    if (!m_book || m_state != "open")
        return;
    m_size = percent;
    m_keep = page;
    m_found.clear(); // their places are old
    m_next = m_text.isEmpty() ? -1 : 0;
    emit searched();
    next();
}

void Document::enqueue(PageResponse *response)
{
    m_queue << response;
    next();
}

// Pages come first; a search goes on whenever there is none to draw.
void Document::next()
{
    if (m_busy || m_state != "open") {
        if (m_state != "open" && m_state != "opening")
            for (PageResponse *r : std::exchange(m_queue, {}))
                r->finish({});
        return;
    }
    if (m_size) {
        m_process.write("size " + QByteArray::number(std::exchange(m_size, 0)) + ' ' + QByteArray::number(m_keep) + '\n');
        m_sized = true;
        m_busy = true;
        m_patience.start();
        return;
    }
    while (!m_queue.isEmpty()) {
        PageResponse *r = m_queue.takeFirst();
        if (r->cancelled || m_bad.contains(r->page)) {
            r->finish({});
            continue;
        }
        m_current = r;
        const QRect p = r->part;
        m_process.write(QString("render %1 %2 %3 %4 %5 %6\n").arg(r->page).arg(r->width).arg(p.x()).arg(p.y()).arg(p.width()).arg(p.height()).toUtf8());
        m_busy = true;
        m_patience.start();
        return;
    }
    if (!m_word.isEmpty()) {
        m_process.write(std::exchange(m_word, {}));
    } else if (m_links >= 0) {
        m_asked = std::exchange(m_links, -1);
        m_process.write("links " + QByteArray::number(m_asked) + '\n');
    } else if (m_next >= 0) {
        m_sent = m_text;
        m_from = m_next;
        m_process.write("find " + QByteArray::number(m_next) + ' ' + m_text.toUtf8() + '\n');
    } else {
        return;
    }
    m_busy = true;
    m_patience.start();
}

void Document::done(const QImage &image)
{
    m_busy = false;
    m_patience.stop();
    if (m_current)
        std::exchange(m_current, nullptr)->finish(image);
    next();
}

void Document::read()
{
    for (;;) {
        if (m_have >= 0) {
            const qint64 all = m_image.sizeInBytes(), n = m_process.read(reinterpret_cast<char *>(m_image.bits()) + m_have, all - m_have);
            if (n > 0)
                m_have += n;
            if (m_have < all)
                return;
            m_have = -1;
            done(std::exchange(m_image, {}));
        } else if (m_process.canReadLine()) {
            answer(m_process.readLine().trimmed());
        } else {
            if (m_process.bytesAvailable() > 16 * 1024 * 1024) // it has lost its mind
                m_process.kill();
            return;
        }
    }
}

// What comes from there is checked like the document itself: it may have taken over that program.
void Document::answer(const QByteArray &line)
{
    const QByteArray kind = line.split(' ').first(), rest = line.mid(kind.size() + 1);
    const auto list = [](const QByteArray &json, int page) {
        QVariantList out;
        for (const QJsonValue &v : QJsonDocument::fromJson(json).array()) {
            const QJsonArray a = v.toArray();
            const auto part = [&](int i) { return std::clamp(a[i].toDouble(), 0.0, 1.0); };
            if (a.size() >= 4)
                out << QVariantMap{{"page", a.size() > 4 ? a[4].toInt() : page}, {"x", part(0)}, {"y", part(1)}, {"w", part(2)}, {"h", part(3)}};
        }
        return out;
    };
    if (kind == "image" && m_current) {
        const int w = rest.left(rest.indexOf(' ')).toInt(), h = rest.mid(rest.indexOf(' ') + 1).toInt();
        if (w < 1 || h < 1 || w > 30000 || h > 30000 || qint64(w) * h > MOST) {
            m_process.kill();
            return;
        }
        m_image = QImage(w, h, QImage::Format_RGB32);
        m_have = 0;
        if (m_image.isNull()) {
            m_have = -1;
            m_process.kill();
        }
    } else if (kind == "info") {
        const QJsonObject o = QJsonDocument::fromJson(rest).object();
        m_shapes.clear();
        for (const QJsonValue &v : o["shapes"].toArray())
            m_shapes << std::clamp(v.toDouble(1.4), 0.05, 20.0);
        m_outline.clear();
        for (const QJsonValue &v : o["outline"].toArray())
            m_outline << QVariantMap{{"title", v["title"].toString()}, {"page", std::clamp<int>(v["page"].toInt(-1), -1, int(m_shapes.size()) - 1)}, {"level", std::clamp(v["level"].toInt(), 0, 5)}};
        m_title = o["title"].toString();
        if (!m_tried.isEmpty())
            m_password = m_tried;
        m_wrong = false;
        m_book = o["book"].toBool();
        m_state = m_shapes.isEmpty() ? "broken" : "open";
        emit changed();
        if (std::exchange(m_sized, false))
            emit resized(std::clamp<int>(o["at"].toInt(), 0, std::max<int>(0, int(m_shapes.size()) - 1)));
        done({});
    } else if (kind == "locked") {
        if (m_tried.isEmpty() && !m_password.isEmpty()) { // after a crash
            m_tried = m_password;
            m_process.write("password " + m_tried + '\n');
            return;
        }
        m_wrong = !m_tried.isEmpty();
        m_tried.clear();
        m_state = "locked";
        emit changed();
        done({});
    } else if (kind == "broken" || kind == "protected") {
        m_state = kind;
        emit changed();
        done({});
    } else if (kind == "found") {
        if (m_next >= 0 && m_sent == m_text && m_from == m_next && m_found.size() < 5000)
            m_found << list(rest.mid(rest.indexOf(' ') + 1), std::clamp<int>(rest.left(rest.indexOf(' ')).toInt(), 0, int(m_shapes.size()) - 1));
    } else if (kind == "next" || kind == "end") {
        const int to = kind == "next" ? rest.toInt() : -1;
        // Another search may have been asked for in the meantime; that one starts at 0.
        if (m_next >= 0 && m_sent == m_text && m_from == m_next)
            m_next = to > m_next ? to : -1;
        emit searched();
        done({});
    } else if (kind == "word") {
        QStringList out;
        for (const QJsonValue &v : QJsonDocument::fromJson(rest).array())
            if (out.size() < 3)
                out << v.toString().simplified().left(200);
        out.removeAll(QString());
        if (!out.isEmpty())
            emit word(out);
        done({});
    } else if (kind == "links") {
        QVariantList out = list(rest, -1);
        out.removeIf([this](const QVariant &v) { const int p = v.toMap()["page"].toInt(); return p < 0 || p >= m_shapes.size(); });
        emit links(m_asked, out);
        done({});
    } else {
        done({});
    }
}

void Document::ended()
{
    if (m_state.isEmpty())
        return;
    m_patience.stop();
    m_busy = false;
    m_have = -1;
    m_image = {};
    if (m_current) {
        m_bad << m_current->page;
        std::exchange(m_current, nullptr)->finish({});
    } else if (m_next >= 0) { // the search was too much for it
        m_next = -1;
        emit searched();
    }
    if (m_state == "protected")
        return;
    if (m_state == "opening" || m_state == "broken" || ++m_crashes > 20) {
        m_state = "broken";
        emit changed();
        next();
        return;
    }
    m_tried.clear();
    begin();
}

QVariantList Document::library() const
{
    const QJsonObject seen = history();
    QList<std::pair<qint64, QVariantMap>> all;
    for (const char *folder : {"/Documents", "/Downloads"}) {
        QDirIterator it(QDir::homePath() + folder, {"*.pdf", "*.epub", "*.docx", "*.pptx", "*.xlsx"}, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (it.hasNext() && all.size() < 2000) {
            const QFileInfo i = it.nextFileInfo();
            const QJsonObject s = seen[i.filePath()].toObject();
            all.append({std::max(i.lastModified().toMSecsSinceEpoch(), qint64(s["seen"].toDouble())),
                {{"path", i.filePath()}, {"name", s["title"].toString(i.completeBaseName())}, {"page", s["page"].toInt()}, {"pages", s["pages"].toInt()}}});
        }
    }
    std::stable_sort(all.begin(), all.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QVariantList out;
    for (const auto &a : std::as_const(all))
        out << a.second;
    return out;
}

int Document::remembered(const QString &file) const
{
    const QJsonObject s = history()[QFileInfo(file).absoluteFilePath()].toObject();
    const int page = s["page"].toInt(), pages = s["pages"].toInt();
    // A book has other pages since the size of its text was changed.
    return m_book && pages > 0 && pages != m_shapes.size() ? int(qint64(page) * m_shapes.size() / pages) : page;
}

void Document::remember(int page)
{
    if (m_state != "open")
        return;
    QJsonObject all = history();
    all[m_file] = QJsonObject{{"page", page}, {"pages", m_shapes.size()}, {"seen", double(QDateTime::currentMSecsSinceEpoch())}};
    if (m_book && !m_title.isEmpty()) { // its file is often called something else
        QJsonObject one = all[m_file].toObject();
        one["title"] = m_title;
        all[m_file] = one;
    }
    while (all.size() > 500) { // forget the one that wasn't read for longest
        auto oldest = all.begin();
        for (auto it = all.begin(); it != all.end(); ++it)
            if (it.value().toObject()["seen"].toDouble() < oldest.value().toObject()["seen"].toDouble())
                oldest = it;
        all.erase(oldest);
    }
    QDir().mkpath(QFileInfo(historyFile()).path());
    if (QSaveFile f(historyFile()); f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(all).toJson(QJsonDocument::Compact)) > 0)
        f.commit();
}

// The first page of a file in the library, kept as a picture after the first time.
static QImage cover(const QString &file, int width)
{
    const QFileInfo i(file);
    const QByteArray key = QCryptographicHash::hash((file + '\n' + QString::number(i.lastModified().toMSecsSinceEpoch()) + '\n' + QString::number(i.size()) + '\n' + QString::number(width)).toUtf8(), QCryptographicHash::Sha1).toHex();
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/elios/covers", kept = folder + '/' + key + ".jpg";
    if (QImage image(kept); !image.isNull())
        return image;
    QProcess p;
    p.setStandardErrorFile(QProcess::nullDevice());
    if (!Document::start(&p, file, {"--cover", QString::number(width)}))
        return {};
    if (!p.waitForFinished(15000)) {
        p.kill();
        p.waitForFinished(1000);
        return {};
    }
    const QList<QByteArray> head = p.readLine(100).trimmed().split(' ');
    const int w = head.value(1).toInt(), h = head.value(2).toInt();
    const QByteArray pixels = p.readAll();
    if (head[0] != "image" || w != width || h < 1 || h > 30000 || pixels.size() != qint64(w) * h * 4)
        return {};
    QImage image = QImage(reinterpret_cast<const uchar *>(pixels.constData()), w, h, w * 4, QImage::Format_RGB32).copy(0, 0, w, std::min(h, w * 3 / 2));
    QDir().mkpath(folder);
    // Only the newest are kept.
    const QStringList old = QDir(folder).entryList({"*.jpg"}, QDir::Files, QDir::Time);
    for (qsizetype n = 300; n < old.size(); n++)
        QFile::remove(folder + '/' + old[n]);
    if (QSaveFile f(kept); f.open(QIODevice::WriteOnly) && image.save(&f, "JPG", 85))
        f.commit();
    return image;
}

QQuickImageResponse *PageProvider::requestImageResponse(const QString &id, const QSize &requested)
{
    auto *r = new PageResponse;
    if (id.startsWith("cover/")) {
        const QString file = QUrl::fromPercentEncoding(id.section('/', 2).toUtf8()); // cover/COLOURS/FILE
        r->colours = id.section('/', 1, 1);
        const int width = std::clamp(requested.width(), 50, 1000);
        m_pool.start([r, file, width] { r->finish(r->cancelled ? QImage() : cover(file, width)); });
        return r;
    }
    const QStringList n = id.split('/');
    r->page = n.value(0).toInt();
    r->width = n.value(1).toInt();
    r->colours = n.value(2);
    if (n.size() >= 7)
        r->part = QRect(n[3].toInt(), n[4].toInt(), n[5].toInt(), n[6].toInt());
    QMetaObject::invokeMethod(Document::shared(), [r] { Document::shared()->enqueue(r); }, Qt::QueuedConnection);
    return r;
}
