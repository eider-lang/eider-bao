// This process: who it is, its terminal, and what it becomes.
#include "unix.h"

#include <dlfcn.h>
#include <algorithm>
#include <grp.h>
#include <poll.h>
#include <pthread.h>
#include <pwd.h>
#include <termios.h>
#include <time.h>
#include <utility>

namespace bao {

void prepareProcess()
{
    // A program that is started without one of these must not find another file there.
    for (int fd = 0; fd < 3; fd++)
        if (fcntl(fd, F_GETFD) < 0)
            open("/dev/null", O_RDWR);
    // Writing to a pipe that nobody reads is an error, not the end. A handler, as programs that
    // are started would inherit that the signal is ignored.
    struct sigaction nothing { };
    nothing.sa_handler = [](int) { };
    nothing.sa_flags = SA_RESTART;
    sigaction(SIGPIPE, &nothing, nullptr);
    sigaction(SIGXFSZ, &nothing, nullptr); // a file that may not grow is an error of the write
    // What a shell ignores for a program in the background would be ignored by all that this one starts, too. Not so for
    // the end of the terminal: that is what `nohup` is for.
    for (int number = 1; number < NSIG; number++) {
        struct sigaction now;
        if (number != SIGHUP && !sigaction(number, nullptr, &now) && now.sa_handler == SIG_IGN)
            signal(number, SIG_DFL);
    }
}

// Where the limit for core dumps is 0 the system would still write out all that the engine has reserved if a program
// gets the dumps.
void leaveNoCore()
{
    struct rlimit limit { };
    if (!getrlimit(RLIMIT_CORE, &limit) && !limit.rlim_cur)
        noCore();
}

int64_t nanoseconds()
{
    timespec t;
    clock_gettime(kClock, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

std::string workingDirectory()
{
    char path[4096];
    return getcwd(path, sizeof path) ? path : "";
}

std::vector<std::string> givenArguments(int count, char** texts) { return { texts, texts + count }; }
bool isAbsolute(std::string_view path) { return path.starts_with('/'); }
const bool kShownOtherwise = false;
std::string native(std::string path) { return path; }
std::string slashed(std::string path) { return path; }
std::string pipePath(std::string_view) { return ""; }
std::string namespacedPath(const std::string& path) { return path; }

// The absolute path without `.`, `..`, and slashes that are too many. Links stay: as in Node, one that is there
// already is followed wherever it leads.
std::string cleanPath(std::string_view path) { return plainPath(path); }
std::string plainPath(std::string_view path)
{
    std::string from;
    if (!isAbsolute(path)) {
        from = workingDirectory();
        from += '/';
    }
    from += path;
    std::string out;
    for (size_t at = 0; at < from.size();) {
        size_t end = std::min(from.find('/', at), from.size());
        std::string_view part = std::string_view(from).substr(at, end - at);
        at = end + 1;
        if (part.empty() || part == ".")
            continue;
        if (part == "..")
            out.resize(out.empty() ? 0 : out.rfind('/'));
        else
            out.append("/").append(part);
    }
    return out.empty() ? "/" : out;
}

std::vector<std::string> variables()
{
    std::vector<std::string> all;
    for (char** entry = environ; *entry; entry++)
        all.emplace_back(*entry);
    return all;
}

void forgetVariable(const char* name) { unsetenv(name); }

std::string userLine()
{
    passwd entry { }, *found = nullptr;
    char text[4096];
    if (getpwuid_r(getuid(), &entry, text, sizeof text, &found) || !found)
        return "";
    return std::string(entry.pw_name) + "::" + std::to_string(entry.pw_uid) + ":" + std::to_string(entry.pw_gid) + "::" + entry.pw_dir + ":" + entry.pw_shell;
}

int64_t identity(std::string_view which)
{
    return which == "pid" ? getpid() : which == "ppid" ? getppid() : which == "uid" ? getuid() : which == "euid" ? geteuid() : which == "gid" ? getgid() : which == "egid" ? getegid() : int64_t(-1);
}

std::string groups()
{
    std::vector<gid_t> all(std::max(getgroups(0, nullptr), 0));
    all.resize(std::max(getgroups(all.size(), all.data()), 0));
    std::string text;
    for (gid_t one : all)
        text += (text.empty() ? "" : " ") + std::to_string(one);
    return text;
}

int becomeUser(std::string_view what, const std::vector<std::variant<uint32_t, std::string>>& given)
{
    std::vector<gid_t> ids;
    std::string first;
    for (size_t i = 0; i < given.size(); i++) {
        auto* name = std::get_if<std::string>(&given[i]);
        auto unknown = -static_cast<int>(i) - 1;
        if (!i && what == "initgroups") {
            passwd* found = name ? nullptr : getpwuid(std::get<uint32_t>(given[i]));
            if (!name && !found)
                return unknown;
            first = name ? *name : found->pw_name;
            ids.push_back(0);
        } else if (!name)
            ids.push_back(std::get<uint32_t>(given[i]));
        else if (what.ends_with("uid")) {
            passwd* found = getpwnam(name->c_str());
            if (!found)
                return unknown;
            ids.push_back(found->pw_uid);
        } else {
            group* found = getgrnam(name->c_str());
            if (!found)
                return unknown;
            ids.push_back(found->gr_gid);
        }
    }
    int failed = what == "setuid" ? setuid(ids[0]) : what == "seteuid" ? seteuid(ids[0]) : what == "setgid" ? setgid(ids[0]) : what == "setegid" ? setegid(ids[0])
        : what == "setgroups"                  ? setgroups(ids.size(), ids.data())
                                               : initgroups(first.c_str(), ids[1]);
    return failed ? errno : 0;
}

int fileMask(int mask)
{
    mode_t before = umask(mask < 0 ? 0 : static_cast<mode_t>(mask));
    if (mask < 0)
        umask(before);
    return before;
}

std::string usage(bool thread)
{
    rusage u;
    if (thread)
        threadUsage(u);
    else
        processUsage(u);
    auto microseconds = [](timeval t) { return static_cast<long>(t.tv_sec * 1000000L + t.tv_usec); };
    std::string text;
    for (long one : { microseconds(u.ru_utime), microseconds(u.ru_stime), u.ru_maxrss, u.ru_ixrss, u.ru_idrss, u.ru_isrss, u.ru_minflt, u.ru_majflt, u.ru_nswap,
             u.ru_inblock, u.ru_oublock, u.ru_msgsnd, u.ru_msgrcv, u.ru_nsignals, u.ru_nvcsw, u.ru_nivcsw })
        text += (text.empty() ? "" : " ") + std::to_string(one);
    return text;
}

double residentBytes()
{
    if (double now = residentNow())
        return now;
    rusage usage;
    processUsage(usage);
    return usage.ru_maxrss * 1024.0;
}

int becomeProgram(const std::string& file, std::string arguments, std::string variables)
{
    std::vector<char*> lists[2];
    std::string* texts[] = { &arguments, &variables };
    for (int i = 0; i < 2; ++i) {
        std::string& text = *texts[i];
        for (size_t at = 0; at < text.size(); at = text.find('\0', at) + 1)
            lists[i].push_back(text.data() + at);
        lists[i].push_back(nullptr);
    }
    int flags[3];
    for (int fd = 0; fd < 3; ++fd) {
        flags[fd] = fcntl(fd, F_GETFD);
        if (flags[fd] >= 0)
            fcntl(fd, F_SETFD, flags[fd] & ~FD_CLOEXEC);
    }
    sigset_t none, before;
    sigemptyset(&none);
    pthread_sigmask(SIG_SETMASK, &none, &before);
    execve(file.c_str(), lists[0].data(), lists[1].data());
    int error = errno;
    pthread_sigmask(SIG_SETMASK, &before, nullptr);
    for (int fd = 0; fd < 3; ++fd)
        if (flags[fd] >= 0)
            fcntl(fd, F_SETFD, flags[fd]);
    return error;
}

int sendSignal(int process, int number) { return kill(process, number) ? errno : 0; }

static struct sigaction interruptBefore;
static void (*interrupted)();
void onInterrupt(void (*handler)())
{
    if (handler && !interrupted) {
        struct sigaction action { };
        action.sa_handler = [](int) {
            int saved = errno;
            interrupted();
            errno = saved;
        };
        interrupted = handler;
        sigaction(SIGINT, &action, &interruptBefore);
    } else if (!handler && interrupted) {
        sigaction(SIGINT, &interruptBefore, nullptr);
        interrupted = nullptr;
    }
}

bool isTerminal(int fd) { return isatty(fd); }

int terminalSize(int fd, bool columns)
{
    winsize size;
    return ioctl(fd, TIOCGWINSZ, &size) ? 0 : columns ? size.ws_col : size.ws_row;
}

void outputAsErrors() { dup2(STDERR_FILENO, STDOUT_FILENO); }

static int rawTerminal = -1;
static termios terminalBefore;
void restoreTerminal()
{
    if (rawTerminal >= 0)
        tcsetattr(std::exchange(rawTerminal, -1), TCSANOW, &terminalBefore);
}
int rawInput(int fd, bool on)
{
    if (!on) {
        if (rawTerminal == fd)
            restoreTerminal();
        return 0;
    }
    if (rawTerminal == fd)
        return 0;
    restoreTerminal();
    termios now;
    if (tcgetattr(fd, &now))
        return errno;
    terminalBefore = now;
    now.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    now.c_oflag |= ONLCR;
    now.c_cflag |= CS8;
    now.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
    now.c_cc[VMIN] = 1;
    now.c_cc[VTIME] = 0;
    if (tcsetattr(fd, TCSADRAIN, &now))
        return errno;
    rawTerminal = fd;
    // Also when somebody ends the program from outside.
    for (int which : { SIGTERM, SIGHUP }) {
        struct sigaction action;
        if (sigaction(which, nullptr, &action) || action.sa_handler != SIG_DFL)
            continue;
        action = { };
        action.sa_flags = SA_RESETHAND | SA_NODEFER;
        action.sa_handler = [](int number) { restoreTerminal(); raise(number); };
        sigaction(which, &action, nullptr);
    }
    return 0;
}

void* openLibrary(const std::string& path, int flags, std::string& error)
{
    void* library = dlopen(path.empty() ? nullptr : path.c_str(), flags ? flags : RTLD_LAZY);
    if (!library)
        error = dlerror();
    return library;
}
void endConnections() { }
void closeLibrary(void* library) { dlclose(library); }
void* findSymbol(void* library, const char* name) { return dlsym(library, name); }

} // namespace bao
