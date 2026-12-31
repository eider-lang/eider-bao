// What the shared code needs of Linux by its own names. host/macos/native.h has the same.
#pragma once
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <netpacket/packet.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <time.h>

namespace bao {

constexpr clockid_t kClock = CLOCK_MONOTONIC; // the clock of Eider's time.mono_ns
constexpr int kKeepIdle = TCP_KEEPIDLE;
constexpr int kLink = AF_PACKET; // the family of a network card's own address
inline const unsigned char* hardwareAddress(const sockaddr* a)
{
    auto* link = reinterpret_cast<const sockaddr_ll*>(a);
    return link->sll_halen == 6 ? link->sll_addr : nullptr;
}
inline timespec changedAt(const struct stat& s) { return s.st_mtim; }
inline auto blockOf(const struct statfs& f) { return f.f_frsize; }

} // namespace bao
