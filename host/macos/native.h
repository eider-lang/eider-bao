// What the shared code needs of macOS by its own names. host/linux/native.h has the same.
#pragma once
#include <net/if_dl.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0 // a socket has SO_NOSIGPIPE instead: see quiet()
#endif
#ifndef MSG_CMSG_CLOEXEC
#define MSG_CMSG_CLOEXEC 0
#endif

extern char** environ; // no header there declares it

namespace bao {

constexpr clockid_t kClock = CLOCK_UPTIME_RAW; // the clock of Eider's time.mono_ns
constexpr int kKeepIdle = TCP_KEEPALIVE;
constexpr int kLink = AF_LINK; // the family of a network card's own address
inline const unsigned char* hardwareAddress(const sockaddr* a)
{
    auto* link = reinterpret_cast<const sockaddr_dl*>(a);
    return link->sdl_alen == 6 ? reinterpret_cast<const unsigned char*>(LLADDR(link)) : nullptr;
}
inline timespec changedAt(const struct stat& s) { return s.st_mtimespec; }
inline auto blockOf(const struct statfs& f) { return f.f_bsize; }

} // namespace bao
