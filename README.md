# eider-bao

**A JavaScript and TypeScript runtime in the style of [Bun](https://bun.com), written in
[Eider](https://github.com/eider-lang/eider-lang) on JavaScriptCore. The program is called `bao`.**

[Get started](#get-started) · [What works, in detail](docs/reference.md) · [Samples](tests/samples) · [Tenets](TENETS.md) · [Development](docs/development.md)

> [!WARNING]
> **Early: it runs small programs and services, but it is not ready for real work.** The
> [open issues](https://github.com/eider-lang/eider-bao/issues) are the roadmap. Like Eider it is alpha, and it can change with each release.
> It runs on Linux, on Macs with Apple silicon and, new, on Windows.

- **TypeScript and JSX without a build step.** `bao main.ts` runs the file at once, and `bao check` finds mistakes in types.
- **One program for the whole job.** It runs code, installs npm packages, runs tests, bundles, and makes executables.
- **Packages from npm.** Express, Fastify, Koa, `ws`, Socket.IO, axios, got and undici give the same results as on Node.
- **The web's APIs.** `fetch`, streams, `WebSocket`, `crypto.subtle` and more: 95% of the web platform tests that it runs pass.
- **A server built in.** `Bao.serve` has routes, middleware, compression, WebSockets, TLS and HTTP/2.
- **Permissions that the kernel holds as well.** With `--permission`, a program reaches only the files, hosts and programs that you allow.
  On Linux kernels with Landlock, the kernel enforces the rules for files, programs and TCP ports too.
- **Install scripts don't run unasked.** Only packages in `trustedDependencies` may run theirs, and archives are checked against the
  registry's checksums.

## Get started

For:

- **Macs with Apple silicon** (M1 or newer), with macOS 15 or newer. Intel Macs are not supported.
- **Linux** on x86-64 or ARM (aarch64), with glibc 2.34 or newer: Debian 12, Ubuntu 22.04, Fedora 35, RHEL 9, and later ones.
- **Windows** on x86-64: Windows 10 version 1903 or newer, or Server 2022 or newer (tested on Server 2022 and 2025). This is new, and some of Node is
  missing there: see [Limits](#limits).

With [mise](https://mise.jdx.dev), on macOS and Linux:

```sh
mise use -g github:eider-lang/eider-bao
```

mise offers a release about a day after it is published. For the latest one before that, add `--minimum-release-age 0s`.

Or with the install script, on macOS and Linux:

```sh
curl -fsSL https://raw.githubusercontent.com/eider-lang/eider-bao/main/install.sh | sh
```

This puts `bao` into `~/.bao/bin` and says how to add that to your `PATH`. `| sh -s -- --version 0.0.20` installs a certain version, and
`--dir` another place. To remove bao, delete `~/.bao`, where it also keeps its cache of packages.

On Windows, in PowerShell:

```powershell
irm https://raw.githubusercontent.com/eider-lang/eider-bao/main/install.ps1 | iex
```

This puts `bao.exe` into `%USERPROFILE%\.bao\bin`, and says how to add that to your `PATH`.

Or by hand: the [releases](https://github.com/eider-lang/eider-bao/releases/latest) have `bao-macos-aarch64.tar.gz`,
`bao-linux-x86_64.tar.gz`, `bao-linux-aarch64.tar.gz` and `bao-windows-x86_64.tar.gz`. Unpack one and put its `bao` where you like; it needs no other file.

Later, `bao upgrade` replaces bao with the newest release, and `bao upgrade <version>` with a certain one, if you installed it with the
script or by hand. It checks the download, and that the new version starts, before it replaces anything. With mise, use `mise upgrade`.

```console
$ bao add hono          # or `bao install`, for what package.json asks
$ bao main.ts           # TypeScript and JSX, with no build step
$ bao                   # a prompt, for trying things out
$ bao --watch main.ts   # again when a file changes
$ bao --env-file prod.env main.ts   # instead of .env, .env.<NODE_ENV> and .env.local, which are read by themselves
$ bao run build         # a script of package.json, or a package's command
$ bao test              # *.test.ts and similar files
$ bao check             # mistakes in types
$ bao check --editor    # your editor knows the types of bao, too
$ bao permissions main.ts   # what the program reads, writes and reaches, as a list to hold it to
```

## Examples

### A web service

```ts
Bao.serve({
  port: 3000,
  routes: {
    '/hello/:name': (request) => new Response(`Hello, ${request.params.name}!\n`),
  },
  fetch: () => new Response('Not found\n', { status: 404 }),
})
```

```console
$ bao server.ts &
$ curl localhost:3000/hello/eider
Hello, eider!
```

### A test

`test` and `expect` are there without an import, as in Jest. `sum.test.ts`:

```ts
test('adds', () => {
  expect(1 + 2).toBe(3)
})
```

```console
$ bao test
sum.test.ts:
✓ adds [0.63ms]
```

[`tests/samples`](tests/samples) has programs that work this way, among them an API on Express, a JSON API with Hono and Zod, chat rooms
over WebSockets, and a todo app whose Solid 2 components run on the server and in the browser.

## What works

Each part is described, with what is missing in it, in [docs/reference.md](docs/reference.md).

| Part | In short |
|---|---|
| Language | TypeScript, JSX, decorators, ES modules, CommonJS, and the `paths` of `tsconfig.json` |
| Packages | `bao install`, `add`, `remove`, `update`, `ci`; workspaces, private registries, a lock file |
| Tools | `bao test` with snapshots, mocks and coverage; `bao build` for bundles, and for executables with `--compile`; `bao check` for types; `bao permissions`, which finds what a program needs |
| Web APIs | `fetch`, streams, `URL`, `WebSocket`, `crypto` and others |
| `Bao` | `serve`, `file`, `write`, `spawn`, `build`, `Transpiler` |
| Native code | files of Eider, imported as they are (`import { add } from './adder.ei'`); functions of shared libraries in C, Rust and others (`node:ffi`); packages with native addons, such as `sharp`, `better-sqlite3` and `bcrypt` |
| Node | most `node:` modules, among them `http`, `https`, `net`, `tls`, `fs`, `stream`, `zlib`, `crypto` and `worker_threads` ([test results](tests/nodejs/RESULTS.md)) |

## Limits

- **On Linux** it needs glibc, so Alpine and other systems with musl do not work. Intel Macs and Windows on ARM are not supported.
- **On Windows**, `Bao.serve` cannot listen on a named pipe yet; `node:net` and `node:http` can. A server that is sent to another program may not finish closing.
- **On macOS and Windows**, the kernel does not enforce permissions; bao itself does.
- **Types are not checked** when a program runs, only removed; `bao check` checks them.
- **Native addons** load if they use only Node-API, as most do. Those that use V8 or libuv themselves do not.
- **`bao build` has no CSS** yet.
- **An executable** from `--compile` is about 80 MB on x86-64. Read [NOTICE.md](NOTICE.md) before you give one to others.
- **Not all of Node.** `node:vm` ignores `timeout`, `node:tls` has no renegotiation, `crypto` has no X448 or Ed448 keys, and more:
  [the `node:` modules](docs/reference.md#what-works), and [why Node's other tests fail](tests/nodejs/left).

## Development

```console
$ scripts/build.sh      # build/bao
$ tests/changed.sh      # the tests that your changes since origin/main can break
```

What you need for it, how bao is put together and how it is tested are in [docs/development.md](docs/development.md).

## License

Copyright 2026 klxdev. Licensed under the [Apache License, Version 2.0](LICENSE).

The engine is JavaScriptCore, parts of which are under the LGPL: see [NOTICE.md](NOTICE.md).
