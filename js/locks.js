// navigator.locks: locks by name, for all threads of the program. The main thread keeps the books, and
// the others ask it.
const lockNames = new Map(); // on the main thread: name to { held, queue }, both of { thread, id, name, mode }
const tellLock = (thread, id, what, data) => {
  if (thread) internal.sendToThread(thread, '%', { id, what, data }, []);
  else lockWaits.get(id)?.(what, data);
};
const nextLock = (name) => {
  const at = lockNames.get(name), { held, queue } = at;
  while (queue.length && (!held.length || (queue[0].mode === 'shared' && held[0].mode === 'shared'))) {
    const one = queue.shift();
    held.push(one);
    tellLock(one.thread, one.id, 'grant');
  }
  if (!held.length && !queue.length) lockNames.delete(name);
};
// Takes away what `gone` says, held or waiting.
const dropLocks = (names, gone) => {
  for (const name of names) {
    const at = lockNames.get(name);
    if (!at) continue;
    at.held = at.held.filter((one) => !gone(one));
    at.queue = at.queue.filter((one) => !gone(one));
    nextLock(name);
  }
};
const keepLocks = ({ what, thread, id, name, mode, steal, ifAvailable }) => {
  if (what === 'release') return dropLocks([name], (one) => one.thread === thread && one.id === id);
  if (what === 'query') { // its own first
    const shown = (key) => [...lockNames.values()].flatMap((at) => at[key]).sort((a, b) => (b.thread === thread) - (a.thread === thread)).map((one) => ({ name: one.name, mode: one.mode, clientId: `node-${process.pid}-${one.thread}` }));
    return tellLock(thread, id, 'answer', { held: shown('held'), pending: shown('queue') });
  }
  if (!lockNames.has(name)) lockNames.set(name, { held: [], queue: [] });
  const at = lockNames.get(name), one = { thread, id, name, mode };
  if (steal) {
    for (const other of at.held.splice(0)) tellLock(other.thread, other.id, 'broken');
    at.queue.unshift(one);
  } else if (ifAvailable && (at.queue.length || (at.held.length && (mode !== 'shared' || at.held[0].mode !== 'shared')))) return tellLock(thread, id, 'miss');
  else at.queue.push(one);
  nextLock(name);
  if (at.queue.includes(one)) tellLock(thread, id, 'queued');
};
// A thread has ended, or one asks or answers.
const heardLock = (message) => {
  if (message === undefined) { const alive = new Set(__bao_threads()); dropLocks([...lockNames.keys()], (one) => one.thread && !alive.has(one.thread)); }
  else if (internal.worker) lockWaits.get(message.id)?.(message.what, message.data);
  else keepLocks(message);
};

const lockWaits = new Map(); // of this thread: what to do with the answers, by number
let lastLock = 0;
const askLocks = (question) => {
  const { worker } = internal;
  if (worker) internal.sendToThread(0, '%', { ...question, thread: worker.thread }, []);
  else keepLocks({ ...question, thread: 0 });
};
// A thread stays until it has its answer, but not until a lock is free.
const holdForLock = () => {
  if (!internal.worker) return () => {};
  const timer = ++lastOperation;
  __bao_timer(timer, 1e12);
  return () => __bao_timer_stop(timer);
};
class Lock {
  #name; #mode;
  constructor(key, name, mode) {
    if (key !== internal) throw checks.make(TypeError, 'ERR_ILLEGAL_CONSTRUCTOR', 'Illegal constructor');
    this.#name = name;
    this.#mode = mode;
  }
  get name() { return this.#name; }
  get mode() { return this.#mode; }
  get [Symbol.toStringTag]() { return 'Lock'; }
  [Symbol.for('nodejs.util.inspect.custom')](depth, options, inspect) { return #name in this && depth >= 0 ? `Lock ${inspect({ name: this.#name, mode: this.#mode }, options)}` : 'Lock'; }
}
const lockEvent = (kind, event) => {
  const channel = requireBuiltin('diagnostics_channel').channel(`locks.request.${kind}`);
  if (channel.hasSubscribers) channel.publish(event);
};
class LockManager {
  constructor(key) { if (key !== internal) throw checks.make(TypeError, 'ERR_ILLEGAL_CONSTRUCTOR', 'Illegal constructor'); }
  async request(name, options, callback = undefined) {
    if (!(this instanceof LockManager)) throw checks.make(TypeError, 'ERR_INVALID_THIS', 'Value of "this" must be of type LockManager');
    if (callback === undefined) [options, callback] = [undefined, options];
    name = asText(name);
    checks.function(callback, 'callback');
    const { mode = 'exclusive', ifAvailable = false, steal = false, signal } = options ?? {}, not = (why) => { throw new DOMException(why, 'NotSupportedError'); };
    if (mode !== 'shared' && mode !== 'exclusive') throw checks.make(TypeError, 'ERR_INVALID_ARG_VALUE', `mode '${mode}' is not a valid enum value of type LockMode.`);
    if (signal !== undefined) checks.signal(signal, 'options.signal');
    if (name[0] === '-') not('Lock name may not start with hyphen');
    if (ifAvailable && steal) not('ifAvailable and steal are mutually exclusive');
    if (steal && mode !== 'exclusive') not('mode: "shared" and steal are mutually exclusive');
    if (signal && (steal || ifAvailable)) not('signal cannot be used with steal or ifAvailable');
    signal?.throwIfAborted();
    const id = ++lastLock, event = { name, mode, ifAvailable: !!ifAvailable, steal: !!steal }, letGo = holdForLock();
    const release = () => { lockWaits.delete(id); askLocks({ what: 'release', id, name }); };
    let onAbort, breaks;
    const broken = new Promise((_, reject) => { breaks = () => reject(new DOMException('The operation was aborted', 'AbortError')); });
    broken.catch(() => {});
    lockEvent('start', event);
    try {
      const answer = await new Promise((resolve, reject) => {
        lockWaits.set(id, (what) => {
          letGo();
          if (what === 'broken') breaks(); else if (what !== 'queued') resolve(what);
        });
        if (signal) signal.addEventListener('abort', onAbort = () => reject(signal.reason), { once: true });
        askLocks({ what: 'request', id, name, mode, steal: !!steal, ifAvailable: !!ifAvailable });
      });
      if (onAbort) signal.removeEventListener('abort', onAbort);
      signal?.throwIfAborted();
      lockEvent(answer, event);
      const run = async () => callback(answer === 'grant' ? new Lock(internal, name, mode) : null);
      const result = await Promise.race([broken, run()]);
      lockEvent('end', { ...event, error: undefined });
      return result;
    } catch (error) {
      lockEvent('end', { ...event, error });
      throw error;
    } finally { release(); }
  }
  async query() {
    if (!(this instanceof LockManager)) throw checks.make(TypeError, 'ERR_INVALID_THIS', 'Value of "this" must be of type LockManager');
    const id = ++lastLock, letGo = holdForLock();
    const state = await new Promise((resolve) => { lockWaits.set(id, (what, data) => resolve(data)); askLocks({ what: 'query', id }); });
    lockWaits.delete(id);
    letGo();
    return state;
  }
  get [Symbol.toStringTag]() { return 'LockManager'; }
}
for (const [Class, names] of [[Lock, ['name', 'mode']], [LockManager, ['request', 'query']]]) for (const name of names) Object.defineProperty(Class.prototype, name, { enumerable: true });
internal.locks = new LockManager(internal);
