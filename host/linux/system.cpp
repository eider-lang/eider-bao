#include "unix.h"

#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <gnu/libc-version.h>
#include <linux/fs.h>
#include <memory>
#include <sched.h>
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
void noCore() { prctl(PR_SET_DUMPABLE, 0); }

double residentNow()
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
    return getsockopt(fd, SOL_SOCKET, SO_DOMAIN, &family, &size) ? -1 : family == AF_INET ? 4 : family == AF_INET6 ? 6 : 0;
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

int64_t describeFile(int at, const char* path, bool follow, std::string& answer)
{
    int flags = path ? follow ? 0 : AT_SYMLINK_NOFOLLOW : AT_EMPTY_PATH;
    struct statx s;
    if (statx(at, path ? path : "", flags | AT_NO_AUTOMOUNT, STATX_BASIC_STATS | STATX_BTIME, &s) < 0)
        return -errno;
    auto& born = s.stx_mask & STATX_BTIME ? s.stx_btime : s.stx_ctime;
    const int64_t numbers[] = { static_cast<int64_t>(makedev(s.stx_dev_major, s.stx_dev_minor)), s.stx_mode, s.stx_nlink, s.stx_uid, s.stx_gid,
        static_cast<int64_t>(makedev(s.stx_rdev_major, s.stx_rdev_minor)), s.stx_blksize, static_cast<int64_t>(s.stx_ino), static_cast<int64_t>(s.stx_size), static_cast<int64_t>(s.stx_blocks),
        s.stx_atime.tv_sec, s.stx_atime.tv_nsec, s.stx_mtime.tv_sec, s.stx_mtime.tv_nsec, s.stx_ctime.tv_sec, s.stx_ctime.tv_nsec, born.tv_sec, born.tv_nsec };
    answerNumbers(numbers, answer);
    return 0;
}

// The bits that a new file of this program does not get.
static mode_t maskOfFiles()
{
    static const mode_t mask = [] {
        mode_t found = 0777;
        if (FILE* file = fopen("/proc/self/status", "re")) {
            char line[256];
            while (fgets(line, sizeof line, file))
                if (unsigned n; sscanf(line, "Umask: %o", &n) == 1)
                    found = n;
            fclose(file);
        }
        return found;
    }();
    return mask;
}

static int copyInto(int folder, const char* name, int in, char* room, size_t size)
{
    static std::atomic<bool> shares = true; // whether the file system lets two files have the same blocks
    struct stat s;
    if (fstat(in, &s))
        return errno;
    mode_t mode = s.st_mode & 0777;
    int out = openat(folder, name, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode);
    if (out < 0)
        return errno;
    int error = mode & maskOfFiles() && fchmod(out, mode) ? errno : 0;
    bool done = false;
    if (!error && s.st_size && shares) {
        done = !cloneFile(in, out);
        if (!done)
            shares = false;
    }
    while (!error && !done) {
        ssize_t n = read(in, room, size);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            error = errno;
        for (ssize_t at = 0; at < n && !error;) {
            ssize_t m = write(out, room + at, static_cast<size_t>(n - at));
            if (m >= 0)
                at += m;
            else if (errno != EINTR)
                error = errno;
        }
        done = n < static_cast<ssize_t>(size); // plain files only have less at their end
    }
    if (close(out) && !error && errno != EINTR)
        error = errno;
    return error;
}

int64_t copyFolder(const char* from, const char* to, std::string& answer)
{
    if (mkdir(to, 0777) && errno != EEXIST)
        return -errno;
    DIR* directory = opendir(from);
    if (!directory)
        return -errno;
    int folder = open(to, O_RDONLY | O_DIRECTORY | O_CLOEXEC), error = folder < 0 ? errno : 0;
    constexpr size_t size = 1 << 17;
    auto room = std::make_unique_for_overwrite<char[]>(size);
    while (!error) {
        errno = 0;
        dirent* entry = readdir(directory);
        if (!entry) {
            error = errno;
            break;
        }
        const char* name = entry->d_name;
        if (!strcmp(name, ".") || !strcmp(name, ".."))
            continue;
        int type = entry->d_type;
        struct stat s;
        if (type == DT_UNKNOWN && !fstatat(dirfd(directory), name, &s, AT_SYMLINK_NOFOLLOW))
            type = IFTODT(s.st_mode);
        if (type == DT_DIR)
            answer.append(name).push_back('\0');
        if (type != DT_REG)
            continue;
        int in = openat(dirfd(directory), name, O_RDONLY | O_CLOEXEC);
        if (in < 0) {
            error = errno;
            break;
        }
        error = copyInto(folder, name, in, room.get(), size);
        close(in);
    }
    if (folder >= 0)
        close(folder);
    closedir(directory);
    return -error;
}
int syncData(int fd) { return fdatasync(fd); }
int openNotifier() { return inotify_init1(IN_CLOEXEC | IN_NONBLOCK); }
int watchFile(int notifier, const char* path)
{
    return inotify_add_watch(notifier, path, IN_ATTRIB | IN_CREATE | IN_MODIFY | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF | IN_MOVED_FROM | IN_MOVED_TO);
}
int unwatchFile(int notifier, int number) { return inotify_rm_watch(notifier, number); }
int cloneFile(int from, int to) { return ioctl(to, FICLONE, from); }

std::string libraryVersion() { return gnu_get_libc_version(); }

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

void bao_widen(int32_t fd) { fcntl(fd, F_SETPIPE_SZ, 262144); }
void bao_started(int32_t pid)
{
    sched_param usual { };
    if (sched_getscheduler(0) == SCHED_BATCH) // host/linux/cpu.cpp
        sched_setscheduler(pid, SCHED_OTHER, &usual);
}
