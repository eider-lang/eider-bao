// module.register, and --experimental-loader: hooks that may be asynchronous, in a thread of their own.
// The thread that loads a module waits until it has their answer.
const internal = globalThis.__bao_internal, { check, startWorker, errorOf } = internal;
const hooks = require('bao:hooks');
const { takeMessage } = internal;

let thread; // { port, turn }
const serving = internal.worker?.kind === 'web' && !!internal.worker.data?.hooks;
const ask = (what, data, transfer = []) => {
  if (!thread) {
    const turn = new Int32Array(new SharedArrayBuffer(4));
    const worker = startWorker({ file: `${require('process').cwd()}/[hooks].mjs`, source: "import 'bao:hooks-thread';", kind: 'web', data: { hooks: true, turn } }, {});
    worker.hold(false);
    thread = { port: worker.port, turn };
    process.once('exit', () => worker.terminate());
  }
  const at = Atomics.load(thread.turn, 0);
  thread.port.postMessage({ what, data }, transfer);
  __bao_flush();
  Atomics.wait(thread.turn, 0, at);
  const { value, error, exit, never } = takeMessage(thread.port).data;
  if (exit !== undefined) process.reallyExit(exit);
  if (never) throw check.make(Error, 'ERR_ASYNC_LOADER_REQUEST_NEVER_SETTLED', `Async loader request never settled: ${what}`);
  if (error) throw errorOf(error);
  return value;
};
const contextOf = (what, { conditions, importAttributes, parentURL, format }) => (what === 'load' ? { format, importAttributes: { ...importAttributes } } : { conditions, importAttributes: { ...importAttributes }, parentURL });
// `importAssertions` is the old name of the attributes.
const withAlias = (context) => Object.defineProperty(context, 'importAssertions', { get() { return this.importAttributes; }, set(value) { this.importAttributes = value; }, configurable: true });

const register = (specifier, parentURL, options) => {
  if (serving) throw check.make(Error, 'ERR_METHOD_NOT_IMPLEMENTED', 'module.register() cannot be called from the thread of the hooks');
  if (parentURL !== null && typeof parentURL === 'object' && !(parentURL instanceof URL)) { options = parentURL; ({ parentURL } = options); }
  ask('register', { specifier: `${specifier}`, parentURL: `${parentURL ?? 'data:'}`, data: options?.data }, options?.transferList);
  hooks.setOthers({
    resolve: (specifier, context) => ({ __proto__: null, ...ask('resolve', { what: specifier, context: contextOf('resolve', context) }) }),
    load: (url, context) => ({ __proto__: null, ...ask('load', { what: url, context: contextOf('load', context) }) }),
  });
};
// For the options of the command: what a module throws is all that is said.
const registerFirst = (specifier, parentURL) => {
  try { register(specifier, parentURL); } catch (error) {
    __bao_write(2, `${error?.shown ?? (Object(error) === error ? internal.inspect(error) : String(error))}\n`);
    __bao_flush();
    process.reallyExit(1);
  }
};
module.exports = { register, registerFirst };

if (serving) {
  const { port, data: { turn } } = internal.worker, { postMessage } = port, exit = process.reallyExit;
  let waiting = false;
  // The hooks are not to see how this thread is run.
  Object.defineProperties(internal.worker, { port: { value: null }, data: { value: null } });
  __bao_on_meta(() => undefined);
  const answer = (message, transfer = []) => {
    if (!waiting) return;
    __bao_flush();
    postMessage.call(port, message, transfer);
    waiting = false;
    port.ref();
    Atomics.add(turn, 0, 1);
    Atomics.notify(turn, 0);
  };
  const last = (code = process.exitCode ?? 0) => { answer({ exit: Number(code) }); Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 5000); exit.call(process, code); };
  process.exit = last;
  // Nothing is left that could settle what somebody waits for.
  internal.idle = () => { if (!waiting) return false; answer({ never: true }); return true; };

  let warned = false;
  const chains = { resolve: [], load: [] };
  const run = async (name, first, context) => {
    let usual, from;
    const say = (hook) => `"${hook.url} '${name}' hook's`;
    const step = (i) => async (what, given) => {
      const hook = chains[name][i];
      if (what === undefined) what = first;
      if (typeof what !== 'string') throw check.invalidType(`${chains[name][i + 1].url} '${name}' hook's next${name === 'load' ? 'Load' : 'Resolve'}() ${name === 'load' ? 'url' : 'specifier'}`, 'string', what);
      if (name === 'load' && !URL.canParse(what)) throw check.make(TypeError, 'ERR_INVALID_ARG_VALUE', `The argument 'url' must be a URL string. Received '${what}'`);
      if (given !== undefined && (typeof given !== 'object' || given === null)) throw check.invalidType(`${chains[name][i + 1].url} '${name}' hook's next${name === 'load' ? 'Load' : 'Resolve'}() context`, 'object', given);
      if (given) Object.assign(context, given);
      if (!hook) {
        if (name === 'resolve') return { ...hooks.usualPlace(what, context) };
        from = what;
        const { source, format } = hooks.usualText(what, context);
        return { ...usual = { source: format === 'commonjs' ? null : source, format } };
      }
      let went = false;
      const next = step(i - 1);
      const result = await (0, hook.run)(what, withAlias({ ...context }), (...args) => { went = true; return next(...args); });
      if (result === null || typeof result !== 'object') throw check.make(TypeError, 'ERR_INVALID_RETURN_VALUE', `Expected an object to be returned from the ${say(hook)} function"${check.received(result).replace(' Received', ' but got')}.`);
      if (!went && result.shortCircuit !== true) throw check.make(Error, 'ERR_LOADER_CHAIN_INCOMPLETE', `${say(hook)} function" did not call the next hook in its chain and did not explicitly signal a short circuit. If this is intentional, include \`shortCircuit: true\` in the hook's return.`);
      return result;
    };
    const hook = chains[name].at(-1), result = await step(chains[name].length - 1)(first, context);
    const bad = (wanted, key) => check.make(TypeError, 'ERR_INVALID_RETURN_PROPERTY_VALUE', `Expected ${wanted} to be returned for the "${key}" from the ${say(hook)} function" but got ${check.received(result[key]).replace(/^ Received /, '')}.`);
    if (name === 'resolve') {
      const { url, format, importAttributes } = result;
      if (typeof url !== 'string' || !URL.canParse(url)) throw bad('a URL string', 'url');
      if (format != null && typeof format !== 'string') throw bad('a string', 'format');
      if (importAttributes != null && typeof importAttributes !== 'object') throw bad('an object', 'importAttributes');
      return { url, format: format ?? undefined, importAttributes };
    }
    const { source, format } = result;
    if (format != null && typeof format !== 'string') throw bad('a string', 'format');
    if (source != null && typeof source !== 'string' && !ArrayBuffer.isView(source) && !(source instanceof ArrayBuffer) && !(source instanceof SharedArrayBuffer)) throw bad('a string, an ArrayBuffer, or a TypedArray', 'source');
    if (source == null && format !== 'commonjs' && format !== 'builtin' && !first.startsWith('node:')) throw bad('a string, an ArrayBuffer, or a TypedArray', 'source');
    // One that is as the file has it is left to the thread that wants it.
    return { source, format: format ?? undefined, changed: !(usual && from === first && source === usual.source && (format ?? undefined) === usual.format) && !(source == null && (format === 'commonjs' || format === 'builtin')) };
  };
  const work = {
    async register({ specifier, parentURL, data }) {
      const context = { parentURL, conditions: hooks.conditionsNow(), importAttributes: {} };
      const { url } = chains.resolve.length ? await run('resolve', specifier, context) : hooks.usualPlace(specifier, context);
      const module = await import(url);
      for (const name of ['initialize', 'resolve', 'load']) if (module[name] !== undefined) check.function(module[name], name);
      if (module.globalPreload && !module.initialize && !warned) { warned = true; process.emitWarning('`globalPreload` has been removed; use `initialize` instead.', 'UnsupportedWarning'); }
      for (const name of ['resolve', 'load']) if (module[name]) chains[name].push({ url, run: module[name] });
      return module.initialize?.(data);
    },
    resolve: ({ what, context }) => run('resolve', what, context),
    load: ({ what, context }) => run('load', what, context),
  };
  // Only one waits at a time. The next message is only read when this has an answer.
  port.addEventListener('message', async ({ data: { what, data } }) => {
    waiting = true;
    port.unref();
    try {
      const value = await work[what](data);
      answer({ value: what === 'register' ? undefined : value });
    } catch (error) {
      internal.tellError({ postMessage: (told) => { try { answer({ error: told }); } catch { answer({ error: { error: new Error(`${internal.inspect(error)} was thrown`), more: { shown: internal.inspect(error) } } }); } } }, error);
    }
  });
  port.start();
}
