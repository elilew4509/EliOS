// SPDX-License-Identifier: GPL-2.0-or-later
#include "book.h"
#include "office.h"
#include <QAbstractTextDocumentLayout>
#include <QBuffer>
#include <QImageReader>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>
#include <QTextBlock>
#include <QTextCursor>
#include <QUrl>
#include <QXmlStreamReader>
#include <QtCore/private/qzipreader_p.h>
#include <algorithm>
#include <cmath>

using Qt::StringLiterals::operator""_L1;
using Qt::StringLiterals::operator""_s;
constexpr qint64 MOST_TEXT = 12 << 20, MOST_IMAGE = 48 << 20;
constexpr int MOST_CHAPTERS = 5000, MOST_PAGES = 20000;

static QString resolved(const QString &base, const QString &url)
{
    // Paths in a book are URLs, relative to the file they are in.
    QUrl b;
    b.setScheme("epub");
    b.setPath('/' + base);
    const QUrl u = b.resolved(QUrl(url));
    if (u.scheme() != "epub"_L1)
        return {};
    const QString path = QUrl::fromPercentEncoding(u.path(QUrl::FullyEncoded).toUtf8()).mid(1);
    return u.hasFragment() ? path + '#' + u.fragment(QUrl::FullyDecoded) : path;
}

static QString decoded(const QByteArray &data)
{
    const auto encoding = QStringConverter::encodingForData(data);
    QStringDecoder decode(encoding.value_or(QStringConverter::Utf8));
    return decode(data);
}

// Of a book's own style only what carries meaning is kept. Its colours, sizes and fonts are not:
// the reader chooses those.
static QString tame(const QString &declarations)
{
    static const QSet<QString> kept{u"font-style"_s, u"font-weight"_s, u"text-align"_s, u"text-indent"_s, u"text-decoration"_s, u"vertical-align"_s,
        u"margin-left"_s, u"margin-right"_s, u"page-break-before"_s, u"page-break-after"_s, u"white-space"_s, u"list-style-type"_s};
    QString out;
    for (const QStringView d : QStringView(declarations).split(u';')) {
        const qsizetype colon = d.indexOf(u':');
        if (colon > 0 && kept.contains(d.left(colon).trimmed().toString().toLower()) && !d.contains('('_L1))
            out += d.trimmed().toString() + ';';
    }
    return out;
}

static QString tameSheet(QString css)
{
    static const QRegularExpression comment(u"/\\*.*?\\*/"_s, QRegularExpression::DotMatchesEverythingOption), rule(u"([^{}@;]+)\\{([^{}]*)\\}"_s);
    css.replace(comment, u" "_s);
    QString out;
    for (auto it = rule.globalMatch(css); it.hasNext() && out.size() < 60000;) {
        const auto m = it.next();
        if (const QString body = tame(m.captured(2)); !body.isEmpty())
            out += m.captured(1).trimmed() + '{' + body + "}\n";
    }
    return out;
}

// XHTML as a book has it, for Qt's reader of HTML.
static QString prepared(QString html)
{
    static const auto many = QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption;
    static const QRegularExpression head(u"<\\?.*?\\?>|<!--.*?-->|<(script|title)\\b[^>]*>.*?</\\1\\s*>"_s, many);
    static const QRegularExpression drawn(u"<image\\b[^>]*?href\\s*=\\s*([\"'][^\"']*[\"'])[^>]*?/?>(\\s*</image>)?"_s, many), svg(u"</?svg\\b[^>]*>"_s, many);
    static const QRegularExpression empty(u"<([a-z][a-z0-9]*)\\b([^<>]*)/>"_s, many);
    static const QRegularExpression sheet(u"(<style\\b[^>]*>)(.*?)(</style\\s*>)"_s, many), style(u"(<[^<>]*\\sstyle\\s*=\\s*)(\"[^\"]*\"|'[^']*')"_s, many);
    static const QSet<QString> alone{u"br"_s, u"hr"_s, u"img"_s, u"link"_s, u"meta"_s, u"col"_s, u"wbr"_s, u"input"_s};
    const auto each = [&html](const QRegularExpression &what, auto &&with) {
        QString out;
        qsizetype at = 0;
        for (auto it = what.globalMatch(html); it.hasNext();) {
            const auto m = it.next();
            out += QStringView(html).mid(at, m.capturedStart() - at);
            out += with(m);
            at = m.capturedEnd();
        }
        if (at)
            html = out + QStringView(html).mid(at);
    };
    static const QRegularExpression untyped(u"<(link|style)\\b(?![^>]*\\stype\\s*=)"_s, many); // Qt wants to be told
    html.replace(head, QString());
    html.replace(untyped, u"<\\1 type=\"text/css\""_s);
    html.replace(drawn, u"<img src=\\1 />"_s);
    html.replace(svg, QString());
    each(empty, [](const auto &m) { return alone.contains(m.captured(1).toLower()) ? m.captured(0) : '<' + m.captured(1) + m.captured(2) + "></" + m.captured(1) + '>'; });
    each(sheet, [](const auto &m) { return m.captured(1) + tameSheet(m.captured(2)) + m.captured(3); });
    each(style, [](const auto &m) { return m.captured(1) + '"' + tame(m.captured(2).mid(1).chopped(1)).remove('"') + '"'; });
    return html;
}

class Book::Text : public QTextDocument {
public:
    Text(const Book *book, const QString &path) : m_book(book), m_path(path) { }
    // The size a picture has on the page. Only its head is read.
    QSizeF room(const QTextImageFormat &f, double em) const
    {
        QByteArray data = m_book->read(resolved(m_path, f.name()), MOST_IMAGE);
        QBuffer buffer(&data);
        QSizeF size = QImageReader(&buffer).size();
        if (size.isEmpty())
            return {1, 1};
        if (f.width() > 1 && f.width() < size.width())
            size *= f.width() / size.width();
        const QSizeF most(WIDTH - 2 * MARGIN - 1, HEIGHT - 2 * MARGIN - 2 * em);
        return size.width() > most.width() || size.height() > most.height() ? size.scaled(most, Qt::KeepAspectRatio) : size;
    }

protected:
    QVariant loadResource(int type, const QUrl &url) override
    {
        const QString path = resolved(m_path, url.toString(QUrl::FullyEncoded));
        if (type == StyleSheetResource)
            return tameSheet(decoded(m_book->read(path, 1 << 20)));
        if (type != ImageResource)
            return {};
        QByteArray data = m_book->read(path, MOST_IMAGE);
        QBuffer buffer(&data);
        QImageReader reader(&buffer);
        if (const QSize size = reader.size(); size.width() > 1600 || size.height() > 2000)
            reader.setScaledSize(size.scaled(1600, 2000, Qt::KeepAspectRatio));
        const QImage image = reader.read();
        return image.isNull() ? QImage(1, 1, QImage::Format_ARGB32_Premultiplied) : image;
    }

private:
    const Book *m_book;
    const QString m_path;
};

Book::Book() = default;
Book::~Book() = default;

QByteArray Book::read(const QString &path, qint64 most) const
{
    const auto it = m_sizes.constFind(path.section('#', 0, 0));
    return it == m_sizes.constEnd() || *it > most ? QByteArray() : m_zip->fileData(it.key());
}

Book::Result Book::open(QIODevice *file)
{
    m_zip = std::make_unique<QZipReader>(file);
    for (const QZipReader::FileInfo &i : m_zip->fileInfoList())
        if (i.isFile && m_sizes.size() < 50000)
            m_sizes.insert(i.filePath, i.size);
    if (m_sizes.contains("[Content_Types].xml"_L1)) {
        Office office;
        if (!office.open([this](const QString &path) { return read(path, 4 * MOST_TEXT); }))
            return Broken;
        for (const Office::Part &p : std::as_const(office.parts)) {
            m_byPath.insert(p.path, int(m_chapters.size()));
            m_chapters.append({p.path, 0, 1, {}});
            m_made.insert(p.path, p.html);
        }
        for (const Office::Entry &e : std::as_const(office.entries))
            m_entries.append({e.title, e.target.mid(1), e.level});
        return Good;
    }
    QString package;
    for (QXmlStreamReader x(read("META-INF/container.xml", 1 << 20)); !x.atEnd() && package.isEmpty();)
        if (x.readNext() == QXmlStreamReader::StartElement && x.name() == "rootfile"_L1)
            package = x.attributes().value("full-path"_L1).toString();
    struct Item {
        QString path, type;
    };
    QHash<QString, Item> items;
    QStringList spine;
    QString nav, ncx, coverId;
    for (QXmlStreamReader x(read(package, MOST_TEXT)); !x.atEnd();) {
        if (x.readNext() != QXmlStreamReader::StartElement)
            continue;
        const auto a = x.attributes();
        if (x.name() == "title"_L1 && m_title.isEmpty()) {
            m_title = x.readElementText(QXmlStreamReader::IncludeChildElements).simplified().left(300);
        } else if (x.name() == "meta"_L1 && a.value("name"_L1) == "cover"_L1) {
            coverId = a.value("content"_L1).toString();
        } else if (x.name() == "item"_L1) {
            const Item i{resolved(package, a.value("href"_L1).toString()), a.value("media-type"_L1).toString()};
            const auto properties = a.value("properties"_L1).split(u' ');
            if (properties.contains("nav"_L1))
                nav = i.path;
            if (properties.contains("cover-image"_L1))
                m_cover = i.path;
            if (i.type == "application/x-dtbncx+xml"_L1)
                ncx = i.path;
            items.insert(a.value("id"_L1).toString(), i);
        } else if (x.name() == "itemref"_L1 && spine.size() < MOST_CHAPTERS) {
            spine << a.value("idref"_L1).toString();
        }
    }
    if (m_cover.isEmpty() && items.value(coverId).type.startsWith("image/"_L1))
        m_cover = items.value(coverId).path;
    for (const QString &id : std::as_const(spine)) {
        const Item i = items.value(id);
        if (!m_sizes.contains(i.path) || m_byPath.contains(i.path))
            continue;
        m_byPath.insert(i.path, int(m_chapters.size()));
        m_chapters.append({i.path, 0, 1, {}});
    }
    if (m_chapters.isEmpty())
        return Broken;
    // Fonts may be scrambled, they aren't used. Text that is can't be read here.
    for (QXmlStreamReader x(read("META-INF/encryption.xml", 4 << 20)); !x.atEnd();)
        if (x.readNext() == QXmlStreamReader::StartElement && x.name() == "CipherReference"_L1 && m_byPath.contains(resolved({}, x.attributes().value("URI"_L1).toString())))
            return Protected;
    if (!nav.isEmpty())
        readContents(read(nav, MOST_TEXT), nav, false);
    if (m_entries.isEmpty() && !ncx.isEmpty())
        readContents(read(ncx, MOST_TEXT), ncx, true);
    return Good;
}

void Book::readContents(const QByteArray &data, const QString &base, bool ncx)
{
    const auto list = ncx ? "navPoint"_L1 : "ol"_L1;
    QXmlStreamReader x(data);
    int level = -1;
    bool inside = ncx;
    QString title;
    while (!x.atEnd() && m_entries.size() < 2000) {
        const auto token = x.readNext();
        if (token == QXmlStreamReader::EndElement) {
            if (x.name() == list)
                level--;
            else if (!ncx && x.name() == "nav"_L1 && inside)
                return;
        }
        if (token != QXmlStreamReader::StartElement)
            continue;
        if (!ncx && x.name() == "nav"_L1) {
            for (const auto &a : x.attributes())
                inside = inside || (a.name() == "type"_L1 && a.value() == "toc"_L1);
        } else if (!inside) {
            continue;
        } else if (x.name() == list) {
            level++;
        } else if (ncx && x.name() == "text"_L1) {
            title = x.readElementText(QXmlStreamReader::IncludeChildElements);
        } else if (x.name() == (ncx ? "content"_L1 : "a"_L1)) {
            const QString to = x.attributes().value(ncx ? "src"_L1 : "href"_L1).toString();
            if (!ncx)
                title = x.readElementText(QXmlStreamReader::IncludeChildElements);
            if (level >= 0)
                m_entries.append({title.simplified().left(300), resolved(base, to), std::min(level, 5)});
        }
    }
}

// One chapter on its pages.
std::shared_ptr<Book::Text> Book::lay(int chapter)
{
    for (qsizetype i = 0; i < m_recent.size(); i++)
        if (m_recent[i].first == chapter) {
            m_recent.move(i, 0);
            return m_recent.first().second;
        }
    const QString path = m_chapters[chapter].path;
    auto t = std::make_shared<Text>(this, path);
    const double em = 20.0 * m_percent / 100;
    QFont font(QStringList{"Liberation Serif", "DejaVu Serif"});
    font.setPixelSize(qRound(em));
    font.setHintingPreference(QFont::PreferNoHinting); // so that lines end at the same words at any width
    t->setUndoRedoEnabled(false);
    t->setUseDesignMetrics(true);
    t->setDefaultFont(font);
    t->setDocumentMargin(MARGIN);
    t->setDefaultStyleSheet(u"p{margin-top:0;margin-bottom:%1px} a{text-decoration:underline;color:#000000}"_s.arg(qRound(em * 0.4)));
    QUrl base;
    base.setScheme("epub");
    base.setPath('/' + path);
    t->setBaseUrl(base);
    t->setHtml(m_made.contains(path) ? m_made[path] : prepared(decoded(read(path, MOST_TEXT))));
    QList<std::pair<int, QTextImageFormat>> images;
    for (QTextBlock b = t->begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it)
            if (const QTextFragment f = it.fragment(); f.charFormat().isImageFormat())
                for (int n = 0; n < f.length(); n++)
                    images.append({f.position() + n, f.charFormat().toImageFormat()});
    for (auto &[at, format] : images) {
        const QSizeF size = t->room(format, em);
        format.setWidth(size.width());
        format.setHeight(size.height());
        QTextCursor c(t.get());
        c.setPosition(at);
        c.setPosition(at + 1, QTextCursor::KeepAnchor);
        c.setCharFormat(format);
        if (c.block().length() == 2) { // alone, as a cover is
            QTextBlockFormat middle;
            middle.setAlignment(Qt::AlignHCenter);
            c.mergeBlockFormat(middle);
        }
    }
    t->setPageSize({WIDTH, HEIGHT});
    m_recent.prepend({chapter, t});
    if (m_recent.size() > 2)
        m_recent.removeLast();
    return t;
}

// The rectangles of some characters of a block, one for each line, in the chapter.
static QList<QRectF> places(const QTextDocument &t, const QTextBlock &b, int from, int to)
{
    QList<QRectF> out;
    const QPointF origin = t.documentLayout()->blockBoundingRect(b).topLeft();
    for (int i = 0; i < b.layout()->lineCount(); i++) {
        const QTextLine l = b.layout()->lineAt(i);
        const int a = std::max(from, l.textStart()), z = std::min(to, l.textStart() + l.textLength());
        if (a >= z)
            continue;
        const double x = l.cursorToX(a), end = l.cursorToX(z);
        out << QRectF(origin.x() + std::min(x, end), origin.y() + l.y(), std::abs(end - x), l.height());
    }
    return out;
}

static int sheet(double y) { return std::max(0, int(y / Book::HEIGHT)); }

void Book::arrange(int percent)
{
    m_percent = std::clamp(percent, 50, 300);
    m_recent.clear();
    m_pages = 0;
    for (int i = 0; i < m_chapters.size(); i++) {
        Chapter &c = m_chapters[i];
        c.first = m_pages;
        c.names.clear();
        const auto t = lay(i);
        c.pages = std::max(1, t->pageCount());
        for (QTextBlock b = t->begin(); b.isValid(); b = b.next())
            for (auto it = b.begin(); !it.atEnd(); ++it) {
                const QTextFragment f = it.fragment();
                const QStringList names = f.charFormat().anchorNames();
                if (names.isEmpty() || c.names.size() > 20000)
                    continue;
                const auto at = places(*t, b, f.position() - b.position(), f.position() - b.position() + 1);
                for (const QString &n : names)
                    if (!c.names.contains(n))
                        c.names.insert(n, at.isEmpty() ? 0 : sheet(at.first().y()));
            }
        m_pages += c.pages;
        if (m_pages > MOST_PAGES) { // no book; what there is can be read
            m_chapters.resize(i + 1);
            break;
        }
    }
}

int Book::chapterOf(int page) const
{
    const auto it = std::upper_bound(m_chapters.begin(), m_chapters.end(), page, [](int p, const Chapter &c) { return p < c.first; });
    return std::max(0, int(it - m_chapters.begin()) - 1);
}

int Book::target(const QString &url) const
{
    const int chapter = m_byPath.value(url.section('#', 0, 0), -1);
    return chapter < 0 || chapter >= m_chapters.size() ? -1 : m_chapters[chapter].first + m_chapters[chapter].names.value(url.section('#', 1), 0);
}

QJsonArray Book::outline()
{
    QJsonArray out;
    for (const Entry &e : std::as_const(m_entries))
        out.append(QJsonObject{{"title", e.title}, {"page", target(e.target)}, {"level", e.level}});
    return out;
}

QImage Book::draw(int page, int width, QRect part)
{
    if (page < 0 || page >= m_pages || width < 1 || width > 12000)
        return {};
    const double scale = width / WIDTH;
    if (part.isEmpty())
        part = QRect(0, 0, width, int(std::ceil(HEIGHT * scale)));
    if (qint64(part.width()) * part.height() > 40'000'000)
        return {};
    QImage image(part.size(), QImage::Format_RGB32);
    if (image.isNull())
        return {};
    image.fill(Qt::white);
    const int chapter = chapterOf(page);
    const auto t = lay(chapter);
    const QRectF sheet(0, (page - m_chapters[chapter].first) * HEIGHT, WIDTH, HEIGHT);
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    p.translate(-part.topLeft());
    p.scale(scale, scale);
    p.translate(0, -sheet.y());
    p.setClipRect(sheet);
    QAbstractTextDocumentLayout::PaintContext context;
    context.palette.setColor(QPalette::Text, Qt::black);
    context.clip = sheet;
    t->documentLayout()->draw(&p, context);
    return image;
}

QImage Book::cover(int width)
{
    QByteArray data = read(m_cover, MOST_IMAGE);
    QBuffer buffer(&data);
    QImageReader reader(&buffer);
    const QSize size = reader.size();
    if (!size.isEmpty() && size.height() < size.width() * 8LL) {
        reader.setScaledSize({width, std::max(1, int(qint64(size.height()) * width / size.width()))});
        if (const QImage image = reader.read(); !image.isNull()) {
            QImage out(image.size(), QImage::Format_RGB32);
            out.fill(Qt::white);
            QPainter(&out).drawImage(0, 0, image);
            return out;
        }
    }
    m_chapters.resize(1);
    arrange(100);
    return draw(0, width, {});
}

// Letters without their case and accents, and for each where it came from.
static QString folded(const QString &text, QList<int> *from)
{
    QString out;
    for (int i = 0; i < text.size(); i++) {
        if (text[i].unicode() < 128) {
            out += text[i].toLower();
        } else if (text[i] == QChar(0x2019) || text[i] == QChar(0x2018)) {
            out += '\'';
        } else if (text[i] == QChar(0x201c) || text[i] == QChar(0x201d)) {
            out += '"';
        } else if (text[i].isSpace()) {
            out += ' ';
        } else if (text[i] == QChar::SoftHyphen) {
            continue;
        } else {
            for (const QChar c : QString(text[i]).normalized(QString::NormalizationForm_KD).toCaseFolded())
                if (!c.isMark())
                    out += c;
        }
        if (from)
            while (from->size() < out.size())
                *from << i;
    }
    return out;
}

int Book::find(int page, const QString &text, QList<std::pair<int, QJsonArray>> *found)
{
    const QString what = folded(text, nullptr);
    if (page < 0 || page >= m_pages || what.isEmpty())
        return -1;
    const int chapter = chapterOf(page);
    const Chapter &c = m_chapters[chapter];
    const auto t = lay(chapter);
    QMap<int, QJsonArray> on;
    for (QTextBlock b = t->begin(); b.isValid(); b = b.next()) {
        QList<int> from;
        const QString all = folded(b.text(), &from);
        for (qsizetype at = all.indexOf(what); at >= 0; at = all.indexOf(what, at + what.size())) {
            const auto r = places(*t, b, from[at], from[at + what.size() - 1] + 1);
            if (r.isEmpty())
                continue;
            const int p = sheet(r.first().y());
            if (QJsonArray &a = on[p]; c.first + p >= page && a.size() < 200)
                a.append(QJsonArray{r.first().x() / WIDTH, r.first().y() / HEIGHT - p, r.first().width() / WIDTH, r.first().height() / HEIGHT});
        }
    }
    for (auto it = on.cbegin(); it != on.cend(); ++it)
        if (!it->isEmpty())
            found->append({c.first + it.key(), *it});
    return c.first + c.pages < m_pages ? c.first + c.pages : -1;
}

QJsonArray Book::links(int page)
{
    QJsonArray out;
    if (page < 0 || page >= m_pages)
        return out;
    const int chapter = chapterOf(page), on = page - m_chapters[chapter].first;
    const auto t = lay(chapter);
    for (QTextBlock b = t->begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment f = it.fragment();
            if (!f.charFormat().isAnchor() || f.charFormat().anchorHref().isEmpty())
                continue;
            const int to = target(resolved(m_chapters[chapter].path, f.charFormat().anchorHref()));
            if (to < 0)
                continue;
            for (const QRectF &r : places(*t, b, f.position() - b.position(), f.position() - b.position() + f.length()))
                if (sheet(r.y()) == on && out.size() < 500)
                    out.append(QJsonArray{r.x() / WIDTH, r.y() / HEIGHT - on, r.width() / WIDTH, r.height() / HEIGHT, to});
        }
    return out;
}

QStringList Book::terms(const QString &word, const QString &next)
{
    const auto bare = [](QString w) {
        w.remove(QChar::SoftHyphen);
        while (!w.isEmpty() && !w.back().isLetterOrNumber()) w.chop(1);
        while (!w.isEmpty() && !w.front().isLetterOrNumber()) w.remove(0, 1);
        return w.left(100);
    };
    const QString a = bare(word), b = bare(next), end = word.trimmed().right(1);
    QStringList out;
    if (a.isEmpty())
        return out;
    if (!b.isEmpty() && (end == "-" || end == u"‐" || end == QChar::SoftHyphen))
        out << a + b << a + '-' + b;
    else if (!b.isEmpty() && a.back() == end && next.trimmed().front() == b.front()) // nothing between them, such as a comma
        out << a + ' ' + b;
    return out << a;
}

QStringList Book::word(int page, QPointF at)
{
    if (page < 0 || page >= m_pages)
        return {};
    const int chapter = chapterOf(page);
    const auto t = lay(chapter);
    const int hit = t->documentLayout()->hitTest({at.x() * WIDTH, (page - m_chapters[chapter].first + at.y()) * HEIGHT}, Qt::ExactHit);
    if (hit < 0)
        return {};
    const QTextBlock b = t->findBlock(hit);
    const QString text = b.text();
    const auto part = [&](qsizetype from, qsizetype *end) { // up to the next space
        while (*end < text.size() && !text[*end].isSpace()) ++*end;
        return text.sliced(from, *end - from);
    };
    qsizetype from = std::min<qsizetype>(hit - b.position(), text.size()), end = from;
    while (from > 0 && !text[from - 1].isSpace()) from--;
    const QString word = part(from, &end);
    while (end < text.size() && text[end].isSpace()) end++;
    const qsizetype second = end;
    return terms(word, part(second, &end));
}

std::pair<int, int> Book::placeOf(int page)
{
    page = std::clamp(page, 0, std::max(0, m_pages - 1));
    const int chapter = chapterOf(page);
    const double top = (page - m_chapters[chapter].first) * HEIGHT + MARGIN;
    return {chapter, std::max(0, lay(chapter)->documentLayout()->hitTest({MARGIN + 1, top + 2}, Qt::FuzzyHit))};
}

int Book::pageOf(std::pair<int, int> place)
{
    if (place.first >= m_chapters.size())
        return 0;
    const auto t = lay(place.first);
    const QTextBlock b = t->findBlock(std::min(place.second, t->characterCount() - 1));
    const auto at = places(*t, b, place.second - b.position(), place.second - b.position() + 1);
    return m_chapters[place.first].first + (at.isEmpty() ? 0 : std::min(sheet(at.first().y()), m_chapters[place.first].pages - 1));
}
