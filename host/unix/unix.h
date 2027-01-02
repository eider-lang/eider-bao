// What Linux and macOS share, and what of it they do in different ways (host/linux, host/macos).
#pragma once
#include "system.h"

#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "native.h" // of host/linux or host/macos

namespace bao {

void noCore();
double residentNow(); // 0 if the system does not say
void threadUsage(rusage&);
void processUsage(rusage&); // ru_maxrss is in units of 1024 bytes
void quiet(int fd); // writing to a socket whose other side has gone is an error, and no signal

int64_t describeFile(int at, const char* path, bool follow, std::string& answer); // see js/node/fs.js
// Makes the folder `to` with copies of the files in `from`, none of which may be there already, and answers with the names
// of the folders in `from`, each ended by a NUL. Links and the like stay behind. -ENOSYS where this is no faster than core/sources.ei.
int64_t copyFolder(const char* from, const char* to, std::string& answer);
// Answers with the numbers that describe a file: as whole ones, and then as doubles.
template<size_t n> void answerNumbers(const int64_t (&numbers)[n], std::string& answer)
{
    double same[n];
    for (size_t i = 0; i < n; i++) // the first ten, as those of devices and files, have no sign
        same[i] = i < 10 ? static_cast<double>(static_cast<uint64_t>(numbers[i])) : static_cast<double>(numbers[i]);
    answer.assign(reinterpret_cast<const char*>(numbers), sizeof numbers);
    answer.append(reinterpret_cast<const char*>(same), sizeof same);
}
int syncData(int fd);
int cloneFile(int from, int to); // both share their blocks until one changes; not 0 if they cannot

} // namespace bao
