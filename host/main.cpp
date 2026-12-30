// `bao`: install packages, or evaluate a JavaScript module, then hand the main thread to the event loop.
#include "host.h"

#include <JavaScriptCore/BytecodeCacheError.h>
#include <JavaScriptCore/CachedBytecode.h>
#include <JavaScriptCore/Completion.h>
#include <JavaScriptCore/InitializeThreading.h>
#include <JavaScriptCore/JSCInlines.h>
#include <JavaScriptCore/Options.h>
#include <JavaScriptCore/SourceCode.h>
#include <wtf/FileHandle.h>
#include <wtf/MainThread.h>
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>
#include <fcntl.h>
#include <sched.h>
#include <unistd.h>

#include "baocore.h"
#include "prelude.h"

using namespace JSC;

// The prelude's bytecode, which scripts/build.sh makes with a first bao, so that starting does not
// parse the prelude. The engine compares it with the source and its own build, and parses if they differ.
extern "C" const uint8_t bao_bytecode[], bao_bytecode_end[];

class PreludeSource final : public StringSourceProvider {
public:
    static SourceCode make() { return SourceCode(adoptRef(*new PreludeSource), 1, 1); }
    RefPtr<CachedBytecode> cachedBytecode() const final
    {
        size_t size = static_cast<size_t>(bao_bytecode_end - bao_bytecode);
        if (!size)
            return nullptr;
        // Not a copy, so it must never be freed. Each engine has its own, as it fills in a table.
        if (!bytecode)
            bytecode = &CachedBytecode::create(adoptMallocSpan<uint8_t, VMMalloc>(std::span(const_cast<uint8_t*>(bao_bytecode), size)), { }).leakRef();
        return bytecode;
    }

    // When this thread's engine is gone.
    static void forget()
    {
        if (bytecode)
            std::exchange(bytecode, nullptr)->leafExecutables().clear(); // all but a few bytes of it
    }

private:
    static thread_local CachedBytecode* bytecode;
    PreludeSource()
        : StringSourceProvider(String::fromUTF8(kPrelude), SourceOrigin { }, SourceTaintedOrigin::Untainted, "bao:prelude"_s, TextPosition(), SourceProviderSourceType::Program)
    {
    }
};

thread_local CachedBytecode* PreludeSource::bytecode = nullptr;

static void initializeEngine()
{
    WTF::initializeMainThread();
    JSC::initialize([] {
        Options::useSharedArrayBuffer() = true;
        // As in V8: a function that returns a call stays in the stack of an error, and one that calls itself
        // for ever ends with a RangeError.
        Options::useTailCalls() = false;
        bao::limitMemory();
    });
}

static int writeBytecode(const std::string& file)
{
    initializeEngine();
    VM& vm = VM::create(HeapType::Large).leakRef();
    JSLockHolder lock(vm);
    BytecodeCacheError error;
    auto out = FileSystem::openFile(String::fromUTF8(file.c_str()), FileSystem::FileOpenMode::ReadWrite);
    bool ok = out && generateProgramBytecode(vm, PreludeSource::make(), out, error) && !error.isValid();
    if (!ok)
        fprintf(stderr, "error: cannot make the prelude's bytecode: %s\n", error.message().utf8().data());
    return !ok;
}

bool bao::createEngine()
{
    bao::State& s = bao::state();
    s.engineStart = bao::monotonic();
    VM& vm = VM::create(HeapType::Large).leakRef();
    s.vm = &vm;
    JSLockHolder lock(vm);
    bao::watchMemory(vm);
    if (s.worker)
        vm.ensureTerminationException(); // which has to be there before it is needed
    if (s.coverage) {
        vm.enableControlFlowProfiler();
        vm.enableTypeProfiler();
    }
    auto* global = reinterpret_cast<JSGlobalObject*>(s.global = bao::createGlobalObject(vm));
    gcProtect(global);

    NakedPtr<Exception> exception;
    evaluate(global, PreludeSource::make(), JSValue(), exception);
    if (exception)
        bao::printError(global, exception->value());
    return !exception;
}

void bao::dropEngine()
{
    State& s = state();
    {
        VM& vm = *s.vm;
        JSLockHolder lock(vm); // and it goes when this lock does
        for (auto* function : { &s.fire, &s.dispatch, &s.event, &s.describe, &s.atExit, &s.onError, &s.runTicks, &s.metaResolve, &s.onRefused, &s.hookResolve, &s.hookLoad, &s.onMessage })
            function->clear();
        s.buffers.clear();
        s.entry.clear();
        s.promises.clear();
        s.rejected.clear();
        s.handledLate.clear();
        s.covered.clear();
        gcUnprotect(reinterpret_cast<JSGlobalObject*>(s.global));
        s.vm = nullptr;
        vm.derefSuppressingSaferCPPChecking();
    }
    PreludeSource::forget();
}

static constexpr auto kUsage = R"(usage: bao [options] <file.ts|file.tsx|file.js> [arguments]
       bao <command> [arguments]

Commands
  run [<script|file>]     Runs a script of package.json, a command of a package, or a file
  build <file>...         Puts a program and its modules in one file; see bao build --help
  test [<name>...]        Runs the tests in *.test.ts and similar files; see bao test --help
  install                 Installs what package.json asks for; --production: without devDependencies
  ci                      Installs exactly what bao.lock has
  add [-d] <package>...   Adds packages and installs them; -d: for development only, -E: this version only
  remove <package>...     Removes packages
  update [<package>...]   Installs the newest versions that package.json allows; --latest: the newest of all
  upgrade [<version>]     Replaces this bao with its newest release, or with that version

Options
  --watch                 Starts again when a file that was loaded changes
  --env-file <file>       Reads this file of variables, not .env, .env.<NODE_ENV> and .env.local
  --env-file-if-exists <file>     The same, but the file may be missing
  --no-env-file           Reads none
  -e, --eval <code>       Runs TypeScript from the command line; - reads it from standard input
  -p, --print <code>      Prints the value of an expression, or of the last statement
  -i, --interactive       Runs what is typed, line by line; so does bao alone, in a terminal
  -c, --check             Only checks that the file can be read as JavaScript or TypeScript
  --test [<pattern>...]   Runs files of tests that use node:test, as Node does, with its --test-... options
  --bench <pattern>...    Runs files of benchmarks that use node:bench, with its --bench-... options
  -r, --require <module>  Loads this module before the program; --import does the same
  --permission            The program may read, write, start and connect to only what these allow:
                          --allow-fs-read=<path|*>, --allow-fs-write=<path|*>, --allow-net[=<host>], --allow-child-process,
                          --allow-worker. On Linux the kernel holds it to that, too, if it can; with --permission-kernel=require
                          the program does not start where it cannot. --permission-audit allows all and tells node:diagnostics_channel
  -C, --conditions <name> One more condition for the exports of packages
  --unhandled-rejections=<mode>   throw, strict, warn, none or warn-with-error-codes
  --no-warnings, --disable-warning=<code|type>, --trace-warnings, --redirect-warnings=<file>
  --no-deprecation, --trace-deprecation, --throw-deprecation, --stack-trace-limit=<n>, --expose-gc
                          As in Node. Others of its options that change nothing here are taken, too
  --max-http-header-size <bytes>  How long the head of an HTTP/1 message may be in node:http
  --insecure-http-parser  node:http takes messages that break the rules, too
  -v, --version           Prints bao's version
  -h, --help              Prints this
)";

[[noreturn]] static void misuse(const std::string& why)
{
    fprintf(stderr, "error: %s\n\n%s", why.c_str(), kUsage);
    bao::finish(9); // as Node does
}

// Options of Node's that the prelude reads (js/process.js), and those that bao has no need of: what they
// ask for is so already, or is about an engine that is not here.
static bool isNodeOption(std::string_view option)
{
    static constexpr std::string_view kKnown[] = {
        "--insecure-http-parser", "--pending-deprecation", "--preserve-symlinks", "--preserve-symlinks-main", "--no-warnings", "--warnings", "--trace-warnings", "--no-deprecation", "--trace-deprecation",
        "--throw-deprecation", "--trace-uncaught", "--expose-gc", "--expose_gc", "--enable-source-maps", "--use-system-ca", "--no-use-system-ca", "--use-bundled-ca", "--use-openssl-ca", "--node-snapshot",
        "--no-node-snapshot", "--abort-on-uncaught-exception", "--abort_on_uncaught_exception", "--verify-base-objects", "--no-addons", "--track-heap-objects", "--experimental-strip-types",
        "--no-experimental-strip-types", "--experimental-transform-types", "--experimental-vm-modules", "--experimental-worker", "--experimental-require-module",
        "--no-experimental-require-module", "--experimental-detect-module", "--experimental-eventsource", "--experimental-websocket", "--experimental-fetch",
        "--experimental-global-webcrypto", "--experimental-import-meta-resolve", "--experimental-test-coverage", "--async-context-frame",
        "--permission", "--no-permission", "--experimental-permission", "--permission-audit", "--allow-child-process", "--allow-worker", "--allow-net", "--allow-addons", "--allow-wasi", "--allow-inspector", "--allow-openssl-store", "--allow-ffi",
        "--experimental-bench", "--test-only", "--test-forbid-only", "--no-test-forbid-only", "--test-force-exit", "--test-update-snapshots", "--test-randomize",
        "--tls-min-v1.0", "--tls-min-v1.1", "--tls-min-v1.2", "--tls-min-v1.3", "--tls-max-v1.2", "--tls-max-v1.3", "--trace-tls",
        "--disallow-code-generation-from-strings", "--network-family-autoselection", "--no-network-family-autoselection",
    };
    static constexpr std::string_view kWithValue[] = {
        "--max-http-header-size=", "--permission-kernel=", "--unhandled-rejections=", "--disable-warning=", "--redirect-warnings=", "--stack-trace-limit=", "--stack_trace_limit=",
        "--stack-size=", "--stack_size=", "--gc-interval=", "--title=", "--require=", "--import=", "--conditions=", "--experimental-loader=", "--loader=", "--max-old-space-size=", "--max_old_space_size=", "--max-old-space-size-percentage=", "--max-semi-space-size=", "--input-type=", "--tls-cipher-list=", "--tls-keylog=",
        "--allow-fs-read=", "--allow-fs-write=", "--allow-net=", "--disable-proto=", "--network-family-autoselection-attempt-timeout=",
        "--bench-name-pattern=", "--bench-samples=", "--bench-warmup=", "--bench-isolation=", "--bench-reporter=", "--bench-reporter-destination=",
        "--test-name-pattern=", "--test-skip-pattern=", "--test-reporter=", "--test-reporter-destination=", "--test-concurrency=", "--test-timeout=", "--test-isolation=",
        "--experimental-test-isolation=", "--test-shard=", "--test-random-seed=", "--test-global-setup=", "--test-rerun-failures=", "--experimental-test-tag-filter=",
    };
    for (auto known : kKnown)
        if (option == known)
            return true;
    for (auto known : kWithValue)
        if (option.starts_with(known))
            return true;
    return false;
}
// Those of node:test, and some others, can have their value in the next argument.
static bool wantsValue(const std::string& option)
{
    static constexpr std::string_view kOthers[] = {
        "--input-type", "--unhandled-rejections", "--disable-warning", "--redirect-warnings", "--title", "--max-http-header-size", "--tls-cipher-list", "--tls-keylog", "--conditions", "--experimental-loader", "--loader", "--allow-fs-read", "--allow-fs-write",
    };
    if (std::find(std::begin(kOthers), std::end(kOthers), option) != std::end(kOthers))
        return true;
    return option.find('=') == option.npos && (option.starts_with("--test-") || option.starts_with("--bench-") || option.starts_with("--experimental-test-")) && isNodeOption(option + "=");
}

// NODE_OPTIONS: those of its options that bao knows, before the ones of the command. What the command has
// too, as programs that `fork` starts do, counts once.
static void readEnvironmentOptions()
{
    const char* text = getenv("NODE_OPTIONS");
    if (!text || !*text)
        return;
    std::vector<std::string> words;
    bool within = false, open = false;
    for (; *text; text++) {
        if (*text == ' ' && !within) {
            open = false;
            continue;
        }
        if (!open)
            words.emplace_back();
        open = true;
        if (*text == '"')
            within = !within;
        else if (*text == '\\' && within && text[1])
            words.back() += *++text;
        else
            words.back() += *text;
    }
    std::vector<std::string> known;
    auto& options = bao::nodeOptions;
    for (size_t i = 0; i < words.size(); i++) {
        std::string word = words[i].starts_with("--") ? "--" + words[i].substr(2) : words[i];
        std::replace(word.begin(), word.begin() + static_cast<ptrdiff_t>(std::min(word.find('='), word.size())), '_', '-');
        bool more = i + 1 < words.size();
        if ((word == "-r" || word == "--require" || word == "--import") && more) {
            std::string pair[] = { word, words[++i] };
            if (std::search(options.begin(), options.end(), pair, pair + 2) == options.end())
                known.insert(known.end(), pair, pair + 2);
            continue;
        }
        if (!isNodeOption(word) && more && isNodeOption(word + "="))
            word += "=" + words[++i];
        if (isNodeOption(word) && std::find(options.begin(), options.end(), word) == options.end())
            known.push_back(word);
    }
    options.insert(options.begin(), known.begin(), known.end());
}

// Whether a control group lets this process use the time of one CPU at most, as `docker run --cpus=1` does:
// it sees all CPUs then, but has to stop when its threads have used that up together.
static bool hasQuotaOfOne()
{
    auto text = [](const std::string& path) {
        std::string s;
        if (FILE* file = fopen(path.c_str(), "re")) {
            char piece[4096];
            while (size_t n = fread(piece, 1, sizeof piece, file)) s.append(piece, n);
            fclose(file);
        }
        return s;
    };
    std::string groups = text("/proc/self/cgroup");
    for (size_t at = 0; at < groups.size();) {
        // number:controllers:path; version 2 has the number 0 and no controllers.
        std::string line = groups.substr(at, groups.find('\n', at) - at);
        at += line.size() + 1;
        size_t first = line.find(':'), second = line.find(':', first + 1);
        if (first == line.npos || second == line.npos)
            continue;
        std::string controllers = "," + line.substr(first + 1, second - first - 1) + ",", path = line.substr(second + 1);
        bool two = controllers == ",,";
        if (!two && controllers.find(",cpu,") == controllers.npos)
            continue;
        // The limits of the groups around it hold too. In a container only the last may be there, which is its own.
        for (;;) {
            if (path == "/")
                path.clear();
            long long quota = -1, period = 0;
            if (two)
                sscanf(text("/sys/fs/cgroup" + path + "/cpu.max").c_str(), "%lld %lld", &quota, &period); // or "max"
            else {
                sscanf(text("/sys/fs/cgroup/cpu" + path + "/cpu.cfs_quota_us").c_str(), "%lld", &quota);
                sscanf(text("/sys/fs/cgroup/cpu" + path + "/cpu.cfs_period_us").c_str(), "%lld", &period);
            }
            if (quota > 0 && quota <= period)
                return true;
            if (path.empty() || path.rfind('/') == path.npos)
                break;
            path.resize(path.rfind('/'));
        }
    }
    return false;
}

// With one CPU, JavaScript and the tasks of the server take turns on it. By default a
// thread that is woken interrupts the one that woke it, so each request costs two switches;
// SCHED_BATCH leaves that one its turn, and work is handed over in batches. Eider's four workers
// would only wake each other: a worker that blocks still gets a replacement.
static void suitOneCPU()
{
    cpu_set_t cpus;
    bool one = !sched_getaffinity(0, sizeof cpus, &cpus) && CPU_COUNT(&cpus) == 1;
    bao::oneCPU = one || hasQuotaOfOne();
    if (!one) // the threads can run at the same time then, and the rest gains nothing
        return;
    sched_param none { };
    if (sched_getscheduler(0) == SCHED_OTHER)
        sched_setscheduler(0, SCHED_BATCH, &none); // the threads that follow have it too
    if (getenv("EIDER_WORKERS"))
        return;
    setenv("EIDER_WORKERS", "1", 1);
    eider_start_tasks();
    unsetenv("EIDER_WORKERS"); // it is not for the programs that this one starts
}

static bool isFile(const std::string& name);
static bool hasPermissionModel()
{
    return std::any_of(bao::nodeOptions.begin(), bao::nodeOptions.end(), [](auto& one) { return one == "--permission" || one == "--experimental-permission" || one == "--permission-audit"; });
}

// What the project allows the program, if its package.json says so. With the model on already, by an option or by the
// program that started this one, package.json does not count: it could allow more than that.
static void addProjectPermissions(const std::string& program)
{
    if (hasPermissionModel() || std::find(bao::nodeOptions.begin(), bao::nodeOptions.end(), "--no-permission") != bao::nodeOptions.end())
        return;
    if (!isFile(program))
        return;
    const std::string file = bao::state().result; // for `./main`, main.ts
    int code = eider_program_permissions(file.c_str());
    if (code == 1)
        return;
    const std::string all = bao::state().result;
    if (code) {
        fprintf(stderr, "error: %s\n", all.c_str());
        bao::finish(1);
    }
    std::vector<std::string> options;
    for (size_t from = 0, to; (to = all.find('\0', from)) != all.npos; from = to + 1)
        options.push_back(all.substr(from, to - from));
    bao::nodeOptions.insert(bao::nodeOptions.begin(), options.begin(), options.end());
}

// With the permission model, the program may be read, and what is loaded before it.
static void allowPrograms(const std::string& name)
{
    if (!eider_resolve_module(name.c_str(), "", 0))
        bao::allowReading(bao::state().result);
    char folder[PATH_MAX];
    std::string here = std::string(getcwd(folder, sizeof folder) ? folder : "") + "/_";
    for (size_t i = 0; i < bao::nodeOptions.size(); i++) {
        std::string_view option = bao::nodeOptions[i];
        std::string module;
        if ((option == "-r" || option == "--require" || option == "--import") && i + 1 < bao::nodeOptions.size())
            module = bao::nodeOptions[++i];
        else if (option.starts_with("--require=") || option.starts_with("--import="))
            module = option.substr(option.find('=') + 1);
        if (!module.empty() && !eider_resolve_module(module.c_str(), here.c_str(), !option.starts_with("--import")))
            bao::allowReading(bao::state().result);
    }
}

[[noreturn]] static void runProgram(const std::string& name, std::vector<std::string> arguments)
{
    if (bao::readPermissions(bao::nodeOptions)) {
        allowPrograms(name);
        if (std::string why = bao::confinePermissions(name, bao::state().envFiles); !why.empty()) {
            fprintf(stderr, "error: the kernel cannot hold the permissions: %s\n", why.c_str());
            bao::finish(1);
        }
    }
    initializeEngine();
    bao::state().file = name;
    bao::state().arguments = std::move(arguments);
    if (!bao::watchEngine()) {
        perror("bao: eventfd");
        bao::finish(1);
    }
    bao::registerThread();
    if (!bao::createEngine())
        bao::finish(1);
    bao::beginPermissions();
    bao::start(name.c_str());
    suitOneCPU();
    eider_run_loop(); // ends the process
    bao::finish(1);
}

bao::Program bao::program;

// What `bao build --compile` appends (core/build.ei): the program, its length in 8 bytes, the least first, and this.
static constexpr std::string_view kCompiled { "\0bao program 1\0\0", 16 };

static bool readProgram()
{
    char path[4096];
    ssize_t n = readlink("/proc/self/exe", path, sizeof path);
    int fd = open("/proc/self/exe", O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    char end[24];
    off_t size = lseek(fd, 0, SEEK_END);
    bool ok = n > 0 && size > 24 && pread(fd, end, 24, size - 24) == 24 && std::string_view(end + 8, 16) == kCompiled;
    uint64_t length = 0;
    for (int i = 8; ok && i--;)
        length = length << 8 | static_cast<uint8_t>(end[i]);
    ok = ok && length <= static_cast<uint64_t>(size - 24);
    if (ok) {
        std::string source(length, '\0');
        for (size_t at = 0; ok && at < length;) {
            ssize_t got = pread(fd, source.data() + at, length - at, size - 24 - static_cast<off_t>(length - at));
            ok = got > 0 || (got < 0 && errno == EINTR);
            at += got > 0 ? static_cast<size_t>(got) : 0;
        }
        if (ok)
            bao::program = { std::string(path, static_cast<size_t>(n)) + ".js", std::move(source) };
        else
            fputs("error: cannot read the program in this executable\n", stderr);
    }
    close(fd);
    return ok;
}

static bool isFile(const std::string& name)
{
    return !eider_resolve_module(name.c_str(), "", 0);
}

static std::string readInput()
{
    std::string all;
    char buffer[65536];
    for (size_t n; (n = fread(buffer, 1, sizeof buffer, stdin)) > 0;)
        all.append(buffer, n);
    return all;
}

int main(int argc, char** argv)
{
    // Writing to a pipe that nobody reads is an error, not the end. A handler, as programs that
    // are started would inherit that the signal is ignored.
    struct sigaction nothing { };
    nothing.sa_handler = [](int) { };
    nothing.sa_flags = SA_RESTART;
    sigaction(SIGPIPE, &nothing, nullptr);
    sigaction(SIGXFSZ, &nothing, nullptr); // a file that may not grow is an error of the write
    std::vector<std::string> arguments(argv + std::min(argc, 1), argv + argc);
    std::string called = argc ? argv[0] : "";
    // A program that was compiled gets all the arguments. With BAO_AS_BAO, which `fork` and Bao.build set,
    // its executable is bao, and the first argument says what to run.
    bool asBao = getenv("BAO_AS_BAO");
    unsetenv("BAO_AS_BAO");
    if (readProgram()) {
        // `fork` puts options before the program's path.
        auto path = std::find(arguments.begin(), arguments.end(), bao::program.path);
        bool own = !asBao || (path != arguments.end() && (path == arguments.begin() || arguments[0].starts_with('-')));
        if (asBao && own) {
            bao::nodeOptions.assign(arguments.begin(), path);
            arguments.erase(arguments.begin(), path + 1);
        }
        readEnvironmentOptions();
        if (own)
            runProgram(bao::program.path, std::move(arguments));
    }
    // Packages' commands ask for Node, and may give it options that mean nothing here.
    bool node = called == "node" || called.ends_with("/node");
    if (arguments.size() == 2 && arguments[0] == "--write-bytecode")
        bao::finish(writeBytecode(arguments[1]));
    bool watch = false, eval = false, print = false, check = false, interactive = false, tests = false, bench = false;
    bool dash = false; // the program comes from standard input because `-` says so
    std::string env = node ? "-" : ""; // which `.env` files to read
    size_t at = 0;
    std::string code;
    for (; at < arguments.size() && arguments[at].starts_with('-'); at++) {
        const std::string& option = arguments[at];
        if (option == "-v" || option == "--version") {
            puts(node ? "v24.0.0" : "0.0.11");
            bao::finish(0);
        }
        if (option == "-h" || option == "--help") {
            fputs(kUsage, stdout);
            bao::finish(0);
        }
        if (option == "-p" || option == "--print" || option == "-pe") {
            print = true;
            if (at + 1 < arguments.size() && (arguments[at + 1] == "-e" || arguments[at + 1] == "--eval" || arguments[at + 1].starts_with("--eval=")))
                continue;
        }
        if (print || option == "-e" || option == "--eval" || option.starts_with("--eval=")) {
            if (option.starts_with("--eval="))
                code = option.substr(7);
            else if (at + 1 == arguments.size() || isNodeOption(arguments[at + 1]) || arguments[at + 1] == "-p" || arguments[at + 1] == "-e" || arguments[at + 1] == "-r") {
                fprintf(stderr, "%s: %s requires an argument\n", called.c_str(), option.c_str());
                return 9;
            }
            else
                code = arguments[++at];
            if (print && code.starts_with("\\-")) // `-p "\-42"`, so that it is no option
                code.erase(0, 1);
            eval = true;
            at++;
            // More options may follow; the first that is not one of these is the program's.
            while (at < arguments.size()) {
                if (arguments[at] == "-i" || arguments[at] == "--interactive") {
                    interactive = true;
                    at++;
                } else if (isNodeOption(arguments[at]))
                    bao::nodeOptions.push_back(arguments[at++]);
                else if ((arguments[at] == "-r" || arguments[at] == "--require" || arguments[at] == "--import") && at + 1 < arguments.size()) {
                    bao::nodeOptions.push_back(arguments[at++]);
                    bao::nodeOptions.push_back(arguments[at++]);
                } else
                    break;
            }
            if (at < arguments.size() && arguments[at] == "--")
                at++;
            break;
        }
        if (option == "-") {
            code = readInput();
            eval = dash = true;
            at++;
            break;
        }
        if (option == "--") {
            at++;
            break;
        }
        // `node --run name -- arguments`: `bao run`, but quiet and without the scripts before and after it.
        if (option == "--run" || option.starts_with("--run=")) {
            // Without a name it lists them.
            std::string name = option != "--run" ? option.substr(6) : at + 1 < arguments.size() && !arguments[at + 1].starts_with('-') ? arguments[++at] : "";
            auto rest = std::find(arguments.begin() + static_cast<ptrdiff_t>(at), arguments.end(), "--");
            bao::runAsNode(name, { rest == arguments.end() ? rest : rest + 1, arguments.end() });
        }
        if (option == "--watch-kill-signal" || option.starts_with("--watch-kill-signal=")) {
            if (option == "--watch-kill-signal" && at + 1 == arguments.size())
                misuse(option + " needs a signal");
            std::string name = option == "--watch-kill-signal" ? arguments[++at] : option.substr(20);
            if (!bao::setWatchSignal(name)) {
                fprintf(stderr, "TypeError [ERR_UNKNOWN_SIGNAL]: Unknown signal: %s\n", name.c_str());
                return 1;
            }
            continue;
        }
        if (bench && option.starts_with("--watch"))
            watch = true;
        else if (option == "--bench") {
            bench = true;
            bao::nodeOptions.push_back(option);
        } else if (option == "--watch")
            watch = true;
        else if (option == "--test") {
            tests = true;
            bao::nodeOptions.push_back(option);
        } else if (option == "-C" || wantsValue(option)) {
            if (at + 1 == arguments.size())
                misuse(option + " needs a value");
            bao::nodeOptions.push_back((option == "-C" ? "--conditions" : option) + "=" + arguments[++at]);
        } else if (option == "-i" || option == "--interactive")
            interactive = true;
        else if (option == "--no-env-file")
            env = "-";
        else if (option == "--env-file" || option.starts_with("--env-file=")) {
            if (option == "--env-file" && at + 1 == arguments.size())
                misuse(option + " needs a file");
            if (env == "-")
                env.clear();
            env.append(option == "--env-file" ? arguments[++at] : option.substr(11)).push_back('\0');
        }
        else if (option == "--env-file-if-exists" || option.starts_with("--env-file-if-exists=")) {
            if (option == "--env-file-if-exists" && at + 1 == arguments.size())
                misuse(option + " needs a file");
            if (env == "-")
                env.clear();
            env.append("?" + (option == "--env-file-if-exists" ? arguments[++at] : option.substr(21))).push_back('\0');
        }
        else if (option == "-c" || option == "--check")
            check = true;
        else if (isNodeOption(option))
            bao::nodeOptions.push_back(option);
        else if (option == "--max-http-header-size" || option == "--unhandled-rejections" || option == "--disable-warning" || option == "--redirect-warnings" || option == "--title" || option == "--tls-cipher-list" || option == "--tls-keylog") {
            if (at + 1 == arguments.size())
                misuse(option + " needs a value");
            bao::nodeOptions.push_back(option + "=" + arguments[++at]);
        } else if (option == "-r" || option == "--require" || option == "--import") {
            if (at + 1 == arguments.size())
                misuse(option + " needs a module");
            bao::nodeOptions.push_back(option);
            bao::nodeOptions.push_back(arguments[++at]);
        } else if (asBao) // of Node's or its engine's, for a program that runs itself
            bao::nodeOptions.push_back(option);
        else if (!node)
            misuse("unknown option " + option);
    }
    readEnvironmentOptions();
    if (!node && !eval && !check && !tests && !bench) {
        size_t program = at + (at < arguments.size() && arguments[at] == "run");
        while (program < arguments.size() && arguments[program] == "--watch")
            program++;
        if (program < arguments.size())
            addProjectPermissions(arguments[program]);
    }
    for (auto& option : bao::nodeOptions) {
        if (option.starts_with("--disable-proto=") && option != "--disable-proto=delete" && option != "--disable-proto=throw") {
            fprintf(stderr, "%s: invalid mode passed to --disable-proto\n", called.c_str());
            return 12;
        }
        if (option.starts_with("--max_old_space_size="))
            option.replace(0, 21, "--max-old-space-size=");
        if (std::string wrong = bao::wrongMemoryOption(option); !wrong.empty()) {
            fprintf(stderr, "%s: %s\n", called.c_str(), wrong.c_str());
            return 9;
        }
        if (option.starts_with("--permission-kernel=")) {
            static constexpr std::string_view kHow[] = { "auto", "require", "off", "only" };
            if (std::find(std::begin(kHow), std::end(kHow), std::string_view(option).substr(20)) == std::end(kHow)) {
                fprintf(stderr, "%s: --permission-kernel is auto, require or off\n", called.c_str());
                return 9;
            }
        }
        if (option.starts_with("--allow-net=") && !bao::isNetRule(option.substr(12))) {
            fprintf(stderr, "%s: %s: not a host, address or range, with or without a port; give the option once for each\n", called.c_str(), option.c_str());
            return 9;
        }
        if ((option.starts_with("--allow-fs-") || option.starts_with("--allow-net=")) && !hasPermissionModel()) {
            fprintf(stderr, "%s: --permission is required\n", called.c_str());
            return 1;
        }
    }
    for (auto& option : bao::nodeOptions)
        if (option == "--experimental-test-tag-filter=") {
            fprintf(stderr, "%s: %s requires an argument\n", called.c_str(), option.c_str());
            return 9;
        }
    if (bench) {
        for (auto [is, name] : std::initializer_list<std::pair<bool, const char*>> { { eval, "--eval" }, { interactive, "--interactive" }, { watch, "--watch" }, { check, "--check" }, { tests, "--test" } })
            if (is) {
                fprintf(stderr, "%s: either --bench or %s can be used, not both\n", called.c_str(), name);
                return 9;
            }
        bao::state().envFiles = env;
        runProgram("node:bao:benchfiles", { arguments.begin() + static_cast<ptrdiff_t>(at), arguments.end() });
    }
    // `node --test`: js/bao/nodetest.js runs the files that the arguments name.
    if (tests && !eval) {
        if (watch)
            bao::nodeOptions.push_back("--watch");
        bao::state().envFiles = env;
        runProgram("node:bao:nodetest", { arguments.begin() + static_cast<ptrdiff_t>(at), arguments.end() });
    }
    // A program can come from standard input; without one there is a prompt.
    if (!eval && at == arguments.size() && !watch && !check && isatty(STDIN_FILENO))
        interactive = true;
    bool piped = false;
    if (!eval && !interactive && at == arguments.size() && !watch && !isatty(STDIN_FILENO)) {
        code = readInput();
        eval = piped = true;
    }
    auto given = [](std::string_view option) { return std::find(bao::nodeOptions.begin(), bao::nodeOptions.end(), option) != bao::nodeOptions.end(); };
    if (given("--tls-min-v1.3") && given("--tls-max-v1.2")) {
        fprintf(stderr, "bao: either --tls-min-v1.3 or --tls-max-v1.2 can be used, not both\n");
        return 9;
    }
    for (auto& option : bao::nodeOptions) {
        static constexpr std::string_view kModes[] = { "throw", "strict", "warn", "none", "warn-with-error-codes" };
        if (option.starts_with("--unhandled-rejections=") && std::find(std::begin(kModes), std::end(kModes), std::string_view(option).substr(23)) == std::end(kModes))
            misuse("invalid value for --unhandled-rejections");
    }
    if (print && given("--input-type=module")) {
        fprintf(stderr, "%s: --print cannot be used with ESM input\n", called.c_str());
        return 9;
    }
    if (print)
        code = "__bao_internal.printed((" + code + "\n))";
    if (interactive) {
        if (std::any_of(bao::nodeOptions.begin(), bao::nodeOptions.end(), [](auto& option) { return option.starts_with("--input-type"); })) {
            fputs("Cannot specify --input-type for REPL\n", stderr);
            bao::finish(9);
        }
        bao::state().envFiles = env;
        std::vector<std::string> rest;
        if (eval)
            rest.push_back(std::move(code));
        runProgram("node:bao:repl", std::move(rest));
    }
    std::string command = eval || at == arguments.size() ? "" : arguments[at];
    std::vector<std::string> rest(arguments.begin() + static_cast<ptrdiff_t>(std::min(at + !eval, arguments.size())), arguments.end());
    // `bao run --watch main.ts` and `bao test --watch` too.
    if ((command == "run" && !rest.empty() && rest[0] == "--watch") || ((command == "test" || command == "build") && std::find(rest.begin(), rest.end(), "--watch") != rest.end())) {
        rest.erase(std::find(rest.begin(), rest.end(), "--watch"));
        watch = true;
    }
    if (watch) {
        if (command.empty())
            misuse("--watch needs a program");
        std::vector<std::string> again { "bao" };
        if (env == "-")
            again.push_back("--no-env-file");
        else
            for (size_t from = 0, to; (to = env.find('\0', from)) != std::string::npos; from = to + 1)
                again.push_back(env[from] == '?' ? "--env-file-if-exists=" + env.substr(from + 1, to - from - 1) : "--env-file=" + env.substr(from, to - from));
        again.insert(again.end(), bao::nodeOptions.begin(), bao::nodeOptions.end());
        again.push_back(command);
        again.insert(again.end(), rest.begin(), rest.end());
        bao::watch(std::move(again), command == "build");
    }
    bao::state().envFiles = env;
    if (check && eval) {
        if (!piped) {
            fprintf(stderr, "%s: either --check or --eval can be used, not both\n", called.c_str());
            bao::finish(9);
        }
        runProgram("node:bao:check", { "[stdin]", std::move(code) });
    }
    if (eval) {
        char here[4096];
        bao::state().evalPath = std::string(getcwd(here, sizeof here) ? here : "") + "/[eval].tsx";
        bao::state().evalSource = std::move(code);
        if (dash)
            rest.insert(rest.begin(), "-"); // it is in process.argv, as in Node
        runProgram("[eval].tsx", std::move(rest));
    }
    if (command.empty())
        misuse("which program?");
    if (check) {
        if (!isFile(command)) {
            fprintf(stderr, "error: there is no file %s\n", command.c_str());
            bao::finish(1);
        }
        rest = { command };
        runProgram("node:bao:check", std::move(rest));
    }
    if (node)
        runProgram(command, std::move(rest));

    static const struct { const char* name; const char* is; } kInstall[] = {
        { "install", "install" }, { "i", "install" }, { "add", "add" }, { "a", "add" }, { "ci", "ci" },
        { "remove", "remove" }, { "rm", "remove" }, { "uninstall", "remove" }, { "un", "remove" }, { "r", "remove" },
        { "update", "update" }, { "up", "update" },
    };
    for (auto& known : kInstall) {
        if (command != known.name)
            continue;
        // The command and its arguments.
        rest.insert(rest.begin(), known.is);
        for (auto& argument : rest)
            bao::state().op.first.append(argument).push_back('\0');
        eider_install(); // ends the process
    }
    if (command == "upgrade") {
        for (auto& argument : rest)
            bao::state().op.first.append(argument).push_back('\0');
        eider_upgrade(); // ends the process
    }
    if (command == "build") {
        for (auto& argument : rest)
            bao::state().op.first.append(argument).push_back('\0');
        eider_build(); // ends the process
    }
    if (command == "test") {
        bao::state().envFiles = "-"; // the processes for the files read them
        runProgram("node:bao:runner", std::move(rest));
    }
    if (command == "node:bao:testfile") { // what that starts for each file
        dup2(STDERR_FILENO, STDOUT_FILENO); // so that what tests print stays between their results
        if (!rest.empty())
            bao::state().testFile = rest[0];
        bao::state().coverage = !rest.empty() && rest.back() == "--coverage";
        runProgram(command, std::move(rest));
    }
    if (command == "run") {
        if (rest.empty()) {
            bao::listScripts();
            bao::finish(0);
        }
        command = rest[0];
        rest.erase(rest.begin());
        bao::runScript(command, rest);
    } else if (!isFile(command))
        bao::runScript(command, rest);
    bool hooked = std::any_of(bao::nodeOptions.begin(), bao::nodeOptions.end(), [](auto& option) { return option.find("loader=") != std::string::npos; }); // which may know it
    if (!hooked && !isFile(command) && command.find_first_of("./") == std::string::npos) {
        fprintf(stderr, "error: there is no script, command or file %s\n", command.c_str());
        bao::finish(1);
    }
    runProgram(command, std::move(rest));
}
