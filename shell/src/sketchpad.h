// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QImage>
#include <QQuickPaintedItem>

// A sheet of paper to draw on with a finger. Drawn at the screen's own resolution, and only the
// strip around the finger is redrawn. Undo keeps the squares that a stroke changed, not whole pages.
class SketchPad : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString tool MEMBER m_tool NOTIFY toolChanged) // pen, marker, eraser
    Q_PROPERTY(QColor colour MEMBER m_colour NOTIFY toolChanged)
    Q_PROPERTY(qreal thickness MEMBER m_thickness NOTIFY toolChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(bool modified READ modified NOTIFY changed)
    Q_PROPERTY(bool blank READ blank NOTIFY changed)
public:
    explicit SketchPad(QQuickItem *parent = nullptr);
    void paint(QPainter *painter) override;
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool modified() const { return m_modified; }
    bool blank() const { return m_blank; }
    Q_INVOKABLE bool load(const QString &path); // "" for a new sheet
    Q_INVOKABLE QString save(const QString &path); // error text or ""
    Q_INVOKABLE QString create() const; // a free name in ~/Pictures/Sketches
    Q_INVOKABLE void undo() { step(m_undo, m_redo); }
    Q_INVOKABLE void redo() { step(m_redo, m_undo); }
    const QImage &page() const { return m_page; }

    // The finger, in the item's coordinates.
    void begin(QPointF at);
    void extend(QPointF to);
    void end();

signals:
    void toolChanged();
    void changed();

protected:
    void touchEvent(QTouchEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override { begin(event->position()); }
    void mouseMoveEvent(QMouseEvent *event) override { extend(event->position()); }
    void mouseReleaseEvent(QMouseEvent *) override { end(); }
    void touchUngrabEvent() override { end(); }

private:
    struct Tile { QPoint at; QImage old; };
    using Step = QList<Tile>;
    void prepare();
    QTransform placement() const; // from the page to the item
    void keep(const QRect &area);
    void line(QPointF from, QPointF control, QPointF to);
    void step(QList<Step> &from, QList<Step> &to);
    QImage m_page;
    QString m_tool = "pen";
    QColor m_colour = Qt::black;
    qreal m_thickness = 6;
    QList<Step> m_undo, m_redo;
    Step m_step;
    QPointF m_previous, m_middle;
    int m_finger = -1;
    bool m_drawing = false, m_modified = false, m_blank = true;
};
