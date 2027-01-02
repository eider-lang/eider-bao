// The permission model (`--permission`): which files, programs, threads and connections JavaScript may use.
// The host functions ask here before they do something, so that no way around js/ is a way around this.
#include "config.h"
#include "host.h"
#include "confine.h"
#include "system.h"
#include "native.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <vector>
#include <fcntl.h>
#include <cstdio>
#include <climits>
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
Confined confined; // what the kernel holds of it

// For `bao permissions` (core/learn.ei), which started this program: what it does that nothing allows, each once, as the
// permission's digit and on what, or nothing for all.
std::string recordFile;
std::set<std::string> recorded;

bool recording() { return mode == Audit && !recordFile.empty(); }

void record(char kind, const std::string& on)
{
    std::lock_guard guard(lock);
    std::string line = kind + on.substr(0, on.find('\0'));
    line.push_back('\0');
    if (recorded.insert(line).second)
        std::ofstream(recordFile, std::ios::binary | std::ios::app).write(line.data(), static_cast<std::streamsize>(line.size()));
}

// ---- The network. `--allow-net=` takes a name, `*.name`, an address, a range of addresses, `*` for all public
// addresses, each with `:port` or for all ports, and `unix:/path`.

using Address = std::array<uint8_t, 16>; // that of IPv4 as IPv6 writes it, ::ffff:1.2.3.4
constexpr int kAnyPort = -1;

struct NetRule {
    enum Kind { Name, Below, Range, Public, Unix } kind;
    std::string text, name;
    Address address { };
    int bits = 0, port = kAnyPort;
    Rule path { };
};
std::vector<NetRule> netRules;
// What the names that a rule has led to, with the rule's port: these may be private, too. By a name that only
// `*.name` or `*` allows, a program would get at the machine's own network, so of those only public ones count.
std::set<std::pair<Address, int>> resolved;
std::map<Address, std::string> namesOf; // what led to an address, while recording
std::atomic<int> refusedAddresses { 0 }; // that fetch and WebSocket have not heard of yet

std::optional<Address> addressOf(std::string text)
{
    Address out { };
    if (text.size() > 2 && text.front() == '[' && text.back() == ']')
        text = text.substr(1, text.size() - 2);
    text.resize(std::min(text.find('%'), text.size()));
    if (inet_pton(AF_INET, text.c_str(), &out[12]) == 1) {
        out[10] = out[11] = 0xff;
        return out;
    }
    if (inet_pton(AF_INET6, text.c_str(), out.data()) == 1)
        return out;
    return std::nullopt;
}

std::optional<std::pair<Address, int>> addressOf(const sockaddr* at)
{
    Address out { };
    if (at && at->sa_family == AF_INET) {
        auto* four = reinterpret_cast<const sockaddr_in*>(at);
        out[10] = out[11] = 0xff;
        memcpy(&out[12], &four->sin_addr, 4);
        return { { out, ntohs(four->sin_port) } };
    }
    if (at && at->sa_family == AF_INET6) {
        auto* six = reinterpret_cast<const sockaddr_in6*>(at);
        memcpy(out.data(), &six->sin6_addr, 16);
        return { { out, ntohs(six->sin6_port) } };
    }
    return std::nullopt;
}

bool within(const Address& address, const Address& range, int bits)
{
    int whole = bits / 8, rest = bits % 8;
    return std::equal(range.begin(), range.begin() + whole, address.begin()) && (!rest || !((address[whole] ^ range[whole]) >> (8 - rest)));
}

bool isFour(const Address& a) { return within(a, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff }, 96); }
bool isUnspecified(const Address& a) { return std::all_of(a.begin() + (isFour(a) ? 12 : 0), a.end(), [](uint8_t b) { return !b; }); }

// An address of the internet: not of this machine, a private network, one link (which clouds have their secrets
// on), or a group, nor one that is kept for something else.
bool isPublic(const Address& a)
{
    struct Four {
        uint8_t at[4];
        int bits;
    };
    static constexpr Four kNot[] = { { { 0 }, 8 }, { { 10 }, 8 }, { { 100, 64 }, 10 }, { { 127 }, 8 }, { { 169, 254 }, 16 }, { { 172, 16 }, 12 }, { { 192, 0, 0 }, 24 }, { { 192, 0, 2 }, 24 },
        { { 192, 88, 99 }, 24 }, { { 192, 168 }, 16 }, { { 198, 18 }, 15 }, { { 198, 51, 100 }, 24 }, { { 203, 0, 113 }, 24 }, { { 224 }, 3 } };
    auto four = [](const uint8_t* at) {
        Address address { };
        std::copy(at, at + 4, address.begin());
        return std::none_of(std::begin(kNot), std::end(kNot), [&](auto& no) {
            Address range { };
            std::copy(std::begin(no.at), std::end(no.at), range.begin());
            return within(address, range, no.bits);
        });
    };
    if (isFour(a))
        return four(&a[12]);
    if (within(a, { 0, 0x64, 0xff, 0x9b }, 96)) // of IPv4, by way of a translator
        return four(&a[12]);
    if (within(a, { 0x20, 0x02 }, 16)) // the same by a tunnel
        return four(&a[2]);
    return within(a, { 0x20 }, 3) && !within(a, { 0x20, 0x01 }, 23) && !within(a, { 0x20, 0x01, 0x0d, 0xb8 }, 32) && !within(a, { 0x3f, 0xff }, 20);
}

// As names are compared: small letters, and without the dot at the end.
std::string nameOf(std::string name)
{
    for (char& c : name)
        c = c >= 'A' && c <= 'Z' ? c + 32 : c;
    if (name.ends_with('.'))
        name.pop_back();
    return name;
}

bool isLocalName(const std::string& name) { return name == "localhost" || name.ends_with(".localhost"); }

struct Target {
    std::string host; // or the path of a Unix socket
    int port = kAnyPort;
};

int portOf(std::string_view text)
{
    int port = 0;
    if (text.empty() || text.size() > 5)
        return -2;
    for (char c : text) {
        if (c < '0' || c > '9')
            return -2;
        port = port * 10 + c - '0';
    }
    return port > 65535 ? -2 : port;
}

// `host`, `host:port`, `[address]:port`, an address of IPv6 as it is, or a URL. The port is -2 if it is none.
Target targetOf(std::string text)
{
    Target target;
    if (size_t scheme = text.find("://"); scheme != text.npos) {
        std::string name = text.substr(0, scheme);
        text = text.substr(scheme + 3);
        text.resize(std::min(text.find_first_of("/?#"), text.size()));
        if (size_t at = text.rfind('@'); at != text.npos)
            text = text.substr(at + 1);
        target.port = name == "https" || name == "wss" ? 443 : name == "http" || name == "ws" ? 80 : kAnyPort;
    }
    if (!isAbsolute(text) && !(text.find(':') != text.rfind(':') && text.front() != '[')) {
        size_t colon = text.rfind(':'), end = text.rfind(']');
        if (colon != text.npos && (end == text.npos || colon > end)) {
            target.port = portOf(std::string_view(text).substr(colon + 1));
            text.resize(colon);
        }
    }
    if (text.size() > 2 && text.front() == '[' && text.back() == ']')
        text = text.substr(1, text.size() - 2);
    target.host = std::move(text);
    return target;
}

std::string shown(const Target& target)
{
    if (isAbsolute(target.host))
        return "unix:" + target.host;
    std::string host = target.host.find(':') == target.host.npos ? target.host : "[" + target.host + "]";
    return target.port < 0 ? host : host + ":" + std::to_string(target.port);
}

Rule ruleOf(const std::string& text);
bool matches(const Rule&, const std::string& path);

std::optional<NetRule> netRuleOf(const std::string& text)
{
    NetRule rule { NetRule::Name, text, { } };
    if (text.starts_with("unix:") && isAbsolute(text.substr(5))) {
        rule.kind = NetRule::Unix;
        std::string path = text.substr(5), pipe = pipePath(path);
        size_t star = pipe.find('*');
        rule.path = pipe.empty() ? ruleOf(path) : Rule { pipe.substr(0, star), star != pipe.npos };
        return rule;
    }
    if (text.find("://") != text.npos)
        return std::nullopt;
    Target target = targetOf(text);
    rule.port = target.port;
    std::string host = nameOf(target.host);
    if (rule.port < kAnyPort || host.empty())
        return std::nullopt;
    if (host == "*") {
        rule.kind = NetRule::Public;
        return rule;
    }
    size_t slash = host.find('/');
    if (auto address = addressOf(host.substr(0, slash))) {
        rule.kind = NetRule::Range;
        rule.address = *address;
        rule.bits = 128;
        if (slash != host.npos) {
            bool four = host.find(':') == host.npos;
            int bits = portOf(std::string_view(host).substr(slash + 1));
            if (bits < 0 || bits > (four ? 32 : 128))
                return std::nullopt;
            rule.bits = four ? bits + 96 : bits;
        }
        return rule;
    }
    if (host.starts_with("*.")) {
        rule.kind = NetRule::Below;
        host = host.substr(1);
    }
    // Digits and dots alone are an address with a mistake, or one that is written in a way of its own.
    if (host.size() < (rule.kind == NetRule::Below ? 2 : 1) || host.find_first_not_of("0123456789.") == host.npos)
        return std::nullopt;
    for (unsigned char c : host)
        if (!(c == '-' || c == '.' || c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z')))
            return std::nullopt;
    rule.name = host;
    return rule;
}

enum How {
    Reach, // to connect, or to send
    LookUp, // only a name, for whatever port
    Listen,
};

bool fits(const NetRule& rule, int port, How how) { return rule.port == kAnyPort || rule.port == port || how == LookUp; }

// With `lock` held.
bool addressAllowed(const Address& address, int port, How how)
{
    bool open = isPublic(address);
    if (how != Listen && (resolved.contains({ address, port }) || resolved.contains({ address, kAnyPort })))
        return true;
    return std::any_of(netRules.begin(), netRules.end(), [&](auto& rule) {
        if (!fits(rule, port, how))
            return false;
        if (rule.kind == NetRule::Range)
            return within(address, rule.address, rule.bits) || (how == Listen && rule.bits == 128 && isUnspecified(address) && isUnspecified(rule.address));
        return rule.kind == NetRule::Public && open && how != Listen;
    });
}

bool netAllowed(const Target& target, How how)
{
    if (target.host.empty() && how != Listen)
        return false;
    if (isAbsolute(target.host)) {
        std::string path = target.host.find('\0') == target.host.npos ? target.host : "";
        std::string pipe = pipePath(path), same = pipe.empty() ? plainPath(path) : pipe;
        return !path.empty() && std::any_of(netRules.begin(), netRules.end(), [&](auto& rule) { return rule.kind == NetRule::Unix && matches(rule.path, same); });
    }
    if (auto address = target.host.empty() ? Address { } : addressOf(target.host))
        return addressAllowed(*address, target.port, how);
    std::string name = nameOf(target.host);
    return std::any_of(netRules.begin(), netRules.end(), [&](auto& rule) {
        if (!fits(rule, target.port, how))
            return false;
        if (rule.kind == NetRule::Name)
            return name == rule.name;
        if (how == Listen || isLocalName(name))
            return false;
        return rule.kind == NetRule::Public || (rule.kind == NetRule::Below && name.size() > rule.name.size() && name.ends_with(rule.name));
    });
}

Rule ruleOf(const std::string& text)
{
    // What comes after a star does not count.
    if (size_t star = text.find('*'); star != text.npos) {
        std::string path = plainPath(text.substr(0, star) + "x"); // so that what it ends with stays as it is
        path.pop_back();
        return { path, true };
    }
    std::string path = plainPath(text);
    std::error_code none;
    // With a slash at its end it is a folder that the program may make first.
    if (slashed(text).ends_with('/') || std::filesystem::is_directory(path, none))
        return { path.ends_with('/') ? path : path + "/", true };
    return { path, false };
}

bool matches(const Rule& rule, const std::string& path)
{
    if (!rule.open)
        return path == rule.path;
    return path.starts_with(rule.path) || (rule.path.ends_with('/') && path.size() + 1 == rule.path.size() && rule.path.starts_with(path));
}

bool allowed(int scope, const std::string* path, How how = Reach)
{
    std::lock_guard guard(lock);
    if (scope == kFileSystem)
        return whole[FileRead] && whole[FileWrite];
    if (whole[scope])
        return true;
    if (scope == Net && path)
        return netAllowed(targetOf(*path), how);
    if (scope > FileWrite || !path || path->find('\0') != path->npos)
        return false;
    std::string at = plainPath(*path);
    return std::any_of(rules[scope].begin(), rules[scope].end(), [&](auto& rule) { return matches(rule, at); });
}

// What is wrong with an operation: a scope, and on what. With `all`, a rule for one path does not do.
struct Need {
    int scope;
    std::string on;
    bool all = false;
    How how = Reach;
    bool asGiven = false; // whether the error names the path as it was given, as Node's does for some functions
    bool datagram = false; // to send from, as far as is known
};

std::vector<Need> needsOfFile(int64_t operation, const std::string& path, const std::string& data)
{
    auto reads = [](const std::string& p) { return Need { FileRead, p }; };
    auto writes = [](const std::string& p) { return Need { FileWrite, p }; };
    // The numbers are those of core/files.ei and host/files.cpp.
    switch (operation) {
    case 1: case 4: case 6: case 14: case 15: // read, stat, list, a part
    case 24: case 29: case 33: case 40: case 56: // stat, readlink, access, statfs, list
        return { reads(path) };
    case 5: case 11: case 25: // lstat, realpath
        return { { FileRead, path, false, Reach, data == "given" } };
    case 50: // chdir
        return { { FileRead, path, false, Reach, true } };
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
    case 12: case 70: // symlink, and that of Windows: it could lead anywhere
        return { { kFileSystem, "", true } };
    case 39: // fchmod, and with a path lchmod
        if (!path.empty())
            return { writes(path) };
        [[fallthrough]];
    case 28: case 38: case 41: case 45: // fsync, futimes, fchmod, fdatasync, fchown: a descriptor for reading would do
        return { { FileWrite, "", true } };
    case 43: // mkdtemp
        return { { FileWrite, path + "XXXXXX", false, Reach, true } };
    case 57: // mkstemp
        return { reads(path + "XXXXXX"), writes(path + "XXXXXX") };
    case 20: { // open
        long flags = strtol(data.c_str(), nullptr, 10);
        std::vector<Need> needs;
        if ((flags & O_ACCMODE) != O_WRONLY)
            needs.push_back(reads(path));
        int writing = O_CREAT | O_TRUNC | O_APPEND;
#ifdef O_TEMPORARY
        writing |= O_TEMPORARY; // deletes it at the end
#endif
        if ((flags & O_ACCMODE) != O_RDONLY || flags & writing)
            needs.push_back(writes(path));
        return needs;
    }
    case 46: case 58: { // programs, as core/programs.ei reads them: how many streams, their kinds, four more, the file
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
        return { { Net, path, false, LookUp } };
    case 21: case 22: case 23: case 26: case 27: // close, read, write, fstat, ftruncate: of what is open already
    case 47: case 48: case 49: case 53: case 54: case 55: case 59: case 62: case 103: // messages, descriptors, a port, a pair of sockets, priority, compression, holding, a program's end
        return { };
    }
    return { { kFileSystem, "", true } }; // one that nobody thought of here
}

// The rule that would allow a target, or nothing. Whoever listens on port 0 gets any.
std::string ruleFor(const std::string& on)
{
    Target target = targetOf(on);
    if (!target.port)
        target.port = kAnyPort;
    std::string rule = shown(target);
    return netRuleOf(rule) ? rule : "";
}

String textOf(const std::string& bytes) { return String::fromUTF8ReplacingInvalidSequences(byteCast<char8_t>(std::span(bytes))); }

// What node:os and node:dns read for functions that need no permission of their own, or that for the network.
bool tellsOfSystem(int64_t operation, const std::string& path, const std::string& data)
{
    static constexpr std::string_view kSystem[] = { "/proc/meminfo", "/proc/cpuinfo", "/proc/stat", "/proc/uptime", "/proc/loadavg", "/proc/self/status", "/proc/self/cgroup", "/proc/self/cmdline",
        "/proc/sys/kernel/osrelease", "/proc/sys/kernel/version", "/proc/sys/kernel/hostname" };
    if (operation != 1 && operation != 15 && !(operation == 20 && !(strtol(data.c_str(), nullptr, 10) & (O_ACCMODE | O_CREAT | O_TRUNC | O_APPEND))))
        return false;
    if (std::find(std::begin(kSystem), std::end(kSystem), path) != std::end(kSystem))
        return true;
    if (path.starts_with("/sys/fs/cgroup/") && path.find("..") == path.npos)
        return true;
    std::lock_guard guard(lock);
    return (path == "/etc/resolv.conf" || path == "/etc/hosts") && (whole[Net] || !netRules.empty() || recording());
}

JSObject* refusal(JSGlobalObject* globalObject, const Need& need)
{
    VM& vm = globalObject->vm();
    const Known& scope = kScopes[need.scope];
    String message = need.scope == kFileSystem ? "fs.symlink API requires full fs.read and fs.write permissions."_str
        : need.all ? "This API needs --allow-fs-write=* with the permission model."_str
        : need.scope == Net && !ruleFor(need.on).empty() ? makeString("Access to this API has been restricted. Use --allow-net to manage permissions: --allow-net="_s, textOf(ruleFor(need.on)), " allows this."_s)
                              : makeString("Access to this API has been restricted. Use "_s, scope.option, " to manage permissions."_s);
    JSObject* error = createError(globalObject, message);
    error->putDirect(vm, Identifier::fromString(vm, "code"_s), jsNontrivialString(vm, "ERR_ACCESS_DENIED"_s));
    if (!need.all) {
        error->putDirect(vm, Identifier::fromString(vm, "permission"_s), jsNontrivialString(vm, scope.name));
        error->putDirect(vm, Identifier::fromString(vm, "resource"_s), jsString(vm, textOf(need.scope <= FileWrite && !need.asGiven ? namespacedPath(need.on) : need.on)));
    }
    return error;
}

void record(const Need& need)
{
    if (need.scope == kFileSystem) {
        record('0', "");
        record('1', "");
    } else if (need.all || need.scope > FileWrite && need.scope != Net)
        record(static_cast<char>('0' + need.scope), "");
    else if (need.scope <= FileWrite) {
        std::string path = cleanPath(need.on);
        if (need.on.ends_with("XXXXXX")) // mkdtemp and mkstemp: another name each time
            path.replace(path.size() - 6, 6, "*");
        record(static_cast<char>('0' + need.scope), path);
    } else {
        Target target = targetOf(need.on);
        bool any = need.how == Listen && !target.port;
        if (auto address = addressOf(target.host); address && need.how == Reach) {
            std::lock_guard guard(lock);
            if (auto name = namesOf.find(*address); name != namesOf.end())
                target.host = name->second;
        }
        std::string rule = ruleFor(shown(target));
        record(need.how == LookUp ? 'l' : any && need.datagram ? 'b' : '4', rule);
    }
}

// Tells node:diagnostics_channel, and answers the error if it may not be. It can throw, too.
JSObject* check(JSGlobalObject* globalObject, const Need& need)
{
    if (allowed(need.scope, need.all ? nullptr : &need.on, need.how))
        return nullptr;
    if (recording())
        record(need);
    VM& vm = globalObject->vm();
    auto scope = DECLARE_THROW_SCOPE(vm);
    if (auto* tell = state().onRefused.get()) {
        MarkedArgumentBuffer arguments;
        arguments.append(jsNumber(need.scope));
        arguments.append(jsString(vm, textOf(need.on)));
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

// To listen at an address: as `listenOn` takes it, with a sign before it.
JSObject* refusedListening(JSGlobalObject* globalObject, const std::string& host, int port)
{
    if (!restricted())
        return nullptr;
    // A socket that is there already is of no address that a rule could have.
    if (host.starts_with('#'))
        return check(globalObject, { Net, "" });
    std::string at = host.starts_with('+') ? host.substr(1) : host;
    if (!isAbsolute(at) && !at.starts_with('\x01'))
        at = shown({ at.empty() ? "::" : at, port });
    return check(globalObject, { Net, at, false, Listen });
}

JSObject* refusedDatagram(JSGlobalObject* globalObject, int call, const std::string& address, int port)
{
    enum { Bind = 2, Connect = 3, SendTo = 5, Adopt = 14 };
    if (!restricted() || (call != Bind && call != Connect && call != SendTo && call != Adopt))
        return nullptr;
    // The system chooses the port of a socket that only sends, and one that is connected knows where to.
    if ((call == Bind && !port) || (call == SendTo && address.empty())) {
        std::lock_guard guard(lock);
        if (!netRules.empty())
            return nullptr;
    }
    if (call == Bind && !port)
        return check(globalObject, { Net, shown({ address.empty() ? "::" : address, 0 }), false, Listen, false, true });
    if (call == Bind)
        return refusedListening(globalObject, address, port);
    return check(globalObject, { Net, call == Adopt || address.empty() ? "" : shown({ address, port }) });
}

JSObject* refusedFile(JSGlobalObject* globalObject, int64_t operation, const std::string& path, const std::string& data)
{
    if (!restricted())
        return nullptr;
    auto scope = DECLARE_THROW_SCOPE(globalObject->vm());
    if (tellsOfSystem(operation, path, data))
        return nullptr;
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
        else if (number && !isAbsolute(on)) // node:http gives a port with a path too
            on = shown({ on, static_cast<int>(number) });
        return check(globalObject, { Net, on });
    }
    if (kind == kAdopt && number / 4 > 2) { // pipes, and what connects a program with its parent, are none of these
        int family = familyOfSocket(static_cast<int>(number / 4));
        if (family > 0)
            return check(globalObject, { Net, "" });
    }
    return nullptr;
}

void recordPermissions()
{
    if (const char* file = getenv("BAO_PERMISSION_RECORD"))
        recordFile = file;
    forgetVariable("BAO_PERMISSION_RECORD");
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
            else if (i == Net && option.starts_with("--allow-net=")) {
                if (auto rule = netRuleOf(std::string(option.substr(12))))
                    netRules.push_back(*rule);
            } else if (i <= FileWrite && option.starts_with(name) && option.substr(name.size()).starts_with('=')) {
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

bool isNetRule(const std::string& text) { return netRuleOf(text).has_value(); }

bool mayRead(const std::string& path) { return allowed(FileRead, &path); }
bool mayLoadAddons() { return !std::ranges::contains(nodeOptions, "--no-addons") && allowed(Addon, nullptr); }

// The program itself, and what is loaded before it.
void allowReading(const std::string& path)
{
    std::lock_guard guard(lock);
    rules[FileRead].push_back({ plainPath(path), false });
    std::error_code failed;
    if (auto real = std::filesystem::canonical(path, failed); !failed)
        rules[FileRead].push_back({ plainPath(real.generic_string()), false });
}

// Has the kernel hold it as well, before there is a second thread. It gets no less than what the rules allow, or the
// nearest that it can hold. `--permission-kernel=` is `auto`, `require` (or the program does not start), `off`, or for tests
// `only`: then nothing else holds.
std::string confinePermissions(const std::string& program, const std::string& envFiles)
{
    std::string how = "auto";
    Wish wish;
    auto value = [](std::string_view option, std::string_view name) { return option.starts_with(name) ? std::string(option.substr(name.size())) : ""; };
    for (auto& option : nodeOptions) {
        if (auto given = value(option, "--permission-kernel="); !given.empty())
            how = given;
        for (auto* name : { "--redirect-warnings=", "--tls-keylog=" })
            if (auto file = value(option, name); !file.empty())
                wish.writes.push_back(plainPath(file));
    }
    if (mode != Enforce || how == "off")
        return "";
    if (whole[ChildProcess])
        confined.why = "programs that are started would be held to the same, so not with --allow-child-process";
    else if (program.starts_with("node:bao:"))
        confined.why = "only for a program, not for this command";
    else {
        wish.readAll = whole[FileRead] || whole[OpenSSLStore]; // that reads any file
        wish.writeAll = whole[FileWrite];
        wish.netAll = whole[Net];
        for (int i : { FileRead, FileWrite })
            for (auto& [path, open] : rules[i]) {
                // What starts so can only be given with the folder.
                std::string at = open ? path.substr(0, path.rfind('/') + 1) : path;
                (i == FileRead ? wish.reads : wish.writes).push_back(at);
            }
        for (auto& rule : netRules) {
            if (rule.kind == NetRule::Unix)
                continue;
            wish.names = true;
            if (rule.port == kAnyPort)
                wish.netAll = true;
            else
                wish.ports.push_back(rule.port);
        }
        auto& reads = wish.runtimeReads;
        reads.push_back(ownPath());
        for (auto* name : { "NODE_EXTRA_CA_CERTS", "SSL_CERT_FILE", "SSL_CERT_DIR" })
            if (const char* path = getenv(name); path && *path)
                reads.push_back(path);
        const char* set = getenv("NODE_ENV");
        std::string kind = set && *set ? set : "development";
        for (auto& name : { std::string(".env"), std::string(".env.local"), ".env." + kind, ".env." + kind + ".local" })
            reads.push_back(name);
        for (size_t from = 0, to; (to = envFiles.find('\0', from)) != envFiles.npos; from = to + 1)
            reads.push_back(envFiles.substr(envFiles[from] == '?' ? from + 1 : from, to - from - (envFiles[from] == '?')));
        // What says how modules are found and compiled, in the folders above what is loaded.
        std::set<std::string> folders;
        std::vector<std::string> starts { plainPath("_") };
        for (auto& rule : rules[FileRead])
            starts.push_back(rule.path);
        for (auto& start : starts)
            for (std::string at = start; at.rfind('/') != at.npos && !at.empty();) {
                at.resize(at.rfind('/'));
                folders.insert(at);
            }
        for (auto& folder : folders) {
            reads.push_back(folder + "/package.json");
            reads.push_back(folder + "/node_modules/@tsconfig");
            std::error_code failed;
            if (std::error_code none; !std::filesystem::exists(folder + "/tsconfig.json", none))
                continue;
            for (auto& one : std::filesystem::directory_iterator(folder + "/", failed))
                if (std::string name = one.path().filename().string(); name.starts_with("tsconfig") && name.ends_with(".json"))
                    reads.push_back(one.path().generic_string());
        }
        confined = confine(wish);
        if (how == "only")
            mode = Off;
    }
    return how == "auto" || confined.why.empty() ? "" : confined.why;
}

// The prelude has read what it needs, `.env` for one: what follows is the program's.
void beginPermissions() { begun = true; }

// __bao_permission(0): 0 without the model, 1 with it, 2 if it only tells
// __bao_permission(1, scope, reference): whether that is allowed
// __bao_permission(2, scope, reference): takes it back, for good
// __bao_permission(3, scope, resource, as given): throws if it is not allowed
// __bao_permission(4, tell): `tell(scope, resource)` hears of what is not allowed
// __bao_permission(5): from now on it holds
// __bao_permission(7, target): the error, if a connection was refused for the address that a name led to
// __bao_permission(8, rule): whether `--allow-net=rule` still holds
// __bao_permission(9): what the kernel holds, by the names of the options with commas between; why it does not, after a colon
// __bao_permission(10): the file that a program which is started has to tell, too, if `bao permissions` runs this one
// __bao_permission(6, path): the bytes of a file, for who may use OpenSSL's stores; undefined if there is none
JSC_DEFINE_HOST_FUNCTION(permission, (JSGlobalObject* globalObject, CallFrame* callFrame))
{
    VM& vm = globalObject->vm();
    auto throwScope = DECLARE_THROW_SCOPE(vm);
    int what = callFrame->argument(0).asInt32();
    if (!what)
        return JSValue::encode(jsNumber(static_cast<int>(mode)));
    if (what == 10)
        return JSValue::encode(recording() ? jsString(vm, textOf(recordFile)) : jsUndefined());
    if (what == 4) {
        state().onRefused.set(vm, asObject(callFrame->argument(1)));
        return JSValue::encode(jsUndefined());
    }
    if (what == 9) {
        std::string text;
        for (auto& one : confined.what)
            text += (text.empty() ? "" : ",") + one;
        return JSValue::encode(jsString(vm, textOf(text + ":" + confined.why)));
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
    if (what == 7 || what == 8) {
        std::string on = bytesOf(globalObject, callFrame->argument(1));
        RETURN_IF_EXCEPTION(throwScope, { });
        if (what == 7) {
            if (refusedAddresses.load() <= 0)
                return JSValue::encode(jsUndefined());
            refusedAddresses--;
            return JSValue::encode(refusal(globalObject, { Net, on }));
        }
        std::lock_guard guard(lock);
        return JSValue::encode(jsBoolean(std::any_of(netRules.begin(), netRules.end(), [&](auto& rule) { return rule.text == on; })));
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
        if (scope == Net) {
            std::erase_if(netRules, [&](auto& rule) { return !given || rule.text == on; });
            resolved.clear();
        }
        if (scope <= FileWrite) {
            if (!given)
                rules[scope].clear();
            else
                std::erase(rules[scope], ruleOf(on));
        }
        return JSValue::encode(jsUndefined());
    }
    JSObject* error = restricted() ? check(globalObject, { scope, on, false, LookUp, callFrame->argument(3).isTrue() }) : nullptr;
    RETURN_IF_EXCEPTION(throwScope, { });
    if (error)
        throwException(globalObject, throwScope, error);
    return JSValue::encode(jsUndefined());
}

}

// ---- What the program is linked with in place of the system's functions (scripts/build.sh), so that no
// connection of Eider's code goes to an address that no rule allows, whatever name led to it.

using namespace bao;

static bool limited()
{
    if (mode != Enforce || !restricted())
        return false;
    std::lock_guard guard(lock);
    return !whole[Net];
}

bool bao::mayConnect(const sockaddr* at, bool (*besides)(const sockaddr*))
{
    if (recording() && restricted()) {
        auto to = addressOf(at);
        if (to && !allowed(Net, nullptr) && !(besides && besides(at))) {
            char text[INET6_ADDRSTRLEN] = { };
            if (isFour(to->first))
                inet_ntop(AF_INET, &to->first[12], text, sizeof text);
            else
                inet_ntop(AF_INET6, to->first.data(), text, sizeof text);
            std::string name;
            {
                std::lock_guard guard(lock);
                if (addressAllowed(to->first, to->second, Reach))
                    return true;
                if (auto known = namesOf.find(to->first); known != namesOf.end())
                    name = known->second;
            }
            std::string on = shown({ name.empty() ? text : name, to->second });
            if (!allowed(Net, &on))
                record({ Net, on });
        }
        return true;
    }
    if (!limited())
        return true;
    auto to = addressOf(at);
    if (!to)
        return true;
    {
        std::lock_guard guard(lock);
        if (addressAllowed(to->first, to->second, Reach))
            return true;
    }
    if (besides && besides(at))
        return true;
    refusedAddresses++;
    return false;
}

// Connections go to addresses, and rules name hosts: so what a name led to is remembered.
void bao::nameResolved(const char* name, const addrinfo* found)
{
    if (!name || addressOf(std::string(name)))
        return;
    std::string wanted = nameOf(name);
    if (recording()) {
        std::lock_guard guard(lock);
        for (const addrinfo* one = found; one; one = one->ai_next)
            if (auto at = addressOf(one->ai_addr))
                namesOf.try_emplace(at->first, wanted);
        return;
    }
    if (!limited())
        return;
    std::lock_guard guard(lock);
    for (auto& rule : netRules) {
        bool below = rule.kind == NetRule::Below && !isLocalName(wanted) && wanted.size() > rule.name.size() && wanted.ends_with(rule.name);
        if (!below && !(rule.kind == NetRule::Name && rule.name == wanted))
            continue;
        for (const addrinfo* one = found; one; one = one->ai_next)
            if (auto at = addressOf(one->ai_addr); at && (!below || isPublic(at->first)))
                resolved.insert({ at->first, rule.port });
    }
}
