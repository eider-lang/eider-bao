// What Linux and macOS do in different ways. host/linux and host/macos each have all of these functions;
// the build takes one of the folders. No other file of host/ asks which system it is.
#pragma once
#include <cstdint>
#include <spawn.h>
#include <string>
#include <sys/resource.h>
#include <sys/types.h>
#include <netdb.h>

#include "native.h" // of host/linux or host/macos, which the build has on its path

namespace bao {

extern const char* const systemName; // as process.platform has it
void suitCPUs(); // once, before there are other threads

std::string ownPath(); // of this executable; empty if the system does not say
std::string signalName(int number); // without SIG; empty for a number that is no signal
void endWithParent(); // in a child, before it becomes another program
void leaveNoCore();
double residentBytes(); // 0 if the system does not say
void threadUsage(rusage&);
void processUsage(rusage&); // ru_maxrss is in units of 1024 bytes
// The text that Linux has in one of its files on the system, with those lines that bao reads.
std::string systemText(const std::string& path);
std::string systemAuthorities(); // the certificates that this system trusts, as PEM text

// Descriptors that programs which are started do not get.
int openPair(int pair[2]); // two sockets of this machine
int openPipe(int pipe[2]);
int openSocket(int family, int type, bool wait); // for a network
void quiet(int fd); // writing to a socket whose other side has gone is an error, and no signal
void breakConnection(int fd); // the other side hears of a reset, not of an end
int familyOfSocket(int fd); // -1 if it is not one

// A descriptor that can be read from when another thread has said so, until it is cleared.
int openWaker();
void wake(int waker); // also from a signal's handler
void clearWaker(int waker);

// Hears once of each time that something becomes possible for a socket.
struct Happened {
    uint64_t tag;
    bool readable, hung; // `hung`: the other side sends no more, or it is broken
};
int openPoller();
bool watchSocket(int poller, int fd, uint64_t tag, bool writing); // `writing`: hears of room to write, too
void forgetSocket(int poller, int fd);
int waitForSockets(int poller, Happened* out, int most, int milliseconds); // -1 is for ever

// A descriptor that can be read from when a process has ended, or -1.
int watchProcess(pid_t);
// For posix_spawn: what the attributes need beside the shared ones, as flags; and to have a program get the
// descriptor under its number, if that is open here.
short spawnAttributes(posix_spawnattr_t*);
void keepDescriptor(posix_spawn_file_actions_t*, int fd);

// What the two functions that replace the system's in this program ask (host/permission.cpp).
bool mayConnect(const sockaddr*);
void nameResolved(const char* name, const addrinfo* found);

// Files. Below 0 is minus the system's error number.
int64_t describeFile(int at, const char* path, bool follow, std::string& answer); // see host/files.cpp
ssize_t copyPart(int from, int to, size_t most); // without the bytes passing through here; -1 and ENOSYS if it cannot
int syncData(int fd);
int openNotifier(); // the system's messages about files, as a descriptor
int watchFile(int notifier, const char* path);
int unwatchFile(int notifier, int number);
int cloneFile(int from, int to); // both share their blocks until one changes; not 0 if they cannot

} // namespace bao

// For core/loop.ei, whose own reading works only where a waker is an eventfd.
extern "C" void bao_waker_clear(int32_t waker);
