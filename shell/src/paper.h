// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QList>
#include <QObject>
#include <QSize>
#include <QVariantMap>
#include <functional>

class QImage;

// A Word or PDF file made of a note, to hand in. The first line is the title; "# " begins a heading, "- " and "1. " a list,
// and **bold** and *italic* are what they say. Everything else is a paragraph, a line each.
class Paper : public QObject {
    Q_OBJECT
public:
    struct Run { QString text; bool bold = false, italic = false; int from = 0, to = 0; }; // from, to: where in the line
    struct Block {
        enum Kind { Title, Heading, Text, Bullet, Number, Box } kind = Text;
        int level = 0; // of a heading, from 1; or the number itself
        QList<Run> runs;
    };
    using QObject::QObject;
    Q_INVOKABLE int words(const QString &note) const;
    Q_INVOKABLE QVariantMap make(const QString &note, bool word, bool wide) const; // into Downloads: {path, error}; wide: double spaced
    static QList<Block> read(const QString &note);
    static QList<Run> runs(const QString &line, QList<int> *signs = nullptr); // signs: the places that only say how
    static bool writeWord(const QList<Block> &blocks, const QString &path, bool wide, bool letter);
    // Pictures, a page each, upright or across as the picture is. next: the picture with this number, for a box of dots, or an empty one to end it.
    static bool bind(int count, const std::function<QImage(int number, QSize box)> &next, const QString &path, bool letter);
    static bool writePdf(const QList<Block> &blocks, const QString &path, bool wide, bool letter);
};
