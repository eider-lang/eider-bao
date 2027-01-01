# Developing bao

How bao is put together, built and tested. What it is for is in the [README](../README.md).

## Layout

| Directory | Language | What it does |
|---|---|---|
| `engine/` | shell | Builds JavaScriptCore from a pinned WebKit release and the patches in `engine/patches` |
| `codecs/` | shell | Builds zlib, Brotli and zstd, which `node:zlib` uses, from pinned releases |
| `host/` | C++ | `main`, the module loader, the bridge to Eider |
| `core/` | Eider | The TypeScript compiler, module resolution, the package installer, the event loop, HTTP |
| `js/` | JavaScript | The APIs scripts see |

What differs between Linux, macOS and Windows is in folders of its own, and the other files do not ask which system it is:

| Directories | What each has |
|---|---|
| `host/linux`, `host/macos`, `host/windows` | The functions of `host/system.h`, and in `native.h` the system's own names |
| `core/linux`, `core/macos`, `core/windows` | The values of `core/platform.ei`; `core/system.ei` picks the right ones |
| `js/linux`, `js/macos`, `js/windows` | Signals, error numbers and the like, as `system.js` |
| `scripts/linux`, `scripts/macos`, `scripts/windows` | How bao is linked |

To change what bao does on one system, look there first. Something new that only one has goes there too, with
an answer for the other.

Two rules shape bao:

- **C++ owns the main thread, and JavaScript runs only there.** JavaScriptCore aborts on the
  stacks Eider's runtime manages, so the Eider core is a static library that C++ calls.
- **Eider owns the event loop** (`core/loop.ei`), which runs on the main thread. JavaScript
  queues operations with the host; the loop collects them after each turn and does the waiting
  in Eider tasks. Finished work and HTTP requests come back through one channel, and each
  gets a turn of JavaScript.

## Building

Linux on x86-64 or ARM (aarch64), tested on Fedora and AlmaLinux, or a Mac with Apple silicon. Needs an [Eider](https://github.com/eider-lang/eider-lang)
toolchain of the 0.12 series, clang, CMake, Ninja, Ruby, Python 3, Perl, make and curl. For Windows, the engine is built on Linux and the rest on
Windows with LLVM-MinGW: `.github/workflows/windows.yml` has the steps.

On a Mac that is Xcode 26.4 or newer, and `brew install bash coreutils cmake ninja`; for the tests also
`findutils gnu-sed gnu-tar gawk grep`, and `sudo ifconfig lo0 alias 127.0.0.2`: only Linux has all addresses of 127.0.0.0/8 from the start.

```console
$ scripts/build.sh      # build/bao; again after an edit: only what changed
$ tests/changed.sh      # the tests that your changes since origin/main can break
$ tests/test.sh         # bao's own tests, all of them
```

Releases are built with `scripts/build.sh --release`, which takes longer and makes the bundler and the package manager faster.
Measure with that one too.

Few tests, each with a reason: Node's own tests and the web platform tests come first, so ours are for
what those do not see, such as bao's own APIs, its event loop and its mistakes of the past. A new
check goes into the script that already covers its area; a new file is for an area that has none.

CI also runs only the tests of what a push changed. Every night after a day with changes it runs all of
them: bao's own, Node's (`tests/nodejs/run.sh`), the web platform tests, and packages from npm.

The first build downloads the engine, which is published for Linux with glibc 2.34 or newer, and for macOS.
Where there is none, or with `BAO_ENGINE=source`, it fetches part of WebKit and compiles
JavaScriptCore, which takes several minutes and 1 GB of disk. Later builds reuse `engine/out`.
