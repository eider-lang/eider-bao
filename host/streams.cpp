// The connections of node:net: plain sockets that the event loop reads and writes itself. JavaScript is told
// the same as of those that have a task (`carry` in core/sockets.ei): what comes, one piece for each time it
// asks, and the end. What it writes goes out at once if there is room.
//
// Everything here belongs to one event loop and runs on its thread.
#include "streams.h"
#include "host.h"

#include <JavaScriptCore/CallFrame.h>
#include <JavaScriptCore/JSArrayBufferView.h>
#include <JavaScriptCore/JSCInlines.h>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <memory>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

extern "C" {
void bao_event(int64_t, int32_t, const uint8_t*, uint64_t);
void bao_piece(int64_t, int32_t, const uint8_t*, uint64_t);
void bao_tune(int32_t, const uint8_t*, uint64_t);
}

namespace bao {
using namespace JSC;

namespace {

// What JavaScript is told (core/sockets.ei), and asks for (js/sockets.js).
enum Told : int32_t { kBinary = 2, kClosed = 3, kOpened = 4, kEnded = 7, kWritten = 9 };
enum Ask : int32_t { kWrite = 0, kText = 1, kLatin1 = 2, kEnd = 4, kKill = 5, kTune = 6, kMore = 20, kAdopt = 22 };

struct Stream {
    int fd;
    int64_t id;
    std::string greeting, out; // `out`: written by JavaScript, but not sent yet
    size_t sent = 0; // of `out`
    std::string last = std::string(2, '\0'); // of what `kClosed` says
    bool opened = false; // JavaScript knows
    bool asked = false; // it waits for a piece
    bool readable = true; // there may be more to read
    bool hung = false; // the other side sends no more, which is still to be read
    bool ended = false; // and has been
    bool ending = false, shut = false; // our side is to end, and has
    bool waiting = false; // JavaScript waits to hear that `out` is sent
    bool broken = false; // nothing can be sent
    bool queued = false;
    bool held = true; // it may keep the program alive
};

struct Streams {
    int epoll;
    std::unordered_map<int64_t, std::unique_ptr<Stream>> all;
    std::deque<int64_t> ready;
    int64_t gone = 0;

    ~Streams()
    {
        for (auto& [id, s] : all)
            if (s->fd >= 0)
                close(s->fd);
    }
};
thread_local std::unique_ptr<Streams> streams;

const uint8_t* bytes(const std::string& s) { return reinterpret_cast<const uint8_t*>(s.data()); }

void queue(Stream& s)
{
    if (!s.queued) {
        s.queued = true;
        streams->ready.push_back(s.id);
    }
}

Stream* find(int64_t id)
{
    if (!streams)
        return nullptr;
    auto found = streams->all.find(id);
    return found == streams->all.end() ? nullptr : found->second.get();
}

// JavaScript hears of it in turns of their own.
void drop(Stream& s)
{
    if (s.fd < 0)
        return;
    close(s.fd);
    s.fd = -1;
    s.broken = true;
    queue(s);
}

// Sends what it can, from `p`: how much that was. `broken` is set if the connection is.
size_t push(Stream& s, const char* p, size_t n)
{
    size_t sent = 0;
    while (sent < n) {
        ssize_t k = send(s.fd, p + sent, n - sent, MSG_DONTWAIT | MSG_NOSIGNAL);
        if (k > 0)
            sent += k;
        else if (k < 0 && errno == EINTR)
            continue;
        else {
            s.broken = !(k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK));
            break;
        }
    }
    return sent;
}

void shut(Stream& s)
{
    s.ending = false;
    s.shut = true;
    shutdown(s.fd, SHUT_WR);
    if (s.ended)
        drop(s);
}

// 1: done, 0: `kWritten` follows, -1: it cannot be sent.
int write(Stream& s, std::string_view data)
{
    if (s.broken || s.shut || s.ending)
        return -1;
    size_t sent = s.out.empty() ? push(s, data.data(), data.size()) : 0;
    if (s.broken)
        return -1;
    if (sent == data.size())
        return 1;
    s.out.append(data.substr(sent));
    s.waiting = true;
    return 0;
}

// JavaScript never hears of it at once, as in Node: a program may still have to say that it waits for the end.
int end(Stream& s)
{
    if (s.fd < 0 || s.shut)
        return 1;
    s.waiting = true;
    if (!s.out.empty() && !s.broken)
        s.ending = true;
    else {
        shut(s);
        queue(s);
    }
    return 0;
}

bool add(int64_t id, int fd, std::string&& greeting)
{
    if (!streams)
        return false;
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    epoll_event event { .events = EPOLLIN | EPOLLOUT | EPOLLRDHUP | EPOLLET, .data = { .u64 = kStream | (static_cast<uint64_t>(id) & (kStream - 1)) } };
    if (epoll_ctl(streams->epoll, EPOLL_CTL_ADD, fd, &event))
        return false;
    auto s = std::make_unique<Stream>();
    s->fd = fd;
    s->id = id;
    s->greeting = std::move(greeting);
    queue(*s);
    streams->all.insert_or_assign(id, std::move(s));
    return true;
}

// One thing that JavaScript is to hear, in a turn; false if there is none. The stream stays where it is
// meanwhile, whatever the program does.
bool turn(Stream& s)
{
    if (s.fd >= 0 && !s.opened) {
        s.opened = true;
        queue(s);
        std::string greeting = std::move(s.greeting);
        bao_event(s.id, kOpened, bytes(greeting), greeting.size());
        return true;
    }
    if (!s.out.empty() && !s.broken) {
        s.sent += push(s, s.out.data() + s.sent, s.out.size() - s.sent);
        if (s.sent == s.out.size()) {
            std::string().swap(s.out);
            s.sent = 0;
            if (s.ending)
                shut(s);
        }
    }
    if (s.waiting && (s.out.empty() || s.broken)) {
        s.waiting = false;
        bool failed = !s.out.empty();
        std::string().swap(s.out);
        s.sent = 0;
        if (failed && s.ending && s.fd >= 0)
            shut(s);
        queue(s);
        bao_event(s.id, kWritten, bytes(s.last), failed ? 1 : 0);
        return true;
    }
    if (s.fd < 0) {
        std::string last = std::move(s.last);
        int64_t id = s.id;
        streams->all.erase(id);
        streams->gone = id;
        bao_event(id, kClosed, bytes(last), last.size());
        return true;
    }
    if (!s.asked || !s.readable || s.ended)
        return false;
    static thread_local char piece[65536];
    ssize_t n;
    do
        n = recv(s.fd, piece, sizeof piece, MSG_DONTWAIT);
    while (n < 0 && errno == EINTR);
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        s.readable = false;
        return false;
    }
    s.asked = false;
    if (n > 0) {
        // Less than there was room for is all there was; what comes later is told of again.
        s.readable = s.hung || n == sizeof piece;
        bao_piece(s.id, kBinary, reinterpret_cast<const uint8_t*>(piece), n);
        return true;
    }
    if (n < 0) {
        s.last = std::string("\0\1", 2) + strerror(errno);
        drop(s);
        return true;
    }
    s.ended = true;
    // When JavaScript has written everything it ends our side, too, or gives the connection up.
    if (s.shut)
        drop(s);
    bao_event(s.id, kEnded, bytes(s.last), 0);
    return true;
}

// Text goes out as it is in memory where that is the same, which it nearly always is.
int writeText(Stream& s, const String& text, bool latin1)
{
    if (text.is8Bit() && (latin1 || text.containsOnlyASCII())) {
        auto span = text.span8();
        return write(s, { reinterpret_cast<const char*>(span.data()), span.size() });
    }
    if (latin1) {
        std::string bytes;
        bytes.reserve(text.length());
        for (char16_t c : text.span16())
            bytes.push_back(static_cast<char>(c));
        return write(s, bytes);
    }
    auto utf8 = text.utf8(StrictConversionReplacingUnpairedSurrogatesWithFFFD);
    return write(s, { utf8.data(), utf8.length() });
}

// __bao_stream(id, what, data): undefined if this connection is not one of these; else see `write`
JSC_DEFINE_HOST_FUNCTION(askStream, (JSGlobalObject* globalObject, CallFrame* callFrame))
{
    auto scope = DECLARE_THROW_SCOPE(globalObject->vm());
    int64_t id = callFrame->argument(0).asAnyInt();
    int32_t what = callFrame->argument(1).asInt32();
    JSValue data = callFrame->argument(2);
    if (what == kAdopt)
        return JSValue::encode(jsBoolean(add(id, data.asInt32(), { })));
    Stream* s = find(id);
    if (!s)
        return JSValue::encode(jsUndefined());
    int answer = 1;
    if (what == kMore) {
        s->asked = true;
        if (s->readable)
            queue(*s);
    } else if (what == kEnd)
        answer = end(*s);
    else if (auto* view = dynamicDowncast<JSArrayBufferView>(data); view && what == kWrite) {
        auto span = view->span();
        answer = write(*s, { reinterpret_cast<const char*>(span.data()), span.size() });
    } else if (what == kText || what == kLatin1) {
        auto text = data.toWTFString(globalObject);
        RETURN_IF_EXCEPTION(scope, { });
        answer = writeText(*s, text, what == kLatin1);
    } else if (what == kKill || what == kTune) {
        std::string how;
        if (data.isString()) {
            auto text = data.toWTFString(globalObject);
            RETURN_IF_EXCEPTION(scope, { });
            auto utf8 = text.utf8();
            how.assign(utf8.data(), utf8.length());
        }
        if (s->fd >= 0 && !how.empty() && how != "d")
            bao_tune(s->fd, bytes(how), how.size());
        // Another program may have the socket, too: this one is not to hear of it any more.
        if (s->fd >= 0 && how == "d")
            epoll_ctl(streams->epoll, EPOLL_CTL_DEL, s->fd, nullptr);
        if (what == kKill)
            drop(*s);
    } else
        return JSValue::encode(jsUndefined());
    return JSValue::encode(jsNumber(answer));
}

} // namespace

void openStreams(int epoll)
{
    streams = std::make_unique<Streams>();
    streams->epoll = epoll;
}
void closeStreams() { streams = nullptr; }
bool streamsReady() { return streams && !streams->ready.empty(); }

void streamHappened(uint64_t which, uint32_t events)
{
    Stream* s = find(static_cast<int64_t>(which << 2) >> 2);
    if (!s)
        return;
    s->hung |= !!(events & (EPOLLRDHUP | EPOLLHUP | EPOLLERR));
    s->readable |= s->hung || (events & EPOLLIN);
    if ((s->asked && s->readable) || !s->out.empty())
        queue(*s);
}

int stepStreams()
{
    while (streamsReady()) {
        auto found = streams->all.find(streams->ready.front());
        streams->ready.pop_front();
        if (found == streams->all.end())
            continue;
        found->second->queued = false;
        streams->gone = 0;
        if (turn(*found->second))
            return streams->gone ? 2 : 1;
    }
    return 0;
}

void addStreamFunctions(VM& vm, JSGlobalObject* globalObject)
{
    globalObject->putDirectNativeFunction(vm, globalObject, Identifier::fromString(vm, "__bao_stream"_s), 3, askStream,
        ImplementationVisibility::Public, NoIntrinsic, static_cast<unsigned>(PropertyAttribute::DontEnum));
}

} // namespace bao

extern "C" {

// Takes a connection, which JavaScript knows as `id`; false if that cannot be.
bool bao_stream_add(int64_t id, int32_t fd, const uint8_t* greeting, uint64_t n)
{
    return bao::add(id, fd, std::string(reinterpret_cast<const char*>(greeting), n));
}
bool bao_stream_is(int64_t id) { return bao::find(id); }
void bao_stream_kill(int64_t id)
{
    if (auto* s = bao::find(id))
        bao::drop(*s);
}
// Whether it keeps the program alive while something can happen to it; false if this is not a stream.
bool bao_stream_hold(int64_t id, bool held)
{
    auto* s = bao::find(id);
    if (s)
        s->held = held;
    return s;
}
// Whether one of them does: as in Node, none that is neither read nor written to.
bool bao_stream_alive()
{
    if (bao::streams)
        for (auto& [id, s] : bao::streams->all)
            if (s->held && (s->asked || s->waiting || s->queued))
                return true;
    return false;
}
int64_t bao_stream_gone() { return bao::streams->gone; }

}
