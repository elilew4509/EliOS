// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QString>
#include <QStringList>
#include <QVariantMap>

// The user's own things in one zip file: the folders Documents and Pictures as they are, and in the folder "EliOS" the settings, places
// in books, writing on PDFs, learned words, calendars of others and websites on the home screen. FileWork packs and unpacks it.
// Not in it: what websites know (logins), passwords of Wi-Fis, the PIN; and music and films, which are large and came from a computer.
namespace Backup {
extern const QStringList FOLDERS;
QString name();                                    // of today's
bool collect(const QString &folder);               // writes the folder "EliOS" into this one
// From an unpacked one into the home folder. Nothing that is there is replaced: a file with other contents goes beside it with a number,
// and a setting counts only where the user has changed nothing yet. It may come from anywhere, so all but the user's files is read,
// checked and written anew. {error, files: how many came, beside: names of those with a number}
QVariantMap takeIn(const QString &folder, const QString &home);
}
