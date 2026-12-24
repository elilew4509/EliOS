// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QVariantMap>

class TextFile : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE QVariantMap load(const QString &path) const; // {text, error}
    Q_INVOKABLE QString save(const QString &path, const QString &text) const; // error text or ""
    Q_INVOKABLE bool exists(const QString &path) const;
};
