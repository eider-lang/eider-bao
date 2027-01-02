// Sockets, and what core/datagram.ei cannot ask yet: what kind of socket a descriptor is.
#include "unix.h"

#include <cstdio>
#include <cstring>
#include <poll.h>

namespace bao {

void closeDescriptor(int fd) { close(fd); }
void neverBlock(int fd)
{
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    quiet(fd);
}

std::string errorText(int number) { return strerror(number); }
const bool shortReadIsAll = true;
int64_t receiveSome(int socket, void* out, size_t most)
{
    ssize_t n;
    do n = recv(socket, out, most, MSG_DONTWAIT);
    while (n < 0 && errno == EINTR);
    return n >= 0 ? n : errno == EAGAIN || errno == EWOULDBLOCK ? kLater : kFailed;
}

int64_t sendSome(int socket, const void* data, size_t size)
{
    ssize_t n;
    do n = send(socket, data, size, MSG_DONTWAIT | MSG_NOSIGNAL);
    while (n < 0 && errno == EINTR);
    return n >= 0 ? n : errno == EAGAIN || errno == EWOULDBLOCK ? kLater : kFailed;
}

bool isNamedPipe(int) { return false; }
void endSending(int socket) { shutdown(socket, SHUT_WR); }

bool waitForWaker(int waker, double milliseconds)
{
    pollfd ready { waker, POLLIN, 0 };
    return poll(&ready, 1, static_cast<int>(milliseconds)) > 0;
}

int64_t adoptDatagram(int fd)
{
    int type = 0;
    socklen_t size = sizeof type;
    if (getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &size))
        return -errno;
    return type != SOCK_DGRAM ? -EINVAL : familyOfSocket(fd) == 6 ? 6 : 4;
}

} // namespace bao

// Changes how a TCP socket works. `how` is a letter and numbers: "n 1" for no delay, "k 1 60 1 10" to
// keep it alive (after how many seconds, how many between two probes, how many probes), "t 16" for
// the type of service, "r" to break the connection off so that the other side gets a reset, and "x"
// to wake whoever waits for it, as it is closed next.
extern "C" void bao_tune(int32_t fd, const uint8_t* p, uint64_t n)
{
    std::string how(reinterpret_cast<const char*>(p), n);
    int values[4] = {};
    if (how.size() > 1)
        sscanf(how.c_str() + 1, "%d %d %d %d", &values[0], &values[1], &values[2], &values[3]);
    auto set = [&](int level, int name, int value) { setsockopt(fd, level, name, &value, sizeof value); };
    if (how[0] == 'n')
        set(IPPROTO_TCP, TCP_NODELAY, values[0]);
    else if (how[0] == 't') {
        set(IPPROTO_IP, IP_TOS, values[0]);
        set(IPPROTO_IPV6, IPV6_TCLASS, values[0]);
    } else if (how[0] == 'k') {
        set(SOL_SOCKET, SO_KEEPALIVE, values[0]);
        if (values[0]) {
            if (values[1])
                set(IPPROTO_TCP, bao::kKeepIdle, values[1]);
            set(IPPROTO_TCP, TCP_KEEPINTVL, values[2] ? values[2] : 1);
            set(IPPROTO_TCP, TCP_KEEPCNT, values[3] ? values[3] : 10);
        }
    } else if (how[0] == 'm') { // packets to a group leave by the interface that the system chooses
        in_addr any { INADDR_ANY };
        setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, &any, sizeof any);
    } else if (how[0] == 'r') {
        bao::breakConnection(fd);
    } else if (how[0] == 'x') {
        // The end is not said here if nobody is stuck in a write: when bytes are left that nobody read,
        // closing resets the connection, and the other side is to learn that first.
        // What had come by now does not count: Node would have read it. But when that is a lot, the other
        // side is still sending, and has to hear that this goes nowhere.
        char piece[16384];
        int waiting = 0;
        if (!ioctl(fd, FIONREAD, &waiting) && waiting > 0 && waiting <= static_cast<int>(sizeof piece))
            (void)!recv(fd, piece, sizeof piece, MSG_DONTWAIT);
        pollfd state { fd, POLLOUT, 0 };
        shutdown(fd, poll(&state, 1, 0) == 1 && (state.revents & POLLOUT) ? SHUT_RD : SHUT_RDWR);
    }
}
