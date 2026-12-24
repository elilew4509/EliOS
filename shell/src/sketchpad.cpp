// SPDX-License-Identifier: GPL-2.0-or-later
#include "sketchpad.h"
#include <QDateTime>
#include <QDir>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QSaveFile>
#include <cmath>

static constexpr int TILE = 128;                    // 64 kB each
static constexpr int MOST_TILES = 480;              // 30 MB of undo
static const QRgb PAPER = qRgb(0xfd, 0xfc, 0xf8);

SketchPad::SketchPad(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptTouchEvents(true);
    setOpaquePainting(true);
}

void SketchPad::prepare()
{
    if (!m_page.isNull() || width() < 1 || height() < 1)
        return;
    const qreal ratio = window() ? window()->effectiveDevicePixelRatio() : 1;
    m_page = QImage((size() * ratio).toSize(), QImage::Format_RGB32);
    m_page.fill(PAPER);
}

// One to one if the page has the item's size; else, after turning the iPad, as large as fits.
QTransform SketchPad::placement() const
{
    const qreal ratio = window() ? window()->effectiveDevicePixelRatio() : 1, own = 1 / ratio;
    const QSizeF page = m_page.size();
    const qreal scale = std::min({own, width() / page.width(), height() / page.height()});
    const QPointF corner((width() - page.width() * scale) / 2, (height() - page.height() * scale) / 2);
    return QTransform::fromTranslate(std::round(corner.x() * ratio) / ratio, std::round(corner.y() * ratio) / ratio).scale(scale, scale);
}

void SketchPad::paint(QPainter *painter)
{
    prepare();
    const QRectF clip = painter->hasClipping() ? painter->clipBoundingRect() : boundingRect();
    const QTransform place = placement();
    const QRectF sheet = place.mapRect(QRectF(m_page.rect()));
    if (!sheet.contains(clip))
        painter->fillRect(clip, fillColor());
    const QRect part = place.inverted().mapRect(clip).toAlignedRect().adjusted(-1, -1, 1, 1) & m_page.rect();
    painter->setRenderHint(QPainter::SmoothPixmapTransform, place.m11() * (window() ? window()->effectiveDevicePixelRatio() : 1) < 0.999);
    painter->drawImage(place.mapRect(QRectF(part)), m_page, part);
}

bool SketchPad::load(const QString &path)
{
    m_page = {};
    if (!path.isEmpty()) {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        if (reader.size().width() > 4096 || reader.size().height() > 4096)
            reader.setScaledSize(reader.size().scaled(2048, 2048, Qt::KeepAspectRatio));
        const QImage read = reader.read();
        if (!read.isNull()) {
            m_page = QImage(read.size(), QImage::Format_RGB32);
            m_page.fill(PAPER); // under what is see-through
            QPainter(&m_page).drawImage(0, 0, read);
        }
    }
    m_undo.clear();
    m_redo.clear();
    m_modified = false;
    m_blank = m_page.isNull();
    update();
    emit changed();
    return path.isEmpty() || !m_blank;
}

QString SketchPad::create() const
{
    const QString folder = QDir::homePath() + "/Pictures/Sketches";
    QDir().mkpath(folder);
    const QString base = folder + "/Sketch " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH.mm");
    QString path = base + ".png";
    for (int i = 2; QFileInfo::exists(path); i++)
        path = base + QString(" (%1).png").arg(i);
    return path;
}

QString SketchPad::save(const QString &path)
{
    QSaveFile f(path);
    if (m_page.isNull() || !f.open(QIODevice::WriteOnly) || !m_page.save(&f, "PNG", 70) || !f.commit())
        return tr("The sketch could not be saved.");
    m_modified = false;
    emit changed();
    return {};
}

void SketchPad::keep(const QRect &area)
{
    const QRect r = area & m_page.rect();
    if (r.isEmpty())
        return;
    for (int y = r.top() / TILE; y <= r.bottom() / TILE; y++)
        for (int x = r.left() / TILE; x <= r.right() / TILE; x++) {
            const QPoint at(x * TILE, y * TILE);
            if (std::none_of(m_step.cbegin(), m_step.cend(), [&](const Tile &t) { return t.at == at; }))
                m_step << Tile{at, m_page.copy(QRect(at, QSize(TILE, TILE)) & m_page.rect())};
        }
}

void SketchPad::line(QPointF from, QPointF control, QPointF to)
{
    const QTransform place = placement();
    const qreal ratio = window() ? window()->effectiveDevicePixelRatio() : 1;
    const qreal wide = m_thickness * ratio * (m_tool == "marker" ? 3.5 : m_tool == "eraser" ? 5 : 1);
    QPainterPath path(from);
    path.quadTo(control, to);
    const QRect area = path.controlPointRect().adjusted(-wide, -wide, wide, wide).toAlignedRect();
    keep(area);
    QPainter p(&m_page);
    p.setRenderHint(QPainter::Antialiasing);
    QColor ink = m_tool == "eraser" ? QColor(PAPER) : m_colour;
    if (m_tool == "marker") {
        // The darker of paper and ink, so that a stroke crossing itself leaves no blots.
        p.setCompositionMode(QPainter::CompositionMode_Darken);
        ink = QColor::fromRgbF(0.5f + ink.redF() / 2, 0.5f + ink.greenF() / 2, 0.5f + ink.blueF() / 2);
    }
    p.setPen(QPen(ink, wide, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (from == to)
        p.drawPoint(from);
    else
        p.drawPath(path);
    update(place.mapRect(QRectF(area)).toAlignedRect().adjusted(-1, -1, 1, 1));
}

void SketchPad::begin(QPointF at)
{
    prepare();
    if (m_drawing || m_page.isNull())
        return;
    m_drawing = true;
    m_step.clear();
    m_previous = m_middle = placement().inverted().map(at);
    line(m_middle, m_middle, m_middle);
}

void SketchPad::extend(QPointF to)
{
    if (!m_drawing)
        return;
    // Curves through the middles between the points: smooth, without waiting for later points.
    const QPointF p = placement().inverted().map(to), middle = (m_previous + p) / 2;
    if ((p - m_previous).manhattanLength() < 2)
        return;
    line(m_middle, m_previous, middle);
    m_previous = p;
    m_middle = middle;
}

void SketchPad::end()
{
    if (!m_drawing)
        return;
    if (m_middle != m_previous)
        line(m_middle, (m_middle + m_previous) / 2, m_previous);
    m_drawing = false;
    m_finger = -1;
    m_undo << m_step;
    m_step.clear();
    m_redo.clear();
    qsizetype tiles = 0;
    for (const Step &s : std::as_const(m_undo))
        tiles += s.size();
    while (tiles > MOST_TILES && m_undo.size() > 1)
        tiles -= m_undo.takeFirst().size();
    m_modified = true;
    m_blank = false;
    emit changed();
}

void SketchPad::step(QList<Step> &from, QList<Step> &to)
{
    if (m_drawing || from.isEmpty())
        return;
    Step s = from.takeLast();
    QPainter p(&m_page);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    for (Tile &t : s) {
        const QImage now = m_page.copy(QRect(t.at, t.old.size()));
        p.drawImage(t.at, t.old);
        t.old = now;
    }
    p.end();
    to << s;
    m_modified = true;
    update();
    emit changed();
}

void SketchPad::touchEvent(QTouchEvent *event)
{
    // One finger draws. Others, and the edge of the hand, are ignored until it leaves.
    for (const QEventPoint &p : event->points()) {
        if (p.state() == QEventPoint::Pressed && m_finger < 0) {
            m_finger = p.id();
            begin(p.position());
        } else if (p.id() == m_finger && p.state() == QEventPoint::Updated) {
            extend(p.position());
        } else if (p.id() == m_finger && p.state() == QEventPoint::Released) {
            extend(p.position());
            end();
        }
    }
    event->accept();
}
