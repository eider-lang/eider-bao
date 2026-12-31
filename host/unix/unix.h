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

void endWithParent(); // in a child, before it becomes another program
void noCore();
double residentNow(); // 0 if the system does not say
void threadUsage(rusage&);
void processUsage(rusage&); // ru_maxrss is in units of 1024 bytes
void quiet(int fd); // writing to a socket whose other side has gone is an error, and no signal

int64_t describeFile(int at, const char* path, bool follow, std::string& answer); // see js/node/fs.js
int syncData(int fd);
int cloneFile(int from, int to); // both share their blocks until one changes; not 0 if they cannot

} // namespace bao
