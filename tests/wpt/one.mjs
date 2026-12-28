// Runs one file of the web platform tests and prints its results as JSON, for run.mjs.
//   bao one.mjs <root of the tests> <addresses of their server: http, https and HTTP/2> <file, from the root> [<variant, such as ?1-100>]
import fs from 'node:fs';
import path from 'node:path';

const [root, servers, name, variant = ''] = process.argv.slice(2);
const addresses = servers.split(' '), base = `${addresses[/\.h2\./.test(name) ? 2 : /\.https\./.test(name) ? 1 : 0]}/${name.replace(/\.js$/, '.html')}${variant}`;
globalThis.self = globalThis;
globalThis.GLOBAL = { isWindow: () => false, isWorker: () => false, isShadowRealm: () => false };
globalThis.location = new URL(base);
delete globalThis.Worker; // their scripts would have to come from the server
const { fetch } = globalThis, read = (url) => fs.readFileSync(path.join(root, decodeURIComponent(new URL(url, base).pathname).replace('/resources/WebIDLParser.js', '/resources/webidl2/lib/webidl2.js')), 'utf8');
// The server fills in its own address in some.
const script = async (url) => (/\.sub\./.test(url) ? (await fetch(new URL(url, base))).text() : read(url));
// Addresses are relative to the page, which bao does not have.
const absolute = (input) => {
  if (typeof input !== 'string' || URL.canParse(input)) return input;
  return URL.canParse(input, base) ? new URL(input, base).href : input;
};
globalThis.fetch = (...args) => { if (args.length) args[0] = absolute(args[0]); return fetch(...args); };
if (!name.includes('idlharness')) globalThis.Request = new Proxy(Request, { construct: (Type, args, target) => { if (args.length) args[0] = absolute(args[0]); return Reflect.construct(Type, args, target); } });
// Before the harness starts, which takes the tests to be complete when nothing happens for a turn.
const source = await script(`/${name}`), scripts = [];
for (const [, url] of source.matchAll(/^\/\/ META: script=(\S+)/gm)) scripts.push(await script(url));
(0, eval)(`${read('/resources/testharness.js')}\n//# sourceURL=testharness.js`);
// Those that compare with the interfaces' definitions ask what is there in a worker.
if (name.includes('idlharness')) globalThis.DedicatedWorkerGlobalScope = class { static [Symbol.hasInstance](value) { return value === globalThis; } };
const page = new EventTarget();
for (const name of ['addEventListener', 'removeEventListener', 'dispatchEvent']) globalThis[name] ??= page[name].bind(page);
const results = [];
let done = false;
const finish = (status, message) => {
  if (done) return;
  done = true;
  process.stdout.write(`${JSON.stringify({ status, message, results })}\n`, () => process.exit(0));
};
add_result_callback(({ name, status, message }) => results.push([name, status, message ?? undefined]));
add_completion_callback((_, { status, message }) => finish(['ok', 'error', 'timeout', 'error'][status], message ?? undefined));
// Errors that nothing caught reach the harness as events, as in a browser; some tests make them.
process.on('uncaughtException', (error) => { if (!dispatchEvent(Object.assign(new Event('error', { cancelable: true }), { error, message: String(error?.message) }))) return; finish('error', `uncaught: ${error?.message ?? error}`); });
process.on('unhandledRejection', (reason, promise) => { if (!dispatchEvent(Object.assign(new Event('unhandledrejection', { cancelable: true }), { reason, promise }))) return; finish('error', `unhandled rejection: ${reason?.message ?? reason}`); });
setTimeout(() => finish('timeout'), 20000);
try {
  // As one script, because they share their `const`s.
  (0, eval)(`${[...scripts, source].join('\n;\n')}\n//# sourceURL=${name}`);
} catch (error) { finish('error', `${error}`); }
