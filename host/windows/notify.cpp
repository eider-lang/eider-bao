// Messages about files, made of what ReadDirectoryChangesW tells in the form that Linux's inotify has, which node:fs reads.
// One watch tells of a whole tree, with names from its root. For a file it is its directory that is watched.
#include "native.h"
#include "system.h"

#include <cerrno>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

extern "C" int64_t ec_sock_pair(int32_t);
extern "C" int64_t ec_out_copy(uint8_t*, uint64_t, int64_t);

namespace bao {
namespace {

constexpr uint32_t kModified = 2, kCreated = 0x100, kDeleted = 0x200, kSelfDeleted = 0x400, kIgnored = 0x8000, kDirectory = 0x40000000;

struct Watched {
    int number, out;
    std::wstring directory, file; // file: only this one in it, if it has a name
    HANDLE handle, stop, begun; // begun: what happens from now on is told
    std::thread thread;
};
// Never taken down: their threads run until the process ends.
auto& lock = *new std::mutex;
auto& watched = *new std::map<int, std::unique_ptr<Watched>>;
auto& notifiers = *new std::map<int, int>; // the end that node:fs reads, and the one that is written here
int last = 0;

std::string utf8(std::wstring_view wide)
{
    std::string out(static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr);
    return out;
}

void tell(const Watched& w, uint32_t mask, const std::string& name)
{
    struct { int number; uint32_t mask, cookie, length; } head { w.number, mask, 0, static_cast<uint32_t>(name.empty() ? 0 : name.size() + 1) };
    std::string all(reinterpret_cast<const char*>(&head), sizeof head);
    if (!name.empty())
        all.append(name).push_back('\0');
    sendSome(w.out, all.data(), all.size()); // one that does not fit is lost, as on Linux
}

void follow(Watched& w)
{
    alignas(DWORD) char buffer[65536];
    constexpr DWORD kinds = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_ATTRIBUTES | FILE_NOTIFY_CHANGE_SIZE
        | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_CREATION | FILE_NOTIFY_CHANGE_SECURITY;
    OVERLAPPED state { };
    state.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    while (ReadDirectoryChangesW(w.handle, buffer, sizeof buffer, w.file.empty(), kinds, nullptr, &state, nullptr)) {
        SetEvent(w.begun);
        HANDLE events[] = { w.stop, state.hEvent };
        DWORD size = 0;
        if (WaitForMultipleObjects(2, events, FALSE, INFINITE) == WAIT_OBJECT_0) {
            CancelIoEx(w.handle, &state);
            GetOverlappedResult(w.handle, &state, &size, TRUE);
            CloseHandle(state.hEvent);
            return;
        }
        if (!GetOverlappedResult(w.handle, &state, &size, TRUE))
            break;
        ResetEvent(state.hEvent);
        for (size_t at = 0; size;) { // none: there were too many
            auto* one = reinterpret_cast<FILE_NOTIFY_INFORMATION*>(buffer + at);
            std::wstring_view name(one->FileName, one->FileNameLength / sizeof(wchar_t));
            bool gone = one->Action == FILE_ACTION_REMOVED || one->Action == FILE_ACTION_RENAMED_OLD_NAME, changed = one->Action == FILE_ACTION_MODIFIED;
            uint32_t mask = gone ? kDeleted : changed ? kModified : kCreated;
            if (w.file.empty()) {
                DWORD attributes = GetFileAttributesW((w.directory + L"\\" + std::wstring(name)).c_str());
                bool directory = attributes != INVALID_FILE_ATTRIBUTES && attributes & FILE_ATTRIBUTE_DIRECTORY;
                tell(w, mask | (directory ? kDirectory : 0), slashed(utf8(name)));
            } else if (CompareStringOrdinal(name.data(), static_cast<int>(name.size()), w.file.data(), static_cast<int>(w.file.size()), TRUE) == CSTR_EQUAL)
                tell(w, mask, "");
            if (!one->NextEntryOffset)
                break;
            at += one->NextEntryOffset;
        }
    }
    SetEvent(w.begun);
    CloseHandle(state.hEvent);
    if (w.file.empty())
        tell(w, kSelfDeleted, "");
    tell(w, kIgnored, "");
}

} // namespace

int openNotifier()
{
    int64_t failed = ec_sock_pair(2); // datagrams, so that each message comes whole
    if (failed < 0) {
        errno = static_cast<int>(-failed);
        return -1;
    }
    int32_t ends[2];
    ec_out_copy(reinterpret_cast<uint8_t*>(ends), sizeof ends, 0);
    for (int fd : ends)
        neverBlock(fd);
    std::lock_guard guard(lock);
    if (auto old = notifiers.find(ends[0]); old != notifiers.end())
        closeDescriptor(old->second); // of a thread that has ended
    notifiers[ends[0]] = ends[1];
    return ends[0];
}

int watchFile(int notifier, const char* path)
{
    std::wstring name(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, path, -1, nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path, -1, name.data(), static_cast<int>(name.size()));
    wchar_t full[32768];
    DWORD size = GetFullPathNameW(name.c_str(), 32768, full, nullptr), attributes = size ? GetFileAttributesW(full) : INVALID_FILE_ATTRIBUTES;
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        errno = ENOENT;
        return -1;
    }
    std::wstring directory(full, size), file;
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        size_t slash = directory.find_last_of(L'\\');
        file = directory.substr(slash + 1);
        directory.resize(slash + 1);
    }
    HANDLE handle = CreateFileW(directory.c_str(), FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        errno = EACCES;
        return -1;
    }
    std::lock_guard guard(lock);
    auto w = std::make_unique<Watched>(++last, notifiers[notifier], std::move(directory), std::move(file), handle, CreateEventW(nullptr, TRUE, FALSE, nullptr), CreateEventW(nullptr, TRUE, FALSE, nullptr));
    Watched* one = w.get();
    watched[one->number] = std::move(w);
    one->thread = std::thread([one] { follow(*one); });
    WaitForSingleObject(one->begun, INFINITE);
    return one->number;
}

int unwatchFile(int, int number)
{
    std::unique_ptr<Watched> w;
    {
        std::lock_guard guard(lock);
        auto at = watched.find(number);
        if (at == watched.end())
            return 0;
        w = std::move(at->second);
        watched.erase(at);
    }
    SetEvent(w->stop);
    w->thread.join();
    CloseHandle(w->handle);
    CloseHandle(w->stop);
    CloseHandle(w->begun);
    return 0;
}

} // namespace bao
