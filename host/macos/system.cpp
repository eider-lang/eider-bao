#include "confine.h"
#include "system.h"

#include <CoreServices/CoreServices.h>
#include <Security/Security.h>
#include <algorithm>
#include <cerrno>
#include <climits>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <map>
#include <mutex>
#include <mach-o/dyld.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <mach/processor_info.h>
#include <pthread.h>
#include <string_view>
#include <strings.h>
#include <sys/event.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace bao {

const char* const systemName = "darwin";
void suitCPUs() { }
Confined confine(const Wish&) { return { { }, "only Linux has Landlock" }; }

std::string ownPath()
{
    char path[PATH_MAX], real[PATH_MAX];
    uint32_t size = sizeof path;
    return _NSGetExecutablePath(path, &size) || !realpath(path, real) ? "" : real;
}

std::string signalName(int number)
{
    if (number <= 0 || number >= NSIG)
        return "";
    std::string name = sys_signame[number];
    for (char& c : name)
        c = static_cast<char>(toupper(c));
    return name;
}

void endWithParent() { } // the system has nothing for it
void leaveNoCore() { }

double residentBytes()
{
    mach_task_basic_info info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    return task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) ? 0 : static_cast<double>(info.resident_size);
}

void threadUsage(rusage& usage)
{
    usage = { };
    thread_basic_info info;
    mach_msg_type_number_t count = THREAD_BASIC_INFO_COUNT;
    if (thread_info(pthread_mach_thread_np(pthread_self()), THREAD_BASIC_INFO, reinterpret_cast<thread_info_t>(&info), &count))
        return;
    usage.ru_utime = { info.user_time.seconds, info.user_time.microseconds };
    usage.ru_stime = { info.system_time.seconds, info.system_time.microseconds };
}

void processUsage(rusage& usage)
{
    getrusage(RUSAGE_SELF, &usage);
    usage.ru_maxrss /= 1024;
}

static std::string text(const char* name)
{
    char value[1024];
    size_t size = sizeof value;
    return sysctlbyname(name, value, &size, nullptr, 0) ? "" : std::string(value, strnlen(value, size));
}

template<typename T> static T number(const char* name)
{
    T value { };
    size_t size = sizeof value;
    return sysctlbyname(name, &value, &size, nullptr, 0) ? T { } : value;
}

std::string systemText(const std::string& path)
{
    char line[512];
    std::string all;
    if (path == "/proc/sys/kernel/osrelease")
        return text("kern.osrelease");
    if (path == "/proc/sys/kernel/version")
        return text("kern.version");
    if (path == "/proc/sys/kernel/hostname")
        return text("kern.hostname");
    if (path == "/proc/self/status")
        return "Uid:\t" + std::to_string(getuid()) + "\n";
    if (path == "/proc/loadavg") {
        double load[3] = { };
        getloadavg(load, 3);
        snprintf(line, sizeof line, "%.2f %.2f %.2f", load[0], load[1], load[2]);
        return line;
    }
    if (path == "/proc/uptime") {
        auto start = number<timeval>("kern.boottime");
        timeval now;
        gettimeofday(&now, nullptr);
        return std::to_string(static_cast<double>(now.tv_sec - start.tv_sec) + (now.tv_usec - start.tv_usec) / 1e6);
    }
    if (path == "/proc/meminfo") {
        vm_statistics64 memory { };
        mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
        host_statistics64(mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&memory), &count);
        // What programs can have without another losing it.
        uint64_t free = (static_cast<uint64_t>(memory.free_count) + memory.inactive_count + memory.purgeable_count) * static_cast<uint64_t>(getpagesize());
        return "MemTotal: " + std::to_string(number<uint64_t>("hw.memsize") / 1024) + " kB\nMemAvailable: " + std::to_string(free / 1024) + " kB\n";
    }
    if (path == "/proc/cpuinfo" || path == "/proc/stat") {
        natural_t count = 0;
        processor_info_array_t info;
        mach_msg_type_number_t size;
        if (host_processor_info(mach_host_self(), PROCESSOR_CPU_LOAD_INFO, &count, &info, &size))
            return "";
        auto* loads = reinterpret_cast<processor_cpu_load_info_t>(info);
        std::string model = text("machdep.cpu.brand_string");
        uint64_t speed = number<uint64_t>("hw.cpufrequency") / 1000000; // an Apple chip does not say
        for (natural_t i = 0; i < count; i++) {
            if (path == "/proc/cpuinfo")
                all += "model name\t: " + model + "\ncpu MHz\t: " + std::to_string(speed) + "\n";
            else {
                auto* ticks = loads[i].cpu_ticks;
                snprintf(line, sizeof line, "cpu%u %u %u %u %u 0 0\n", i, ticks[CPU_STATE_USER], ticks[CPU_STATE_NICE], ticks[CPU_STATE_SYSTEM], ticks[CPU_STATE_IDLE]);
                all += line;
            }
        }
        vm_deallocate(mach_task_self(), reinterpret_cast<vm_address_t>(info), size * sizeof(integer_t));
        return all;
    }
    if (path == "/proc/self/cmdline") {
        int which[] = { CTL_KERN, KERN_PROCARGS2, getpid() };
        size_t size = 0;
        if (sysctl(which, 3, nullptr, &size, nullptr, 0))
            return "";
        std::string raw(size, '\0');
        if (sysctl(which, 3, raw.data(), &size, nullptr, 0) || size < sizeof(int))
            return "";
        int count;
        memcpy(&count, raw.data(), sizeof count);
        // The number of arguments, the program's path, more than one NUL, and the arguments.
        size_t at = raw.find('\0', sizeof count);
        at = at == raw.npos ? size : raw.find_first_not_of('\0', at);
        for (; count > 0 && at < size; count--) {
            size_t end = std::min(raw.find('\0', at), size);
            all += raw.substr(at, end - at) + '\0';
            at = end + 1;
        }
        return all;
    }
    return "";
}

// What the user or an administrator has said of a certificate for TLS: 1 trust it, -1 never, 0 nothing.
static int saidOf(SecCertificateRef certificate, SecTrustSettingsDomain where)
{
    CFArrayRef settings = nullptr;
    if (SecTrustSettingsCopyTrustSettings(certificate, where, &settings) || !settings)
        return 0;
    int said = CFArrayGetCount(settings) ? 0 : 1; // without conditions it is for all
    for (CFIndex i = 0; i < CFArrayGetCount(settings); i++) {
        auto one = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(settings, i));
        if (auto policy = static_cast<SecPolicyRef>(const_cast<void*>(CFDictionaryGetValue(one, kSecTrustSettingsPolicy)))) {
            CFDictionaryRef about = SecPolicyCopyProperties(policy);
            const void* use = about ? CFDictionaryGetValue(about, kSecPolicyOid) : nullptr;
            bool tls = use && CFEqual(use, kSecPolicyAppleSSL);
            if (about)
                CFRelease(about);
            if (!tls)
                continue;
        }
        if (CFDictionaryContainsKey(one, kSecTrustSettingsPolicyString)) // only for one server
            continue;
        SInt32 result = kSecTrustSettingsResultTrustRoot;
        if (auto number = static_cast<CFNumberRef>(CFDictionaryGetValue(one, kSecTrustSettingsResult)))
            CFNumberGetValue(number, kCFNumberSInt32Type, &result);
        if (result == kSecTrustSettingsResultDeny) {
            said = -1;
            break;
        }
        if (result == kSecTrustSettingsResultTrustRoot || result == kSecTrustSettingsResultTrustAsRoot)
            said = 1;
    }
    CFRelease(settings);
    return said;
}
// The system's own, and those that people have added to a keychain and trust.
std::string systemAuthorities()
{
    static const std::string all = [] {
        CFMutableArrayRef good = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
        auto consider = [&](CFArrayRef list, bool trusted) {
            for (CFIndex i = 0; list && i < CFArrayGetCount(list); i++) {
                auto certificate = static_cast<SecCertificateRef>(const_cast<void*>(CFArrayGetValueAtIndex(list, i)));
                int said = saidOf(certificate, kSecTrustSettingsDomainUser);
                if (!said)
                    said = saidOf(certificate, kSecTrustSettingsDomainAdmin);
                if (said > 0 || (!said && trusted))
                    CFArrayAppendValue(good, certificate);
            }
            if (list)
                CFRelease(list);
        };
        CFArrayRef list = nullptr;
        consider(SecTrustCopyAnchorCertificates(&list) ? nullptr : list, true);
        for (auto where : { kSecTrustSettingsDomainUser, kSecTrustSettingsDomainAdmin }) {
            list = nullptr;
            consider(SecTrustSettingsCopyCertificates(where, &list) ? nullptr : list, false);
        }
        std::string text;
        CFDataRef data = nullptr;
        if (!SecItemExport(good, kSecFormatPEMSequence, kSecItemPemArmour, nullptr, &data) && data) {
            text.assign(reinterpret_cast<const char*>(CFDataGetBytePtr(data)), static_cast<size_t>(CFDataGetLength(data)));
            CFRelease(data);
        }
        CFRelease(good);
        return text;
    }();
    return all;
}

static int closed(int fd)
{
    if (fd >= 0)
        fcntl(fd, F_SETFD, FD_CLOEXEC);
    return fd;
}

int openPair(int pair[2])
{
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair))
        return -1;
    for (int i : { 0, 1 }) {
        closed(pair[i]);
        quiet(pair[i]);
        // The system's 8 KB make programs wait that write more than that before they read.
        int size = 262144;
        setsockopt(pair[i], SOL_SOCKET, SO_SNDBUF, &size, sizeof size);
        setsockopt(pair[i], SOL_SOCKET, SO_RCVBUF, &size, sizeof size);
    }
    return 0;
}
int openPipe(int ends[2])
{
    if (pipe(ends))
        return -1;
    closed(ends[0]);
    closed(ends[1]);
    return 0;
}
int openSocket(int family, int type, bool wait)
{
    int fd = closed(socket(family, type, 0));
    if (fd >= 0) {
        quiet(fd);
        if (!wait)
            fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    }
    return fd;
}
void quiet(int fd)
{
    int on = 1, before = errno;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
    errno = before;
}
void breakConnection(int fd)
{
    linger none { 1, 0 };
    setsockopt(fd, SOL_SOCKET, SO_LINGER, &none, sizeof none);
    disconnectx(fd, SAE_ASSOCID_ANY, SAE_CONNID_ANY);
}
int familyOfSocket(int fd)
{
    sockaddr_storage at { };
    socklen_t size = sizeof at;
    return getsockname(fd, reinterpret_cast<sockaddr*>(&at), &size) ? -1 : at.ss_family;
}

// A queue can itself be waited for.
int openWaker()
{
    int queue = closed(kqueue());
    struct kevent event;
    EV_SET(&event, 1, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, nullptr);
    if (queue >= 0 && kevent(queue, &event, 1, nullptr, 0, nullptr)) {
        close(queue);
        return -1;
    }
    return queue;
}
void wake(int waker)
{
    struct kevent event;
    EV_SET(&event, 1, EVFILT_USER, 0, NOTE_TRIGGER, 0, nullptr);
    kevent(waker, &event, 1, nullptr, 0, nullptr);
}
void clearWaker(int waker)
{
    struct kevent event;
    timespec none { };
    kevent(waker, nullptr, 0, &event, 1, &none);
}

int openPoller() { return closed(kqueue()); }
bool watchSocket(int poller, int fd, uint64_t tag, bool writing)
{
    struct kevent events[2];
    EV_SET(&events[0], fd, EVFILT_READ, EV_ADD | EV_CLEAR, 0, 0, reinterpret_cast<void*>(tag));
    EV_SET(&events[1], fd, EVFILT_WRITE, EV_ADD | EV_CLEAR, 0, 0, reinterpret_cast<void*>(tag));
    return !kevent(poller, events, writing ? 2 : 1, nullptr, 0, nullptr);
}
void forgetSocket(int poller, int fd)
{
    for (int16_t which : { EVFILT_READ, EVFILT_WRITE }) {
        struct kevent event;
        EV_SET(&event, fd, which, EV_DELETE, 0, 0, nullptr);
        kevent(poller, &event, 1, nullptr, 0, nullptr);
    }
}
int waitForSockets(int poller, Happened* out, int most, int milliseconds)
{
    struct kevent events[64];
    timespec wait { milliseconds / 1000, milliseconds % 1000 * 1000000L };
    int n = kevent(poller, nullptr, 0, events, std::min(most, 64), milliseconds < 0 ? nullptr : &wait);
    for (int i = 0; i < n; i++)
        out[i] = { reinterpret_cast<uint64_t>(events[i].udata), events[i].filter == EVFILT_READ,
            events[i].filter == EVFILT_READ ? !!(events[i].flags & (EV_EOF | EV_ERROR)) : !!(events[i].flags & EV_ERROR) };
    return n;
}

int watchProcess(pid_t pid)
{
    int queue = closed(kqueue());
    struct kevent event;
    EV_SET(&event, pid, EVFILT_PROC, EV_ADD, NOTE_EXIT, 0, nullptr);
    if (queue >= 0 && kevent(queue, &event, 1, nullptr, 0, nullptr)) {
        close(queue);
        return -1;
    }
    return queue;
}

// The system cannot open a descriptor so that no program gets it, so none gets one that is not named here.
short spawnAttributes(posix_spawnattr_t*) { return POSIX_SPAWN_CLOEXEC_DEFAULT; }
void keepDescriptor(posix_spawn_file_actions_t* actions, int fd)
{
    if (fcntl(fd, F_GETFD) >= 0)
        posix_spawn_file_actions_addinherit_np(actions, fd);
}

int64_t describeFile(int at, const char* path, bool follow, std::string& answer)
{
    struct stat s;
    if (path ? fstatat(at, path, &s, follow ? 0 : AT_SYMLINK_NOFOLLOW) : fstat(at, &s))
        return -errno;
    answer.clear();
    for (unsigned long long n : { static_cast<unsigned long long>(s.st_dev), static_cast<unsigned long long>(s.st_mode), static_cast<unsigned long long>(s.st_nlink),
             static_cast<unsigned long long>(s.st_uid), static_cast<unsigned long long>(s.st_gid), static_cast<unsigned long long>(s.st_rdev),
             static_cast<unsigned long long>(s.st_blksize), static_cast<unsigned long long>(s.st_ino), static_cast<unsigned long long>(s.st_size), static_cast<unsigned long long>(s.st_blocks) })
        answer += std::to_string(n) + " ";
    for (const timespec& t : { s.st_atimespec, s.st_mtimespec, s.st_ctimespec, s.st_birthtimespec })
        answer += std::to_string(static_cast<long long>(t.tv_sec)) + " " + std::to_string(t.tv_nsec) + " ";
    answer.pop_back();
    return 0;
}
ssize_t copyPart(int, int, size_t)
{
    errno = ENOSYS;
    return -1;
}
int syncData(int fd) { return fsync(fd); }
// ---- Messages about files, made of FSEvents' in the form that Linux's inotify has, which node:fs reads. One
// watch tells of a whole tree, with names from its root.
namespace {
struct Watched {
    int number, out;
    std::string root;
    FSEventStreamRef stream;
};
std::mutex watchedLock;
std::map<int, Watched*> watched;
std::map<int, int> notifiers; // the end that node:fs reads, and the one that is written here
int lastWatched = 0;

dispatch_queue_t watchQueue()
{
    static dispatch_queue_t queue = dispatch_queue_create("bao.files", nullptr);
    return queue;
}

void tellOf(const Watched& w, uint32_t mask, std::string_view name)
{
    struct { int number; uint32_t mask, cookie, length; } head { w.number, mask, 0, static_cast<uint32_t>(name.empty() ? 0 : name.size() + 1) };
    std::string all(reinterpret_cast<const char*>(&head), sizeof head);
    if (!name.empty())
        all.append(name).push_back('\0');
    (void)!send(w.out, all.data(), all.size(), MSG_DONTWAIT); // one that does not fit is lost, as on Linux
}

void filesChanged(ConstFSEventStreamRef, void* info, size_t count, void* paths, const FSEventStreamEventFlags* flags, const FSEventStreamEventId*)
{
    constexpr uint32_t kAttributes = 4, kModified = 2, kCreated = 0x100, kDeleted = 0x200, kSelfDeleted = 0x400, kIgnored = 0x8000, kDirectory = 0x40000000;
    auto& w = *static_cast<Watched*>(info);
    for (size_t i = 0; i < count; i++) {
        std::string_view path = static_cast<char**>(paths)[i];
        while (path.size() > 1 && path.ends_with('/'))
            path.remove_suffix(1);
        if (!path.starts_with(w.root))
            continue;
        std::string_view name = path.substr(w.root.size());
        if (!name.empty() && name[0] == '/')
            name.remove_prefix(1);
        else if (!name.empty() && w.root != "/")
            continue; // its name only begins as the root's
        struct stat s;
        bool there = !lstat(std::string(path).c_str(), &s);
        uint32_t directory = flags[i] & kFSEventStreamEventFlagItemIsDir ? kDirectory : 0;
        if (name.empty()) {
            if (!there) {
                tellOf(w, kSelfDeleted, name);
                tellOf(w, kIgnored, name);
            } else if (!directory && flags[i] & kFSEventStreamEventFlagItemModified)
                tellOf(w, kModified, name);
            else if (!directory)
                tellOf(w, kAttributes, name);
        } else if (flags[i] & (kFSEventStreamEventFlagItemCreated | kFSEventStreamEventFlagItemRemoved | kFSEventStreamEventFlagItemRenamed))
            tellOf(w, (there ? kCreated : kDeleted) | directory, name);
        else
            tellOf(w, (flags[i] & kFSEventStreamEventFlagItemModified ? kModified : kAttributes) | directory, name);
    }
}

void endWatched(void* one)
{
    auto* w = static_cast<Watched*>(one);
    FSEventStreamStop(w->stream);
    FSEventStreamInvalidate(w->stream);
    FSEventStreamRelease(w->stream);
    delete w;
}
}

int openNotifier()
{
    int ends[2];
    if (socketpair(AF_UNIX, SOCK_DGRAM, 0, ends)) // so that each message comes whole
        return -1;
    int size = 1 << 20;
    for (int fd : ends) {
        closed(fd);
        quiet(fd);
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
        setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &size, sizeof size);
        setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &size, sizeof size);
    }
    std::lock_guard guard(watchedLock);
    if (auto old = notifiers.find(ends[0]); old != notifiers.end())
        close(old->second); // of a thread that has ended
    notifiers[ends[0]] = ends[1];
    return ends[0];
}
int watchFile(int notifier, const char* path)
{
    char real[PATH_MAX];
    if (!realpath(path, real))
        return -1;
    std::lock_guard guard(watchedLock);
    auto* w = new Watched { ++lastWatched, notifiers[notifier], real, nullptr };
    CFStringRef name = CFStringCreateWithFileSystemRepresentation(nullptr, real);
    CFArrayRef names = CFArrayCreate(nullptr, reinterpret_cast<const void**>(&name), 1, &kCFTypeArrayCallBacks);
    FSEventStreamContext context { 0, w, nullptr, nullptr, nullptr };
    w->stream = FSEventStreamCreate(nullptr, filesChanged, &context, names, kFSEventStreamEventIdSinceNow, 0.01, kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagNoDefer);
    CFRelease(names);
    CFRelease(name);
    if (!w->stream) {
        delete w;
        errno = ENOSPC;
        return -1;
    }
    FSEventStreamSetDispatchQueue(w->stream, watchQueue());
    if (!FSEventStreamStart(w->stream)) {
        dispatch_sync_f(watchQueue(), w, endWatched);
        errno = ENOSPC;
        return -1;
    }
    watched[w->number] = w;
    return w->number;
}
int unwatchFile(int, int number)
{
    Watched* w;
    {
        std::lock_guard guard(watchedLock);
        auto at = watched.find(number);
        if (at == watched.end())
            return 0;
        w = at->second;
        watched.erase(at);
    }
    dispatch_sync_f(watchQueue(), w, endWatched); // there, so that it is not telling of something meanwhile
    return 0;
}
int cloneFile(int, int) { return -1; } // the system clones only to a path where nothing is

} // namespace bao

// ---- In place of the system's functions: what is defined here goes before them for all code in this program,
// but not for the system itself.

extern "C" int connect(int fd, const sockaddr* at, socklen_t size)
{
    static auto real = reinterpret_cast<decltype(&connect)>(dlsym(RTLD_NEXT, "connect"));
    if (bao::mayConnect(at))
        return real(fd, at, size);
    errno = EACCES;
    return -1;
}

extern "C" int getaddrinfo(const char* name, const char* service, const addrinfo* hints, addrinfo** found)
{
    static auto real = reinterpret_cast<decltype(&getaddrinfo)>(dlsym(RTLD_NEXT, "getaddrinfo"));
    int error = real(name, service, hints, found);
    if (!error)
        bao::nameResolved(name, *found);
    return error;
}
