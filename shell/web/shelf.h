// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../src/letter.h"
#include <QDir>
#include <QObject>
#include <QRegularExpression>
#include <QStandardPaths>

// Where a page that is saved goes. Its title comes from the web, so it is no file name yet.
class Shelf : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool letter READ letter CONSTANT)
public:
    using QObject::QObject;
    static bool letter() { return letterPaper(); }
    Q_INVOKABLE static QString place(const QString &title) // a name in Downloads that is free
    {
        static const QRegularExpression bad("[\\x{0}-\\x{1f}\\x{7f}/\\\\:*?\"<>|\\p{Cf}\\p{Zl}\\p{Zp}]+"), dots("^[. ]+|[. ]+$");
        QString name = QString(title).replace(bad, " ").simplified();
        while (name.toUtf8().size() > 180) // a file's name has 255 bytes at most
            name.chop(name.back().isLowSurrogate() ? 2 : 1);
        name.remove(dots);
        const QString start = QStandardPaths::writableLocation(QStandardPaths::HomeLocation) + "/Downloads/" + (name.isEmpty() ? QStringLiteral("Page") : name);
        QString path = start + ".pdf";
        for (int n = 2; QFileInfo::exists(path) || QFileInfo(path).isSymLink(); n++)
            path = start + QString(" (%1).pdf").arg(n);
        return path;
    }
};
