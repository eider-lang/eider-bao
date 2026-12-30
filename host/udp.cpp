// What core/datagram.ei cannot ask yet: the machine's network interfaces (eider-lang#338), what kind of
// socket a descriptor is, and the system's last error.
#include "host.h"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netpacket/packet.h>
#include <string>
#include <sys/socket.h>

extern "C" int32_t bao_errno() { return errno; }

namespace bao {

// One line for each address: name, address, netmask, MAC, 1 for one that only this machine has, scope.
int64_t networkInterfaces(std::string& answer)
{
    ifaddrs* all = nullptr;
    if (getifaddrs(&all))
        return -errno;
    auto text = [](const sockaddr* a) {
        char out[INET6_ADDRSTRLEN] = "";
        if (a && a->sa_family == AF_INET6)
            inet_ntop(AF_INET6, &reinterpret_cast<const sockaddr_in6*>(a)->sin6_addr, out, sizeof out);
        else if (a)
            inet_ntop(AF_INET, &reinterpret_cast<const sockaddr_in*>(a)->sin_addr, out, sizeof out);
        return std::string(out);
    };
    for (ifaddrs* i = all; i; i = i->ifa_next) {
        if (!i->ifa_addr || !(i->ifa_flags & IFF_UP) || !(i->ifa_flags & IFF_RUNNING) || (i->ifa_addr->sa_family != AF_INET && i->ifa_addr->sa_family != AF_INET6))
            continue;
        char mac[18] = "00:00:00:00:00:00";
        for (ifaddrs* k = all; k; k = k->ifa_next) {
            if (!k->ifa_addr || k->ifa_addr->sa_family != AF_PACKET || strcmp(k->ifa_name, i->ifa_name))
                continue;
            auto& link = reinterpret_cast<const sockaddr_ll&>(*k->ifa_addr);
            if (link.sll_halen == 6)
                snprintf(mac, sizeof mac, "%02x:%02x:%02x:%02x:%02x:%02x", link.sll_addr[0], link.sll_addr[1], link.sll_addr[2], link.sll_addr[3], link.sll_addr[4], link.sll_addr[5]);
        }
        unsigned scope = i->ifa_addr->sa_family == AF_INET6 ? reinterpret_cast<const sockaddr_in6*>(i->ifa_addr)->sin6_scope_id : 0;
        answer += std::string(i->ifa_name) + " " + text(i->ifa_addr) + " " + text(i->ifa_netmask) + " " + mac + " " + (i->ifa_flags & IFF_LOOPBACK ? "1 " : "0 ") + std::to_string(scope) + "\n";
    }
    freeifaddrs(all);
    return 0;
}

// A socket from elsewhere: 4 or 6 if it is one for UDP.
int64_t adoptDatagram(int fd)
{
    int type = 0, family = 0;
    socklen_t size = sizeof type;
    if (getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &size) || getsockopt(fd, SOL_SOCKET, SO_DOMAIN, &family, &size))
        return -errno;
    return type != SOCK_DGRAM ? -EINVAL : family == AF_INET6 ? 6 : 4;
}

}
