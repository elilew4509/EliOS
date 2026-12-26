// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QByteArray>
#include <QString>
#include <memory>

// What Music needs of the decoders. Songs come from strangers, so they run in a sandbox (sounds.cpp, shell/src/helper.h);
// remote.cpp stands in for them on Music's side.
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
    static std::unique_ptr<Decoder> open(const QString &path, QString *error); // one at a time: the one before falls silent
    static bool tags(const QString &path, Tags *out); // false: not a sound file
    static QByteArray cover(const QString &path);     // a picture file, or nothing
};

// Between the two. A question may bring the open file; the answer is a size and that many bytes.
namespace Sounds {
enum Kind : qint32 { Open, Read, Seek, Describe, Cover }; // Read: value frames; Seek: no answer
struct Question { Kind kind; char ending[8]; qint64 value; }; // ending: of the file's name, by which some formats are told apart
struct Opened { qint32 rate; qint32 trouble; qint64 length; }; // trouble: 1 not this kind of file, 2 copy-protected, 3 damaged
constexpr qint32 MOST = 32 * 1024 * 1024;
}

std::unique_ptr<Decoder> openAac(const QString &path, QString *error); // aac.cpp; error: protected, damaged or kind
