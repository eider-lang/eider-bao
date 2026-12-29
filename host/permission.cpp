// The permission model (`--permission`): which files, programs, threads and connections JavaScript may use.
// The host functions ask here before they do something, so that no way around js/ is a way around this.
#include "config.h"
#include "host.h"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <vector>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <climits>
#include <unistd.h>
#include <JavaScriptCore/Error.h>
#include <JavaScriptCore/JSCInlines.h>

using namespace JSC;

namespace bao {

std::string bytesOf(JSGlobalObject*, JSValue);

namespace {

struct Known {
    ASCIILiteral name, option;
};
// In the order of Scope.
constexpr Known kScopes[] = {
    { "FileSystemRead"_s, "--allow-fs-read"_s }, { "FileSystemWrite"_s, "--allow-fs-write"_s }, { "ChildProcess"_s, "--allow-child-process"_s },
    { "WorkerThreads"_s, "--allow-worker"_s }, { "Net"_s, "--allow-net"_s }, { "Addon"_s, "--allow-addons"_s }, { "WASI"_s, "--allow-wasi"_s },
    { "Inspector"_s, "--allow-inspector"_s }, { "OpenSSLStore"_s, "--allow-openssl-store"_s }, { "FFI"_s, "--allow-ffi"_s },
    { "FileSystem"_s, ""_s }, // both of the first, for all files
};
constexpr int kFileSystem = std::size(kScopes) - 1, kCount = kFileSystem;

// What was allowed for a path: itself, or with `open` all that starts so.
struct Rule {
    std::string path;
    bool open;
    bool operator==(const Rule&) const = default;
};

enum Mode { Off, Enforce, Audit };
Mode mode = Off; // set before there is a second thread
std::atomic<bool> begun { false };
std::mutex lock; // for what follows, which `drop` changes for all threads
bool whole[kCount];
std::vector<Rule> rules[2]; // for reading and for writing

// The absolute path without `.`, `..`, and slashes that are too many. Links stay: as in Node, one that is there
// already is followed wherever it leads.
std::string plain(std::string_view path)
{
    std::string from;
    if (!path.starts_with('/')) {
        char here[4096];
        from = getcwd(here, sizeof here) ? here : "/";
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

Rule ruleOf(const std::string& text)
{
    // What comes after a star does not count.
    if (size_t star = text.find('*'); star != text.npos) {
        std::string before = text.substr(0, star), path = plain(before);
        if ((before.empty() || before.ends_with('/')) && !path.ends_with('/'))
            path += '/';
        return { path, true };
    }
    std::string path = plain(text);
    struct stat s;
    if (!stat(path.c_str(), &s) && S_ISDIR(s.st_mode))
        return { path.ends_with('/') ? path : path + "/", true };
    return { path, false };
}

bool matches(const Rule& rule, const std::string& path)
{
    if (!rule.open)
        return path == rule.path;
    return path.starts_with(rule.path) || (rule.path.ends_with('/') && path.size() + 1 == rule.path.size() && rule.path.starts_with(path));
}

bool allowed(int scope, const std::string* path)
{
    std::lock_guard guard(lock);
    if (scope == kFileSystem)
        return whole[FileRead] && whole[FileWrite];
    if (whole[scope])
        return true;
    if (scope > FileWrite || !path || path->find('\0') != path->npos)
        return false;
    std::string at = plain(*path);
    return std::any_of(rules[scope].begin(), rules[scope].end(), [&](auto& rule) { return matches(rule, at); });
}

// What is wrong with an operation: a scope, and on what. With `all`, a rule for one path does not do.
struct Need {
    int scope;
    std::string on;
    bool all = false;
};

std::vector<Need> needsOfFile(int64_t operation, const std::string& path, const std::string& data)
{
    auto reads = [](const std::string& p) { return Need { FileRead, p }; };
    auto writes = [](const std::string& p) { return Need { FileWrite, p }; };
    // The numbers are those of core/files.ei and host/files.cpp.
    switch (operation) {
    case 1: case 4: case 5: case 6: case 11: case 14: case 15: // read, stat, lstat, list, realpath, a part
    case 24: case 25: case 29: case 33: case 40: case 56: case 50: // stat, lstat, readlink, access, statfs, list, chdir
        return { reads(path) };
    case 2: case 3: case 7: case 8: case 13: // write, append, mkdir, remove, chmod
    case 30: case 32: case 34: case 35: case 36: case 37: case 42: case 44: // utimes, chown, truncate, mkdir, rmdir, unlink, lutimes, lchown
        return { writes(path) };
    case 9: // rename
        return { reads(path), writes(path), writes(data) };
    case 10: // copy
        return { reads(path), writes(data) };
    case 51: case 52: // copy, with a digit before the new path
        return { reads(path), writes(data.substr(std::min<size_t>(1, data.size()))) };
    case 31: // link: what may be written through it must be allowed to be written
        return { reads(path), writes(path), writes(data) };
    case 12: // symlink: it could lead anywhere
        return { { kFileSystem, "", true } };
    case 28: case 38: case 39: case 41: case 45: // fsync, futimes, fchmod, fdatasync, fchown: a descriptor for reading would do
        return { { FileWrite, "", true } };
    case 43: // mkdtemp
        return { writes(path + "XXXXXX") };
    case 57: // mkstemp
        return { reads(path + "XXXXXX"), writes(path + "XXXXXX") };
    case 20: { // open
        long flags = strtol(data.c_str(), nullptr, 10);
        std::vector<Need> needs;
        if ((flags & O_ACCMODE) != O_WRONLY)
            needs.push_back(reads(path));
        if ((flags & O_ACCMODE) != O_RDONLY || flags & (O_CREAT | O_TRUNC | O_APPEND))
            needs.push_back(writes(path));
        return needs;
    }
    case 46: case 58: { // programs, as host/spawn.cpp reads them: how many streams, their kinds, four more, the file
        size_t at = 0;
        auto next = [&] {
            size_t end = std::min(path.find('\0', at), path.size());
            std::string part = path.substr(at, end - at);
            at = std::min(end + 1, path.size());
            return part;
        };
        for (int i = 0; i < (operation == 58 ? 3 : 0); i++)
            next();
        for (long left = strtol(next().c_str(), nullptr, 10) + 4; left > 0 && at < path.size(); left--)
            next();
        return { { ChildProcess, next() } };
    }
    case 60: case 61: // names of the network
        return { { Net, path } };
    }
    return { };
}

JSObject* refusal(JSGlobalObject* globalObject, const Need& need)
{
    VM& vm = globalObject->vm();
    const Known& scope = kScopes[need.scope];
    String message = need.scope == kFileSystem ? "fs.symlink API requires full fs.read and fs.write permissions."_str
        : need.all ? "This API needs --allow-fs-write=* with the permission model."_str
                              : makeString("Access to this API has been restricted. Use "_s, scope.option, " to manage permissions."_s);
    JSObject* error = createError(globalObject, message);
    error->putDirect(vm, Identifier::fromString(vm, "code"_s), jsNontrivialString(vm, "ERR_ACCESS_DENIED"_s));
    if (!need.all) {
        error->putDirect(vm, Identifier::fromString(vm, "permission"_s), jsNontrivialString(vm, scope.name));
        error->putDirect(vm, Identifier::fromString(vm, "resource"_s), jsString(vm, String::fromUTF8ReplacingInvalidSequences(byteCast<char8_t>(std::span(need.on)))));
    }
    return error;
}

// Tells node:diagnostics_channel, and answers the error if it may not be. It can throw, too.
JSObject* check(JSGlobalObject* globalObject, const Need& need)
{
    if (allowed(need.scope, need.all ? nullptr : &need.on))
        return nullptr;
    VM& vm = globalObject->vm();
    auto scope = DECLARE_THROW_SCOPE(vm);
    if (auto* tell = state().onRefused.get()) {
        MarkedArgumentBuffer arguments;
        arguments.append(jsNumber(need.scope));
        arguments.append(jsString(vm, String::fromUTF8ReplacingInvalidSequences(byteCast<char8_t>(std::span(need.on)))));
        call(globalObject, tell, arguments, "not a function"_s);
        RETURN_IF_EXCEPTION(scope, nullptr);
    }
    return mode == Audit ? nullptr : refusal(globalObject, need);
}

}

bool restricted() { return mode != Off && begun; }

JSObject* refused(JSGlobalObject* globalObject, Permission scope, const std::string& on)
{
    return restricted() ? check(globalObject, { scope, on }) : nullptr;
}

JSObject* refusedFile(JSGlobalObject* globalObject, int64_t operation, const std::string& path, const std::string& data)
{
    if (!restricted())
        return nullptr;
    auto scope = DECLARE_THROW_SCOPE(globalObject->vm());
    for (auto& need : needsOfFile(operation, path, data)) {
        JSObject* error = check(globalObject, need);
        RETURN_IF_EXCEPTION(scope, nullptr);
        if (error)
            return error;
    }
    return nullptr;
}

JSObject* refusedOperation(JSGlobalObject* globalObject, int kind, int64_t number, const std::string& first, const std::string& second)
{
    if (!restricted())
        return nullptr;
    constexpr int kAdopt = 22;
    if (kind == Op::File)
        return refusedFile(globalObject, number, first, second);
    if (kind == Op::Fetch || kind == Op::Connect) {
        // `method NUL URL` for one, and for the others the host with the port, or for a WebSocket NUL and the URL
        size_t end = std::min(first.find('\0'), first.size());
        std::string on = first.substr(0, end);
        if (kind == Op::Fetch || number < 0)
            on = first.substr(std::min(end + 1, first.size())), on.resize(std::min(on.find('\0'), on.size()));
        else if (number)
            on += ":" + std::to_string(number);
        return check(globalObject, { Net, on });
    }
    if (kind == kAdopt && number / 4 > 2) { // pipes, and what connects a program with its parent, are none of these
        int family = 0;
        socklen_t size = sizeof family;
        if (!getsockopt(static_cast<int>(number / 4), SOL_SOCKET, SO_DOMAIN, &family, &size) && (family == AF_INET || family == AF_INET6))
            return check(globalObject, { Net, "" });
    }
    return nullptr;
}

bool readPermissions(const std::vector<std::string>& options)
{
    for (std::string_view option : options) {
        if (option == "--permission" || option == "--experimental-permission")
            mode = Enforce;
        else if (option == "--permission-audit" && mode == Off)
            mode = Audit;
        for (int i = 0; i < kCount; i++) {
            std::string_view name { kScopes[i].option.characters(), kScopes[i].option.length() };
            if (option == name && i > FileWrite)
                whole[i] = true;
            else if (i <= FileWrite && option.starts_with(name) && option.substr(name.size()).starts_with('=')) {
                std::string path(option.substr(name.size() + 1));
                if (path == "*")
                    whole[i] = true;
                else if (!path.empty())
                    rules[i].push_back(ruleOf(path));
            }
        }
    }
    return mode != Off;
}

// The program itself, and what is loaded before it.
void allowReading(const std::string& path)
{
    std::lock_guard guard(lock);
    rules[FileRead].push_back({ plain(path), false });
    char real[PATH_MAX];
    if (realpath(path.c_str(), real))
        rules[FileRead].push_back({ real, false });
}

// The prelude has read what it needs, `.env` for one: what follows is the program's.
void beginPermissions() { begun = true; }

// __bao_permission(0): 0 without the model, 1 with it, 2 if it only tells
// __bao_permission(1, scope, reference): whether that is allowed
// __bao_permission(2, scope, reference): takes it back, for good
// __bao_permission(3, scope, resource): throws if it is not allowed
// __bao_permission(4, tell): `tell(scope, resource)` hears of what is not allowed
// __bao_permission(5): from now on it holds
// __bao_permission(6, path): the bytes of a file, for who may use OpenSSL's stores; undefined if there is none
JSC_DEFINE_HOST_FUNCTION(permission, (JSGlobalObject* globalObject, CallFrame* callFrame))
{
    VM& vm = globalObject->vm();
    auto throwScope = DECLARE_THROW_SCOPE(vm);
    int what = callFrame->argument(0).asInt32();
    if (!what)
        return JSValue::encode(jsNumber(static_cast<int>(mode)));
    if (what == 4) {
        state().onRefused.set(vm, asObject(callFrame->argument(1)));
        return JSValue::encode(jsUndefined());
    }
    if (what == 5) {
        beginPermissions();
        return JSValue::encode(jsUndefined());
    }
    if (what == 6) {
        std::string path = bytesOf(globalObject, callFrame->argument(1));
        RETURN_IF_EXCEPTION(throwScope, { });
        JSObject* error = refused(globalObject, OpenSSLStore, "");
        RETURN_IF_EXCEPTION(throwScope, { });
        if (error) {
            throwException(globalObject, throwScope, error);
            return { };
        }
        std::error_code failed;
        if (!std::filesystem::is_regular_file(path, failed))
            return JSValue::encode(jsUndefined());
        std::ifstream in(path, std::ios::binary);
        if (!in)
            return JSValue::encode(jsUndefined());
        RELEASE_AND_RETURN(throwScope, JSValue::encode(bytesValue(globalObject, { std::istreambuf_iterator<char>(in), { } })));
    }
    int scope = callFrame->argument(1).asInt32();
    if (scope < 0 || scope >= kCount)
        return JSValue::encode(jsBoolean(false));
    bool given = !callFrame->argument(2).isUndefined();
    std::string on = bytesOf(globalObject, callFrame->argument(2));
    RETURN_IF_EXCEPTION(throwScope, { });
    if (what == 1)
        return JSValue::encode(jsBoolean(allowed(scope, given ? &on : nullptr)));
    if (what == 2) {
        std::lock_guard guard(lock);
        if (!given)
            whole[scope] = false;
        if (scope <= FileWrite) {
            if (!given)
                rules[scope].clear();
            else
                std::erase(rules[scope], ruleOf(on));
        }
        return JSValue::encode(jsUndefined());
    }
    JSObject* error = refused(globalObject, static_cast<Permission>(scope), on);
    RETURN_IF_EXCEPTION(throwScope, { });
    if (error)
        throwException(globalObject, throwScope, error);
    return JSValue::encode(jsUndefined());
}

}
