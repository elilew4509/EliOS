// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "helper.h"
#include <QImage>
#include <QQuickAsyncImageProvider>
#include <QThreadPool>
#include <atomic>
#include <functional>

// Pictures from strangers are decoded by a helper in a sandbox (shell/pages/pictures.cpp), one after the other. If one
// ends it, that one stays empty, and the next gets a new helper.
class Pictures {
public:
    struct Request { qint32 width, height, crop; }; // crop: it fills the box, and what is beyond is cut off
    struct Answer { qint32 width, height; };        // then the pixels; 0 0 for none
    static Pictures *shared();
    // Waits for its turn; for any thread but the first. Takes the file.
    QImage read(int fd, QSize box, bool crop);
    void later(const std::function<void()> &work) { m_pool.start(work); }
    QImage decode(int fd, QSize box, bool crop); // only within later()

private:
    Pictures() { m_pool.setMaxThreadCount(1); }
    QThreadPool m_pool;
    Helper m_helper{"pictures"};
};

// image://picture/fit/PATH and image://picture/crop/PATH; PATH as encodeURIComponent() writes it
class PictureProvider : public QQuickAsyncImageProvider {
public:
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requested) override;
};
