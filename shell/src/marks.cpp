// SPDX-License-Identifier: GPL-2.0-or-later
#include "marks.h"
#include "document.h"
#include "filework.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

constexpr double PAGE = 1000; // a page's width
constexpr int MOST_MARKS = 50000;

static QFont letters(double size)
{
    QFont f(QStringList{"Liberation Sans", "DejaVu Sans"});
    f.setPixelSize(std::clamp(int(std::lround(size)), 4, 400));
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

void Marks::Mark::measure()
{
    if (kind == Text)
        box = QFontMetricsF(letters(size)).boundingRect(text).united(QRectF(0, -size * 0.8, size, size)).translated(points.value(0)).adjusted(-3, -3, 3, 3);
    else
        box = points.boundingRect().adjusted(-size, -size, size, size);
}

void Marks::Mark::draw(QPainter *painter, const QColor &ink) const
{
    QColor c = ink.alpha() ? ink : colour;
    if (kind == Text) {
        painter->setPen(c);
        painter->setFont(letters(size));
        painter->drawText(points.value(0), text);
        return;
    }
    if (kind == Marker)
        c.setAlphaF(0.4f);
    painter->setPen(QPen(c, size, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    if (points.size() == 1) {
        painter->drawPoint(points[0]);
        return;
    }
    // Curves through the middles between the points, as in Sketch.
    QPainterPath path(points.value(0));
    for (qsizetype i = 1; i + 1 < points.size(); i++)
        path.quadTo(points[i], (points[i] + points[i + 1]) / 2);
    path.lineTo(points.last());
    painter->drawPath(path);
}

void Marks::draw(QPainter *painter, const QList<One> &marks, int page, const QColor &ink)
{
    painter->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    const QRectF seen = painter->hasClipping() ? painter->clipBoundingRect() : QRectF();
    for (const One &m : marks)
        if (m->page == page && (seen.isNull() || seen.intersects(m->box)))
            m->draw(painter, ink);
}

// ---- kept

Marks *Marks::shared()
{
    static auto *one = new Marks;
    return one;
}

Marks::Marks(QObject *parent) : QObject(parent)
{
    m_later.setSingleShot(true);
    m_later.setInterval(1000);
    connect(&m_later, &QTimer::timeout, this, &Marks::keep);
}

static QString folder() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/elios/marks"; }

// Its beginning, end and size: films of a megabyte a page are not read through for this.
QString Marks::keyOf(const QString &file)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    constexpr qint64 PART = 256 * 1024;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QByteArray::number(f.size()) + '\n');
    hash.addData(f.read(PART));
    if (f.size() > PART && f.seek(std::max(PART, f.size() - PART)))
        hash.addData(f.read(PART));
    return hash.result().toHex().left(40);
}

QVariantList Marks::pages() const
{
    QVariantList out;
    for (const One &m : m_marks)
        if (!out.contains(m->page))
            out << m->page;
    return out;
}

void Marks::open(const QString &file)
{
    if (file == m_file)
        return;
    close();
    m_file = file;
    m_key = keyOf(file);
    QList<One> marks;
    if (QFile f(folder() + '/' + m_key + ".json"); !m_key.isEmpty() && f.open(QIODevice::ReadOnly))
        for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).object()["marks"].toArray()) {
            Mark m;
            const QString kind = v["kind"].toString();
            m.kind = kind == "text" ? Mark::Text : kind == "marker" ? Mark::Marker : Mark::Pen;
            m.page = v["page"].toInt();
            m.colour = QColor(v["colour"].toString());
            m.size = std::clamp(v["size"].toDouble(), 0.5, 400.0);
            m.text = v["text"].toString();
            const QJsonArray points = v["points"].toArray(); // in tenths
            for (qsizetype i = 0; i + 1 < points.size(); i += 2)
                m.points << QPointF(points[i].toDouble() / 10, points[i + 1].toDouble() / 10);
            if (m.points.isEmpty() || !m.colour.isValid() || marks.size() >= MOST_MARKS)
                continue;
            m.measure();
            marks << std::make_shared<const Mark>(m);
        }
    set(marks, false);
}

void Marks::close()
{
    if (m_later.isActive())
        keep();
    m_file.clear();
    m_key.clear();
    m_undo.clear();
    m_redo.clear();
    m_problem.clear();
    set({}, false);
}

void Marks::keep()
{
    m_later.stop();
    if (m_key.isEmpty())
        return;
    const QString path = folder() + '/' + m_key + ".json";
    QString problem;
    if (m_marks.isEmpty()) {
        QFile::remove(path);
    } else {
        QJsonArray out;
        for (const One &m : std::as_const(m_marks)) {
            QJsonArray points;
            for (const QPointF &p : m->points) {
                points.append(int(std::lround(p.x() * 10)));
                points.append(int(std::lround(p.y() * 10)));
            }
            QJsonObject o{{"kind", m->kind == Mark::Text ? "text" : m->kind == Mark::Marker ? "marker" : "pen"}, {"page", m->page}, {"colour", m->colour.name()}, {"size", m->size}, {"points", points}};
            if (m->kind == Mark::Text)
                o["text"] = m->text;
            out.append(o);
        }
        QDir().mkpath(folder());
        QSaveFile f(path);
        const QByteArray json = QJsonDocument(QJsonObject{{"file", m_file}, {"marks", out}}).toJson(QJsonDocument::Compact);
        if (!f.open(QIODevice::WriteOnly) || f.write(json) != json.size() || !f.commit())
            problem = tr("What you wrote could not be saved. Is there room left?");
    }
    if (m_problem != problem) {
        m_problem = problem;
        emit changed();
    }
}

// ---- changed

void Marks::set(const QList<One> &marks, bool step)
{
    if (step) {
        m_undo << m_marks; // the marks themselves are shared, so this is little
        if (m_undo.size() > 200)
            m_undo.removeFirst();
        m_redo.clear();
        m_later.start();
    }
    {
        const std::lock_guard lock(m_mutex);
        m_marks = marks;
    }
    m_version++;
    emit changed();
}

void Marks::step(QList<QList<One>> &from, QList<QList<One>> &to)
{
    if (from.isEmpty())
        return;
    to << m_marks;
    const QList<One> marks = from.takeLast();
    m_later.start();
    set(marks, false);
}

void Marks::add(Mark mark)
{
    if (m_key.isEmpty() || mark.points.isEmpty() || m_marks.size() >= MOST_MARKS)
        return;
    mark.measure();
    QList<One> marks = m_marks;
    marks << std::make_shared<const Mark>(std::move(mark));
    set(marks);
}

static double distance(QPointF p, QPointF a, QPointF b)
{
    const QPointF d = b - a;
    const double length = QPointF::dotProduct(d, d), t = length > 0 ? std::clamp(QPointF::dotProduct(p - a, d) / length, 0.0, 1.0) : 0;
    const QPointF off = p - (a + t * d);
    return std::hypot(off.x(), off.y());
}

bool Marks::erase(int page, QPointF at, double radius, bool begins)
{
    const auto hit = [&](const One &m) {
        if (m->page != page || !m->box.adjusted(-radius, -radius, radius, radius).contains(at))
            return false;
        if (m->kind == Mark::Text)
            return true;
        for (qsizetype i = 0; i < m->points.size(); i++)
            if (distance(at, m->points[std::max<qsizetype>(0, i - 1)], m->points[i]) <= radius + m->size / 2)
                return true;
        return false;
    };
    QList<One> marks = m_marks;
    if (!marks.removeIf(hit))
        return false;
    if (!begins)
        m_later.start();
    set(marks, begins);
    return true;
}

QVariantMap Marks::textAt(int page, qreal x, qreal y) const
{
    for (qsizetype i = m_marks.size() - 1; i >= 0; i--)
        if (const Mark &m = *m_marks[i]; m.kind == Mark::Text && m.page == page && m.box.contains(x, y))
            return {{"at", int(i)}, {"text", m.text}, {"size", m.size}, {"colour", m.colour}, {"x", m.points[0].x()}, {"y", m.points[0].y()}};
    return {};
}

void Marks::write(int page, qreal x, qreal y, const QString &text, qreal size, const QColor &colour, int instead)
{
    const QString line = text.simplified().left(500);
    QList<One> marks = m_marks;
    if (instead >= 0 && instead < marks.size())
        marks.removeAt(instead);
    else if (line.isEmpty())
        return;
    if (!line.isEmpty()) {
        Mark m{Mark::Text, page, colour, size, QPolygonF{{x, y}}, line, {}};
        m.measure();
        marks << std::make_shared<const Mark>(m);
    }
    if (!m_key.isEmpty())
        set(marks);
}

// ---- a PDF with both

QByteArray Marks::sheets(const QVariantList &shapes, const QList<int> &pages) const
{
    QBuffer out;
    out.open(QIODevice::WriteOnly);
    {
        QPdfWriter w(&out);
        w.setResolution(1200);
        w.setPageMargins({0, 0, 0, 0});
        QPainter p;
        for (qsizetype i = 0; i < pages.size(); i++) {
            w.setPageSize(QPageSize(QSizeF(612, 612 * shapes[pages[i]].toDouble()), QPageSize::Point, {}, QPageSize::ExactMatch));
            if (i)
                w.newPage();
            else if (!p.begin(&w))
                return {};
            p.resetTransform();
            p.scale(w.width() / PAGE, w.width() / PAGE);
            draw(&p, m_marks, pages[i], Qt::transparent);
        }
    }
    return out.data();
}

void Marks::make(const QVariantList &shapes)
{
    if (busy())
        return;
    keep();
    QList<int> pages;
    QStringList numbers;
    for (const QVariant &v : this->pages())
        if (v.toInt() >= 0 && v.toInt() < shapes.size())
            pages << v.toInt();
    std::sort(pages.begin(), pages.end());
    for (const int n : std::as_const(pages))
        numbers << QString::number(n);
    const QByteArray writing = pages.isEmpty() ? QByteArray() : sheets(shapes, pages);
    if (writing.isEmpty()) {
        emit made({}, tr("Nothing is written on it yet."));
        return;
    }
    m_process = new QProcess(this);
    m_process->setStandardErrorFile(QProcess::nullDevice());
    const auto end = [this, file = m_file](bool good) {
        QProcess *p = std::exchange(m_process, nullptr);
        if (!p)
            return;
        p->disconnect(this);
        const QByteArray pdf = good ? p->readAllStandardOutput() : QByteArray();
        p->deleteLater();
        const QFileInfo from(file);
        const QString where = QFileInfo(from.path()).isWritable() ? from.path() : QDir::homePath() + "/Downloads";
        const QString path = FileWork::freeName(where, tr("%1 (written).pdf").arg(from.completeBaseName()));
        QString error;
        if (!pdf.startsWith("%PDF-"))
            error = tr("No PDF could be made of this document.");
        else if (QSaveFile f(path); !f.open(QIODevice::WriteOnly) || f.write(pdf) != pdf.size() || !f.commit())
            error = tr("The file could not be written. Is there room left?");
        emit busyChanged();
        emit made(error.isEmpty() ? path : QString(), error);
    };
    connect(m_process, &QProcess::finished, this, [end](int code, QProcess::ExitStatus how) { end(how == QProcess::NormalExit && code == 0); });
    QTimer::singleShot(120000, m_process, [p = m_process] { p->kill(); });
    if (!Document::start(m_process, m_file, {numbers.join(',')}, "stamp")) {
        end(false);
        return;
    }
    m_process->write(writing);
    m_process->closeWriteChannel();
    emit busyChanged();
}

// ---- seen

QImage MarksProvider::requestImage(const QString &id, QSize *size, const QSize &)
{
    const QStringList n = id.split('/');
    const int width = n.value(1).toInt(), height = n.value(2).toInt();
    const QString colours = n.value(3);
    QRect part(0, 0, width, height);
    if (n.size() >= 9)
        part = QRect(n[5].toInt(), n[6].toInt(), n[7].toInt(), n[8].toInt());
    if (width < 1 || part.isEmpty() || qint64(part.width()) * part.height() > 40'000'000)
        part = QRect(0, 0, 1, 1);
    QImage out(part.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.translate(-part.topLeft());
    p.scale(width / PAGE, width / PAGE);
    p.setClipRect(QRectF(part.x() * PAGE / width, part.y() * PAGE / width, part.width() * PAGE / width, part.height() * PAGE / width));
    Marks::draw(&p, Marks::shared()->all(), n.value(0).toInt(), colours.size() == 13 ? QColor('#' + colours.right(6)) : QColor(Qt::transparent));
    *size = out.size();
    return out;
}

MarkPad::MarkPad(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAcceptTouchEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setKeepTouchGrab(true);
    setKeepMouseGrab(true);
    connect(this, &MarkPad::moved, this, [this] { update(); });
    connect(this, &MarkPad::changed, this, [this] { update(); });
    connect(Marks::shared(), &Marks::changed, this, [this] { update(); });
}

int MarkPad::pageAt(double y) const
{
    int a = 0, b = count() - 1;
    while (a < b) {
        const int m = (a + b + 1) / 2;
        top(m) <= y ? a = m : b = m - 1;
    }
    return a;
}

void MarkPad::paint(QPainter *painter)
{
    if (!count() || m_sheet < 1)
        return;
    const QRectF dirty = painter->hasClipping() ? painter->clipBoundingRect() : boundingRect();
    const QList<Marks::One> marks = Marks::shared()->all();
    for (int p = pageAt(dirty.top()); p < count() && top(p) < dirty.bottom(); p++) {
        painter->save();
        painter->translate(m_origin.x(), top(p));
        painter->scale(m_sheet / PAGE, m_sheet / PAGE);
        painter->setClipRect(QRectF(0, 0, PAGE, (m_tops[p + 1] - m_tops[p]) * PAGE), Qt::IntersectClip);
        Marks::draw(painter, marks, p, m_ink);
        if (m_down && m_mark.page == p && !m_mark.points.isEmpty())
            m_mark.draw(painter, m_ink);
        painter->restore();
    }
}

QPointF MarkPad::onPage(QPointF at) const
{
    const int p = m_mark.page;
    return {std::clamp((at.x() - m_origin.x()) / m_sheet, 0.0, 1.0) * PAGE, std::clamp((at.y() - top(p)) / m_sheet, 0.0, m_tops[p + 1] - m_tops[p]) * PAGE};
}

void MarkPad::refresh(const QRectF &box)
{
    const double s = m_sheet / PAGE;
    update(QRectF(m_origin.x() + box.x() * s, top(m_mark.page) + box.y() * s, box.width() * s, box.height() * s).toAlignedRect().adjusted(-2, -2, 2, 2));
}

void MarkPad::begin(QPointF at)
{
    if (!count() || m_sheet < 1)
        return;
    m_mark = Marks::Mark{m_tool == "marker" ? Marks::Mark::Marker : Marks::Mark::Pen, pageAt(at.y()), m_colour, m_tool == "marker" ? m_thickness * 7 : m_thickness, {}, {}, {}};
    m_way = 0;
    m_erased = false;
    m_down = true;
    m_middle = at;
    if (m_tool == "eraser")
        m_erased = Marks::shared()->erase(m_mark.page, onPage(at), 12, true);
    else if (m_tool != "text")
        m_mark.points << onPage(at);
    extend(at);
}

void MarkPad::extend(QPointF to)
{
    if (!m_down)
        return;
    const QPointF off = to - m_middle;
    m_middle = to;
    m_way += std::hypot(off.x(), off.y());
    const QPointF p = onPage(to);
    if (m_tool == "eraser") {
        if (Marks::shared()->erase(m_mark.page, p, 12, !m_erased))
            m_erased = true;
        return;
    }
    if (m_mark.points.isEmpty())
        return;
    if (m_mark.points.size() > 1 || m_way > 0) {
        if ((p - m_mark.points.last()).manhattanLength() < 1.2 || m_mark.points.size() > 20000)
            return;
        m_mark.points << p;
    }
    // Only the strip around the finger is drawn again.
    refresh(QPolygonF(m_mark.points.mid(std::max<qsizetype>(0, m_mark.points.size() - 4))).boundingRect().adjusted(-m_mark.size, -m_mark.size, m_mark.size, m_mark.size));
}

void MarkPad::end(bool good)
{
    if (!std::exchange(m_down, false))
        return;
    if (good && m_tool == "text" && m_way < 20) {
        const QPointF p = onPage(m_middle);
        emit touched(m_mark.page, p.x(), p.y());
    } else if (good && !m_mark.points.isEmpty()) {
        Marks::shared()->add(m_mark);
    }
    m_mark.points.clear();
    update();
}

void MarkPad::touchEvent(QTouchEvent *event)
{
    QList<QPointF> down;
    for (const QEventPoint &p : event->points())
        if (p.state() != QEventPoint::Released)
            down << p.position();
    const auto writing = std::find_if(event->points().begin(), event->points().end(), [this](const QEventPoint &p) { return p.id() == m_finger; });
    const auto &first = event->points().first();
    if (m_fingers < 2 && down.size() >= 2 && (!m_down || m_way < 25)) { // a second one, and the first has hardly written: they move the pages
        end(false);
        m_fingers = 2;
        m_apart = 0;
    }
    if (m_fingers >= 2) {
        if (down.size() == 2) {
            const QPointF middle = (down[0] + down[1]) / 2, across = down[1] - down[0];
            const double apart = std::max(20.0, std::hypot(across.x(), across.y()));
            if (m_apart > 0)
                emit dragged(middle.x() - m_middle.x(), middle.y() - m_middle.y(), apart / m_apart, middle.x(), middle.y());
            m_middle = middle;
            m_apart = apart;
        } else {
            m_apart = 0; // begins again with the next pair
        }
    } else if (first.state() == QEventPoint::Pressed && !m_down && event->points().size() == 1) {
        m_fingers = 1;
        m_finger = first.id();
        begin(first.position());
    } else if (m_down && writing != event->points().end()) { // the edge of the hand is ignored
        extend(writing->position());
        if (writing->state() == QEventPoint::Released)
            end(true);
    }
    if (down.isEmpty())
        m_fingers = 0;
    event->accept();
}
