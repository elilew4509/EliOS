// SPDX-License-Identifier: GPL-2.0-or-later
// The text of Word, PowerPoint and Excel files as HTML, for Book: headings, lists, tables, pictures, notes and equations.
// Not their layout: fonts, colours and places on the page are left out, as with books.
#pragma once
#include <QByteArray>
#include <QList>
#include <QString>
#include <functional>

struct Office {
    struct Part {
        QString path, html; // pictures are found relative to the path
    };
    struct Entry {
        QString title, target;
        int level;
    };
    QList<Part> parts;
    QList<Entry> entries;
    using Read = std::function<QByteArray(const QString &path)>;
    bool open(const Read &read); // false: none of them
};
