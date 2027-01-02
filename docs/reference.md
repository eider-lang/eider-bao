# bao: what works, in detail

What bao does, part by part, with what is missing. Installing it is in the [README](../README.md).

## What works

- **TypeScript and JSX.** Types are removed, not checked, when a program runs: `bao check` does that. Enums, namespaces, parameter
  properties, `using`, `export =` and decorators work: the standard ones, and those of
  `experimentalDecorators` with `emitDecoratorMetadata`, for NestJS or TypeORM.
  `jsx`, `jsxImportSource` and `paths` in `tsconfig.json` are followed. `Bao.Transpiler` gives
  programs the same compiler.
- **Packages.** `bao install`, `add`, `remove` and `update` put npm packages into `node_modules`
  and write `bao.lock`; `bao ci` is for CI. Packages can also come from git, an address, an
  archive or a directory, and from private registries that `.npmrc` names. `workspaces`,
  `overrides` and `resolutions` are followed. Archives are checked against the registry's
  checksums and kept in `~/.bao/cache`. Install scripts of packages run only for those in
  `trustedDependencies`. `bao install` and `bao run` warn when `engines` in `package.json` asks for another version of `bao`,
  or of `node` than the one in `process.version`; with `engine-strict=true` in `.npmrc` they stop.
- **Scripts.** `bao run <name>` runs a script with its `pre` and `post` scripts, or a command from
  `node_modules/.bin`; `bao <name>` does too when there is no such file. Commands written for
  Node run on `bao` when there is no Node on the PATH. `-e` and `-p` take code, `-` or a pipe gives it.
  `--stdin-filename src/app.ts` says what code from a pipe is called in errors, and where its imports are seen from; no such file is needed.
  `bao` alone, or with `-i`, runs what is typed, line by line: TypeScript, `import` and `await` work there, and
  Ctrl+R looks for earlier lines, which are kept in `~/.bao/history` (or where `NODE_REPL_HISTORY` says).
  Options that people use with `node` work too, among them `-r`, `--import`, `--check`,
  `--unhandled-rejections` and those about warnings; `bao --help` lists them.
- **Bundles.** `bao build main.ts --outfile app.js` puts a program and its packages in one file, for
  `bao`, Node or browsers (`--target`), without the parts that are not used, also of what `import()` loads. `--minify`,
  `--sourcemap`, `--external`, `--define` and `--format` (`esm`, `cjs`, `iife`) are as in Bun, and
  `Bao.build` does the same for programs. With `--splitting`, what `import()` loads and what several
  programs share get files of their own, and modules still run in the order the program says;
  without it a dynamic `import()` is in the same file and runs when it is reached. No CSS yet.
  `--watch` builds again when a file of the bundle changes, and a mistake does not end it. For programs that is
  `await Bao.build({ ..., watch: true, onBuild(result) {} })`, which gives the first result, with `stop()`.
  Errors in a file with a source map, inline or beside it, tell the place in the file that it was made from, in `error.stack` too;
  `process.setSourceMapsEnabled(false)` ends that, and maps beside files in `node_modules` are not read.
  Sizes and times beside esbuild and Bun: `bench/bundle/RESULTS.md`.
- **Executables.** `bao build main.ts --compile --outfile app` writes one file with the program and bao
  in it (about 80 MB on x86-64), which runs where there is no bao. All arguments are the program's, and it reads no
  `.env` files. Files that the program opens, and those of workers, are not in it: `import.meta.url` is
  beside the executable, so put them there. If `package.json` has permissions for the program, the executable keeps it to them, and a path that is not absolute is as
  seen from the folder of the executable. It runs on the systems that the `bao` it was made with runs
  on. With `--sourcemap`, its errors tell the places in your sources. On a Mac, an executable that is signed with the hardened runtime
  needs the entitlement `com.apple.security.cs.allow-jit`, and no other for bao. Before you give one to others, read [NOTICE.md](../NOTICE.md).
- **Tests.** `bao test` runs each test file in a process of its own, several at a time. `bao:test`
  has Jest's `test`, `describe`, `expect`, mocks, fake timers and snapshots, which are globals too;
  `bao test --help` lists the options, among them `--coverage`, `-t`, `--bail` and JUnit reports. `--files '*.unit.ts'` says which files are tests, and `--reporter`
  takes a reporter written for `node:test`, by its path or package. The report of `--coverage` has the files that no test loads, too (what git ignores is left out);
  `--coverage-exclude` leaves out others. `"bao": { "test": { "files": [...], "coverage-exclude": [...] } }` in `package.json` is the same.
  Files that use `node:test` run with it too, or as in Node with `bao --test`, its filters, reporters
  (`spec`, `tap`, `dot`, `junit`), watch mode and snapshots.
  `jest.mock`, `vi.mock` and `mock.module` replace a module, also for the static imports of the
  test file. Files that import from `vitest` or `@jest/globals` get bao's functions.
- **Benchmarks.** `node:bench`, which is new and experimental in Node: `bench`, `suite`, hooks, parameters, `createRunner` and `runFile`.
  `bao --bench 'bench/*.ts'` runs each file in a program of its own, with `--bench-samples`, `--bench-warmup`,
  `--bench-name-pattern`, `--bench-isolation=none` and `--bench-reporter` (`spec`, `json` or a module). It needs no `--experimental-bench`.
- **Modules.** ES modules from files and packages, with `exports` and `imports` in
  `package.json`, JSON modules, dynamic `import`, top-level `await` and `import.meta`. An import with another query
  (`./a.js?v=2`) loads the file again. As in Bun,
  imports may leave out extensions and `index` files.
- **CommonJS.** `require`, `module` and `exports`, from the same resolver; ES modules can import
  CommonJS ones with their named exports, and `require` loads ES modules that have no top-level
  `await`. Tools can hook in as in Node, through `Module._load`, `Module._resolveFilename`,
  `require.extensions` and `module._compile`, or with `module.registerHooks`, `module.register` and
  `--experimental-loader`; `--conditions` adds a condition for `exports`.
- **Eider in TypeScript.** Import a file of [Eider](https://eider-lang.github.io/) as it is, and call what it exports:

  ```
  // adder.ei
  export fn add(a: i32, b: i32) -> i32 { a + b }
  ```

  ```ts
  import { add } from './adder.ei';
  console.log(add(2, 3)); // 5
  ```

  bao compiles the file the first time and again when it, or another Eider file of its package, changes. That needs Eider 0.13 or newer on your machine.
  `bao check` knows the types, and your editor does after `bao check --editor`. An exported function can take and return numbers, `bool`, `String` and `List[u8]` (a `Uint8Array`);
  64-bit integers come back as `bigint`. Anything that does not fit is an error before the call, but a failure inside Eider, such as
  a division by zero, ends the program. `bao build` puts the compiled library beside its output, also with `--compile`: give it along. Whoever
  runs that does not need Eider. Under `--permission` a program needs `--allow-ffi`.
- **Native code in other languages.** `node:ffi` calls the functions of any shared library, as in Node 26, without an addon. On Linux, for example:

  ```ts
  import { dlopen } from 'node:ffi';
  const { functions } = dlopen('libm.so.6', { pow: { return: 'double', arguments: ['double', 'double'] } });
  console.log(functions.pow(2, 10)); // 1024
  ```

  It works with C, Rust and other languages that make shared libraries. The library's functions can also call yours (`registerCallback`): an
  error that yours throws reaches the code that called the library, where Node ends the program. A wrong signature or address can crash the program,
  as in C. Structures passed by value and functions like `printf` that take any number of arguments are not supported, and there can be 256 callbacks at a time (fewer on Windows).
  Under `--permission` a program needs `--allow-ffi`.
- **Native addons.** Packages with code in C, C++ or Rust (`.node` files) load if they use
  [Node-API](https://nodejs.org/api/n-api.html), up to version 10; most do, such as `sharp`, `better-sqlite3` and `bcrypt`. Those
  that use V8 or libuv themselves do not load. `bao build` puts a program's addons beside its output, also with `--compile`:
  give them along. An addon that needs other libraries from its package, as `sharp` does, stays in `node_modules`, which then
  has to be there. Under `--permission` a program needs `--allow-addons`. An addon can do what it
  likes inside the process: allow only packages that you trust.
- **Node's options.** Among them `--run <script>`, which starts a script of `package.json` without those before
  and after it, `--watch-kill-signal`, `--disable-proto=delete|throw`, `--disallow-code-generation-from-strings` and
  `--network-family-autoselection-attempt-timeout`. A context of `node:vm` keeps to its `codeGeneration`.
  `Buffer()`, `url.parse` and `punycode` warn as in Node, but not when a package uses them.
- **Web APIs.** `fetch` (also of `data:` and `blob:` URLs), `Request`, `Response`, `Headers`,
  `FormData`, `Blob`, `File`, `URL`, `URLSearchParams`, `URLPattern`, the streams with their byte
  streams, `CompressionStream`, `TextEncoder`, `TextDecoder` with all encodings of the web,
  `AbortController`, events, `structuredClone`, `performance`, timers, `console`, `MessageChannel`,
  `BroadcastChannel`, `WebSocket`, `navigator` with its `locks`, `reportError` and `crypto` with `crypto.subtle`. The body of a
  `fetch` response is read as it comes; that of a request is sent whole. `tests/wpt/run.sh` runs
  the web platform tests, with their own server: 95% pass, which is the level agreed on, and `tests/wpt/expected.json` lists the rest, such as
  the curves X448 and Ed448.
- **`Bao.serve({ port, hostname, unix, tls, routes, middleware, compress, fetch, error, websocket })`**, on 127.0.0.1 unless
  told otherwise. Routes have `:name` parts, `*`, and a handler for each method, or are a fixed
  response or file. With `tls` it speaks HTTP/2 too. `requestCert` with `ca` admits only clients with a
  certificate from those authorities. `maxRequestBodySize` (128 MB) and
  `idleTimeout` (10 s) are the limits. On SIGTERM a program that does not listen for it stops
  accepting, answers what it has begun, and ends. `request.signal` is aborted when the client leaves
  before the answer is complete (not over HTTP/2). Streams are sent as they come. WebSockets have topics (`subscribe`, `publish`), as in
  Bun.
- **Middleware of `Bao.serve`.** `middleware` is a function `(request, next, server)` or a list of them, the first one outermost. `await next()` gives
  the response of the rest, routes and `fetch` alike, and what it returns is the answer: `async (request, next) => { const response = await next();
  response.headers.set('x-a', '1'); return response; }`. An object in the list is for some paths, written as in `routes`: `{ '/admin/*': onlyAdmins }`. When something throws,
  `next()` gives the response of `error`, if there is one.
- **Compression of `Bao.serve`.** With `compress: true`, text, JSON, JavaScript, SVG and the like of 1 KB or more go out as `zstd`, `br` or `gzip`, whichever the client
  likes best. Streams are sent piece by piece as before. Not compressed: streams of events, ranges, and what has a `Content-Encoding` or `Cache-Control: no-transform`.
  Use `no-transform` for a page that has both a secret and something that the request says, since the length can then give the secret away (BREACH).
- **Files and processes.** `Bao.file(path)` is a `Blob` that is read when it is needed; as a
  response it is sent without passing through JavaScript, with ranges. `Bao.write`, `Bao.spawn`,
  `Bao.spawnSync`, `Bao.which` and `Bao.sleep` are as in Bun.
- **Threads.** `Worker` and `node:worker_threads` run TypeScript in a thread with an engine of its
  own. Buffers and ports can be transferred, `SharedArrayBuffer` and `Atomics` work, and
  `terminate` also stops one that is busy. The standard streams of a worker are those of its `Worker`
  object, `SHARE_ENV` and `postMessageToThread` work, and `import` takes `data:` URLs. Missing: `resourceLimits`
  have no effect, and there are no profiles of a worker and no `moveMessagePortToContext`.
- **`node:` modules:** `http`, `https`, `net`, `tls`, `fs`, `child_process`, `stream`, `zlib`, `crypto`,
  `readline`, `repl`, `dns`, `dgram`, `http2`, `domain` and most of the smaller ones. Express, Fastify, Koa, `ws`, Socket.IO, axios, got
  and undici give the same results as on Node. How many of Node's own tests pass for each module is in
  [RESULTS.md](../tests/nodejs/RESULTS.md), and why the others do not in [left](../tests/nodejs/left). Missing:
  the experimental ZIP archives of `zlib`. `tls` and `https` speak TLS 1.2 and 1.3 (and older
  versions when asked to), with sessions that go on, keys known to both sides, and several certificates on a
  server (SNI), also on a connection that is open (STARTTLS). They have no renegotiation and no Diffie-Hellman
  over finite fields (`DHE-` ciphers), and such shared keys only up to TLS 1.2. `fetch` speaks TLS 1.2 and 1.3, `Bao.serve` TLS 1.3 only.
  `fs` has all of Node's functions. `node:http` speaks strict HTTP/1.1 over `node:net` on both sides; `--max-http-header-size` and
  `--insecure-http-parser` work as in Node. `crypto` has no X448 or Ed448 keys, and reads no
  PKCS #12 files sealed with RC2 or RC4. Post-quantum keys (ML-DSA and ML-KEM) are only in `crypto.subtle`, which has
  the other algorithms of Node but Argon2, X448, Ed448 and the hybrids of ML-KEM.
  `AsyncLocalStorage` follows promises, `await`, sockets and requests; the hooks of `createHook` do not hear of
  promises and sockets, and `domain` does not follow promises. `vm` contexts have a global object and classes of
  their own, enough for happy-dom to run a page's scripts; `timeout` has no effect, and there are no
  `vm` modules.
- **Types.** `bao check` finds mistakes in types with TypeScript's own checker: in the project that the nearest `tsconfig.json` describes, with its `references`, or in all TypeScript below the
  folder if there is none. `bao check main.ts` checks some files, `bao check <folder>` one project, `--watch` goes on. It uses the `typescript` of the project. Without one it fetches TypeScript 7
  and the types of Node to `~/.bao/check` the first time (38 MB, and it tests their checksums). The types of Node, `Bao` and `bao:test` are known without being in `tsconfig.json`.
  It ends with 1 if there are mistakes, and writes nothing in the project. A script of yours called `check` is `bao run check`.
- **Editors.** `bao check --editor`, once in a project, lets your editor know the types of Node, `Bao` and `bao:test`, and of the Eider files you import. It puts
  them into the folder `.bao`, which git ignores. If the project has no `tsconfig.json`, it writes one. If it has one, it says which line to add:
  `"extends": "./.bao/tsconfig.json"`. When an Eider file changes, its types follow the next time you run the program or `bao check`. Run the command again
  after you add types that hold everywhere without an import, such as `@types/jest`. Other people who get your project run `bao check` once, and it makes the folder for them.
- **Permissions.** With `--permission` a program may only read its own file, and use what is allowed: `--allow-fs-read=<path>` and
  `--allow-fs-write=<path>` (once for each path; a folder with all in it, or `*`), `--allow-net`, `--allow-child-process` and
  `--allow-worker`. All else throws `ERR_ACCESS_DENIED`, in Node's functions and bao's. `process.permission.has()` asks,
  `process.permission.drop()` gives one back for good, and `--permission-audit` only tells `node:diagnostics_channel`. In the runtime alone,
  this guards against mistakes of code that is trusted, not against hostile code: see the next point.
- **Permissions that the kernel holds.** On Linux with Landlock (5.13 or newer, where it is turned on; TCP ports from 6.7), the kernel holds a program with `--permission` to them as well,
  so that a mistake in the engine or in bao is not a way out. `process.permission.kernel` says which it `holds`, or the `reason` why none; with `--permission-kernel=require`, or `"kernel": "require"`
  beside the others in `package.json`, the program does not start without. `--permission-kernel=off` turns it off. It covers reading and writing files, starting programs, and TCP by port.
  What it cannot do, and only the runtime does: tell one host from another (`--allow-net=example.com:443` lets port 443 through, and without a port it does not limit TCP at all), UDP, Unix sockets, names and sizes of files, signals to other
  programs, and `process.permission.drop()`. bao's own needs stay readable: the system's libraries, certificates, time zones, `/etc/passwd`, `.env`, and each `package.json` and `tsconfig` above the program.
  It is stricter in two ways: a link that leads out of what is allowed is refused with `EACCES`, and an allowed folder can be emptied, but not itself removed. Allow folders for writing where you can: for a
  single file, the kernel must let the program remove files anywhere in that file's folder and, if the file is not there yet, write there, too. With `--allow-child-process` the kernel holds nothing, since the programs that are started would be held to the
  same. It is not for `bao test` and other commands of bao.
- **Permissions found for you.** `bao permissions main.ts` runs the program, lets it do everything, and at the end shows the list for `package.json` that it needs.
  With `--write` it is put there, beside what is there already, and from then on bao holds the program to it. Programs that it starts with bao count, too. Run a server in
  the same way, use it, and stop it with Ctrl+C. Only what the program did is in the list, so use all parts of it, and run the command again when something is refused later: it adds only what
  is missing. The program really runs, with nothing held back, so do it only with code that you would run anyway, and read the list before you keep it. More than three files of a folder become
  the folder, code is allowed by its folder, and packages as `node_modules/`. What is `false` in `package.json` stays so.
- **Permissions for a part of the network.** `--allow-net` alone allows all of it, and `--allow-net=<host>` (once for each) only that: a name,
  `*.example.com`, an address, a range such as `10.0.0.0/8`, `*` for the whole internet, each with `:port` or for every port, or
  `unix:/path`, or `unix:\\.\pipe\name` for a named pipe of Windows. It holds for connections, redirects, datagrams, names that are looked up, and the address that a server listens at. A name
  may lead to a private address only if it is allowed by itself: `*` and `*.example.com` do not reach the machine, its
  local network, or a cloud's metadata at `169.254.169.254`, whatever a name resolves to. An allowed name allows its addresses, so another site that has the
  same address and port can be reached, too. `dns.resolve()` also needs the DNS server's address. The error names the option that would allow
  what was refused.
- **Permissions of a project.** `package.json` can say what the project's programs may do, and then every `bao main.ts` holds to it, without options:
  `"bao": { "permissions": { "fs-read": ["."], "fs-write": ["data"], "net": ["api.example.com:443"], "child-process": true, "worker": true } }`.
  The names are those of the options, a list or `true` for all, and paths are as seen from that `package.json`, the first one above the program that has any.
  A folder that the program makes itself needs a slash at its end, as in `"data/"`, here and in the options.
  Options add to them, `--no-permission` turns them off, and with `--permission` only the options count. Programs that this one starts with bao have the same
  permissions. They do not hold for `bao test`, `-e`, or a command in `node_modules`. Do not let a program write its own `package.json`.
- **Memory.** `--max-old-space-size=<MB>` ends a program that still uses more after a garbage collection, with a message and by `SIGABRT`, as Node does;
  buffers do not count. `--max-old-space-size-percentage` is a share of the memory there is. In a container bao sizes its heap by the
  container's limit. With less than 2 GB, a garbage collection stops the program until it is done, which keeps the heap small: with a large heap, the pauses are longer.
- **The process.** `process.stdin`, signals (`process.on('SIGTERM', ...)`), `process.kill`, `execve`, the memory
  and CPU time in use, users and groups, and the `beforeExit`, `uncaughtException` and `unhandledRejection`
  events. Dates follow a change of `process.env.TZ`.
- **The end of a program.** It ends when no timer, operation or server is left, and with exit
  code 1 on an uncaught error, a rejection that nothing handles, or a top-level `await` that
  nothing will settle.
