#pragma once
#include "config.h"
#include <cstdint> // the headers of the engine need it first

#include <JavaScriptCore/ArrayBuffer.h>
#include <JavaScriptCore/JSGlobalObject.h>
#include <JavaScriptCore/JSPromise.h>
#include <JavaScriptCore/SourceCode.h>
#include <JavaScriptCore/Strong.h>
#include <atomic>
#include <deque>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <pthread.h>

namespace bao {

class GlobalObject;

// Something JavaScript asked of the event loop (core/loop.ei, which has the same list).
struct Op {
    enum Kind : int32_t {
        None = 0,
        TimerStart = 1, // id, number: when, in nanoseconds on the monotonic clock
        TimerStop = 2, // id
        TimerRef = 3, // id, number: 1 if the timer keeps the program alive
        Serve = 4, // id, number: what `listenOn` answered
        Respond = 5, // id, number: status, first: headers, second: body
        File = 6, // id, number: which operation (core/files.ei), first: path, second: data
        Immediate = 7, // id
        Fetch = 8, // id, first: head (core/fetch.ei), second: body
        Abort = 9, // id of a fetch
        Stop = 10, // id, number: server, first: "now" to leave its requests unanswered
        Crypto = 11, // id, first: head (core/crypto.ei), second: arguments
        Read = 12, // id, number: a file descriptor
        Hold = 13, // id of a Read, number: 1 if it keeps the program alive
        Pull = 15, // id, number: a Fetch whose body this asks more of
        Write = 16, // id, number: connection (core/sockets.ei), first: the kind of piece, second: the piece
        Connect = 17, // id, number: port, or -1 for a WebSocket, first: where to
        Listen = 18, // id, number: what `listenOn` answered
        Unlisten = 19, // id of a Listen
        More = 20, // id of a socket that is ready for its next piece
        Worker = 23, // id, number: what __bao_worker answered; settles when its thread has ended
        Signal = 14, // id: which signal, number: 1 to be told of it
    };
    Kind kind = None;
    int64_t id = 0;
    int64_t number = 0;
    std::string first, second;
};

// What one thread sends to another (host/workers.cpp).
struct Message {
    int64_t end = 0;                       // which end of a channel it is for
    bool close = false;                    // the other end was closed: the last one
    std::string text;
    std::vector<JSC::ArrayBufferContents> buffers;
    std::string channel;                   // of a BroadcastChannel: # and its name
};

// What the host keeps between turns, for each thread that runs JavaScript: only that thread uses
// it, but for the members at the end.
// An operation of node:fs, and what came of it (host/work.cpp).
struct Work {
    int64_t id = 0;
    int operation = 0;
    int64_t result = 0;
    std::string answer, path; // the path only of what reads a whole file
};
bool isFileNow(int64_t operation); // whether `fileNow` does it
int64_t fileNow(int operation, std::string& path, const std::string& data, std::string& answer);
void startWork(int64_t id, int operation, std::string&& path, std::string&& data);
bool nextWork(Work&);
void closeWork();

struct State {
    JSC::VM* vm = nullptr;
    GlobalObject* global = nullptr;
    std::string file;                      // the program, as the user named it
    std::vector<std::string> arguments;    // its command line
    JSC::Strong<JSC::JSPromise> entry;     // its module's promise, until that is fulfilled
    JSC::Strong<JSC::JSObject> fire;       // the prelude's function that runs a timer
    JSC::Strong<JSC::JSObject> dispatch;   // the one that answers a request
    JSC::Strong<JSC::JSObject> event;      // the one that hears of connections
    JSC::Strong<JSC::Structure> buffers;   // of a Buffer
    JSC::Strong<JSC::JSObject> describe;   // the one that writes the ES module for a CommonJS one
    JSC::Strong<JSC::JSObject> atExit;     // and the one that runs when nothing is left to do
    JSC::Strong<JSC::JSObject> runTicks;   // runs what process.nextTick was given
    bool ticks = false;                    // whether there is any
    JSC::Strong<JSC::JSObject> onError;    // the one that is told of errors nothing caught
    std::deque<Op> ops;                    // queued by JavaScript, not yet collected
    Op op;                                 // the one the loop is looking at
    std::unordered_map<int64_t, JSC::Strong<JSC::JSPromise>> promises; // by operation id
    struct Rejection {
        JSC::Strong<JSC::JSPromise> promise;
        JSC::Strong<JSC::Unknown> stores; // what AsyncLocalStorage had
    };
    std::vector<Rejection> rejected; // in this turn, with no handler yet
    std::vector<JSC::Strong<JSC::JSPromise>> handledLate; // got a handler after the program heard of them
    bool toldOfRejection = false;
    int64_t engineAt = INT64_MAX;          // when the engine's next timer is due
    JSC::Strong<JSC::JSObject> metaResolve; // makes import.meta.resolve for a module
    JSC::Strong<JSC::JSObject> hookResolve, hookLoad, hookSource; // the program's own say in how modules are loaded
    bool importsJSON = false;              // whether the import() that is being resolved asks for JSON
    WTF::String hookAnswer;                // the last key from hookResolve
    JSC::Strong<JSC::JSObject> onRefused;  // hears of what the permission model does not allow
    JSC::Strong<JSC::JSObject> onMessage;  // the one that hears from other threads
    bool failed = false;                   // an error ended the program
    int failCode = 1;                      // what to end with then
    bool exited = false;                   // process.exit was called, in a worker
    int entryCode = 1;                     // to end with when the program's module is never done
    int64_t worker = 0;                    // which thread this is; 0 is the main one
    int exitCode = 0;                      // process.exitCode
    bool loaded = false;                   // the program's first file has been read
    std::unordered_map<std::string, std::string> commonjs; // JavaScript read but not run yet, by path
    std::unordered_map<std::string, std::string> given;    // what `_compile` got for an ES module, until that is loaded
    std::string evalName = "[eval]";       // what its errors call it
    std::string evalPath, evalSource;      // for `bao -e`: a file that is not there, and its text
    std::unordered_set<std::string> mocked; // modules that a test replaced, by path
    std::string envFiles = "-";            // `.env` files to read: "" the usual ones, "-" none, else paths, each with a NUL
    std::string testFile;                  // what `bao test` runs in this process
    bool coverage = false;                 // whether what runs is counted (bao test --coverage)
    std::vector<std::pair<std::string, JSC::SourceCode>> covered; // the modules that count
    std::string result;                    // bao_result: the last answer from Eider
    pthread_t thread = pthread_self();
    std::atomic<bool> heapFull { false }; // host/memory.cpp
    int engineFd = -1;                     // wakes the event loop, once engineWoken is set
    std::atomic<bool> engineWoken { false };
    std::atomic<bool> stopping { false };  // a worker that runs no more JavaScript
    std::unordered_set<int> files;         // open in a worker, which closes them when it ends
    double engineStart = 0, loopStart = 0, loopEnd = 0; // for performance.nodeTiming, as __bao_now gives them
    double idle = 0;                       // milliseconds that the loop waited
    double rounds = 0, turns = 0;          // of the loop
    std::deque<Message> inbox;             // under the lock of host/workers.cpp
};

State& state(); // this thread's

// host/direct.cpp: whether the program has only one CPU, and the answer to a request that is served without
// a task; false if this is not one, or its task has to give it.
extern bool oneCPU;
bool respondDirectly(int64_t id, int32_t how, std::string_view headers, std::string_view body);
double monotonic(); // milliseconds

// The program that `bao build --compile` put at the end of this executable, for every thread. Its path is
// the executable's with .js, so that what it imports or reads is looked for beside the executable.
struct Program {
    std::string path, source;
};
extern Program program;
// The options that are Node's own, for JavaScript to read; for every thread.
inline std::vector<std::string> nodeOptions;
// Makes this thread's engine and runs the prelude in it; and gives its memory back.
bool createEngine();
void dropEngine();
// Lets other threads send to this one.
void registerThread();
void addWorkerFunctions(JSC::VM&, JSC::JSGlobalObject*);
void addContextFunctions(JSC::VM&, JSC::JSGlobalObject*);
void addCodecFunctions(JSC::VM&, JSC::JSGlobalObject*);
void addTlsFunctions(JSC::VM&, JSC::JSGlobalObject*);
void addStreamFunctions(JSC::VM&, JSC::JSGlobalObject*);
void addHttpFunctions(JSC::VM&, JSC::JSGlobalObject*);
// host/sourcemaps.cpp: has errors tell places by source maps, and hears of the files that may name one.
void placeErrors(JSC::VM&, JSC::JSGlobalObject*);
void noteSourceMap(const std::string& file, std::string_view js, const JSC::SourceCode&, unsigned shift = 0);
void dropSourceMaps();
// Runs the next message from another thread; false if there is none.
bool nextMessage(JSC::JSGlobalObject*);
size_t waitingMessages();
// When nothing is left to do: `exit` listeners, and an error if the program is still waiting.
void lastTurn();
GlobalObject* createGlobalObject(JSC::VM&);
// Prints a thrown or rejected value: its stack, or where it is for a syntax error, and the
// errors it was caused by or holds.
void printError(JSC::JSGlobalObject*, JSC::JSValue);
// Whether the program listens for such errors (process.on) and has been told of this one.
[[noreturn]] void abortProgram();
inline int outputError = 0; // why standard output could not be written, when that was found out between two writes
bool abortsOnError(); // --abort-on-uncaught-exception
bool programHandles(JSC::JSGlobalObject*, JSC::JSValue, JSC::JSPromise* = nullptr, bool late = false);

// Lets the engine's run loop wake the event loop. Call once, before the VM exists.
bool watchEngine(); // false if the process may open no more files
// Loads and evaluates the program's module, as the first turn.
void start(const char* file);
[[noreturn]] void finish(int code);

// host/addons.cpp: native addons
void addAddonFunctions(JSC::VM&, JSC::JSGlobalObject*);
void runAddons(); // calls back what their threads have done, each in a turn
bool addonsWait(); // whether that may still happen
void closeAddons(); // when this thread runs no more JavaScript
// host/ffi.cpp: functions of shared libraries
void addForeignFunctions(JSC::VM&, JSC::JSGlobalObject*);
void closeLibraries(); // when this thread runs no more JavaScript
// One turn of the event loop, for what is not in host/bridge.cpp.
void inTurn(const std::function<void(JSC::JSGlobalObject*)>&);

// host/memory.cpp
void limitMemory();
size_t memoryLimit(); // 0 for none
void watchMemory(JSC::VM&);
void checkMemory(JSC::VM&);
std::string wrongMemoryOption(std::string_view option); // what to say of it

// host/permission.cpp: `--permission`. Each `refused` answers the error to throw, or nothing if JavaScript may
// do that; the hook that it calls can throw, too.
enum Permission { FileRead, FileWrite, ChildProcess, WorkerThreads, Net, Addon, WASI, Inspector, OpenSSLStore, FFI };
void recordPermissions(); // for `bao permissions`, if it started this program
bool readPermissions(const std::vector<std::string>& options);
void allowReading(const std::string& path);
std::string confinePermissions(const std::string& program, const std::string& envFiles); // why it did not, if it has to
void beginPermissions();
bool restricted();
bool mayRead(const std::string& path);
bool mayLoadAddons();
JSC::JSObject* refused(JSC::JSGlobalObject*, Permission, const std::string& on);
JSC::JSObject* refusedListening(JSC::JSGlobalObject*, const std::string& host, int port);
JSC::JSObject* refusedDatagram(JSC::JSGlobalObject*, int call, const std::string& address, int port);
bool isNetRule(const std::string& text); // what follows `--allow-net=`
JSC::JSValue bytesValue(JSC::JSGlobalObject*, const std::string& bytes);
JSC::JSObject* refusedFile(JSC::JSGlobalObject*, int64_t operation, const std::string& path, const std::string& data);
JSC::JSObject* refusedOperation(JSC::JSGlobalObject*, int kind, int64_t number, const std::string& first, const std::string& second);
JSC_DECLARE_HOST_FUNCTION(permission);

// host/cipher.cpp, on bytes that are the program's own
int64_t feedStream(int id, std::span<const uint8_t> in, uint8_t* out);
bool feedsCipher(int id);
size_t hashNow(const char* name, std::span<const uint8_t> in, uint8_t (&out)[64]);

} // namespace bao
