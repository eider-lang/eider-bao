// The permission model below the runtime: Landlock, with which a process gives up rights for good. What the kernel
// refuses stays refused when a mistake in the engine or in bao lets a program past host/permission.cpp.
// It knows folders, files and TCP ports, not names of hosts; docs/reference.md says what that leaves open.
#include "landlock.h"
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace bao {
namespace {

// As in <linux/landlock.h>, of which older systems have less.
constexpr long kCreate = 444, kAdd = 445, kRestrict = 446; // on all architectures
struct Ruleset {
    uint64_t files, ports;
};
struct [[gnu::packed]] FileRule {
    uint64_t allowed;
    int32_t folder;
};
struct PortRule {
    uint64_t allowed, port;
};
constexpr uint64_t bit(int n) { return uint64_t { 1 } << n; }
constexpr uint64_t kExecute = bit(0), kWriteFile = bit(1), kReadFile = bit(2), kReadFolder = bit(3), kRemoveFolder = bit(4), kRemoveFile = bit(5), kMakeFolder = bit(7),
                   kMakeFile = bit(8), kMakeSocket = bit(9), kMakePipe = bit(10), kMakeLink = bit(12), kMove = bit(13), kTruncate = bit(14), kMakeDevices = bit(6) | bit(11);
constexpr uint64_t kRead = kReadFile | kReadFolder, kInFile = kWriteFile | kTruncate, kCreateIn = kMakeFile | kMakeSocket | kMakePipe | kMakeFolder | kInFile,
                   kWrite = kCreateIn | kRemoveFolder | kRemoveFile | kMakeLink | kMove;
constexpr uint64_t kBind = bit(0), kConnect = bit(1);

class Domain {
public:
    Domain(uint64_t files, uint64_t ports)
        : m_files(files)
        , m_ruleset { files, ports }
    {
        m_fd = static_cast<int>(syscall(kCreate, &m_ruleset, ports ? sizeof m_ruleset : sizeof(uint64_t), 0));
    }
    ~Domain() { close(m_fd); }

    // Whether there is something at the path to give the right for.
    bool give(const std::string& path, uint64_t rights)
    {
        int at = open(path.c_str(), O_PATH | O_CLOEXEC);
        if (at < 0)
            return false;
        struct stat s;
        if (!fstat(at, &s) && !S_ISDIR(s.st_mode))
            rights &= kExecute | kReadFile | kInFile;
        rights &= m_files;
        FileRule rule { rights, at };
        if (rights && syscall(kAdd, m_fd, 1, &rule, 0))
            m_failed = true;
        close(at);
        return true;
    }
    void give(int port, uint64_t rights)
    {
        PortRule rule { rights, static_cast<uint64_t>(port) };
        if (syscall(kAdd, m_fd, 2, &rule, 0))
            m_failed = true;
    }
    bool enter() { return m_fd >= 0 && !m_failed && !prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) && !syscall(kRestrict, m_fd, 0); }

private:
    uint64_t m_files;
    Ruleset m_ruleset;
    int m_fd = -1;
    bool m_failed = false;
};

std::string above(const std::string& path)
{
    size_t slash = path.find_last_of('/', path.size() > 1 && path.ends_with('/') ? path.size() - 2 : path.npos);
    return slash == 0 || slash == path.npos ? "/" : path.substr(0, slash);
}

// What is not there yet can only be given with the folder that it will be in.
void giveSoon(Domain& domain, std::string path, uint64_t rights)
{
    while (!domain.give(path, rights) && path != "/")
        path = above(path);
}

// A right belongs to threads, and those that are there already would keep theirs.
bool isAlone()
{
    int count = 0;
    if (DIR* tasks = opendir("/proc/self/task")) {
        while (dirent* one = readdir(tasks))
            count += one->d_name[0] != '.';
        closedir(tasks);
    }
    return count == 1;
}

// What the runtime reads itself, whatever the program may read.
constexpr const char* kSystem[] = { "/proc/self", "/proc/meminfo", "/proc/cpuinfo", "/proc/stat", "/proc/uptime", "/proc/loadavg", "/proc/version", "/proc/filesystems", "/proc/sys/kernel",
    "/proc/sys/vm", "/proc/sys/net", "/sys/fs/cgroup", "/sys/devices/system/cpu", "/sys/kernel/mm/transparent_hugepage", "/lib", "/lib64", "/usr/lib", "/usr/lib64", "/usr/local/lib", "/usr/share/zoneinfo", "/usr/share/locale",
    "/etc/ld.so.cache", "/etc/localtime", "/etc/passwd", "/etc/group", "/etc/nsswitch.conf", "/etc/host.conf", "/etc/hosts", "/etc/resolv.conf", "/etc/gai.conf", "/etc/services", "/etc/protocols",
    "/run/systemd/resolve", "/etc/ssl", "/etc/pki", "/etc/ca-certificates", "/usr/share/ca-certificates", "/dev/urandom", "/dev/random" };
constexpr const char* kDevices[] = { "/dev/null", "/dev/zero", "/dev/full", "/dev/tty" };

} // namespace

Confined confine(const Wish& wish)
{
    long version = syscall(kCreate, nullptr, 0, 1);
    if (version < 1)
        return { { }, errno == EOPNOTSUPP ? "Landlock is turned off in this kernel" : errno == EPERM ? "this container does not allow Landlock" : "this kernel has no Landlock" };
    if (!isAlone())
        return { { }, "there are other threads already" };

    // A move from one folder to another is refused to all who are in a domain, if it is not given.
    uint64_t files = kExecute | (version >= 2 ? kMove : 0);
    if (!wish.readAll)
        files |= kRead;
    if (!wish.writeAll)
        files |= (kWrite | kMakeDevices) & ~(version < 2 ? kMove : 0) & ~(version < 3 ? kTruncate : 0);
    bool ports = version >= 4 && !wish.netAll;
    Domain domain(files, ports ? kBind | kConnect : 0);

    if (wish.writeAll)
        domain.give("/", kMove);
    for (auto* path : kSystem)
        domain.give(path, kRead);
    for (auto* path : kDevices)
        domain.give(path, kReadFile | kWriteFile);
    for (auto& path : wish.reads)
        giveSoon(domain, path, kRead);
    for (auto& path : wish.runtimeReads)
        domain.give(path, kRead);
    for (auto& path : wish.writes) {
        struct stat s;
        bool file = !path.ends_with('/') && (stat(path.c_str(), &s) || !S_ISDIR(s.st_mode));
        giveSoon(domain, path, file ? kCreateIn : kWrite);
        if (file) // to take a file away is a right for its folder
            giveSoon(domain, above(path), kRemoveFile);
    }
    if (ports) {
        for (int port : wish.ports)
            domain.give(port, kBind | kConnect);
        if (wish.names) {
            domain.give(53, kConnect); // long answers of a DNS server
            domain.give(0, kBind); // any port of this side
        }
    }
    if (!domain.enter())
        return { { }, "the kernel refused: " + std::string(strerror(errno)) };
    Confined done;
    done.what = { "child-process" };
    if (!wish.readAll)
        done.what.push_back("fs-read");
    if (!wish.writeAll)
        done.what.push_back("fs-write");
    if (ports)
        done.what.push_back("net");
    return done;
}

} // namespace bao
