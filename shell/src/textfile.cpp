// SPDX-License-Identifier: GPL-2.0-or-later
#include "textfile.h"
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringDecoder>

QVariantMap TextFile::load(const QString &path) const
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {{"text", ""}, {"error", tr("This file can't be opened.")}};
    if (f.size() > 2 * 1024 * 1024)
        return {{"text", ""}, {"error", tr("This file is too large to edit here.")}};
    const QByteArray data = f.readAll();
    QStringDecoder decode(QStringDecoder::Utf8);
    const QString text = decode(data);
    // Saving such a file as text would destroy it, so it is never made editable.
    if (decode.hasError() || data.contains('\0'))
        return {{"text", ""}, {"error", tr("This isn't a text file.")}};
    return {{"text", text}, {"error", ""}};
}

QString TextFile::save(const QString &path, const QString &text) const
{
    QSaveFile f(path); // the old content survives a crash or a full disk
    if (f.open(QIODevice::WriteOnly) && f.write(text.toUtf8()) >= 0 && f.commit())
        return {};
    return tr("This could not be saved here.");
}

bool TextFile::exists(const QString &path) const { return QFileInfo::exists(path) || QFileInfo(path).isSymLink(); }
