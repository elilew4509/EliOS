// SPDX-License-Identifier: GPL-2.0-or-later
// An EPUB, or the text of a Word or PowerPoint file (office.h), laid out on pages of one size, for pages.cpp. Only chapters near the page that was asked
// for are in memory; of the others, just how many pages they have.
#pragma once
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QTextDocument>
#include <memory>

class QZipReader;

class Book {
public:
    static constexpr double WIDTH = 768, HEIGHT = 1024, MARGIN = 60;
    enum Result { Good, Broken, Protected };
    Book();
    ~Book();
    Result open(QIODevice *file);
    void arrange(int percent); // the size of its text
    int pages() const { return m_pages; }
    QString title() const { return m_title; }
    QJsonArray outline();
    QImage draw(int page, int width, QRect part);
    QImage cover(int width);
    // The places of a text in the chapter of this page, from this page on: page, then [[x,y,w,h],...].
    // Returns the page to go on from, or -1.
    int find(int page, const QString &text, QList<std::pair<int, QJsonArray>> *found);
    QJsonArray links(int page);
    QStringList word(int page, QPointF at); // see terms(); the place in fractions of the page
    // What to look up for a word and the one after it, best first. "photo-", "synthesis" may be one word.
    static QStringList terms(const QString &word, const QString &next);
    // Where a page's text is, whatever the size: chapter and character.
    std::pair<int, int> placeOf(int page);
    int pageOf(std::pair<int, int> place);

private:
    struct Chapter {
        QString path;
        int first = 0, pages = 1;
        QHash<QString, int> names; // page within it
    };
    struct Entry {
        QString title, target;
        int level;
    };
    class Text;
    QByteArray read(const QString &path, qint64 most) const;
    void readContents(const QByteArray &data, const QString &base, bool ncx);
    std::shared_ptr<Text> lay(int chapter);
    int chapterOf(int page) const;
    int target(const QString &url) const; // the page a link leads to, or -1
    std::unique_ptr<QZipReader> m_zip;
    QHash<QString, qint64> m_sizes;
    QHash<QString, QString> m_made; // chapters that are not in the file as such
    QList<Chapter> m_chapters;
    QHash<QString, int> m_byPath;
    QList<Entry> m_entries;
    QList<std::pair<int, std::shared_ptr<Text>>> m_recent;
    QString m_title, m_cover;
    int m_pages = 0, m_percent = 100;
};
