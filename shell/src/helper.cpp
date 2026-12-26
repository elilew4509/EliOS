// SPDX-License-Identifier: GPL-2.0-or-later
#include "helper.h"
#include <cstring>
#include <poll.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <unistd.h>

bool Helper::hear(void *data, size_t size, int *file, int patience)
{
    if (pollfd f{3, POLLIN, 0}; poll(&f, 1, patience) <= 0)
        return false;
    iovec part{data, size};
    alignas(cmsghdr) char room[CMSG_SPACE(sizeof(int))];
    msghdr m{};
    m.msg_iov = &part;
    m.msg_iovlen = 1;
    m.msg_control = room;
    m.msg_controllen = sizeof room;
    *file = -1;
    if (recvmsg(3, &m, MSG_WAITALL | MSG_CMSG_CLOEXEC) != ssize_t(size))
        return false;
    if (const cmsghdr *c = CMSG_FIRSTHDR(&m); c && c->cmsg_type == SCM_RIGHTS)
        memcpy(file, CMSG_DATA(c), sizeof *file);
    return true;
}

void Helper::say(const void *data, size_t size)
{
    for (auto *p = static_cast<const char *>(data); size;) {
        const ssize_t n = send(3, p, size, MSG_NOSIGNAL);
        if (n <= 0)
            _exit(0);
        p += n;
        size -= size_t(n);
    }
}

void Helper::limit(size_t bytes)
{
    const rlimit memory{bytes, bytes}, none{0, 0};
    setrlimit(RLIMIT_DATA, &memory);
    setrlimit(RLIMIT_CORE, &none);
}
