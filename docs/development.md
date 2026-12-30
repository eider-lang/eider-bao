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

Two rules shape it:

- **C++ owns the main thread, and JavaScript runs only there.** JavaScriptCore aborts on the
  stacks Eider's runtime manages, so the Eider core is a static library that C++ calls.
- **Eider owns the event loop** (`core/loop.ei`), which runs on the main thread. JavaScript
  queues operations with the host; the loop collects them after each turn and does the waiting
  in Eider tasks. Finished work and HTTP requests come back through one channel, and each
  gets a turn of JavaScript.

## Building

Linux on x86-64 or ARM (aarch64), tested on Fedora and AlmaLinux. Needs an [Eider](https://github.com/eider-lang/eider-lang)
toolchain of the 0.11 series (0.11.3 or newer), clang, CMake, Ninja, Ruby, Python 3, Perl, make and curl.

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

The first build downloads the engine, which is published for both, for Linux with glibc 2.34 or newer.
Where there is none, or with `BAO_ENGINE=source`, it fetches part of WebKit and compiles
JavaScriptCore, which takes several minutes and 1 GB of disk. Later builds reuse `engine/out`.
