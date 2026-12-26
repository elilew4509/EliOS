// SPDX-License-Identifier: GPL-2.0-or-later
// Reads a PDF, or an EPUB, Word, PowerPoint or Excel file (book.h) for Reader. Documents come from strangers and their formats are large, so this runs in a
// sandbox (shell/src/document.cpp): no network, no files; the document is the open file 3.
// It answers one command at a time, from its standard input:
//   password TEXT                     tries it: info or locked
//   render PAGE WIDTH X Y W H         the page WIDTH pixels wide, or a part of that: image W H, then the pixels
//   find FROM TEXT                    a few pages: found PAGE [[x,y,w,h],...] for each, then next PAGE or end
//   size PERCENT PAGE                 of a book's text: info, with where that page's text is now
//   links PAGE                        links [[x,y,w,h,page],...]
//   word PAGE X Y                     word [...]: what stands there, for a dictionary: with the next word, joined over the end of a line, alone
// Places on a page are fractions of its size. "pages --cover WIDTH" writes the first page and ends;
// "pages --size PERCENT" starts with that size.
#include "book.h"
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <poppler-qt6.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>
#include <sys/resource.h>

using Document = std::unique_ptr<Poppler::Document>;
constexpr int MOST = 40'000'000; // pixels

static void say(const QByteArray &line)
{
    fwrite(line.constData(), 1, size_t(line.size()), stdout);
    fputc('\n', stdout);
    fflush(stdout);
}

static Document load(const QByteArray &password = {})
{
    auto *file = new QFile; // read from as long as the document is open
    if (!file->open(3, QIODevice::ReadOnly) || !file->seek(0))
        return nullptr;
    Document d = Poppler::Document::load(file, password, password);
    if (d) {
        d->setRenderHint(Poppler::Document::Antialiasing);
        d->setRenderHint(Poppler::Document::TextAntialiasing);
    }
    return d;
}

static QImage draw(const Poppler::Document &d, int number, int width, QRect part)
{
    const auto page = d.page(number);
    if (!page || width < 1 || width > 12000)
        return {};
    const QSizeF size = page->pageSizeF();
    if (!(size.width() > 0.1) || !(size.height() > 0.1))
        return {};
    const double dots = 72.0 * width / size.width(), height = std::ceil(size.height() * width / size.width());
    if (part.isEmpty())
        part = QRect(0, 0, width, int(std::min(height, 30000.0)));
    if (qint64(part.width()) * part.height() > MOST)
        return {};
    return page->renderToImage(dots, dots, part.x(), part.y(), part.width(), part.height()).convertToFormat(QImage::Format_RGB32);
}

static void send(const QImage &image)
{
    if (image.isNull())
        return say("failed");
    say("image " + QByteArray::number(image.width()) + ' ' + QByteArray::number(image.height()));
    for (int y = 0; y < image.height(); y++)
        fwrite(image.constScanLine(y), 4, size_t(image.width()), stdout);
    fflush(stdout);
}

static QJsonArray place(const QRectF &r) { return {r.x(), r.y(), r.width(), r.height()}; }

static void contents(Poppler::Document &d, const QList<Poppler::OutlineItem> &items, int level, QJsonArray *out)
{
    for (const Poppler::OutlineItem &i : items) {
        if (out->size() >= 2000 || level > 5)
            return;
        auto to = i.destination();
        if (to && to->pageNumber() < 1 && !to->destinationName().isEmpty())
            to.reset(d.linkDestination(to->destinationName()).release());
        out->append(QJsonObject{{"title", i.name().simplified().left(300)}, {"page", to ? to->pageNumber() - 1 : -1}, {"level", level}});
        contents(d, i.children(), level + 1, out);
    }
}

static void describe(Poppler::Document &d)
{
    QJsonArray sizes, outline;
    for (int i = 0; i < std::min(d.numPages(), 20000); i++) {
        const auto page = d.page(i);
        const QSizeF s = page ? page->pageSizeF() : QSizeF();
        const double shape = s.width() > 0.1 ? s.height() / s.width() : 1.4;
        sizes.append(std::isfinite(shape) ? std::clamp(shape, 0.05, 20.0) : 1.4);
    }
    contents(d, d.outline(), 0, &outline);
    say("info " + QJsonDocument(QJsonObject{{"title", d.title().simplified().left(300)}, {"shapes", sizes}, {"outline", outline}}).toJson(QJsonDocument::Compact));
}

static void describe(Book &b, int at)
{
    QJsonArray sizes;
    for (int i = 0; i < b.pages(); i++)
        sizes.append(Book::HEIGHT / Book::WIDTH);
    say("info " + QJsonDocument(QJsonObject{{"title", b.title()}, {"shapes", sizes}, {"outline", b.outline()}, {"book", true}, {"at", at}}).toJson(QJsonDocument::Compact));
}

static int readBook(QFile *file, const QByteArray &option, int number)
{
    Book b;
    const Book::Result result = b.open(file);
    if (option == "--cover") {
        send(result == Book::Good ? b.cover(number) : QImage());
        return 0;
    }
    if (result != Book::Good) {
        say(result == Book::Protected ? "protected" : "broken");
        return 0;
    }
    b.arrange(option == "--size" ? number : 100);
    describe(b, 0);
    std::string input;
    while (std::getline(std::cin, input)) {
        const QByteArray line = QByteArray::fromStdString(input);
        const QByteArray command = line.split(' ').first(), rest = line.mid(command.size() + 1);
        const QList<QByteArray> n = rest.split(' ');
        if (command == "render" && n.size() == 6) {
            send(b.draw(n[0].toInt(), n[1].toInt(), QRect(n[2].toInt(), n[3].toInt(), n[4].toInt(), n[5].toInt())));
        } else if (command == "find") {
            QList<std::pair<int, QJsonArray>> found;
            const int next = b.find(n[0].toInt(), QString::fromUtf8(rest.mid(n[0].size() + 1)), &found);
            for (const auto &[page, places] : std::as_const(found))
                say("found " + QByteArray::number(page) + ' ' + QJsonDocument(places).toJson(QJsonDocument::Compact));
            say(next >= 0 ? "next " + QByteArray::number(next) : QByteArray("end"));
        } else if (command == "links") {
            say("links " + QJsonDocument(b.links(rest.toInt())).toJson(QJsonDocument::Compact));
        } else if (command == "word" && n.size() == 3) {
            say("word " + QJsonDocument(QJsonArray::fromStringList(b.word(n[0].toInt(), {n[1].toDouble(), n[2].toDouble()}))).toJson(QJsonDocument::Compact));
        } else if (command == "size" && n.size() == 2) {
            const auto place = b.placeOf(n[1].toInt());
            b.arrange(n[0].toInt());
            describe(b, b.pageOf(place));
        } else {
            say("failed");
        }
    }
    return 0;
}

int main(int argc, char *argv[])
{
    // Some files ask for endless memory. The answer is the end of this program, not of the iPad's memory.
    const rlimit memory{700u << 20, 700u << 20}, none{0, 0};
    setrlimit(RLIMIT_DATA, &memory);
    setrlimit(RLIMIT_CORE, &none);
    if (QFile file; file.open(3, QIODevice::ReadOnly) && file.seek(0) && file.peek(4) == "PK\3\4") {
        qputenv("QT_QPA_PLATFORM", "offscreen"); // for its fonts
        QGuiApplication app(argc, argv);
        return readBook(&file, argc == 3 ? argv[1] : "", argc == 3 ? atoi(argv[2]) : 0);
    }
    Document d = load();
    if (argc == 3 && std::string(argv[1]) == "--cover") {
        send(d && !d->isLocked() ? draw(*d, 0, atoi(argv[2]), {}) : QImage());
        return 0;
    }
    if (!d) {
        say("broken");
        return 0;
    }
    d->isLocked() ? say("locked") : describe(*d);
    std::string input;
    while (std::getline(std::cin, input)) {
        const QByteArray line = QByteArray::fromStdString(input);
        const QByteArray command = line.split(' ').first(), rest = line.mid(command.size() + 1);
        if (command == "password") {
            Document other = load(rest);
            if (other && !other->isLocked()) {
                d = std::move(other);
                describe(*d);
            } else {
                say("locked");
            }
        } else if (d->isLocked()) {
            say("failed");
        } else if (command == "render") {
            const QList<QByteArray> n = rest.split(' ');
            if (n.size() != 6) {
                say("failed");
                continue;
            }
            send(draw(*d, n[0].toInt(), n[1].toInt(), QRect(n[2].toInt(), n[3].toInt(), n[4].toInt(), n[5].toInt())));
        } else if (command == "find") {
            int at = std::max(0, rest.left(rest.indexOf(' ')).toInt());
            const QString text = QString::fromUtf8(rest.mid(rest.indexOf(' ') + 1));
            for (const int stop = std::min(at + 5, d->numPages()); at < stop; at++) {
                const auto page = d->page(at);
                const QSizeF size = page ? page->pageSizeF() : QSizeF();
                QJsonArray places;
                if (page && size.width() > 0.1 && size.height() > 0.1)
                    for (const QRectF &r : page->search(text, Poppler::Page::IgnoreCase | Poppler::Page::IgnoreDiacritics))
                        if (places.size() < 200)
                            places.append(place({r.x() / size.width(), r.y() / size.height(), r.width() / size.width(), r.height() / size.height()}));
                if (!places.isEmpty())
                    say("found " + QByteArray::number(at) + ' ' + QJsonDocument(places).toJson(QJsonDocument::Compact));
            }
            say(at < d->numPages() ? "next " + QByteArray::number(at) : QByteArray("end"));
        } else if (command == "word") {
            const QList<QByteArray> n = rest.split(' ');
            QStringList out;
            if (const auto page = n.size() == 3 ? d->page(n[0].toInt()) : nullptr) {
                const QSizeF size = page->pageSizeF();
                const QPointF at(n[1].toDouble() * size.width(), n[2].toDouble() * size.height());
                const auto all = page->textList();
                for (size_t i = 0; i < all.size(); i++)
                    if (all[i]->boundingBox().adjusted(-1, -1, 1, 1).contains(at)) {
                        out = Book::terms(all[i]->text(), i + 1 < all.size() ? all[i + 1]->text() : QString());
                        break;
                    }
            }
            say("word " + QJsonDocument(QJsonArray::fromStringList(out)).toJson(QJsonDocument::Compact));
        } else if (command == "links") {
            QJsonArray out;
            if (const auto page = d->page(rest.toInt()))
                for (const auto &link : page->links()) {
                    if (link->linkType() != Poppler::Link::Goto || out.size() >= 500)
                        continue;
                    const auto *go = static_cast<const Poppler::LinkGoto *>(link.get());
                    QJsonArray one = place(link->linkArea().normalized());
                    one.append(go->destination().pageNumber() - 1);
                    if (!go->isExternal() && go->destination().pageNumber() > 0)
                        out.append(one);
                }
            say("links " + QJsonDocument(out).toJson(QJsonDocument::Compact));
        } else {
            say("failed");
        }
    }
    return 0;
}
