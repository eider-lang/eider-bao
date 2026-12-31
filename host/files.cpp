// Work for core/files.ei that is not Eider's. Eider calls it on any thread; the answer is kept for that thread until it
// asks for it. The file system calls are in host/unix/files.cpp, and for Windows in core/windows/files.ei.
#include "system.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <string>

static thread_local std::string answer;

// The listening sockets on which nothing is accepted for now: another program has just got them too, and this one may be
// about to close its own. JavaScript's thread holds them, and the tasks that accept look (core/sockets.ei).
static std::mutex heldLock;
static std::set<int> held;

namespace bao {
int64_t cipherCall(const std::string& head, const std::string& body, std::string& out);
int64_t unpackCall(const std::string& codec, const uint8_t* in, size_t size, std::string& out);
int64_t codecStep(int64_t id);
}

extern "C" {

// Does `call` on `path`, with numbers (or something else) in `data`. 0 or more, or minus the system's error number.
int64_t bao_posix(int32_t call, const uint8_t* p, uint64_t pn, const uint8_t* d, uint64_t dn)
{
    answer.clear();
    std::string path(reinterpret_cast<const char*>(p), pn);
    switch (call) {
    case 55: // of js/node/zlib.js
        return bao::codecStep(strtoll(path.c_str(), nullptr, 10));
    case 62: { // path: 1 to hold, 0 to go on
        int fd = atoi(std::string(reinterpret_cast<const char*>(d), dn).c_str());
        std::lock_guard lock(heldLock);
        if (path == "1")
            held.insert(fd);
        else
            held.erase(fd);
        return 0;
    }
    case 201: // for core/fetch.ei: host/codec.cpp
        return bao::unpackCall(path, d, dn, answer);
    case 202: // for core/files.ei: the path of this executable
        answer = bao::ownPath();
        return 0;
    }
    std::string data(reinterpret_cast<const char*>(d), dn);
    if (call == 200) // for core/crypto.ei: host/cipher.cpp
        return bao::cipherCall(path, data, answer);
    return bao::fileCall(call, path, data, answer);
}

int32_t bao_held(int32_t fd)
{
    std::lock_guard lock(heldLock);
    return held.contains(fd);
}

int64_t bao_posix_size() { return static_cast<int64_t>(answer.size()); }

void bao_posix_take(uint8_t* out, uint64_t n)
{
    memcpy(out, answer.data(), std::min<size_t>(n, answer.size()));
    answer.clear();
    if (answer.capacity() > 1048576)
        answer.shrink_to_fit();
}

}
