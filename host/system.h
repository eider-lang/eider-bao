// What the systems do in different ways: host/linux, host/macos and host/windows have these functions, and host/unix those
// that Linux and macOS share. The build takes the folders of one system. No other file of host/ asks which system it is.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

struct sockaddr;
struct addrinfo;

namespace bao {

extern const char* const systemName; // as process.platform has it
void suitCPUs(); // once, before there are other threads

std::string ownPath(); // of this executable; empty if the system does not say
std::string signalName(int number); // without SIG; empty for a number that is no signal
void leaveNoCore(); // if the limit for core dumps is 0
double residentBytes(); // now, or where the system does not say that, the most so far
std::string usage(bool thread); // what the process or this thread has used: 16 numbers in the order of process.resourceUsage
int64_t nanoseconds(); // on the clock of Eider's time.mono_ns

// This process
void prepareProcess(); // first of all
std::vector<std::string> givenArguments(int count, char** texts); // from those of main, with the name of the program before them
std::string workingDirectory(); // with `/` between its parts; empty if it is gone
bool isAbsolute(std::string_view path);
// All of bao has `/` in paths. Programs see those of files as the system writes them, and give them in either way.
std::string native(std::string path);
std::string slashed(std::string path);
extern const bool kShownOtherwise; // whether `native` changes anything
// The same for what may be no path of a file, as in an error's stack.
inline std::string asSeen(std::string place) { return kShownOtherwise && place.size() > 2 && place[1] == ':' && place[2] == '/' ? native(std::move(place)) : place; }
std::string namespacedPath(const std::string& path); // as path.toNamespacedPath of Node answers it
std::string cleanPath(std::string_view path); // as plainPath, with the letters' case as given
std::string pipePath(std::string_view path); // of a named pipe, the same for all its names; empty if it is none
std::string plainPath(std::string_view path); // absolute, and the same for all names of a file but links
std::vector<std::string> variables(); // "NAME=value"
void forgetVariable(const char* name);
std::string userLine(); // as in /etc/passwd; empty for an unknown one
int64_t identity(std::string_view which); // pid, ppid, uid, euid, gid or egid; -1 for another one
std::string groups();
// setuid, seteuid, setgid, setegid, setgroups or initgroups. An id is a number or a name. Answers 0, the system's error
// number, or -1 for a first name that does not exist, -2 for a second one and so on.
int becomeUser(std::string_view what, const std::vector<std::variant<uint32_t, std::string>>& ids);
int fileMask(int mask); // the umask before; with -1 it stays
// Each part of the last two ends with a NUL. Does not return, or answers the system's error number.
int becomeProgram(const std::string& file, std::string arguments, std::string variables);
void endWithParent(); // the end of the process that started this one ends it too, where the system has that
int sendSignal(int process, int number); // 0 or the system's error number
void onInterrupt(void (*handler)()); // when Ctrl+C is pressed; nullptr for what was before

// A library that is opened stays so. nullptr, with the system's words on it, if it cannot be. `flags` are those of dlopen,
// 0 for the usual ones.
void* openLibrary(const std::string& path, int flags, std::string& error); // no path: this program itself, but on Windows
void closeLibrary(void* library);
void* findSymbol(void* library, const char* name);
std::string libraryVersion(); // of the C library on Linux, nothing elsewhere

// Terminals
bool isTerminal(int fd);
int terminalSize(int fd, bool columns); // 0 for none
// Whether it gives each key as it is pressed and shows nothing by itself. Answers 0 or the system's error number. The end
// of the program puts it back.
int rawInput(int fd, bool on);
void restoreTerminal();
void endConnections(); // before the end of the process, where the system would otherwise drop what they still have
void outputAsErrors(); // what goes to the output comes where errors do
// The text that Linux has in one of its files on the system, with those lines that bao reads.
std::string systemText(const std::string& path);
std::string systemAuthorities(); // the certificates that this system trusts, as PEM text

// Descriptors that programs which are started do not get.
int openPair(int pair[2]); // two sockets of this machine
void closeDescriptor(int fd);
void neverBlock(int fd); // and writing to a socket whose other side has gone is an error, and no signal
// What there is, and what there is room for: how many bytes, 0 at the end, or one of these. errno says why it failed.
constexpr int64_t kLater = -1, kFailed = -2;
// Whether a poller tells of a socket again after a read that got less than it asked for. If not, it is to be read until nothing is left.
extern const bool shortReadIsAll;
std::string errorText(int number); // what the system says of an error, in the words that CODES in js/base.js knows
int64_t receiveSome(int socket, void* out, size_t most);
int64_t sendSome(int socket, const void* data, size_t size);
void endSending(int socket);
bool isNamedPipe(int fd); // of Windows: it cannot end one direction alone
void breakConnection(int fd); // the other side hears of a reset, not of an end
int familyOfSocket(int fd); // 4 or 6, 0 for another one, -1 if it is no socket
int64_t adoptDatagram(int fd); // a socket from elsewhere: 4 or 6 if it is one for UDP, or minus the system's error number
// One line for each address: name, address, netmask, MAC, 1 for one that only this machine has, scope.

// A descriptor that can be read from when another thread has said so, until it is cleared.
int openWaker();
void wake(int waker); // also from a signal's handler
void clearWaker(int waker);
bool waitForWaker(int waker, double milliseconds); // false if it was not woken

// Hears once of each time that something becomes possible for a socket.
struct Happened {
    uint64_t tag;
    bool readable, hung; // `hung`: the other side sends no more, or it is broken
};
int openPoller();
bool watchSocket(int poller, int fd, uint64_t tag, bool writing); // `writing`: hears of room to write, too
void forgetSocket(int poller, int fd);
int waitForSockets(int poller, Happened* out, int most, int milliseconds); // -1 is for ever

// What the two functions that replace the system's in this program ask (host/permission.cpp).
bool mayConnect(const sockaddr*, bool (*besides)(const sockaddr*) = nullptr); // `besides`: what may be if no rule allows it
void nameResolved(const char* name, const addrinfo* found);

// Files. Below 0 is minus the system's error number.
int64_t fileCall(int call, std::string& path, const std::string& data, std::string& answer); // for core/files.ei
constexpr int kReadWhole = 15, kOpenFile = 20, kCloseFile = 21; // of them
extern const bool kFilesHere; // `fileCall` does all that node:fs asks for, and nothing of it is in Eider
int64_t readAt(int fd, uint8_t* out, size_t length, int64_t at); // `at` below 0: where the descriptor is
int openNotifier(); // the system's messages about files, as a descriptor
int watchFile(int notifier, const char* path);
int unwatchFile(int notifier, int number);

} // namespace bao

// For core/loop.ei, whose own reading works only where a waker is an eventfd.
extern "C" void bao_waker_clear(int32_t waker);
// For core/programs.ei. Room for as much between two programs as in the sockets that Node uses: some programs wait
// for others to read. And what a program that has just started is not to have from this one.
extern "C" void bao_widen(int32_t fd);
extern "C" void bao_started(int32_t pid);
