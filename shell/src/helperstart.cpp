// SPDX-License-Identifier: GPL-2.0-or-later
#include "document.h"
#include "helper.h"
#include <QFile>
#include <QSemaphore>
#include <QThreadPool>
#include <csignal>
#include <poll.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

bool Helper::start()
{
    // Not one that may end between this look and the question: well before its own time it is replaced.
    const auto now = std::chrono::steady_clock::now();
    const bool old = m_argument.isEmpty() && now - m_used > std::chrono::milliseconds(IDLE - 5000);
    m_used = now;
    if (pollfd f{m_socket, 0, 0}; m_pid && (old || poll(&f, 1, 0) > 0))
        stop();
    if (m_pid)
        return true;
    int ends[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends))
        return false;
    QList<QByteArray> words{"bwrap"};
    for (const QString &a : Document::confined(m_program))
        words << QFile::encodeName(a);
    if (!m_argument.isEmpty())
        words << m_argument.toUtf8();
    QList<char *> args;
    for (QByteArray &w : words)
        args << w.data();
    args << nullptr;
    // The sandbox ends with the thread that began it, not with the program: so it is one that never ends.
    static auto *starter = [] {
        auto *pool = new QThreadPool;
        pool->setMaxThreadCount(1);
        pool->setExpiryTimeout(-1);
        return pool;
    }();
    int error = 1;
    pid_t pid = 0;
    QSemaphore done;
    starter->start([&] {
        posix_spawn_file_actions_t files;
        posix_spawn_file_actions_init(&files);
        posix_spawn_file_actions_adddup2(&files, ends[1], 3);
        error = posix_spawnp(&pid, "bwrap", &files, nullptr, args.data(), environ);
        posix_spawn_file_actions_destroy(&files);
        done.release();
    });
    done.acquire();
    ::close(ends[1]);
    if (error) {
        ::close(ends[0]);
        return false;
    }
    m_socket = ends[0];
    m_pid = pid;
    return true;
}

void Helper::stop()
{
    if (!m_pid)
        return;
    ::close(m_socket);
    kill(m_pid, SIGKILL);
    waitpid(m_pid, nullptr, 0);
    m_pid = 0;
    m_socket = -1;
}

bool Helper::ask(const void *data, size_t size, int file)
{
    if (!m_pid)
        return false;
    iovec part{const_cast<void *>(data), size};
    alignas(cmsghdr) char room[CMSG_SPACE(sizeof(int))] = {};
    msghdr m{};
    m.msg_iov = &part;
    m.msg_iovlen = 1;
    if (file >= 0) {
        m.msg_control = room;
        m.msg_controllen = sizeof room;
        cmsghdr *c = CMSG_FIRSTHDR(&m);
        c->cmsg_level = SOL_SOCKET;
        c->cmsg_type = SCM_RIGHTS;
        c->cmsg_len = CMSG_LEN(sizeof file);
        memcpy(CMSG_DATA(c), &file, sizeof file);
    }
    if (sendmsg(m_socket, &m, MSG_NOSIGNAL) == ssize_t(size))
        return true;
    stop();
    return false;
}

bool Helper::take(void *data, size_t size)
{
    for (auto *p = static_cast<char *>(data); m_pid && size;) {
        pollfd f{m_socket, POLLIN, 0};
        const ssize_t n = poll(&f, 1, 20000) > 0 ? recv(m_socket, p, size, MSG_DONTWAIT) : 0;
        if (n <= 0) {
            stop();
            break;
        }
        p += n;
        size -= size_t(n);
    }
    return m_pid;
}
