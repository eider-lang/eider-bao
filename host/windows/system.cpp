// What bao needs of Windows (host/system.h). A descriptor is one of Eider's, which has a table of its own over the system's
// handles and sockets, so all work with them goes through the core of Eider (its core/ABI.md).
#include "native.h"
#include "confine.h"
#include "system.h"

#include <winioctl.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <iphlpapi.h>
#include <lmcons.h>
#include <mstcpip.h>
#include <mutex>
#include <psapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <unordered_map>
#include <winternl.h>

extern "C" {
void ec_in_clear(void);
void ec_in_set(const uint8_t*, uint64_t);
int64_t ec_out_len(void);
int64_t ec_out_copy(uint8_t*, uint64_t, int64_t);
int64_t ec_cwd(void);
int64_t ec_args(void);
int64_t ec_self_path(void);
int64_t ec_fd_close(int32_t);
int64_t ec_read_fd(int32_t, int64_t);
int64_t ec_fd_nonblock(int32_t, int32_t);
int64_t ec_fd_wait(int32_t, int32_t, int64_t);
int64_t ec_sock_pair(int32_t);
int64_t ec_sock_recv(int32_t, int64_t, int32_t);
int64_t ec_sock_send(int32_t);
int64_t ec_sock_shutdown(int32_t, int32_t);
int64_t ec_sock_name(int32_t, int32_t);
int64_t ec_sock_setopt(int32_t, int32_t, int64_t);
int64_t ec_poll_new(void);
int64_t ec_poll_ctl(int32_t, int32_t, int32_t, int32_t, int64_t);
int64_t ec_poll_wait(int32_t, int32_t, int64_t);
int64_t ec_waker_new(void);
int64_t ec_waker_wake(int32_t);
int64_t ec_kill(int32_t, int32_t);
void ec_errstr(int64_t);
int64_t ec_term_size(int32_t);
int64_t ec_term_raw(int32_t, int64_t);
void ec_term_end(int64_t);
int64_t ec_time_mono_ns(void);
}

namespace bao {

const char* const systemName = "win32";

static std::wstring wide(std::string_view text)
{
    std::wstring out(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), static_cast<int>(out.size()));
    return out;
}
static std::string text(std::wstring_view wide)
{
    std::string out(static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr);
    return out;
}

static std::string path(std::wstring_view wide)
{
    if (wide.starts_with(L"\\\\?\\"))
        wide.remove_prefix(4);
    std::string out = text(wide);
    for (char& c : out)
        c = c == '\\' ? '/' : c;
    return out;
}

// What the core's last call on this thread answers.
static std::string taken()
{
    std::string out(static_cast<size_t>(ec_out_len()), '\0');
    ec_out_copy(reinterpret_cast<uint8_t*>(out.data()), out.size(), 0);
    return out;
}
static int32_t descriptorIn(const std::string& out, size_t at)
{
    int32_t fd = -1;
    memcpy(&fd, out.data() + at, sizeof fd);
    return fd;
}
static int failed(int64_t n) // sets errno, as the system's own calls do elsewhere
{
    if (n >= 0)
        return static_cast<int>(n);
    errno = static_cast<int>(-n);
    return -1;
}

void suitCPUs() { }
Confined confine(const Wish&) { return { { }, "only Linux has Landlock" }; }

std::string ownPath()
{
    std::wstring name(32768, L'\0');
    name.resize(GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size())));
    return path(name);
}

std::string signalName(int number)
{
    switch (number) {
    case 1: return "HUP";
    case 2: return "INT";
    case 3: return "QUIT";
    case 9: return "KILL";
    case 15: return "TERM";
    case 21: return "BREAK";
    case 28: return "WINCH";
    }
    return "";
}

void leaveNoCore() { }

double residentBytes()
{
    PROCESS_MEMORY_COUNTERS counters { };
    counters.cb = sizeof counters;
    return K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters) ? static_cast<double>(counters.WorkingSetSize) : 0;
}

std::string usage(bool thread)
{
    FILETIME created, exited, kernel { }, user { };
    if (thread)
        GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user);
    else
        GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    auto microseconds = [](FILETIME t) { return static_cast<long long>((static_cast<unsigned long long>(t.dwHighDateTime) << 32 | t.dwLowDateTime) / 10); };
    PROCESS_MEMORY_COUNTERS memory { };
    memory.cb = sizeof memory;
    IO_COUNTERS io { };
    if (!thread) {
        K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof memory);
        GetProcessIoCounters(GetCurrentProcess(), &io);
    }
    std::string out;
    for (long long one : { microseconds(user), microseconds(kernel), static_cast<long long>(memory.PeakWorkingSetSize / 1024), 0LL, 0LL, 0LL, 0LL, static_cast<long long>(memory.PageFaultCount), 0LL,
             static_cast<long long>(io.ReadOperationCount), static_cast<long long>(io.WriteOperationCount), 0LL, 0LL, 0LL, 0LL, 0LL })
        out += (out.empty() ? "" : " ") + std::to_string(one);
    return out;
}

int64_t nanoseconds() { return ec_time_mono_ns(); }

// ---- This process

void prepareProcess()
{
    SetConsoleOutputCP(CP_UTF8);
    _set_fmode(0x8000); // no line ends of its own
    for (FILE* file : { stdin, stdout, stderr })
        _setmode(_fileno(file), 0x8000);
    // The letter of a drive is a capital everywhere else, so that a file has one path only.
    wchar_t folder[32768];
    DWORD n = GetCurrentDirectoryW(32768, folder);
    if (n > 1 && n < 32768 && folder[1] == L':' && folder[0] >= L'a' && folder[0] <= L'z') {
        folder[0] -= L'a' - L'A';
        SetCurrentDirectoryW(folder);
    }
}

// Those of main have lost what the code page of the system does not have.
std::vector<std::string> givenArguments(int, char**)
{
    std::vector<std::string> all;
    ec_args();
    std::string texts = taken();
    for (size_t at = 0, end; (end = texts.find('\0', at)) != std::string::npos; at = end + 1)
        all.push_back(texts.substr(at, end - at));
    return all;
}

std::string workingDirectory()
{
    if (ec_cwd() < 0)
        return "";
    return taken();
}

const bool kShownOtherwise = true;
std::string native(std::string path)
{
    std::replace(path.begin(), path.end(), '/', '\\');
    return path;
}
std::string slashed(std::string path)
{
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}
static std::wstring fullPath(const std::wstring& path)
{
    std::wstring out(GetFullPathNameW(path.c_str(), 0, nullptr, nullptr), L'\0');
    out.resize(out.empty() ? 0 : GetFullPathNameW(path.c_str(), static_cast<DWORD>(out.size()), out.data(), nullptr));
    return out;
}
std::string namespacedPath(const std::string& path)
{
    std::wstring given = wide(path), full = fullPath(given);
    if (full.starts_with(L"\\\\?\\") || full.starts_with(L"\\\\.\\"))
        return path;
    // Windows drops dots and spaces at the end of a name, which Node shows.
    size_t end = given.find_last_not_of(L". ");
    if (end != given.npos && given[end] != L'/' && given[end] != L'\\' && given[end] != L':' && !full.ends_with(given.substr(end + 1)))
        full += given.substr(end + 1);
    return full.starts_with(L"\\\\") ? "\\\\?\\UNC\\" + text(full).substr(2) : full.empty() ? path : "\\\\?\\" + text(full);
}

// A file has one name here whatever the letters' case, the slashes, `\\?\` before it, short names (`PROGRA~1`), or
// dots and spaces that the system drops. What could be a file by another way (streams, devices) gets a name that no
// rule for a file has.
std::string cleanPath(std::string_view path)
{
    std::wstring from = wide(path);
    std::replace(from.begin(), from.end(), L'/', L'\\');
    bool raw = from.starts_with(L"\\\\?\\"), strange = false;
    if (raw) { // the system takes what follows as it stands
        from.erase(0, 4);
        if (_wcsnicmp(from.c_str(), L"UNC\\", 4) == 0)
            from.replace(0, 3, L"\\");
        else
            strange = from.size() < 3 || from[1] != L':' || from[2] != L'\\';
    }
    std::wstring full = fullPath(from.empty() ? L"." : from);
    strange = strange || full.empty() || (raw && full != from) || full.starts_with(L"\\\\.\\") || full.starts_with(L"\\\\?\\") || full.find(L':', 2) != full.npos;
    if (strange)
        return "\x01" + std::string(path);
    // What is there of a path with short names says the long ones.
    if (full.find(L'~') != full.npos)
        for (size_t end = full.size(); end != full.npos && end > 2; end = full.rfind(L'\\', end - 1)) {
            wchar_t named[32768];
            DWORD n = GetLongPathNameW(full.substr(0, end).c_str(), named, 32768);
            if (n && n < 32768) {
                full.replace(0, end, named, n);
                break;
            }
        }
    while (full.size() > 3 && full.ends_with(L'\\'))
        full.pop_back();
    return slashed(text(full));
}
std::string plainPath(std::string_view path)
{
    std::string clean = cleanPath(path);
    if (clean.starts_with('\x01'))
        return clean;
    std::wstring full = wide(clean);
    std::wstring same(full.size(), L'\0');
    LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, full.data(), static_cast<int>(full.size()), same.data(), static_cast<int>(same.size()), nullptr, nullptr, 0);
    return text(same);
}

std::string pipePath(std::string_view path)
{
    std::wstring name = wide(path);
    std::replace(name.begin(), name.end(), L'/', L'\\');
    if (name.size() < 9 || (!name.starts_with(L"\\\\.\\") && !name.starts_with(L"\\\\?\\")) || _wcsnicmp(name.c_str() + 4, L"pipe\\", 5) != 0)
        return "";
    std::wstring same(name.size(), L'\0');
    LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, name.data(), static_cast<int>(name.size()), same.data(), static_cast<int>(same.size()), nullptr, nullptr, 0);
    return "\\\\.\\PIPE\\" + text(same.substr(9));
}

bool isAbsolute(std::string_view path)
{
    auto slash = [](char c) { return c == '/' || c == '\\'; };
    return (!path.empty() && slash(path[0])) || (path.size() > 2 && path[1] == ':' && slash(path[2]));
}

std::vector<std::string> variables()
{
    std::vector<std::string> all;
    wchar_t* block = GetEnvironmentStringsW();
    for (wchar_t* at = block; at && *at; at += wcslen(at) + 1)
        if (*at != L'=') // where each drive's directory is
            all.push_back(text(at));
    FreeEnvironmentStringsW(block);
    return all;
}
void forgetVariable(const char* name)
{
    SetEnvironmentVariableA(name, nullptr);
    _putenv_s(name, "");
}

std::string userLine()
{
    wchar_t name[UNLEN + 1], home[32768];
    DWORD size = UNLEN + 1;
    if (!GetUserNameW(name, &size))
        return "";
    DWORD n = GetEnvironmentVariableW(L"USERPROFILE", home, 32768);
    if (!n && SHGetFolderPathW(nullptr, CSIDL_PROFILE, nullptr, SHGFP_TYPE_CURRENT, home) == S_OK)
        n = wcslen(home);
    // Its folder without the drive's colon, which js/node/os.js puts back.
    std::string folder = text({ home, n < 32768 ? n : 0 });
    if (folder.size() > 1 && folder[1] == ':')
        folder[1] = '\1';
    return text(name) + "::-1:-1::" + folder;
}

int64_t identity(std::string_view which)
{
    if (which == "pid")
        return GetCurrentProcessId();
    if (which != "ppid")
        return -1;
    int64_t parent = 0;
    HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W one { };
    one.dwSize = sizeof one;
    for (BOOL more = Process32FirstW(all, &one); more && !parent; more = Process32NextW(all, &one))
        if (one.th32ProcessID == GetCurrentProcessId())
            parent = one.th32ParentProcessID;
    CloseHandle(all);
    return parent;
}

std::string groups() { return ""; }
int becomeUser(std::string_view, const std::vector<std::variant<uint32_t, std::string>>&) { return ENOSYS; }
int fileMask(int mask)
{
    int before = 0;
    _umask_s(mask < 0 ? 0 : mask & 0600, &before);
    if (mask < 0)
        _umask_s(before, &mask);
    return before;
}
void endWithParent() { }
int becomeProgram(const std::string&, std::string, std::string) { return ENOSYS; } // no program becomes another one here
int sendSignal(int process, int number)
{
    if (number == 28) // SIGWINCH ends no program, and a program can only be ended
        return ENOSYS;
    int64_t n = ec_kill(process, number);
    if (n == -EACCES) { // also said of one that is just ending, which is as good as gone
        if (HANDLE handle = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(process))) {
            if (WaitForSingleObject(handle, 200) == WAIT_OBJECT_0)
                n = -ESRCH;
            CloseHandle(handle);
        }
    }
    return n < 0 ? static_cast<int>(-n) : 0;
}

static void (*interrupted)();
static BOOL WINAPI pressed(DWORD what)
{
    auto handler = interrupted;
    if (what != CTRL_C_EVENT || !handler)
        return FALSE;
    handler();
    return TRUE;
}
void onInterrupt(void (*handler)())
{
    bool before = interrupted;
    interrupted = handler;
    if (before != !!handler)
        SetConsoleCtrlHandler(pressed, !!handler);
}

// ---- Terminals

bool isTerminal(int fd) { return ec_term_size(fd) >= 0; }
int terminalSize(int fd, bool columns)
{
    int64_t size = ec_term_size(fd);
    return size < 0 ? 0 : static_cast<int>(columns ? size % 65536 : size / 65536);
}
void outputAsErrors() { _dup2(2, 1); }

static int rawTerminal = -1;
static int64_t rawNumber = 0;
void restoreTerminal()
{
    if (rawTerminal < 0)
        return;
    rawTerminal = -1;
    ec_term_end(rawNumber);
}
int rawInput(int fd, bool on)
{
    if (rawTerminal == fd && on)
        return 0;
    if (on || rawTerminal == fd)
        restoreTerminal();
    if (!on)
        return 0;
    ec_in_clear();
    int64_t n = ec_term_raw(fd, 0);
    if (n < 0)
        return static_cast<int>(-n);
    rawTerminal = fd;
    rawNumber = n;
    return 0;
}

// ---- Descriptors

// A waker is two of them here, and goes by the one to read from.
static std::mutex wakersLock;
static std::unordered_map<int, int> wakers;

int openPair(int pair[2])
{
    if (failed(ec_sock_pair(1)) < 0)
        return -1;
    std::string both = taken();
    pair[0] = descriptorIn(both, 0);
    pair[1] = descriptorIn(both, 4);
    return 0;
}
void closeDescriptor(int fd)
{
    int other = -1;
    {
        std::lock_guard guard(wakersLock);
        if (auto at = wakers.find(fd); at != wakers.end()) {
            other = at->second;
            wakers.erase(at);
        }
    }
    ec_fd_close(fd);
    if (other >= 0 && other != fd)
        ec_fd_close(other);
}
void neverBlock(int fd) { ec_fd_nonblock(fd, 1); }

static int64_t soFar(int64_t n)
{
    if (n >= 0)
        return n;
    errno = static_cast<int>(-n);
    return errno == EAGAIN || errno == EWOULDBLOCK ? kLater : kFailed;
}
std::string errorText(int number)
{
    ec_errstr(-static_cast<int64_t>(number));
    return taken();
}
const bool shortReadIsAll = false;
int64_t receiveSome(int socket, void* out, size_t most)
{
    int64_t n = soFar(ec_sock_recv(socket, static_cast<int64_t>(most), 0));
    if (n == kFailed && errno == ECONNABORTED)
        errno = ECONNRESET; // which other systems say when the other side wanted no more
    if (n > 0)
        ec_out_copy(static_cast<uint8_t*>(out), static_cast<uint64_t>(n), 0);
    return n;
}
int64_t sendSome(int socket, const void* data, size_t size)
{
    ec_in_set(static_cast<const uint8_t*>(data), size);
    return soFar(ec_sock_send(socket));
}
void endSending(int socket) { ec_sock_shutdown(socket, 1); }
void breakConnection(int fd) { ec_sock_setopt(fd, 15, 1); } // closing it resets it; an end that was told before would come first

bool isNamedPipe(int fd)
{
    if (ec_sock_name(fd, 0) < 0)
        return false;
    std::string at = taken();
    return !at.empty() && at[0] == 3; // as std/net numbers them
}
int familyOfSocket(int fd)
{
    if (ec_sock_name(fd, 0) < 0)
        return -1;
    std::string at = taken();
    return at.empty() ? -1 : at[0] == 4 || at[0] == 6 ? at[0] : 0;
}
int64_t adoptDatagram(int) { return -EINVAL; }

int openWaker()
{
    if (failed(ec_waker_new()) < 0)
        return -1;
    std::string both = taken();
    int fd = descriptorIn(both, 0);
    std::lock_guard guard(wakersLock);
    wakers[fd] = descriptorIn(both, 4);
    return fd;
}
void wake(int waker)
{
    std::lock_guard guard(wakersLock);
    if (auto at = wakers.find(waker); at != wakers.end())
        ec_waker_wake(at->second);
}
void clearWaker(int waker)
{
    while (ec_read_fd(waker, 4096) > 0) { } // until nothing is left, or the poller does not tell of it again
}
bool waitForWaker(int waker, double milliseconds) { return ec_fd_wait(waker, 1, static_cast<int64_t>(milliseconds)) > 0; }

int openPoller() { return failed(ec_poll_new()); }
bool watchSocket(int poller, int fd, uint64_t tag, bool writing) { return ec_poll_ctl(poller, 0, fd, 1 | (writing ? 2 : 0) | 4, static_cast<int64_t>(tag)) >= 0; }
void forgetSocket(int poller, int fd) { ec_poll_ctl(poller, 2, fd, 0, 0); }
int waitForSockets(int poller, Happened* out, int most, int milliseconds)
{
    int n = failed(ec_poll_wait(poller, most < 64 ? most : 64, milliseconds));
    if (n <= 0)
        return n;
    std::string events = taken();
    for (int i = 0; i < n; i++) {
        uint32_t flags;
        memcpy(&out[i].tag, events.data() + 16 * i, 8);
        memcpy(&flags, events.data() + 16 * i + 8, 4);
        out[i].readable = flags & 1;
        out[i].hung = flags & (4 | 8 | 16);
    }
    return n;
}

std::string readAll(const char* path);

// ---- Files: core/windows/files.ei has the calls themselves

static int numberOf(DWORD error)
{
    switch (error) {
    case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: case ERROR_INVALID_NAME: return ENOENT;
    case ERROR_DIRECTORY: return ENOTDIR;
    case ERROR_ALREADY_EXISTS: case ERROR_FILE_EXISTS: return EEXIST;
    case ERROR_ACCESS_DENIED: case ERROR_PRIVILEGE_NOT_HELD: return EACCES;
    case ERROR_INVALID_PARAMETER: return ESRCH; // OpenProcess, of a process that is not there
    default: return EINVAL;
    }
}

// The system has classes, and no numbers from -20 to 19: these are where libuv puts them.
static const struct { DWORD kind; int value; } kPriorities[] = {
    { REALTIME_PRIORITY_CLASS, -20 }, { HIGH_PRIORITY_CLASS, -14 }, { ABOVE_NORMAL_PRIORITY_CLASS, -7 },
    { NORMAL_PRIORITY_CLASS, 0 }, { BELOW_NORMAL_PRIORITY_CLASS, 10 }, { IDLE_PRIORITY_CLASS, 19 },
};
static int64_t priority(const std::string& data, std::string& answer)
{
    int process = atoi(data.c_str());
    size_t space = data.find(' ');
    bool sets = space != std::string::npos;
    HANDLE handle = process ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | (sets ? PROCESS_SET_INFORMATION : 0), FALSE, static_cast<DWORD>(process)) : GetCurrentProcess();
    if (!handle)
        return -numberOf(GetLastError());
    int64_t code = 0;
    if (sets) {
        int value = atoi(data.c_str() + space + 1);
        DWORD kind = value < -14 ? REALTIME_PRIORITY_CLASS : value < -7 ? HIGH_PRIORITY_CLASS : value < 0 ? ABOVE_NORMAL_PRIORITY_CLASS
            : value < 10 ? NORMAL_PRIORITY_CLASS : value < 19 ? BELOW_NORMAL_PRIORITY_CLASS : IDLE_PRIORITY_CLASS;
        if (!SetPriorityClass(handle, kind))
            code = -numberOf(GetLastError());
    }
    DWORD now = GetPriorityClass(handle);
    if (!code && !now)
        code = -numberOf(GetLastError());
    for (auto& one : kPriorities)
        if (one.kind == now)
            answer = std::to_string(one.value);
    if (process)
        CloseHandle(handle);
    return code;
}

// A junction: a folder that leads to another one of this machine, for which nobody needs a right of their own, as for links.
// A long path, which the system takes only when it is marked as one.
static std::wstring marked(const std::wstring& path)
{
    return path.size() >= 248 && path.size() > 2 && path[1] == L':' ? L"\\\\?\\" + path : path;
}

static DWORD makeJunction(const std::wstring& path, const std::wstring& target)
{
    wchar_t full[32768];
    DWORD size = GetFullPathNameW(target.c_str(), 32768, full, nullptr);
    if (!size || size >= 16000)
        return ERROR_INVALID_NAME;
    while (size > 3 && full[size - 1] == L'\\')
        size--;
    std::wstring shown(full, size), real = L"\\??\\" + shown;
    if (!CreateDirectoryW(path.c_str(), nullptr))
        return GetLastError();
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    // REPARSE_DATA_BUFFER, which only the headers for drivers have: both names with a zero after each.
    struct Head { DWORD tag; WORD size, unused, realAt, realSize, shownAt, shownSize; };
    auto bytes = [](const std::wstring& s) { return static_cast<WORD>(s.size() * sizeof(wchar_t)); };
    Head head { IO_REPARSE_TAG_MOUNT_POINT, static_cast<WORD>(8 + bytes(real) + 2 + bytes(shown) + 2), 0, 0, bytes(real), static_cast<WORD>(bytes(real) + 2), bytes(shown) };
    std::string all(reinterpret_cast<const char*>(&head), sizeof head);
    for (auto* name : { &real, &shown })
        all.append(reinterpret_cast<const char*>(name->c_str()), bytes(*name) + 2);
    DWORD error = 0, got = 0;
    if (handle == INVALID_HANDLE_VALUE || !DeviceIoControl(handle, FSCTL_SET_REPARSE_POINT, all.data(), static_cast<DWORD>(all.size()), nullptr, 0, &got, nullptr))
        error = GetLastError();
    if (handle != INVALID_HANDLE_VALUE)
        CloseHandle(handle);
    if (error)
        RemoveDirectoryW(path.c_str());
    return error;
}
// `kind` is d for a folder, f for a file, j for a junction, a for what the target is, and p for that too, as a junction to
// a folder when this user may not make links.
static int64_t makeLink(const std::string& at, char kind, const std::string& to)
{
    std::wstring path = marked(wide(native(at))), target = marked(wide(native(to)));
    std::wstring from = isAbsolute(to) ? target : path.substr(0, path.find_last_of(L'\\') + 1) + target;
    from = marked(from);
    if (kind == 'j') {
        DWORD error = makeJunction(path, from);
        return error ? -numberOf(error) : 0;
    }
    DWORD attributes = GetFileAttributesW(from.c_str());
    bool folder = kind == 'd' || (kind != 'f' && attributes != INVALID_FILE_ATTRIBUTES && attributes & FILE_ATTRIBUTE_DIRECTORY);
    if (CreateSymbolicLinkW(path.c_str(), target.c_str(), (folder ? SYMBOLIC_LINK_FLAG_DIRECTORY : 0) | 2 /* without the right, where the system is set to allow that */))
        return 0;
    DWORD error = GetLastError();
    if (kind == 'p' && folder && error == ERROR_PRIVILEGE_NOT_HELD)
        error = makeJunction(path, from);
    return !error ? 0 : error == ERROR_PRIVILEGE_NOT_HELD ? -EPERM : -numberOf(error);
}

const bool kFilesHere = false;
int64_t readAt(int, uint8_t*, size_t, int64_t) { return -ENOSYS; }

// What core/windows/files.ei does not have, by the numbers of host/unix/files.cpp.
int64_t fileCall(int op, std::string& path, const std::string& data, std::string& answer)
{
    switch (op) {
    case 50: // another current directory
        return SetCurrentDirectoryW(wide(path).c_str()) ? 0 : -numberOf(GetLastError());
    case 53: { // a pair of sockets
        int pair[2];
        if (openPair(pair))
            return -errno;
        answer = std::to_string(pair[0]) + " " + std::to_string(pair[1]);
        return 0;
    }
    case 54:
        return priority(data, answer);
    case 70: // a link; only here it says what it leads to
        return makeLink(path, data.empty() ? 'a' : data[0], data.substr(data.empty() ? 0 : 1));
    }
    return -ENOSYS;
}

static std::string registry(const wchar_t* key, const wchar_t* name)
{
    wchar_t value[512];
    DWORD size = sizeof value;
    return RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_SZ, nullptr, value, &size) ? "" : text({ value, size / sizeof(wchar_t) - 1 });
}

// By the names of Linux's files, and in their form.
std::string systemText(const std::string& path)
{
    static constexpr auto kVersion = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    if (path == "/proc/sys/kernel/osrelease")
        return "10.0." + registry(kVersion, L"CurrentBuildNumber");
    if (path == "/proc/sys/kernel/version")
        return registry(kVersion, L"ProductName");
    if (path == "/proc/sys/kernel/hostname") {
        wchar_t name[256];
        DWORD size = 256;
        return GetComputerNameExW(ComputerNamePhysicalDnsHostname, name, &size) ? text({ name, size }) : "";
    }
    if (path == "/proc/loadavg")
        return "0 0 0"; // as Node answers here
    if (path == "/proc/uptime")
        return std::to_string(static_cast<double>(GetTickCount64()) / 1000);
    if (path == "/proc/meminfo") {
        MEMORYSTATUSEX memory { };
        memory.dwLength = sizeof memory;
        GlobalMemoryStatusEx(&memory);
        return "MemTotal: " + std::to_string(memory.ullTotalPhys / 1024) + " kB\nMemAvailable: " + std::to_string(memory.ullAvailPhys / 1024) + " kB\n";
    }
    std::string all;
    if (path == "/proc/cpuinfo" || path == "/proc/stat") {
        static constexpr auto kProcessor = L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";
        SYSTEM_INFO system;
        GetSystemInfo(&system);
        if (path == "/proc/cpuinfo") {
            DWORD speed = 0, size = sizeof speed;
            RegGetValueW(HKEY_LOCAL_MACHINE, kProcessor, L"~MHz", RRF_RT_REG_DWORD, nullptr, &speed, &size);
            std::string one = "model name\t: " + registry(kProcessor, L"ProcessorNameString") + "\ncpu MHz\t: " + std::to_string(speed) + "\n";
            for (DWORD i = 0; i < system.dwNumberOfProcessors; i++)
                all += one;
            return all;
        }
        std::vector<SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION> times(system.dwNumberOfProcessors);
        ULONG size = 0;
        NtQuerySystemInformation(SystemProcessorPerformanceInformation, times.data(), static_cast<ULONG>(times.size() * sizeof times[0]), &size);
        for (size_t i = 0; i < size / sizeof times[0]; i++) {
            auto hundredths = [](LARGE_INTEGER t) { return std::to_string(t.QuadPart / 100000); };
            LARGE_INTEGER kernel = times[i].KernelTime; // idle time is in it
            kernel.QuadPart -= times[i].IdleTime.QuadPart;
            all += "cpu" + std::to_string(i) + " " + hundredths(times[i].UserTime) + " 0 " + hundredths(kernel) + " " + hundredths(times[i].IdleTime) + " 0 0\n";
        }
        return all;
    }
    if (path == "/proc/self/cmdline") {
        int count = 0;
        wchar_t** words = CommandLineToArgvW(GetCommandLineW(), &count);
        for (int i = 0; i < count; i++)
            all += text(words[i]) + '\0';
        LocalFree(words);
    }
    return all;
}
std::string systemAuthorities()
{
    // Eider's name for those that Windows trusts.
    return readAll("/dev/eider/roots.pem");
}

// Libraries that it needs are looked for beside it first, as Node does.
void* openLibrary(const std::string& file, int, std::string& error)
{
    std::wstring name = wide(file);
    std::replace(name.begin(), name.end(), L'/', L'\\');
    if (HMODULE library = LoadLibraryExW(name.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH))
        return library;
    wchar_t* words = nullptr;
    DWORD why = GetLastError();
    DWORD size = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, why, MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), reinterpret_cast<wchar_t*>(&words), 0, nullptr);
    if (!size)
        size = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, why, 0, reinterpret_cast<wchar_t*>(&words), 0, nullptr);
    error = text({ words ? words : L"", size });
    while (error.ends_with('\n') || error.ends_with('\r'))
        error.pop_back();
    error += error.empty() ? "error " + std::to_string(why) : "";
    error += " " + file;
    LocalFree(words);
    return nullptr;
}
// Windows resets those that a process leaves open, and the other side loses what it has not read yet.
void endConnections()
{
    for (int fd = 3, free = 0; fd < 65536 && free < 1024; fd++) { // the lowest free number is taken first
        if (familyOfSocket(fd) >= 0) {
            ec_fd_close(fd);
            free = 0;
        } else
            free++;
    }
}
void closeLibrary(void* library) { FreeLibrary(static_cast<HMODULE>(library)); }
void* findSymbol(void* library, const char* name) { return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(library), name)); }

std::string libraryVersion() { return { }; }

} // namespace bao

extern "C" {
int64_t ec_read_file(void);
void bao_widen(int32_t) { }
void bao_started(int32_t) { }
uint32_t getuid() { return 0; }
uint32_t getgid() { return 0; }

// As in host/unix/network.cpp.
void bao_tune(int32_t fd, const uint8_t* p, uint64_t n)
{
    std::string how(reinterpret_cast<const char*>(p), n);
    int values[4] = {};
    if (how.size() > 1)
        sscanf(how.c_str() + 1, "%d %d %d %d", &values[0], &values[1], &values[2], &values[3]);
    if (how[0] == 'n')
        ec_sock_setopt(fd, 3, values[0]);
    else if (how[0] == 'k')
        ec_sock_setopt(fd, 4, values[0]);
    else if (how[0] == 'r')
        bao::breakConnection(fd);
    // Nothing for "x": what is shut down for both ways tells its reader of an error, and the other side too. Closing it is enough.
}
}

namespace bao {
std::string readAll(const char* path)
{
    ec_in_set(reinterpret_cast<const uint8_t*>(path), strlen(path));
    return ec_read_file() < 0 ? "" : taken();
}
}

// ---- In place of the system's functions (scripts/windows/link.sh).

// Eider makes its pipes of connections that this program has with itself, and no rule is about those.
static bool toItself(const sockaddr* at)
{
    if (at->sa_family != AF_INET)
        return false;
    auto* to = reinterpret_cast<const sockaddr_in*>(at);
    if (to->sin_addr.s_addr != htonl(INADDR_LOOPBACK))
        return false;
    auto any = [&](auto read, auto* table) {
        DWORD size = 0;
        std::vector<char> room;
        while (read(nullptr, room.data(), &size) == ERROR_INSUFFICIENT_BUFFER)
            room.resize(size += 4096);
        if (room.empty())
            return false;
        auto* all = reinterpret_cast<decltype(table)>(room.data());
        return std::any_of(all->table, all->table + all->dwNumEntries, [&](auto& one) {
            return one.dwOwningPid == GetCurrentProcessId() && static_cast<u_short>(one.dwLocalPort) == to->sin_port;
        });
    };
    return any([](void*, void* out, DWORD* size) { return GetExtendedTcpTable(out, size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0); }, static_cast<MIB_TCPTABLE_OWNER_PID*>(nullptr))
        || any([](void*, void* out, DWORD* size) { return GetExtendedUdpTable(out, size, FALSE, AF_INET, UDP_TABLE_OWNER_PID, 0); }, static_cast<MIB_UDPTABLE_OWNER_PID*>(nullptr));
}

extern "C" {
int WSAAPI __real_connect(SOCKET, const sockaddr*, int);
int WSAAPI __wrap_connect(SOCKET socket, const sockaddr* at, int size)
{
    if (bao::mayConnect(at, toItself))
        return __real_connect(socket, at, size);
    WSASetLastError(WSAEACCES);
    return SOCKET_ERROR;
}

int WSAAPI __real_getaddrinfo(const char*, const char*, const addrinfo*, addrinfo**);
int WSAAPI __wrap_getaddrinfo(const char* name, const char* service, const addrinfo* hints, addrinfo** found)
{
    int error = __real_getaddrinfo(name, service, hints, found);
    if (!error)
        bao::nameResolved(name, *found);
    return error;
}
}
