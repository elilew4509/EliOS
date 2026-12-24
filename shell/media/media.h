// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QByteArray>
#include <QString>
#include <memory>

// What Music needs of the decoders. They are in a module of their own, media.so, which only Music
// loads: in the one program that the shell and all apps share they would cost memory in each.
class Decoder {
public:
    virtual ~Decoder() = default;
    virtual int rate() const = 0;
    virtual qint64 length() const = 0;                       // frames, or 0 if not known
    virtual int read(qint16 *stereo, int frames) = 0;        // 0 at the end
    virtual void seek(qint64 frame) = 0;
};

struct Tags {
    QString title, artist, album, albumArtist;
    int track = 0, disc = 0, year = 0, seconds = 0;
};

struct Media {
    std::unique_ptr<Decoder> (*open)(const QString &path, QString *error);
    bool (*tags)(const QString &path, Tags *out); // false: not a sound file
    QByteArray (*cover)(const QString &path);     // a picture file, or nothing
    static const Media *load(); // null if the module is missing
};

std::unique_ptr<Decoder> openAac(const QString &path, QString *error); // aac.cpp
