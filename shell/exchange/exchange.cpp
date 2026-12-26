// SPDX-License-Identifier: GPL-2.0-or-later
// Files over Wi-Fi: a very small web server for one page, on which another phone or computer takes the offered files and sends some.
// It runs in a sandbox (src/exchange.cpp) that has a network, the offered files, and an empty folder for what arrives: whoever
// takes this program over finds nothing else. Everything needs the code in the address, except the page that asks for it.
//   exchange CODE FOLDER [FILE...]     Says on its output: "port N", "at PERCENT NAME", "got NUMBER NAME", "lost", "taken NAME", "guessed"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QStorageInfo>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <unistd.h>

static QByteArray code;
static QString inbox;
static QStringList offered;
static int guesses = 0, visitors = 0, arrivals = 0;
static constexpr qint64 SPARE = 300'000'000; // stays free on the iPad
static constexpr qsizetype HEAD = 16384, CHUNK = 262144;

static void say(const QByteArray &line)
{
    const QByteArray l = line + '\n';
    if (write(1, l.constData(), size_t(l.size())) != l.size())
        _exit(0);
}

static QByteArray page(const QString &name)
{
    QFile f(":/exchange/" + name);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

class Visitor : public QObject {
public:
    explicit Visitor(QTcpSocket *socket) : QObject(socket), m_socket(socket)
    {
        visitors++;
        socket->setReadBufferSize(4 * CHUNK);
        m_patience.setInterval(60000);
        connect(&m_patience, &QTimer::timeout, socket, &QTcpSocket::abort);
        connect(socket, &QTcpSocket::readyRead, this, &Visitor::read);
        connect(socket, &QTcpSocket::bytesWritten, this, &Visitor::write);
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        m_patience.start();
    }
    ~Visitor() override
    {
        visitors--;
        if (m_state == Taking) { // broken off
            m_file.remove();
            say("lost");
        }
    }

private:
    enum { Reading, Taking, Giving, Dropping } m_state = Reading;

    void read()
    {
        m_patience.start();
        if (m_state == Reading) {
            m_head += m_socket->read(HEAD - m_head.size());
            const qsizetype end = m_head.indexOf("\r\n\r\n");
            if (end < 0) {
                if (m_head.size() >= HEAD)
                    answer("431 Too large", "text/plain", "Too large.");
                return;
            }
            const QByteArray rest = m_head.sliced(end + 4);
            m_head.truncate(end);
            request();
            take(rest);
        }
        while (m_state != Reading && m_socket->bytesAvailable()) {
            const QByteArray data = m_socket->read(CHUNK);
            if (data.isEmpty())
                break;
            take(data);
        }
    }

    void request()
    {
        const QList<QByteArray> lines = m_head.split('\n'), first = lines.first().simplified().split(' ');
        QHash<QByteArray, QByteArray> fields;
        for (const QByteArray &l : lines.sliced(1))
            fields[l.first(qMax<qsizetype>(0, l.indexOf(':'))).toLower()] = l.sliced(l.indexOf(':') + 1).trimmed();
        if (first.size() != 3 || !first[2].startsWith("HTTP/1."))
            return answer("400 Bad request", "text/plain", "Not understood.");
        const bool get = first[0] == "GET", put = first[0] == "PUT";
        bool sized = false;
        m_left = fields.value("content-length").toLongLong(&sized);
        if (m_left < 0 || !put)
            m_left = 0;
        if (!get && !put)
            return answer("405 Not allowed", "text/plain", "Only GET and PUT.");
        const QList<QByteArray> path = first[1].split('?').first().split('/'); // "", code, "get", number
        const QByteArray key = path.value(1), what = path.value(2);
        if (get && key.isEmpty())
            return answer("200 OK", "text/html; charset=utf-8", page("door.html"));
        if (key == "favicon.ico")
            return answer("404 Not found", "text/plain", "None.");
        if (key != code) {
            if (++guesses > 40) { // of about 10^12 possible ones
                say("guessed");
                ::_exit(0);
            }
            return answer("404 Not found", "text/html; charset=utf-8", page("door.html"));
        }
        if (get && what.isEmpty())
            return answer("200 OK", "text/html; charset=utf-8", page("page.html").replace("<!--files-->", list()));
        if (get && what == "get" && path.size() == 4)
            return give(path[3]);
        if (!put || what != "put" || path.size() != 4)
            return answer("404 Not found", "text/plain", "Not here.");
        if (!sized || fields.contains("transfer-encoding"))
            return answer("411 Length required", "text/plain", "How long is it?");
        if (m_left > QStorageInfo(inbox).bytesAvailable() - SPARE)
            return answer("507 No room", "text/plain", "There isn't enough room on the iPad.");
        m_name = QByteArray::fromPercentEncoding(path[3]).left(1000);
        for (char &c : m_name)
            if (uchar(c) < 32 || c == 127)
                c = ' ';
        m_number = ++arrivals;
        m_file.setFileName(inbox + '/' + QString::number(m_number));
        if (!m_file.open(QIODevice::WriteOnly | QIODevice::NewOnly | QIODevice::Unbuffered))
            return answer("500 Not possible", "text/plain", "It can't be written.");
        m_state = Taking;
        m_total = m_left;
        if (fields.value("expect").toLower() == "100-continue")
            m_socket->write("HTTP/1.1 100 Continue\r\n\r\n");
        if (!m_left)
            taken();
    }

    void take(const QByteArray &data)
    {
        if (m_state == Giving)
            return; // m_left counts what goes out
        const QByteArray part = data.first(qMin<qsizetype>(data.size(), m_left)); // nothing after it: one request each
        m_left -= part.size();
        if (m_state == Dropping && !m_left)
            m_socket->disconnectFromHost(); // only now, or the answer might be lost
        if (m_state != Taking || part.isEmpty())
            return;
        if (m_file.write(part) != part.size()) {
            m_file.remove();
            say("lost");
            return answer("507 No room", "text/plain", "It can't be written.");
        }
        if (const int percent = int(100 * (m_total - m_left) / m_total); percent != m_percent)
            say("at " + QByteArray::number(m_percent = percent) + ' ' + m_name);
        if (!m_left)
            taken();
    }

    void taken()
    {
        m_file.close();
        answer("200 OK", "text/plain", "Thank you.");
        say("got " + QByteArray::number(m_number) + ' ' + m_name);
    }

    QByteArray list() const
    {
        QByteArray rows;
        for (qsizetype i = 0; i < offered.size(); i++) {
            const QFileInfo f(offered[i]);
            rows += "<a href=\"/" + code + "/get/" + QByteArray::number(i) + "\"><b>" + f.fileName().toHtmlEscaped().toUtf8() + "</b><i>"
                + QLocale::c().formattedDataSize(f.size(), 1, QLocale::DataSizeSIFormat).toUtf8() + "</i></a>";
        }
        return rows;
    }

    void give(const QByteArray &number)
    {
        bool good = false;
        const int n = number.toInt(&good);
        const QString path = good ? offered.value(n) : QString();
        m_file.setFileName(path);
        if (path.isEmpty() || !QFileInfo(path).isFile() || !m_file.open(QIODevice::ReadOnly))
            return answer("404 Not found", "text/plain", "Not here.");
        m_name = QFileInfo(path).fileName().toUtf8();
        m_left = m_file.size();
        // Always a file to keep, never a page that this address shows.
        m_socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Disposition: attachment; filename*=UTF-8''"
            + m_name.toPercentEncoding() + "\r\n" + common(m_left));
        m_state = Giving;
        write();
    }

    void write()
    {
        m_patience.start();
        if (m_state != Giving)
            return;
        while (m_left > 0 && m_socket->bytesToWrite() < 2 * CHUNK) {
            const QByteArray data = m_file.read(qMin<qint64>(CHUNK, m_left));
            if (data.isEmpty())
                return m_socket->abort(); // it became shorter: better broken off than wrong
            m_socket->write(data);
            m_left -= data.size();
        }
        if (!m_left) {
            m_state = Dropping;
            say("taken " + m_name);
            m_socket->disconnectFromHost();
        }
    }

    static QByteArray common(qint64 length)
    {
        return "Content-Length: " + QByteArray::number(length) + "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
            "Referrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'\r\n\r\n";
    }

    void answer(const char *status, const char *type, const QByteArray &body)
    {
        m_state = Dropping;
        m_socket->write(QByteArray("HTTP/1.1 ") + status + "\r\nContent-Type: " + type + "\r\n" + common(body.size()) + body);
        if (!m_left)
            m_socket->disconnectFromHost();
    }

    QTcpSocket *m_socket;
    QTimer m_patience;
    QByteArray m_head, m_name;
    QFile m_file;
    qint64 m_left = 0, m_total = 0;
    int m_number = 0, m_percent = -1;
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    offered = app.arguments().sliced(1);
    if (offered.size() < 2)
        return 2;
    code = offered.takeFirst().toLatin1();
    inbox = offered.takeFirst();
    QTcpServer server;
    if (!server.listen(QHostAddress::Any, 8080) && !server.listen(QHostAddress::Any)) // easy to type, if it is free
        return 1;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        while (QTcpSocket *s = server.nextPendingConnection()) {
            if (visitors < 24)
                new Visitor(s);
            else
                s->abort(), s->deleteLater();
        }
    });
    say("port " + QByteArray::number(server.serverPort()));
    return app.exec();
}
