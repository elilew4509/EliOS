// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QEvent>
#include <QPointer>
#include <QQuickWindow>

// Is a window on the screen? "active" is something else: of two apps beside each other only one has the keyboard, but both are seen.
class Shown : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickWindow *window READ window WRITE setWindow NOTIFY changed)
    Q_PROPERTY(bool on READ on NOTIFY changed)
public:
    using QObject::QObject;
    QQuickWindow *window() const { return m_window; }
    bool on() const { return m_window && m_window->isExposed(); }
    void setWindow(QQuickWindow *window)
    {
        if (m_window)
            m_window->removeEventFilter(this);
        m_window = window;
        if (window)
            window->installEventFilter(this);
        emit changed();
    }

signals:
    void changed();

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Expose && on() != m_was) {
            m_was = on();
            emit changed();
        }
        return false;
    }

private:
    QPointer<QQuickWindow> m_window;
    bool m_was = false;
};
