// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QVariantList>

// What the Files app does to the disk.
class Files : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString home READ home CONSTANT)
public:
    using QObject::QObject;
    QString home() const;
    Q_INVOKABLE QVariantMap list(const QString &path, bool hidden) const; // {error, entries}
    Q_INVOKABLE QStringList pictures(const QString &folder, bool inside) const; // latest first
    Q_INVOKABLE QString createFolder(const QString &parent, const QString &name) const; // error text or ""
    Q_INVOKABLE QString rename(const QString &path, const QString &name) const;
    Q_INVOKABLE QString trash(const QString &path) const;
    Q_INVOKABLE QString parentOf(const QString &path) const;
};
