// SPDX-License-Identifier: GPL-2.0-or-later
#include "files.h"
#include "filework.h"
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QMimeDatabase>
#include <QStandardPaths>

QString Files::home() const { return QDir::homePath(); }

QString Files::parentOf(const QString &path) const
{
    QDir d(path);
    return d.cdUp() ? d.absolutePath() : path;
}

QVariantMap Files::list(const QString &path, bool hidden) const
{
    const QDir d(path);
    if (!d.exists())
        return {{"error", tr("This folder no longer exists.")}, {"entries", QVariantList()}};
    if (!d.isReadable())
        return {{"error", tr("You don't have access to this folder.")}, {"entries", QVariantList()}};
    QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
    if (hidden)
        filters |= QDir::Hidden;
    QVariantList out;
    const QMimeDatabase mime;
    // Those that Pictures opens (elios-viewer.desktop). "image/" is also what DjVu and Photoshop files are called.
    static const QStringList pictures{"image/png", "image/jpeg", "image/gif", "image/bmp", "image/webp", "image/svg+xml", "image/x-portable-pixmap"};
    for (const QFileInfo &i : d.entryInfoList(filters, QDir::Name | QDir::DirsFirst | QDir::IgnoreCase | QDir::LocaleAware)) {
        const QString type = i.isDir() ? "folder" : mime.mimeTypeForFile(i, QMimeDatabase::MatchExtension).name();
        out << QVariantMap{{"name", i.fileName()}, {"path", i.absoluteFilePath()}, {"folder", i.isDir()},
            {"size", i.isDir() ? -1 : i.size()}, {"modified", i.lastModified()},
            {"kind", i.isDir() ? "folder" : pictures.contains(type) ? "image" : type.startsWith("text/") ? "text" : type.startsWith("audio/") ? "music" : FileWork::isArchive(i.fileName()) ? "archive" : "file"}};
    }
    return {{"error", ""}, {"entries", out}};
}

QStringList Files::pictures(const QString &folder, bool inside) const
{
    QList<std::pair<QDateTime, QString>> found;
    QDirIterator it(folder, {"*.jpg", "*.jpeg", "*.png", "*.gif", "*.bmp", "*.svg", "*.webp"}, QDir::Files | QDir::Readable,
                    inside ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
    while (it.hasNext() && found.size() < 5000) {
        const QFileInfo i = it.nextFileInfo();
        found << std::pair{i.lastModified(), i.absoluteFilePath()};
    }
    std::sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a > b; });
    QStringList out;
    for (const auto &f : std::as_const(found))
        out << f.second;
    return out;
}

static QString checkName(const QString &name)
{
    if (name.trimmed().isEmpty() || name == "." || name == ".." || name.contains('/') || name.contains(QChar(0)))
        return Files::tr("That name can't be used.");
    return name.toUtf8().size() > 255 ? Files::tr("That name is too long.") : QString();
}

QString Files::createFolder(const QString &parent, const QString &name) const
{
    if (const QString e = checkName(name); !e.isEmpty())
        return e;
    if (QFileInfo::exists(parent + '/' + name))
        return tr("Something with that name is already here.");
    return QDir(parent).mkdir(name) ? QString() : tr("The folder could not be created.");
}

QString Files::rename(const QString &path, const QString &name) const
{
    if (const QString e = checkName(name); !e.isEmpty())
        return e;
    const QFileInfo from(path);
    const QString to = from.absolutePath() + '/' + name;
    if (to == from.absoluteFilePath())
        return {};
    if (QFileInfo::exists(to) || QFileInfo(to).isSymLink())
        return tr("Something with that name is already here.");
    return QFile::rename(path, to) ? QString() : tr("The name could not be changed.");
}

QString Files::trash(const QString &path) const
{
    // Qt makes the folder Trash itself, but not the ones above it, which a new user lacks.
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    // Never a plain delete: what doesn't fit in the trash stays where it is.
    return QFile::moveToTrash(path) ? QString() : tr("This could not be moved to the trash.");
}
