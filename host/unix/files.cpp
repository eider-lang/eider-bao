// File system calls that Eider's library does not have, for core/files.ei.
#include "unix.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#include <dirent.h>

namespace bao {

// js/node/fs.js has the same list.
enum Call {
    Open = 20, Close, Read, Write, Stat, LStat, FStat, FTruncate, FSync, ReadLink, UTimes, Link, Chown, Access,
    Truncate, MkDir, RmDir, Unlink, FUTimes, FChmod, StatFS, FDataSync, LUTimes, MkDTemp, LChown, FChown,
    // 46 to 49, 58 and 59 are core/programs.ei
    ChDir = 50, CopyOver = 52, SocketPair, Priority, ListKinds = 56, MkSTemp,
    ReadFile = 63, CopyFolder,
    // 55 and 62 are host/files.cpp; 60 and 61 are core/lookup.ei
};

static int64_t result(int64_t n) { return n < 0 ? -errno : n; }

// dev mode nlink uid gid rdev blksize ino size blocks, then the seconds and nanoseconds of the last
// access, change of the content, change of anything, and of birth (where unknown, the one before).
// For each entry its kind, as core/files.ei numbers them, its name and a NUL; in order of the names.
static int64_t listKinds(const std::string& path, std::string& answer)
{
    DIR* directory = opendir(path.c_str());
    if (!directory)
        return -errno;
    std::vector<std::pair<std::string, char>> all;
    errno = 0;
    while (dirent* entry = readdir(directory)) {
        std::string name = entry->d_name;
        if (name == "." || name == "..")
            continue;
        int type = entry->d_type;
        struct stat s;
        if (type == DT_UNKNOWN && !fstatat(dirfd(directory), entry->d_name, &s, AT_SYMLINK_NOFOLLOW))
            type = IFTODT(s.st_mode);
        char kind = type == DT_REG ? '1' : type == DT_DIR ? '2' : type == DT_LNK ? '4' : type == DT_FIFO ? '5' : type == DT_SOCK ? '6' : type == DT_CHR ? '7' : type == DT_BLK ? '8' : '3';
        all.emplace_back(std::move(name), kind);
        errno = 0;
    }
    int error = errno;
    closedir(directory);
    if (error)
        return -error;
    std::sort(all.begin(), all.end());
    for (auto& [name, kind] : all) {
        answer += kind;
        answer += name;
        answer += '\0';
    }
    return 0;
}

static timespec seconds(double t)
{
    double whole = std::floor(t);
    return { static_cast<time_t>(whole), static_cast<long>((t - whole) * 1e9) };
}

// Copies a file, over one that is there unless `exclusive`; where the file system can, both share their
// blocks until one changes. The new one gets the mode of the other, whatever the umask is. A file that others may not read is at no time open to them.
static int copyOver(const char* from, const char* to, bool exclusive)
{
    int in = open(from, O_RDONLY | O_CLOEXEC);
    struct stat s, t;
    if (in < 0)
        return errno;
    int error = fstat(in, &s) ? errno : 0;
    int out = error ? -1 : open(to, O_WRONLY | O_CREAT | O_CLOEXEC | (exclusive ? O_EXCL : 0), s.st_mode & 0777);
    if (!error && out < 0)
        error = errno;
    if (!error && fstat(out, &t))
        error = errno;
    bool same = !error && s.st_dev == t.st_dev && s.st_ino == t.st_ino; // there is nothing to do
    if (!error && !same && fchmod(out, s.st_mode & 07777) && errno != EPERM)
        error = errno;
    if (!error && !same && ftruncate(out, 0))
        error = errno;
    if (!error && !same && bao::cloneFile(in, out)) {
        char buffer[65536];
        for (ssize_t n; !error && (n = read(in, buffer, sizeof buffer)) != 0;) {
            if (n < 0) {
                if (errno != EINTR)
                    error = errno;
                continue;
            }
            for (ssize_t done = 0; done < n && !error;) {
                ssize_t m = write(out, buffer + done, static_cast<size_t>(n - done));
                if (m >= 0)
                    done += m;
                else if (errno != EINTR)
                    error = errno;
            }
        }
    }
    close(in);
    if (out >= 0 && close(out) && !error)
        error = errno;
    return error;
}

const bool kFilesHere = true;
int64_t readAt(int fd, uint8_t* out, size_t length, int64_t at)
{
    ssize_t n;
    do n = at < 0 ? read(fd, out, length) : pread(fd, out, length, at);
    while (n < 0 && errno == EINTR);
    return result(n);
}

// The whole of a file. 1 if it is not a plain one, which may keep the reader waiting; 2 if it is larger than
// `most` (if that is not 0), and the answer is its size then.
static int64_t readFile(const char* path, int64_t most, std::string& answer)
{
    struct stat s;
    if (stat(path, &s))
        return -errno;
    if (S_ISDIR(s.st_mode)) // the system lets it be opened
        return -EISDIR;
    if (!S_ISREG(s.st_mode))
        return 1;
    if (most && s.st_size > most) {
        answer = std::to_string(s.st_size);
        return 2;
    }
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return -errno;
    // Files of /proc say that they are empty, and are read until their end.
    size_t done = 0, room = s.st_size ? static_cast<size_t>(s.st_size) + 1 : 65536;
    int error = 0;
    for (bool more = true; more;) {
        answer.resize_and_overwrite(room, [&](char* out, size_t) {
            ssize_t n;
            do n = read(fd, out + done, room - done);
            while (n < 0 && errno == EINTR);
            if (n < 0)
                error = errno;
            size_t got = n < 0 ? 0 : static_cast<size_t>(n);
            more = got && (!s.st_size || done + got != static_cast<size_t>(s.st_size));
            done += got;
            return done;
        });
        if (room - done < 4096)
            room *= 2;
    }
    close(fd);
    return -error;
}

int64_t fileCall(int call, std::string& path, const std::string& data, std::string& answer)
{
    auto described = [&](int at, const char* path, bool follow) { return describeFile(at, path, follow, answer); };
    auto number = [&](int which) {
        const char* at = data.c_str();
        char* end = nullptr;
        double value = 0;
        for (int i = 0; i <= which; i++, at = end)
            value = strtod(at, &end);
        return value;
    };
    auto whole = [&](int which) { // what a double cannot hold
        const char* at = data.c_str();
        char* end = nullptr;
        long long value = 0;
        for (int i = 0; i <= which; i++, at = end)
            value = strtoll(at, &end, 10);
        return static_cast<int64_t>(value);
    };
    int fd = static_cast<int>(call == Write ? strtol(path.c_str(), nullptr, 10) : number(0));
    switch (call) {
    case Open:
        return result(open(path.c_str(), static_cast<int>(number(0)) | O_CLOEXEC, static_cast<mode_t>(number(1))));
    case ReadFile:
        return readFile(path.c_str(), whole(0), answer);
    case CopyFolder: // data: the new folder
        return copyFolder(path.c_str(), data.c_str(), answer);
    case Close:
        return result(close(fd));
    case Read: {
        size_t length = static_cast<size_t>(std::min(number(1), 1073741824.0));
        int64_t at = whole(2);
        int64_t n = 0;
        answer.resize_and_overwrite(length, [&](char* out, size_t) -> size_t {
            n = readAt(fd, reinterpret_cast<uint8_t*>(out), length, at);
            return n < 0 ? 0 : static_cast<size_t>(n);
        });
        return std::min<int64_t>(n, 0);
    }
    case Write: {
        const char* where = strchr(path.c_str(), ' ');
        int64_t at = where ? strtoll(where, nullptr, 10) : -1;
        size_t done = 0;
        while (done < data.size()) {
            ssize_t n = at < 0 ? write(fd, data.data() + done, data.size() - done) : pwrite(fd, data.data() + done, data.size() - done, at + static_cast<int64_t>(done));
            if (n < 0 && errno == EINTR)
                continue;
            if (n < 0) // what has gone out before counts
                return done ? static_cast<int64_t>(done) : -errno;
            done += static_cast<size_t>(n);
        }
        return static_cast<int64_t>(done);
    }
    case Stat:
        return described(AT_FDCWD, path.c_str(), true);
    case LStat:
        return described(AT_FDCWD, path.c_str(), false);
    case FStat:
        return described(fd, nullptr, true);
    case FTruncate:
        return result(ftruncate(fd, whole(1)));
    case FSync:
        return result(fsync(fd));
    case FDataSync:
        return result(syncData(fd));
    case ReadLink: {
        char target[4096];
        ssize_t n = readlink(path.c_str(), target, sizeof target);
        if (n >= 0)
            answer.assign(target, static_cast<size_t>(n));
        return result(std::min<ssize_t>(n, 0));
    }
    case UTimes:
    case LUTimes: {
        timespec times[2] = { seconds(number(0)), seconds(number(1)) };
        return result(utimensat(AT_FDCWD, path.c_str(), times, call == LUTimes ? AT_SYMLINK_NOFOLLOW : 0));
    }
    case FUTimes: {
        timespec times[2] = { seconds(number(1)), seconds(number(2)) };
        return result(futimens(fd, times));
    }
    case Link:
        return result(link(path.c_str(), data.c_str()));
    case Chown:
        return result(chown(path.c_str(), static_cast<uid_t>(static_cast<int64_t>(number(0))), static_cast<gid_t>(static_cast<int64_t>(number(1)))));
    case LChown:
        return result(lchown(path.c_str(), static_cast<uid_t>(static_cast<int64_t>(number(0))), static_cast<gid_t>(static_cast<int64_t>(number(1)))));
    case FChown:
        return result(fchown(fd, static_cast<uid_t>(static_cast<int64_t>(number(1))), static_cast<gid_t>(static_cast<int64_t>(number(2)))));
    case Access:
        return result(access(path.c_str(), static_cast<int>(number(0))));
    case Truncate:
        return result(truncate(path.c_str(), whole(0)));
    case MkDir:
        return result(mkdir(path.c_str(), static_cast<mode_t>(number(0))));
    case RmDir:
        return result(rmdir(path.c_str()));
    case Unlink:
        return result(unlink(path.c_str()));
    case FChmod:
        if (!path.empty()) // lchmod, where there is one
            return result(fchmodat(AT_FDCWD, path.c_str(), static_cast<mode_t>(number(1)), AT_SYMLINK_NOFOLLOW));
        return result(fchmod(fd, static_cast<mode_t>(number(1))));
    case MkDTemp:
        path += "XXXXXX";
        if (!mkdtemp(path.data()))
            return -errno;
        answer = path;
        return 0;
    case MkSTemp: { // the descriptor and the path
        path += "XXXXXX";
        int made = mkostemp(path.data(), O_CLOEXEC);
        if (made < 0)
            return -errno;
        answer = std::to_string(made) + " " + path;
        return 0;
    }
    case ListKinds:
        return listKinds(path, answer);
    case ChDir:
        return result(chdir(path.c_str()));
    case SocketPair: { // two numbers
        int pair[2];
        if (openPair(pair))
            return -errno;
        answer = std::to_string(pair[0]) + " " + std::to_string(pair[1]);
        return 0;
    }
    case Priority: { // data: a process, and the new value if there is one; answers the value
        errno = 0;
        if (data.find(' ') != std::string::npos && setpriority(PRIO_PROCESS, static_cast<id_t>(static_cast<int>(number(0))), static_cast<int>(number(1))))
            return -errno;
        int value = getpriority(PRIO_PROCESS, static_cast<id_t>(static_cast<int>(number(0))));
        answer = std::to_string(value);
        return value == -1 && errno ? -errno : 0;
    }
    case CopyOver: // data: 1 if the new file must not be there yet, and its path
        return -copyOver(path.c_str(), data.c_str() + 1, data[0] == '1');
    case StatFS: {
        struct statfs f;
        if (statfs(path.c_str(), &f) < 0)
            return -errno;
        for (auto n : { static_cast<unsigned long>(f.f_type), static_cast<unsigned long>(f.f_bsize), static_cast<unsigned long>(blockOf(f)), static_cast<unsigned long>(f.f_blocks),
                 static_cast<unsigned long>(f.f_bfree), static_cast<unsigned long>(f.f_bavail), static_cast<unsigned long>(f.f_files), static_cast<unsigned long>(f.f_ffree) })
            answer += std::to_string(n) + " ";
        answer.pop_back();
        return 0;
    }
    }
    return -ENOSYS;
}

} // namespace bao
