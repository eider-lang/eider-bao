#include "system.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

namespace bao {

const char* const systemName = "linux";

std::string ownPath()
{
    char path[4096];
    ssize_t n = readlink("/proc/self/exe", path, sizeof path);
    return n > 0 ? std::string(path, static_cast<size_t>(n)) : "";
}

std::string signalName(int number)
{
    const char* name = sigabbrev_np(number);
    return name ? name : "";
}

void endWithParent() { prctl(PR_SET_PDEATHSIG, SIGTERM); }
void leaveNoCore() { prctl(PR_SET_DUMPABLE, 0); }

double residentBytes()
{
    long all = 0, resident = 0;
    FILE* file = fopen("/proc/self/statm", "re");
    if (!file)
        return 0;
    int read = fscanf(file, "%ld %ld", &all, &resident);
    fclose(file);
    return read == 2 ? static_cast<double>(resident) * sysconf(_SC_PAGESIZE) : 0;
}

void threadUsage(rusage& usage) { getrusage(RUSAGE_THREAD, &usage); }

void processUsage(rusage& usage) { getrusage(RUSAGE_SELF, &usage); }

std::string systemText(const std::string& path)
{
    std::string all;
    if (FILE* file = fopen(path.c_str(), "re")) {
        char piece[4096];
        while (size_t n = fread(piece, 1, sizeof piece, file))
            all.append(piece, n);
        fclose(file);
    }
    return all;
}

std::string systemAuthorities()
{
    for (auto* path : { "/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/ca-bundle.pem", "/etc/ssl/cert.pem" })
        if (std::string all = systemText(path); !all.empty())
            return all;
    return "";
}

int openPair(int pair[2]) { return socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair); }
int openPipe(int pipe[2]) { return pipe2(pipe, O_CLOEXEC); }
int openSocket(int family, int type, bool wait) { return socket(family, type | SOCK_CLOEXEC | (wait ? 0 : SOCK_NONBLOCK), 0); }
void quiet(int) { }
void breakConnection(int fd)
{
    sockaddr none { };
    none.sa_family = AF_UNSPEC;
    connect(fd, &none, sizeof none);
}

int familyOfSocket(int fd)
{
    int family = 0;
    socklen_t size = sizeof family;
    return getsockopt(fd, SOL_SOCKET, SO_DOMAIN, &family, &size) ? -1 : family;
}

int openWaker() { return eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK); }
void wake(int waker)
{
    uint64_t one = 1;
    [[maybe_unused]] auto n = write(waker, &one, sizeof one);
}
void clearWaker(int waker)
{
    uint64_t count;
    [[maybe_unused]] auto n = read(waker, &count, sizeof count);
}

int openPoller() { return epoll_create1(EPOLL_CLOEXEC); }
bool watchSocket(int poller, int fd, uint64_t tag, bool writing)
{
    epoll_event event { .events = EPOLLIN | EPOLLRDHUP | EPOLLET | (writing ? EPOLLOUT : 0u), .data = { .u64 = tag } };
    return !epoll_ctl(poller, EPOLL_CTL_ADD, fd, &event);
}
void forgetSocket(int poller, int fd) { epoll_ctl(poller, EPOLL_CTL_DEL, fd, nullptr); }
int waitForSockets(int poller, Happened* out, int most, int milliseconds)
{
    epoll_event events[64];
    int n = epoll_wait(poller, events, most < 64 ? most : 64, milliseconds);
    for (int i = 0; i < n; i++)
        out[i] = { events[i].data.u64, !!(events[i].events & EPOLLIN), !!(events[i].events & (EPOLLRDHUP | EPOLLHUP | EPOLLERR)) };
    return n;
}

// glibc has pidfd_open from 2.36 on; releases are built with 2.34.
int watchProcess(pid_t pid) { return static_cast<int>(syscall(SYS_pidfd_open, pid, 0)); }

short spawnAttributes(posix_spawnattr_t* attributes)
{
    sched_param usual { }; // this process may have another class (host/linux/cpu.cpp)
    posix_spawnattr_setschedpolicy(attributes, SCHED_OTHER);
    posix_spawnattr_setschedparam(attributes, &usual);
    return POSIX_SPAWN_SETSCHEDULER;
}
void keepDescriptor(posix_spawn_file_actions_t* actions, int fd)
{
    if (fd > 2 && fcntl(fd, F_GETFD) >= 0)
        posix_spawn_file_actions_adddup2(actions, fd, fd);
}

int64_t describeFile(int at, const char* path, bool follow, std::string& answer)
{
    int flags = path ? follow ? 0 : AT_SYMLINK_NOFOLLOW : AT_EMPTY_PATH;
    struct statx s;
    if (statx(at, path ? path : "", flags | AT_NO_AUTOMOUNT, STATX_BASIC_STATS | STATX_BTIME, &s) < 0)
        return -errno;
    answer.clear();
    for (unsigned long long n : { static_cast<unsigned long long>(makedev(s.stx_dev_major, s.stx_dev_minor)), static_cast<unsigned long long>(s.stx_mode),
             static_cast<unsigned long long>(s.stx_nlink), static_cast<unsigned long long>(s.stx_uid), static_cast<unsigned long long>(s.stx_gid),
             static_cast<unsigned long long>(makedev(s.stx_rdev_major, s.stx_rdev_minor)), static_cast<unsigned long long>(s.stx_blksize),
             static_cast<unsigned long long>(s.stx_ino), static_cast<unsigned long long>(s.stx_size), static_cast<unsigned long long>(s.stx_blocks) })
        answer += std::to_string(n) + " ";
    for (const statx_timestamp& t : { s.stx_atime, s.stx_mtime, s.stx_ctime, s.stx_mask & STATX_BTIME ? s.stx_btime : s.stx_ctime })
        answer += std::to_string(static_cast<long long>(t.tv_sec)) + " " + std::to_string(t.tv_nsec) + " ";
    answer.pop_back();
    return 0;
}
ssize_t copyPart(int from, int to, size_t most) { return copy_file_range(from, nullptr, to, nullptr, most, 0); }
int syncData(int fd) { return fdatasync(fd); }
int openNotifier() { return inotify_init1(IN_CLOEXEC | IN_NONBLOCK); }
int watchFile(int notifier, const char* path)
{
    return inotify_add_watch(notifier, path, IN_ATTRIB | IN_CREATE | IN_MODIFY | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF | IN_MOVED_FROM | IN_MOVED_TO);
}
int unwatchFile(int notifier, int number) { return inotify_rm_watch(notifier, number); }
int cloneFile(int from, int to) { return ioctl(to, FICLONE, from); }

} // namespace bao

// ---- In place of the system's functions: the linker's --wrap (scripts/linux/link.sh) sends all calls here.

extern "C" int __real_connect(int, const sockaddr*, socklen_t);
extern "C" int __real_getaddrinfo(const char*, const char*, const addrinfo*, addrinfo**);

extern "C" int __wrap_connect(int fd, const sockaddr* at, socklen_t size)
{
    if (bao::mayConnect(at))
        return __real_connect(fd, at, size);
    errno = EACCES;
    return -1;
}

extern "C" int __wrap_getaddrinfo(const char* name, const char* service, const addrinfo* hints, addrinfo** found)
{
    int error = __real_getaddrinfo(name, service, hints, found);
    if (!error)
        bao::nameResolved(name, *found);
    return error;
}
