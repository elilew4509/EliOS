// SPDX-License-Identifier: GPL-2.0-or-later
#include "paper.h"
#include "letter.h"
#include "filework.h"
#include <QAbstractTextDocumentLayout>
#include <QDir>
#include <QImage>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>
#include <QTimeZone>
#include <QVariantMap>
#include <QtCore/private/qzipwriter_p.h>

QList<Paper::Run> Paper::runs(const QString &line, QList<int> *signs)
{
    QList<Run> out;
    bool bold = false, italic = false;
    QString text;
    int from = 0;
    const auto flush = [&](qsizetype to, int skip) {
        if (!text.isEmpty())
            out.append({std::exchange(text, QString()), bold, italic, from, int(to)});
        from = int(to) + skip;
    };
    const auto after = [&](qsizetype i) { return i < line.size() ? line[i] : QChar(' '); };
    for (qsizetype i = 0; i < line.size(); i++) {
        if (line[i] == '\\' && after(i + 1) == '*') {
            if (signs)
                *signs << int(i);
            text += line[++i];
            continue;
        }
        if (line[i] != '*') {
            text += line[i];
            continue;
        }
        const int n = after(i + 1) == '*' ? 2 : 1;
        const QString sign(n, '*');
        bool &on = n == 2 ? bold : italic;
        // It opens before a word if it is closed later, and closes after one. "2 * 3 * 4" stays what it is.
        const bool opens = !on && !after(i + n).isSpace() && line.indexOf(sign, i + n + 1) > 0, closes = on && i > 0 && !line[i - 1].isSpace();
        if (opens || closes) {
            flush(i, n);
            for (int k = 0; signs && k < n; k++)
                *signs << int(i) + k;
            on = !on;
        } else {
            text += sign;
        }
        i += n - 1;
    }
    flush(line.size(), 0);
    return out;
}

QList<Paper::Block> Paper::read(const QString &note)
{
    static const QRegularExpression heading("^(#{1,3})\\s+(.*)$"), bullet("^\\s*[-*•]\\s+(.*)$"), number("^\\s*(\\d{1,4})[.)]\\s+(.*)$");
    QList<Block> out;
    for (const QString &raw : note.split('\n')) {
        const QString line = raw.trimmed();
        if (line.isEmpty())
            continue;
        Block b;
        QString text = line;
        if (const auto m = heading.match(line); m.hasMatch()) {
            b.kind = out.isEmpty() ? Block::Title : Block::Heading;
            b.level = int(m.capturedLength(1));
            text = m.captured(2);
        } else if (out.isEmpty()) {
            b.kind = Block::Title;
        } else if (const auto l = bullet.match(line); l.hasMatch()) {
            b.kind = Block::Bullet;
            text = l.captured(1);
        } else if (const auto n = number.match(line); n.hasMatch()) {
            b.kind = Block::Number;
            b.level = n.captured(1).toInt();
            text = n.captured(2);
        } else if (line.startsWith(u'☐') || line.startsWith(u'☑')) {
            b.kind = Block::Box;
        }
        b.runs = runs(text);
        out << b;
    }
    return out;
}

int Paper::words(const QString &note) const
{
    int n = 0;
    for (const Block &b : read(note)) {
        QString all;
        for (const Run &r : b.runs)
            all += r.text;
        for (const QString &w : all.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts))
            n += std::any_of(w.begin(), w.end(), [](QChar c) { return c.isLetterOrNumber(); });
    }
    return n;
}

static QString escaped(const QString &text)
{
    QString out;
    for (const QChar c : text) // what XML can't hold would make Word refuse the whole file
        if (c >= ' ' || c == '\t')
            out += c;
    return out.toHtmlEscaped();
}

bool Paper::writeWord(const QList<Block> &blocks, const QString &path, bool wide, bool letter)
{
    static const QString space = "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"", head = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
    static const QString relation = "http://schemas.openxmlformats.org/officeDocument/2006/relationships/";
    QString body, lists;
    int list = 1; // 1 is that of the points; every numbered one is its own
    Block::Kind before = Block::Title;
    for (const Block &b : blocks) {
        QString p;
        switch (b.kind) {
        case Block::Title: p = "<w:pStyle w:val=\"Title\"/>"; break;
        case Block::Heading: p = QString("<w:pStyle w:val=\"Heading%1\"/>").arg(b.level); break;
        case Block::Number:
            if (before != Block::Number)
                lists += QString("<w:num w:numId=\"%1\"><w:abstractNumId w:val=\"1\"/><w:lvlOverride w:ilvl=\"0\"><w:startOverride w:val=\"%2\"/></w:lvlOverride></w:num>").arg(++list).arg(b.level);
            [[fallthrough]];
        case Block::Bullet:
            p = QString("<w:pStyle w:val=\"ListParagraph\"/><w:numPr><w:ilvl w:val=\"0\"/><w:numId w:val=\"%1\"/></w:numPr>").arg(b.kind == Block::Bullet ? 1 : list);
            break;
        default: break;
        }
        before = b.kind;
        body += "<w:p>" + (p.isEmpty() ? QString() : "<w:pPr>" + p + "</w:pPr>");
        for (const Run &r : b.runs)
            body += "<w:r>" + (r.bold || r.italic ? QString("<w:rPr>") + (r.bold ? "<w:b/>" : "") + (r.italic ? "<w:i/>" : "") + "</w:rPr>" : QString()) + "<w:t xml:space=\"preserve\">" + escaped(r.text) + "</w:t></w:r>";
        body += "</w:p>\n";
    }
    const auto style = [](const char *id, const char *name, const QString &paragraph, const QString &run) {
        return QString("<w:style w:type=\"paragraph\" w:styleId=\"%1\"><w:name w:val=\"%2\"/><w:basedOn w:val=\"Normal\"/><w:qFormat/><w:pPr>%3</w:pPr><w:rPr>%4</w:rPr></w:style>").arg(QLatin1String(id), QLatin1String(name), paragraph, run);
    };
    const auto level = [](int id, const char *format, const char *text) {
        return QString("<w:abstractNum w:abstractNumId=\"%1\"><w:multiLevelType w:val=\"singleLevel\"/><w:lvl w:ilvl=\"0\"><w:start w:val=\"1\"/><w:numFmt w:val=\"%2\"/><w:lvlText w:val=\"%3\"/><w:lvlJc w:val=\"left\"/><w:pPr><w:ind w:left=\"720\" w:hanging=\"360\"/></w:pPr></w:lvl></w:abstractNum>")
            .arg(id).arg(QLatin1String(format), QString::fromUtf8(text));
    };
    const QString heading = "<w:keepNext/><w:spacing w:before=\"240\" w:after=\"80\"/><w:outlineLvl w:val=\"%1\"/>";
    QZipWriter zip(path);
    const auto add = [&](const char *name, const QString &text) { zip.addFile(QLatin1String(name), (head + text).toUtf8()); };
    add("[Content_Types].xml", "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/><Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
        "<Override PartName=\"/word/numbering.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml\"/><Override PartName=\"/word/footer1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.footer+xml\"/></Types>");
    const QString package = "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">%1</Relationships>", one = "<Relationship Id=\"rId%1\" Type=\"" + relation + "%2\" Target=\"%3\"/>";
    add("_rels/.rels", package.arg(one.arg(1).arg("officeDocument", "word/document.xml")));
    add("word/_rels/document.xml.rels", package.arg(one.arg(1).arg("styles", "styles.xml") + one.arg(2).arg("numbering", "numbering.xml") + one.arg(3).arg("footer", "footer1.xml")));
    add("word/styles.xml", "<w:styles " + space + "><w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii=\"Times New Roman\" w:hAnsi=\"Times New Roman\" w:eastAsia=\"Times New Roman\" w:cs=\"Times New Roman\"/><w:sz w:val=\"24\"/><w:szCs w:val=\"24\"/></w:rPr></w:rPrDefault>"
        "<w:pPrDefault><w:pPr>" + (wide ? "<w:spacing w:after=\"0\" w:line=\"480\" w:lineRule=\"auto\"/>" : "<w:spacing w:after=\"140\" w:line=\"264\" w:lineRule=\"auto\"/>") + "</w:pPr></w:pPrDefault></w:docDefaults>"
        "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/><w:qFormat/></w:style>" +
        style("Title", "Title", "<w:spacing w:after=\"200\"/><w:jc w:val=\"center\"/>", "<w:b/><w:sz w:val=\"32\"/>") + style("Heading1", "heading 1", heading.arg(0), "<w:b/><w:sz w:val=\"28\"/>") +
        style("Heading2", "heading 2", heading.arg(1), "<w:b/><w:sz w:val=\"25\"/>") + style("Heading3", "heading 3", heading.arg(2), "<w:b/><w:i/>") + style("ListParagraph", "List Paragraph", "<w:ind w:left=\"720\"/><w:contextualSpacing/>", {}) + "</w:styles>");
    add("word/numbering.xml", "<w:numbering " + space + ">" + level(0, "bullet", "•") + level(1, "decimal", "%1.") + "<w:num w:numId=\"1\"><w:abstractNumId w:val=\"0\"/></w:num>" + lists + "</w:numbering>");
    add("word/footer1.xml", "<w:ftr " + space + "><w:p><w:pPr><w:spacing w:line=\"240\" w:lineRule=\"auto\"/><w:jc w:val=\"right\"/></w:pPr><w:r><w:fldChar w:fldCharType=\"begin\"/></w:r><w:r><w:instrText>PAGE</w:instrText></w:r><w:r><w:fldChar w:fldCharType=\"end\"/></w:r></w:p></w:ftr>");
    add("word/document.xml", "<w:document " + space + " xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><w:body>" + body + "<w:sectPr><w:footerReference w:type=\"default\" r:id=\"rId3\"/><w:pgSz " +
        (letter ? "w:w=\"12240\" w:h=\"15840\"" : "w:w=\"11906\" w:h=\"16838\"") + "/><w:pgMar w:top=\"1440\" w:right=\"1440\" w:bottom=\"1440\" w:left=\"1440\" w:header=\"720\" w:footer=\"720\" w:gutter=\"0\"/></w:sectPr></w:body></w:document>");
    zip.close();
    return zip.status() == QZipWriter::NoError;
}

bool Paper::writePdf(const QList<Block> &blocks, const QString &path, bool wide, bool letter)
{
    // The sheet is in points; margins and indents in the text are in Qt's 1/96 inch, which it converts for the device itself.
    constexpr double MARGIN = 72, PT = 96 / 72.0;
    QTextDocument t;
    QFont font(QStringList{"Liberation Serif", "DejaVu Serif"});
    font.setPointSizeF(12);
    t.setDefaultFont(font);
    t.setDocumentMargin(0);
    t.setIndentWidth(28 * PT);
    QTextCursor c(&t);
    QTextList *list = nullptr;
    Block::Kind before = Block::Title;
    for (qsizetype i = 0; i < blocks.size(); i++) {
        const Block &b = blocks[i];
        QTextBlockFormat f;
        QTextCharFormat base;
        base.setFont(font);
        f.setLineHeight(wide ? 200 : 110, QTextBlockFormat::ProportionalHeight);
        f.setBottomMargin(wide ? 0 : 7 * PT);
        if (b.kind == Block::Title || b.kind == Block::Heading) {
            base.setFontWeight(QFont::Bold);
            base.setFontPointSize(b.kind == Block::Title ? 16 : b.level == 1 ? 14 : b.level == 2 ? 12.5 : 12);
            base.setFontItalic(b.kind == Block::Heading && b.level == 3);
            f.setTopMargin(b.kind == Block::Title ? 0 : 12 * PT);
            f.setBottomMargin((b.kind == Block::Title ? 10 : 4) * PT);
            f.setHeadingLevel(b.kind == Block::Title ? 0 : b.level);
            if (b.kind == Block::Title)
                f.setAlignment(Qt::AlignHCenter);
        }
        if (i)
            c.insertBlock();
        c.setBlockFormat(f);
        if (b.kind == Block::Bullet || b.kind == Block::Number) {
            if (b.kind != before || !list) {
                QTextListFormat l;
                l.setStyle(b.kind == Block::Bullet ? QTextListFormat::ListDisc : QTextListFormat::ListDecimal);
                if (b.kind == Block::Number)
                    l.setStart(b.level);
                list = c.createList(l);
            } else {
                list->add(c.block());
            }
        } else {
            list = nullptr;
        }
        before = b.kind;
        for (const Run &r : b.runs) {
            QTextCharFormat one = base;
            if (r.bold)
                one.setFontWeight(QFont::Bold);
            if (r.italic)
                one.setFontItalic(true);
            c.insertText(r.text, one);
        }
    }
    QPdfWriter pdf(path);
    pdf.setPageSize(QPageSize(letter ? QPageSize::Letter : QPageSize::A4));
    pdf.setPageMargins({});
    pdf.setResolution(1200);
    pdf.setCreator("EliOS Notes");
    if (!blocks.isEmpty()) {
        QString title;
        for (const Run &r : blocks.first().runs)
            title += r.text;
        pdf.setTitle(title);
    }
    const QSizeF sheet = pdf.pageLayout().pageSize().size(QPageSize::Point), room = sheet - QSizeF(2 * MARGIN, 2 * MARGIN);
    t.documentLayout()->setPaintDevice(&pdf);
    const double dots = pdf.resolution() / 72.0;
    t.setPageSize(room * dots);
    QPainter p;
    if (!p.begin(&pdf))
        return false;
    const int pages = t.pageCount();
    for (int n = 0; n < pages; n++) {
        if (n && !pdf.newPage())
            return false;
        p.save();
        p.translate(MARGIN * dots, MARGIN * dots - n * room.height() * dots);
        QAbstractTextDocumentLayout::PaintContext context;
        context.palette.setColor(QPalette::Text, Qt::black);
        context.clip = QRectF(0, n * room.height() * dots, room.width() * dots, room.height() * dots);
        p.setClipRect(context.clip);
        t.documentLayout()->draw(&p, context);
        p.restore();
        if (pages > 1) {
            p.setFont(font);
            p.drawText(QRectF(MARGIN * dots, (sheet.height() - 50) * dots, room.width() * dots, 20 * dots), Qt::AlignRight | Qt::AlignTop, QString::number(n + 1));
        }
    }
    return p.end();
}

bool Paper::bind(int count, const std::function<QImage(int, QSize)> &next, const QString &path, bool letter)
{
    constexpr int DOTS = 200; // an inch: small writing stays readable, and a photo takes one or two megabytes
    constexpr double EDGE = 18; // points
    QPdfWriter pdf(path);
    pdf.setPageSize(QPageSize(letter ? QPageSize::Letter : QPageSize::A4));
    pdf.setPageMargins({});
    pdf.setResolution(1200);
    pdf.setCreator("EliOS");
    const QSizeF upright = QSizeF(pdf.pageLayout().pageSize().size(QPageSize::Point)) - QSizeF(2 * EDGE, 2 * EDGE);
    const int most = int(upright.height() / 72 * DOTS);
    QPainter p;
    for (int n = 0; n < count; n++) {
        QImage picture = next(n, QSize(most, most));
        if (picture.isNull())
            return false;
        const bool across = picture.width() > picture.height();
        const QSizeF room = across ? upright.transposed() : upright;
        pdf.setPageOrientation(across ? QPageLayout::Landscape : QPageLayout::Portrait);
        if (n ? !pdf.newPage() : !p.begin(&pdf))
            return false;
        const QSizeF size = QSizeF(picture.size()).scaled(room, Qt::KeepAspectRatio);
        if (const int sharp = int(size.width() / 72 * DOTS); picture.width() > sharp)
            picture = picture.scaledToWidth(sharp, Qt::SmoothTransformation);
        if (picture.hasAlphaChannel()) { // paper is white
            QImage paper(picture.size(), QImage::Format_RGB32);
            paper.fill(Qt::white);
            QPainter(&paper).drawImage(0, 0, picture);
            picture = paper;
        }
        const double dots = pdf.resolution() / 72.0;
        const QPointF at(EDGE + (room.width() - size.width()) / 2, EDGE + (room.height() - size.height()) / 2);
        p.drawImage(QRectF(at * dots, size * dots), picture);
    }
    return p.end();
}

QVariantMap Paper::make(const QString &note, bool word, bool wide) const
{
    const QList<Block> blocks = read(note);
    if (blocks.isEmpty())
        return {{"path", ""}, {"error", tr("There is nothing in this note.")}};
    QString name;
    for (const Run &r : blocks.first().runs)
        name += r.text;
    static const QRegularExpression bad(R"([/\\:*?"<>|\x00-\x1f]+)"); // also for the computer of whoever gets it
    name = name.replace(bad, " ").simplified().left(80);
    while (name.startsWith('.'))
        name.remove(0, 1);
    const QString folder = QDir::homePath() + "/Downloads"; // where the browser finds it
    QDir().mkpath(folder);
    const QString path = FileWork::freeName(folder, (name.isEmpty() ? tr("Note") : name) + (word ? ".docx" : ".pdf"));
    const bool letter = letterPaper();
    if (word ? writeWord(blocks, path, wide, letter) : writePdf(blocks, path, wide, letter))
        return {{"path", path}, {"error", ""}};
    QFile::remove(path);
    return {{"path", ""}, {"error", tr("The file could not be written. Is there room left?")}};
}
