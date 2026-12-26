// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "images.h"
#include <QHash>
#include <QImage>
#include <QObject>
#include <QProcess>
#include <QQuickAsyncImageProvider>
#include <QThreadPool>
#include <QTimer>
#include <QVariantList>
#include <atomic>

// One page, or part of one, on its way to the screen: image://page/PAGE/WIDTH/COLOURS[/X/Y/W/H].
// COLOURS are the paper's and the ink's, RRGGBB-RRGGBB, or 0 for the document's own.
class PageResponse : public QQuickImageResponse {
public:
    int page = 0, width = 0;
    QString colours;
    QRect part;
    std::atomic<bool> cancelled{false};
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    void cancel() override { cancelled = true; }
    void finish(const QImage &image)
    {
        m_image = image.isNull() || colours.size() != 13 ? image : asPage(image, QColor('#' + colours.left(6)), QColor('#' + colours.right(6)));
        if (image.isNull()) { // not an error to Qt, which would log it: a dot, which Reader.qml knows
            m_image = QImage(1, 1, QImage::Format_RGB32);
            m_image.fill(Qt::white);
        }
        emit finished();
    }

private:
    QImage m_image;
};

// A PDF or an EPUB. Another program reads it, in a sandbox (shell/pages/pages.cpp); if it crashes over a page,
// that page stays empty and the rest can be read on.
class Document : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY changed) // "", opening, locked, open, broken, protected
    Q_PROPERTY(QString file READ file NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QVariantList shapes READ shapes NOTIFY changed)   // height by width of each page
    Q_PROPERTY(QVariantList outline READ outline NOTIFY changed) // title, page, level
    Q_PROPERTY(bool wrong READ wrong NOTIFY changed)             // the password
    Q_PROPERTY(QVariantList found READ found NOTIFY searched)    // page, x, y, w, h
    Q_PROPERTY(bool book READ book NOTIFY changed) // its text can have any size
    Q_PROPERTY(bool writable READ writable NOTIFY changed) // a PDF that anyone may read: marks.h
    Q_PROPERTY(bool searching READ searching NOTIFY searched)
public:
    explicit Document(QObject *parent = nullptr);
    ~Document() override;
    static Document *shared();
    QString state() const { return m_state; }
    QString file() const { return m_file; }
    QString title() const { return m_title; }
    QVariantList shapes() const { return m_shapes; }
    QVariantList outline() const { return m_outline; }
    bool wrong() const { return m_wrong; }
    QVariantList found() const { return m_found; }
    bool book() const { return m_book; }
    bool writable() const { return m_state == "open" && !m_book && m_password.isEmpty(); }
    bool searching() const { return m_next >= 0; }
    Q_INVOKABLE void open(const QString &file);
    Q_INVOKABLE void close();
    Q_INVOKABLE void unlock(const QString &password);
    Q_INVOKABLE void search(const QString &text); // "" ends it
    Q_INVOKABLE void askLinks(int page);
    Q_INVOKABLE void askWord(int page, double x, double y); // what stands there: word() says it
    Q_INVOKABLE void resize(int percent, int page); // a book's text; resized() says where that page's text went
    // The PDFs and EPUBs in Documents and Downloads, last read or added first: path, name, page, pages.
    Q_INVOKABLE QVariantList library() const;
    Q_INVOKABLE int remembered(const QString &file) const; // the page it was left at
    Q_INVOKABLE void remember(int page);
    void enqueue(PageResponse *response);
    static QStringList confined(const QString &program); // for bwrap: one of the helpers, with nothing of the user's and no network
    static bool start(QProcess *process, const QString &file, const QStringList &arguments, const QString &program = "pages");

signals:
    void changed();
    void searched();
    void resized(int page);
    void word(const QStringList &terms); // to look up, best first
    void links(int page, const QVariantList &links); // x, y, w, h, page

private:
    void setState(const QString &state);
    void begin();
    void next();
    void read();
    void answer(const QByteArray &line);
    void done(const QImage &image);
    void ended();
    QProcess m_process;
    QTimer m_patience;
    QString m_file, m_state, m_title, m_text, m_sent;
    QByteArray m_password, m_tried, m_word;
    QVariantList m_shapes, m_outline, m_found;
    bool m_wrong = false, m_busy = false, m_book = false, m_sized = false;
    int m_size = 0, m_keep = 0; // asked for, 0 for nothing
    int m_next = -1, m_from = -1, m_crashes = 0, m_links = -1, m_asked = -1;
    QList<PageResponse *> m_queue;
    PageResponse *m_current = nullptr;
    QList<int> m_bad;
    QImage m_image;
    qint64 m_have = -1; // bytes of m_image
};

class PageProvider : public QQuickAsyncImageProvider {
public:
    PageProvider() { m_pool.setMaxThreadCount(1); }
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requested) override;

private:
    QThreadPool m_pool;
};
