// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QColor>
#include <QImage>
#include <QObject>
#include <QPolygonF>
#include <QProcess>
#include <QQuickImageProvider>
#include <QQuickPaintedItem>
#include <QTimer>
#include <memory>
#include <mutex>

class QPainter;

// What the user writes on the pages of a PDF in Reader. The PDF stays as it is: the writing is kept beside Reader's own files, by
// what the PDF holds, so that it is found again when the file has moved. make() puts both into a new PDF, to hand in.
// On paper everything is measured in thousandths of the page's width.
class Marks : public QObject {
    Q_OBJECT
    Q_PROPERTY(int version READ version NOTIFY changed)       // another one after each change
    Q_PROPERTY(QVariantList pages READ pages NOTIFY changed)  // those that have some
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)   // with keeping it
public:
    struct Mark {
        enum Kind { Pen, Marker, Text } kind = Pen;
        int page = 0;
        QColor colour;
        double size = 3;     // of the line, or the letters' height
        QPolygonF points;    // Text: one, where its first line stands
        QString text;
        QRectF box;          // measured by measure()
        void measure();
        void draw(QPainter *painter, const QColor &ink) const; // ink: instead of its own color, or none
    };
    using One = std::shared_ptr<const Mark>;
    explicit Marks(QObject *parent = nullptr);
    ~Marks() override { close(); }
    static Marks *shared();
    int version() const { return m_version; }
    QVariantList pages() const;
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool busy() const { return m_process != nullptr; }
    QString problem() const { return m_problem; }
    Q_INVOKABLE void open(const QString &file);
    Q_INVOKABLE void close();
    Q_INVOKABLE void keep(); // now, not in a moment
    Q_INVOKABLE void undo() { step(m_undo, m_redo); }
    Q_INVOKABLE void redo() { step(m_redo, m_undo); }
    Q_INVOKABLE QVariantMap textAt(int page, qreal x, qreal y) const; // {at, text, size, colour}, or empty
    Q_INVOKABLE void write(int page, qreal x, qreal y, const QString &text, qreal size, const QColor &colour, int instead = -1);
    Q_INVOKABLE void make(const QVariantList &shapes); // made() says what became of it
    void add(Mark mark);
    bool erase(int page, QPointF at, double radius, bool begins); // what is there; begins: a step of its own for undo
    QList<One> all() const { const std::lock_guard lock(m_mutex); return m_marks; }
    static void draw(QPainter *painter, const QList<One> &marks, int page, const QColor &ink); // where the painter is clipped to
    static QString keyOf(const QString &file);

signals:
    void changed();
    void busyChanged();
    void made(const QString &path, const QString &error);

private:
    void set(const QList<One> &marks, bool step = true);
    void step(QList<QList<One>> &from, QList<QList<One>> &to);
    QByteArray sheets(const QVariantList &shapes, const QList<int> &pages) const;
    mutable std::mutex m_mutex; // for m_marks: pictures of them are drawn in other threads
    QList<One> m_marks;
    QList<QList<One>> m_undo, m_redo;
    QString m_file, m_key, m_problem;
    QTimer m_later;
    QProcess *m_process = nullptr;
    int m_version = 0;
};

// The writing of one page, or a part of it: image://marks/PAGE/WIDTH/HEIGHT/COLOURS/VERSION[/X/Y/W/H], as in document.h.
class MarksProvider : public QQuickImageProvider {
public:
    MarksProvider() : QQuickImageProvider(QQuickImageProvider::Image, QQuickImageProvider::ForceAsynchronousImageLoading) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;
};

// Lies over the pages while somebody writes. One finger writes; two move the pages.
class MarkPad : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString tool MEMBER m_tool NOTIFY changed) // pen, marker, eraser, text
    Q_PROPERTY(QColor colour MEMBER m_colour NOTIFY changed)
    Q_PROPERTY(qreal thickness MEMBER m_thickness NOTIFY changed)
    Q_PROPERTY(QColor ink MEMBER m_ink NOTIFY changed)       // for all of it, or transparent
    // Where the pages are, as in Reader.qml.
    Q_PROPERTY(QList<qreal> tops MEMBER m_tops NOTIFY moved)
    Q_PROPERTY(qreal sheet MEMBER m_sheet NOTIFY moved)
    Q_PROPERTY(qreal gap MEMBER m_gap NOTIFY moved)
    Q_PROPERTY(QPointF origin MEMBER m_origin NOTIFY moved) // of the first page, in this item
public:
    explicit MarkPad(QQuickItem *parent = nullptr);
    void paint(QPainter *painter) override;

signals:
    void changed();
    void moved();
    void dragged(qreal dx, qreal dy, qreal factor, qreal x, qreal y); // by two fingers, around x, y
    void touched(int page, qreal x, qreal y);                         // with the text tool

protected:
    void touchEvent(QTouchEvent *event) override;
    void touchUngrabEvent() override { end(false); m_fingers = 0; }
    void mousePressEvent(QMouseEvent *event) override { begin(event->position()); }
    void mouseMoveEvent(QMouseEvent *event) override { extend(event->position()); }
    void mouseReleaseEvent(QMouseEvent *) override { end(true); }

private:
    double top(int page) const { return m_origin.y() + m_tops[page] * m_sheet + page * m_gap; }
    int count() const { return std::max(0, int(m_tops.size()) - 1); }
    int pageAt(double y) const;
    QPointF onPage(QPointF at) const; // of m_mark's page
    void begin(QPointF at);
    void extend(QPointF to);
    void end(bool good);
    void refresh(const QRectF &box);
    QString m_tool = "pen";
    QColor m_colour = Qt::black, m_ink = Qt::transparent;
    qreal m_thickness = 3, m_sheet = 0, m_gap = 0;
    QList<qreal> m_tops;
    QPointF m_origin, m_middle;
    Marks::Mark m_mark;
    double m_way = 0, m_apart = 0; // how far this finger went, in points; and how far two are from each other
    int m_fingers = 0, m_finger = -1; // m_finger: the one that writes
    bool m_down = false, m_erased = false;
};
