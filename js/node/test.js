// node:test: test files that are run directly, `bao file.test.mjs`. The tests start once the file
// has declared them; the report is Node's "spec". In `bao test`, each top-level test or suite here
// is one of its tests.
const assert = require('assert');
const util = require('util');
const { performance } = globalThis;
const { AsyncLocalStorage } = require('async_hooks');
const { check, inspect, system } = globalThis.__bao_internal;
const real = { setTimeout, clearTimeout, setInterval, clearInterval, setImmediate, clearImmediate, Date, timeout: AbortSignal.timeout };
const invalidState = (text) => check.make(Error, 'ERR_INVALID_STATE', `Invalid state: ${text}`);
const running = new AsyncLocalStorage(), inHook = new AsyncLocalStorage(); // the test, and which of its hooks
const failure = (cause, type = 'testCodeFailure') => {
  const error = check.make(Error, 'ERR_TEST_FAILURE', typeof cause === 'string' ? cause : cause?.message ?? inspect(cause));
  return Object.assign(error, { failureType: type, cause });
};

// ---- Mocks

class MockFunctionContext {
  #calls = []; #original; #implementation; #restore; #once = new Map(); #times;
  constructor(original, implementation, restore, times) { this.#original = original; this.#implementation = implementation; this.#restore = restore; this.#times = times; }
  get calls() { return this.#calls.slice(); }
  callCount() { return this.#calls.length; }
  mockImplementation(implementation) { check.function(implementation, 'implementation'); this.#implementation = implementation; }
  mockImplementationOnce(implementation, onCall) {
    check.function(implementation, 'implementation');
    const next = this.#calls.length, call = onCall ?? next;
    check.integer(call, 'onCall', next);
    this.#once.set(call, implementation);
  }
  mockReturnValue(value) { this.mockImplementation(() => value); }
  mockResolvedValue(value) { this.mockImplementation(() => Promise.resolve(value)); }
  mockRejectedValue(error) { this.mockImplementation(() => Promise.reject(error)); }
  mockThrownValue(error) { this.mockImplementation(() => { throw error; }); }
  mockReturnValueOnce(value, onCall) { this.mockImplementationOnce(() => value, onCall); }
  mockResolvedValueOnce(value, onCall) { this.mockImplementationOnce(() => Promise.resolve(value), onCall); }
  mockRejectedValueOnce(error, onCall) { this.mockImplementationOnce(() => Promise.reject(error), onCall); }
  mockThrownValueOnce(error, onCall) { this.mockImplementationOnce(() => { throw error; }, onCall); }
  resetCalls() { this.#calls = []; }
  restore() { this.#restore?.(); this.#implementation = this.#original; this.#once.clear(); }
  static next(context) {
    const n = context.#calls.length, once = context.#once.get(n);
    context.#once.delete(n);
    if (once) return once;
    return n >= context.#times ? context.#original : context.#implementation;
  }
  static record(context, call) { context.#calls.push(call); }
}
const { next, record } = MockFunctionContext;
delete MockFunctionContext.next;
delete MockFunctionContext.record;
const mocked = (original, context) => new Proxy(original, {
  apply(target, self, args) {
    const run = next(context), call = { arguments: args, error: undefined, result: undefined, stack: new Error(), target: undefined, this: self };
    try { return (call.result = Reflect.apply(run, self, args)); } catch (error) { call.error = error; throw error; } finally { record(context, call); }
  },
  construct(target, args, newTarget) {
    const run = next(context), call = { arguments: args, error: undefined, result: undefined, stack: new Error(), target, this: undefined };
    try { return (call.result = call.this = Reflect.construct(run, args, newTarget?.mock === context ? target : newTarget)); } catch (error) { call.error = error; throw error; } finally { record(context, call); }
  },
  get(target, name, receiver) { return name === 'mock' ? context : Reflect.get(target, name, receiver); },
});
class MockPropertyContext {
  #object; #name; #original; #value; #accesses = []; #once = new Map();
  constructor(object, name, ...value) {
    this.#object = object;
    this.#name = name;
    this.#original = Object.getOwnPropertyDescriptor(object, name);
    if (!this.#original) throw check.invalidValue('propertyName', name, 'is not a property of the object');
    this.#value = value.length ? value[0] : object[name];
    const { configurable, enumerable, writable, set } = this.#original, constant = writable === false || (writable === undefined && !set);
    Object.defineProperty(object, name, {
      configurable, enumerable,
      get: () => this.#access('get', this.#value),
      set: (next) => { if (constant) throw check.invalidValue('propertyName', name, 'cannot be set'); this.#value = this.#access('set', next); },
    });
  }
  #access(type, value) {
    const n = this.#accesses.length;
    if (this.#once.has(n)) { value = this.#once.get(n); this.#once.delete(n); }
    this.#accesses.push({ type, value, stack: new Error() });
    return value;
  }
  get accesses() { return this.#accesses.slice(); }
  accessCount() { return this.#accesses.length; }
  mockImplementation(value) { if (!this.#original.writable && !this.#original.set) throw check.invalidValue('propertyName', this.#name, 'cannot be set'); this.#object[this.#name] = value; }
  mockImplementationOnce(value, onAccess) { const next = this.#accesses.length; onAccess ??= next; check.integer(onAccess, 'onAccess', next); this.#once.set(onAccess, value); }
  resetAccesses() { this.#accesses = []; }
  restore() { Object.defineProperty(this.#object, this.#name, this.#original); }
}

const APIS = ['setInterval', 'setTimeout', 'setImmediate', 'Date', 'scheduler.wait', 'AbortSignal.timeout'];
let faking = null; // there is one clock at a time
class MockTimers {
  #on = null; #now = 0; #timers = new Map(); #id = 0; #undo = [];
  enable(options = { __proto__: null, apis: APIS, now: 0 }) {
    if (faking) throw invalidState('MockTimers is already enabled!');
    check.object(options, 'options');
    const apis = options.apis ?? APIS, now = options.now ?? 0;
    check.array(apis, 'options.apis');
    apis.forEach((name, i) => { check.string(name, `options.apis[${i}]`); if (!APIS.includes(name)) throw check.invalidValue('options.apis', name, `option ${name} is not supported`); });
    this.#now = now instanceof real.Date ? now.getTime() : now;
    if (typeof this.#now !== 'number') { const bad = this.#now; this.#now = 0; throw check.invalidType('now', ['number', 'Date'], bad); }
    if (!(this.#now >= 0)) { const bad = this.#now; this.#now = 0; throw check.invalidValue('now', bad, 'must be a positive integer or a Date'); }
    this.#on = new Set(apis);
    faking = this;
    const timers = require('timers'), promises = require('timers/promises');
    const replace = (object, name, value) => {
      const before = Object.getOwnPropertyDescriptor(object, name); // none for a method of its class
      Object.defineProperty(object, name, { ...before, ...(before?.get ? { get: () => value } : { value, writable: true }), configurable: true });
      this.#undo.push(() => { if (before) Object.defineProperty(object, name, before); else delete object[name]; });
    };
    const both = (name, value) => { replace(globalThis, name, value); replace(timers, name, value); };
    const drop = (timer) => { this.#timers.delete(typeof timer === 'object' ? timer?.id : Number(timer)); };
    const promised = (kind) => (first, second, third) => {
      const [ms, value, options] = kind === 'setImmediate' ? [-1, first, second] : [first, second, third];
      return new Promise((resolve, reject) => {
        const signal = options?.signal, abort = () => { drop(timer); reject(signal.reason?.name === 'AbortError' ? signal.reason : Object.assign(new Error('The operation was aborted', { cause: signal.reason }), { name: 'AbortError', code: 'ABORT_ERR' })); };
        let timer;
        try { check.signal(signal, 'options.signal'); } catch (error) { return reject(error); }
        if (signal?.aborted) return abort();
        timer = this.#add(() => { signal?.removeEventListener('abort', abort); resolve(value); }, ms);
        signal?.addEventListener('abort', abort, { once: true });
      });
    };
    for (const [name, clear] of [['setTimeout', 'clearTimeout'], ['setInterval', 'clearInterval'], ['setImmediate', 'clearImmediate']]) {
      if (!this.#on.has(name)) continue;
      both(name, (callback, ms, ...args) => {
        check.function(callback, 'callback');
        if (name === 'setImmediate') return this.#add(() => callback(ms, ...args), -1);
        return this.#add(() => callback(...args), ms, name === 'setInterval');
      });
      both(clear, drop);
      if (name !== 'setInterval') replace(promises, name, promised(name));
    }
    if (this.#on.has('setInterval')) {
      const add = (...args) => this.#add(...args);
      replace(promises, 'setInterval', async function* (ms, value, options) {
        const signal = options?.signal, ready = [], gone = () => Object.assign(new Error('The operation was aborted', { cause: signal.reason }), { name: 'AbortError', code: 'ABORT_ERR' });
        if (signal?.aborted) throw gone();
        let wake;
        const timer = add(() => { ready.push(value); wake?.(); }, ms, true), abort = () => wake?.();
        signal?.addEventListener('abort', abort, { once: true });
        try {
          while (true) {
            if (!ready.length && !signal?.aborted) await new Promise((resolve) => { wake = resolve; });
            if (signal?.aborted) throw gone();
            yield ready.shift();
          }
        } finally { drop(timer); signal?.removeEventListener('abort', abort); }
      });
    }
    if (this.#on.has('scheduler.wait')) replace(promises.scheduler, 'wait', (ms, options) => promised('setTimeout')(ms, undefined, options));
    if (this.#on.has('AbortSignal.timeout')) {
      replace(AbortSignal, 'timeout', (ms) => {
        const controller = new AbortController();
        this.#add(() => controller.abort(new DOMException('The operation was aborted due to timeout', 'TimeoutError')), check.uint32(ms, 'delay'));
        return controller.signal;
      });
    }
    if (this.#on.has('Date')) {
      const now = () => this.#now;
      const Fake = function Date(...args) {
        if (!new.target) return new real.Date(now()).toString();
        return Reflect.construct(real.Date, args.length ? args : [now()], new.target === Fake ? real.Date : new.target);
      };
      for (const [name, property] of Object.entries(Object.getOwnPropertyDescriptors(real.Date))) if (name !== 'prototype') Object.defineProperty(Fake, name, { ...property, configurable: true });
      Object.defineProperties(Fake, { prototype: { value: real.Date.prototype }, now: { value: now, writable: true, configurable: true }, length: { value: 7, configurable: true }, isMock: { value: true }, toString: { value: () => 'function Date() { [native code] }' } });
      replace(globalThis, 'Date', Fake);
    }
  }
  #add(callback, ms, every = false) {
    ms = ms === -1 ? -1 : +ms >= 1 && +ms <= 0x7fffffff ? Math.trunc(ms) : 1;
    const id = ++this.#id, timer = { id, at: this.#now + ms, every: every ? ms : 0, callback, ref: () => timer, unref: () => timer, hasRef: () => true, refresh: () => { timer.at = this.#now + ms; if (!this.#timers.has(id)) this.#timers.set(id, timer); return timer; }, close: () => { this.#timers.delete(id); return timer; }, [Symbol.toPrimitive]: () => id, [Symbol.dispose]: () => { this.#timers.delete(id); } };
    this.#timers.set(id, timer);
    return timer;
  }
  #need() { if (!this.#on) throw invalidState('You should enable MockTimers first by calling the .enable function'); }
  #first() { let first; for (const timer of this.#timers.values()) if (!first || timer.at < first.at) first = timer; return first; }
  #until(end) {
    for (let timer; (timer = this.#first()) && timer.at <= end;) {
      this.#now = Math.max(this.#now, timer.at);
      if (timer.every) timer.at = this.#now + timer.every; else this.#timers.delete(timer.id);
      timer.callback();
    }
    this.#now = Math.max(this.#now, end);
  }
  tick(ms = 1) { this.#need(); if (ms < 0) throw check.invalidValue('time', 'positive integer', ms); this.#until(this.#now + ms); }
  runAll() { this.#need(); const last = Math.max(...[...this.#timers.values()].map((timer) => timer.at)); if (this.#timers.size) this.#until(Math.max(last, this.#now)); }
  setTime(ms = 0) { check.number(ms, 'time'); this.#need(); this.#now = ms; }
  reset() { if (!this.#on) return; for (const undo of this.#undo.reverse()) undo(); this.#undo = []; this.#timers.clear(); this.#on = null; this.#now = 0; faking = null; }
  [Symbol.dispose]() { this.reset(); }
}

const timesOf = ({ times = Infinity }) => { if (times !== Infinity) check.integer(times, 'options.times', 1); return times; };
class MockTracker {
  #all = []; #timers;
  get timers() { return (this.#timers ??= new MockTimers()); }
  #make(original, implementation, restore, times) {
    const context = new MockFunctionContext(original, implementation, restore, times);
    this.#all.push(context);
    return mocked(original, context);
  }
  fn(original = function () {}, implementation = original, options = {}) {
    if (original !== null && typeof original === 'object') { options = original; original = function () {}; implementation = original; } else if (implementation !== null && typeof implementation === 'object') { options = implementation; implementation = original; }
    check.function(original, 'original');
    check.function(implementation, 'implementation');
    check.object(options, 'options');
    return this.#make(original, implementation, undefined, timesOf(options));
  }
  method(object, name, implementation, options = {}) {
    if (object === null || (typeof object !== 'object' && typeof object !== 'function')) throw check.invalidType('object', 'Object', object);
    if (typeof name !== 'string' && typeof name !== 'symbol') throw check.invalidType('methodName', ['string', 'symbol'], name);
    if (implementation !== null && typeof implementation === 'object') { options = implementation; implementation = undefined; }
    check.object(options, 'options');
    const { getter = false, setter = false } = options;
    check.boolean(getter, 'options.getter');
    check.boolean(setter, 'options.setter');
    if (getter && setter) throw check.invalidValue('options.setter', setter, "cannot be used with 'options.getter'");
    let owner = object;
    while (owner && !Object.hasOwn(owner, name)) owner = Object.getPrototypeOf(owner);
    const property = owner && Object.getOwnPropertyDescriptor(owner, name), kind = getter ? 'get' : setter ? 'set' : 'value', original = property?.[kind];
    if (typeof original !== 'function') throw check.invalidValue('methodName', original, 'must be a method');
    implementation ??= original;
    check.function(implementation, 'implementation');
    if (Object.getOwnPropertyDescriptor(object, name)?.configurable === false) throw new TypeError(`Cannot redefine property: ${String(name)}`);
    const restore = () => { Object.defineProperty(object, name, property); };
    const mock = this.#make(original, implementation, restore, timesOf(options));
    Object.defineProperty(object, name, { ...property, configurable: true, [kind]: mock });
    return mock;
  }
  getter(object, name, implementation, options = {}) {
    if (implementation !== null && typeof implementation === 'object') { options = implementation; implementation = undefined; }
    if (options.getter === false) throw check.invalidValue('options.getter', false, 'cannot be false');
    return this.method(object, name, implementation, { ...options, getter: true });
  }
  setter(object, name, implementation, options = {}) {
    if (implementation !== null && typeof implementation === 'object') { options = implementation; implementation = undefined; }
    if (options.setter === false) throw check.invalidValue('options.setter', false, 'cannot be false');
    return this.method(object, name, implementation, { ...options, setter: true });
  }
  property(object, name, ...value) {
    if (object === null || (typeof object !== 'object' && typeof object !== 'function')) throw check.invalidType('object', 'Object', object);
    if (typeof name !== 'string' && typeof name !== 'symbol') throw check.invalidType('propertyName', ['string', 'symbol'], name);
    const context = new MockPropertyContext(object, name, ...value);
    this.#all.push(context);
    return new Proxy(object, { get: (target, key, receiver) => (key === 'mock' ? context : Reflect.get(target, key, receiver)) });
  }
  module() { throw Object.assign(new Error('bao has no mock.module of node:test yet; mock.module of bao:test is there in `bao test`'), { code: 'ERR_METHOD_NOT_IMPLEMENTED' }); }
  restoreAll() { for (const one of this.#all) one.restore(); }
  reset() { this.restoreAll(); this.#timers?.reset(); this.#all = []; }
}

// ---- Options: what --test-... asks for (host/main.cpp puts them in process.execArgv)

const { fs, path } = { get fs() { return require('fs'); }, get path() { return require('path'); } };
const asRegExp = (text, name) => {
  const [, source, flags] = /^\/(.*)\/([a-z]*)$/s.exec(text) ?? [, text, ''];
  try { return new RegExp(source, flags); } catch (error) { throw check.invalidValue(name, text, `is an invalid regular expression. ${error.message}`); }
};
// `(db || api) && !slow`; a tag may have * for anything. `and`, `or` and `not` are the same.
const tagFilter = (text, name) => {
  const tokens = [...text.matchAll(/\s*(&&|\|\||[!()]|[^\s&|!()]+|\S)/g)].map((m) => ({ text: m[1], at: m.index + m[0].length - m[1].length }));
  let at = 0;
  const is = (...all) => all.includes(tokens[at]?.text.toLowerCase()), bad = (why) => check.make(TypeError, 'ERR_INVALID_ARG_VALUE', `The argument '${name}' ${why} at position ${tokens[at]?.at ?? text.length}. Received ${inspect(text)}`);
  const unexpected = () => bad(`unexpected token '${tokens[at]?.text ?? 'EOF'}'`);
  const one = () => {
    if (is('!', 'not')) { at++; const what = one(); return (tags) => !what(tags); }
    if (is('(')) { at++; const what = either(); if (!is(')')) throw bad("expected ')'"); at++; return what; }
    if (at >= tokens.length || is('&&', '||', ')', 'and', 'or', '&', '|')) throw unexpected();
    const wanted = tokens[at++].text.toLowerCase(), match = new RegExp(`^${wanted.replace(/[.+?^${}()|[\]\\]/g, '\\$&').replaceAll('*', '.*')}$`, 's');
    return (tags) => tags.some((tag) => match.test(tag));
  };
  const both = () => { let left = one(); while (is('&&', 'and')) { at++; const before = left, right = one(); left = (tags) => before(tags) && right(tags); } return left; };
  const either = () => { let left = both(); while (is('||', 'or')) { at++; const before = left, right = both(); left = (tags) => before(tags) || right(tags); } return left; };
  const out = either();
  if (at < tokens.length) throw unexpected();
  return out;
};
const readFlags = (list) => {
  const all = (...names) => list.flatMap((one) => names.filter((name) => one.startsWith(`--${name}=`)).map((name) => one.slice(name.length + 3))), last = (...names) => all(...names).at(-1);
  const on = (name) => list.findLast((one) => one === `--${name}` || one === `--no-${name}`) === `--${name}`, number = (name) => { const text = last(name); return text === undefined ? undefined : Number(text); };
  return {
    names: all('test-name-pattern').map((one) => asRegExp(one, '--test-name-pattern')), skips: all('test-skip-pattern').map((one) => asRegExp(one, '--test-skip-pattern')),
    tagFilters: all('experimental-test-tag-filter'), only: on('test-only'), forbidOnly: on('test-forbid-only'), timeout: number('test-timeout'), concurrency: number('test-concurrency'),
    isolation: last('test-isolation', 'experimental-test-isolation'), reporters: all('test-reporter'), destinations: all('test-reporter-destination'), update: on('test-update-snapshots'), forceExit: on('test-force-exit'),
    shard: last('test-shard'), randomize: on('test-randomize'), seed: number('test-random-seed'), setup: last('test-global-setup'), rerun: last('test-rerun-failures'), watch: on('watch'),
  };
};
let readAlready;
const flags = () => (readAlready ??= readFlags(process.execArgv));
const isChild = process.env.NODE_TEST_CONTEXT === 'child-v8' || process.env.NODE_TEST_CONTEXT === 'child';

let warnedOfTags = false;
const tagsOf = (tags, outer) => {
  if (tags === undefined) return outer;
  check.array(tags, 'options.tags');
  const all = tags.map((tag, i) => {
    const name = `options.tags[${i}]`;
    check.string(tag, name);
    if (!tag) throw check.invalidValue(name, tag, 'must not be an empty string');
    if (/[\s&|!()*]/.test(tag)) throw check.invalidValue(name, tag, 'must not contain whitespace or any of &, |, !, (, ), *');
    if (/^(and|or|not)$/i.test(tag)) throw check.invalidValue(name, tag, 'must not be the reserved word "and", "or" or "not"');
    return tag.toLowerCase();
  });
  if (all.length && !warnedOfTags) { warnedOfTags = true; process.emitWarning('Test tags is an experimental feature and might change at any time', 'ExperimentalWarning'); }
  return Object.freeze([...new Set([...outer, ...all])]);
};

// ---- Snapshots: Node's files, `<test file>.snapshot`

let serializers = [(value) => JSON.stringify(value, null, 2)], snapshotPath = (file) => (file ? `${file}.snapshot` : null);
const functions = (list, name) => { check.array(list, name); list.forEach((one, i) => check.function(one, `${name}[${i}]`)); return list; };
const serialized = (value, list) => {
  try { for (const one of list) value = one(value); } catch (error) { throw invalidStateBy('The provided serializers did not generate a string.', error); }
  if (typeof value !== 'string') throw invalidState('The provided serializers did not generate a string.');
  return value;
};
const invalidStateBy = (text, cause) => Object.assign(invalidState(text), { cause });
const HOW = 'Missing snapshots can be generated by rerunning the command with the --test-update-snapshots flag.';
const inTemplate = (text) => text.replace(/[\\`]|\$\{/g, '\\$&');
const snapshots = new Map(); // by file: what is in it, and how often each test asked
const snapshotsOf = (file) => {
  let book = snapshots.get(file);
  if (book) return book;
  book = { exports: { __proto__: null }, times: new Map() };
  if (!flags().update) {
    try { require('vm').runInNewContext(fs.readFileSync(file, 'utf8'), { __proto__: null, exports: book.exports }, { filename: file }); } catch (error) {
      throw Object.assign(invalidStateBy(`Cannot read snapshot file '${file}.'${error.code === 'ENOENT' ? ` ${HOW}` : ''}`, error), { filename: file });
    }
  }
  snapshots.set(file, book);
  return book;
};
const writeSnapshots = () => {
  if (!flags().update) return;
  for (const [file, { exports }] of snapshots) {
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, Object.keys(exports).sort().map((name) => `exports[\`${inTemplate(name)}\`] = \`${inTemplate(exports[name])}\`;\n`).join('\n'));
  }
};
const snapshotAssertions = {
  snapshot(test, value, options = {}) {
    check.object(options, 'options');
    const { serializers: list = serializers } = options;
    functions(list, 'options.serializers');
    const file = snapshotPath(test.file);
    if (!file) throw invalidState('Invalid snapshot filename.');
    const book = snapshotsOf(file), n = (book.times.get(test.fullName) ?? 0) + 1, name = `${test.fullName} ${n}`, text = `\n${serialized(value, list)}\n`;
    book.times.set(test.fullName, n);
    if (flags().update) { book.exports[name] = text; return; }
    if (book.exports[name] === undefined) throw Object.assign(invalidState(`Snapshot '${name}' not found in '${file}.' ${HOW}`), { snapshot: name, filename: file });
    assert.strictEqual(text, book.exports[name]);
  },
  fileSnapshot(test, value, file, options = {}) {
    check.string(file, 'path');
    check.object(options, 'options');
    const { serializers: list = serializers } = options;
    functions(list, 'options.serializers');
    const text = serialized(value, list);
    if (flags().update) { fs.mkdirSync(path.dirname(path.resolve(file)), { recursive: true }); fs.writeFileSync(file, text); return; }
    let known;
    try { known = fs.readFileSync(file, 'utf8'); } catch (error) { throw Object.assign(invalidStateBy(`Cannot read snapshot file '${file}.'${error.code === 'ENOENT' ? ` ${HOW}` : ''}`, error), { filename: file }); }
    assert.strictEqual(text, known);
  },
};

// ---- What tests get

const customAssertions = new Map();
const COUNTED = Object.keys(assert).filter((name) => typeof assert[name] === 'function' && !/^(AssertionError|Assert|strict|CallTracker)$/.test(name));
const callsOf = (fn) => { if (typeof fn !== 'function' || !(fn.mock instanceof MockFunctionContext)) throw check.make(TypeError, 'ERR_INVALID_ARG_TYPE', `The "fn" argument must be mock function.${check.received(fn)}`); return fn.mock.calls; };
const wrongCalls = (message, operator, actual, expected) => new assert.AssertionError({ message, operator, actual, expected });
const withArguments = (calls, n, args) => {
  try { assert.deepStrictEqual(calls[n - 1].arguments, args); } catch (error) { error.message = error.message.replace(/^.*/, `Expected call ${n} of mock function to have been called with:`); throw error; }
};
const mockAssertions = {
  called(fn) { if (!callsOf(fn).length) throw wrongCalls('Expected mock function to have been called', 'called', 0); },
  callCount(fn, times) {
    const { length } = callsOf(fn);
    check.integer(times, 'times', 0);
    if (length !== times) throw wrongCalls(`Expected mock function to have been called ${times} times, but it was called ${length} times`, 'callCount', length, times);
  },
  lastCalledWith(fn, ...args) {
    const calls = callsOf(fn);
    if (!calls.length) throw wrongCalls('Expected mock function to have been called', 'lastCalledWith', 0);
    withArguments(calls, calls.length, args);
  },
  nthCalledWith(fn, n, ...args) {
    const calls = callsOf(fn);
    check.integer(n, 'n', 1);
    if (calls.length < n) throw wrongCalls(`Expected mock function to have been called at least ${n} times, but it was called ${calls.length} times`, 'nthCalledWith', calls.length, n);
    withArguments(calls, n, args);
  },
};
const assertionsOf = (test) => {
  const out = { __proto__: null };
  for (const [name, run] of [...COUNTED.map((name) => [name, assert[name]]), ...Object.entries(snapshotAssertions).map(([name, run]) => [name, (...args) => run(test, ...args)]), ...Object.entries(mockAssertions), ...customAssertions]) {
    out[name] = (...args) => { test.asserted(); return Reflect.apply(run, test.context, args); };
  }
  // Its message has the call as it stands in the program.
  if (!customAssertions.has('ok')) out.ok = function ok(...args) { test.asserted(); globalThis.__bao_internal.truthy(ok, args); };
  return out;
};
class SuiteContext {
  #suite;
  constructor(suite) { this.#suite = suite; }
  get name() { return this.#suite.name; }
  get fullName() { return this.#suite.fullName; }
  get filePath() { return this.#suite.file; }
  get signal() { return this.#suite.signal; }
  get passed() { return this.#suite.passed; }
  get error() { return this.#suite.error; }
  get tags() { return this.#suite.tags; }
  get attempt() { return 0; }
  diagnostic(message) { this.#suite.diagnostics.push({ message, level: 'info' }); }
}
class TestContext {
  #test; #assert; #mock;
  constructor(test) { this.#test = test; }
  get name() { return this.#test.name; }
  get fullName() { return this.#test.fullName; }
  get filePath() { return this.#test.file; }
  get signal() { return this.#test.signal; }
  get passed() { return this.#test.passed; }
  get error() { return this.#test.error; }
  get tags() { return this.#test.tags; }
  get attempt() { return 0; }
  get workerId() { return Number(process.env.NODE_TEST_WORKER_ID) || undefined; }
  get assert() { return (this.#assert ??= assertionsOf(this.#test)); }
  get mock() { return (this.#mock ??= this.#test.mock = new MockTracker()); }
  diagnostic(message) { this.#test.diagnostics.push({ message, level: 'info' }); }
  log(message) { this.#test.diagnostics.push({ message, level: 'info' }); }
  plan(count, options) { this.#test.setPlan(count, options); }
  runOnly(value) { if (value && this.#test.harness.options.forbidOnly) this.#test.harness.forbid('runOnly()'); this.#test.runOnly = !!value; }
  skip(message) { this.#test.skipped = typeof message === 'string' ? message : true; }
  todo(message) { this.#test.todo = typeof message === 'string' ? message : true; }
  test(...args) { this.#test.planned?.(); return this.#test.add(false, ...args); }
  before(body, options) { this.#test.hook('before', body, options); }
  after(body, options) { this.#test.hook('after', body, options); }
  beforeEach(body, options) { this.#test.hook('beforeEach', body, options); }
  afterEach(body, options) { this.#test.hook('afterEach', body, options); }
  waitFor(condition, options = {}) {
    check.function(condition, 'condition');
    if (options === null || typeof options !== 'object') throw check.invalidType('options', 'object', options);
    const { interval = 50, timeout = 1000 } = options;
    check.number(interval, 'options.interval');
    check.number(timeout, 'options.timeout');
    return new Promise((resolve, reject) => {
      let cause, over = false, timer;
      const limit = real.setTimeout(() => { over = true; real.clearTimeout(timer); reject(Object.assign(new Error('waitFor() timed out'), cause !== undefined && { cause })); }, timeout);
      const attempt = async () => {
        try { const value = await condition(); if (!over) { over = true; real.clearTimeout(limit); resolve(value); } } catch (error) { cause = error; if (!over) timer = real.setTimeout(attempt, interval); }
      };
      attempt();
    });
  }
}

// ---- Running

const within = async (body, ms, signal, what) => {
  if (!(ms < Infinity) && !signal) return body();
  let timer, abort;
  const stopped = new Promise((resolve, reject) => {
    if (ms < Infinity) timer = real.setTimeout(() => reject(failure(`${what} timed out after ${ms}ms`, 'testTimeoutFailure')), ms);
    abort = () => reject(signal.reason instanceof Error && signal.reason.failureType ? signal.reason : failure(signal.reason ?? 'The operation was aborted', 'testAborted'));
    if (signal?.aborted) abort(); else signal?.addEventListener('abort', abort, { once: true });
  });
  try { return await Promise.race([stopped, signal?.aborted ? undefined : body()]); } finally { real.clearTimeout(timer); signal?.removeEventListener('abort', abort); }
};
// Calls a function that may take a callback after its context.
const call = (body, self, context) => {
  if (body.length < 2) return Reflect.apply(body, self, [context]);
  return new Promise((resolve, reject) => {
    let called = 0;
    const done = (error) => { if (called++) { if (called === 2) process.nextTick(() => { throw failure('callback invoked multiple times', 'multipleCallbackInvocations'); }); return; } if (error) reject(error); else resolve(); };
    const result = Reflect.apply(body, self, [context, done]);
    if (typeof result?.then === 'function') { called++; result.then(() => {}, () => {}); reject(failure('passed a callback but also returned a Promise', 'callbackAndPromisePresent')); }
  });
};
// The engine gives the bracket of a call; Node the last name before it.
let linesOf = {};
const nameBefore = (file, line, column) => {
  if (linesOf.file !== file) { let text = ''; try { text = fs.readFileSync(file, 'utf8'); } catch { /* it is only a place */ } linesOf = { file, lines: text.split('\n') }; }
  const text = linesOf.lines[line - 1];
  return text?.[column - 1] === '(' ? /[\w$]*$/.exec(text.slice(0, column - 1)).index + 1 : column;
};
const placeOf = () => {
  for (const line of new Error().stack.split('\n')) { const found = /@?(?:file:\/\/(?:\/(?=[A-Za-z]:))?)?((?:[A-Za-z]:[/\\]|\/).*):(\d+):(\d+)$/.exec(line); if (found) return { file: system.native(found[1]), line: Number(found[2]), column: nameBefore(found[1], Number(found[2]), Number(found[3])) }; }
  return {};
};
// tracing:node.test:start, :end and :error, for those that listen.
let channels;
const traced = (test, run) => {
  if (!channels) { const { channel } = require('diagnostics_channel'); channels = Object.fromEntries(['start', 'end', 'error'].map((name) => [name, channel(`tracing:node.test:${name}`)])); }
  const { start, end, error: wrong } = channels;
  if (!start.hasSubscribers && !end.hasSubscribers && !wrong.hasSubscribers) return run();
  const data = { name: test.name, nesting: test.nesting, file: test.file, type: test.suite ? 'suite' : 'test' };
  return start.runStores(data, async () => {
    try { return await run(); } catch (error) { data.error = error?.cause ?? error; wrong.publish(data); throw error; } finally { end.publish(data); }
  });
};

const CANCELLED = ['cancelledByParent', 'testAborted', 'testTimeoutFailure'];
// The events of a run, as a stream of { type, data } and by their names.
class TestsStream extends require('stream').Readable {
  constructor() { super({ objectMode: true, highWaterMark: Number.MAX_SAFE_INTEGER }); }
  _read() {}
}
// Mulberry32: the same numbers for the same seed.
const generator = (seed) => () => { seed = (seed + 0x6d2b79f5) >>> 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t ^= t + Math.imul(t ^ (t >>> 7), 61 | t); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
// One run: its tests, what it counts and where it reports.
class Harness {
  ids = 0; held = 0; stream = null; direct = null; onlyUsed = false; current = new Set();
  constructor(options) {
    this.options = options;
    this.zero();
    const { names, skips, tagFilters, seed } = options;
    this.tagFilters = tagFilters.map((one, i) => tagFilter(one, `--experimental-test-tag-filter[${i}]`));
    this.filtering = !!(names.length || skips.length || tagFilters.length || options.only);
    this.random = seed !== undefined;
    this.root = new Test(null, false, '<root>', {}, null, this);
    this.root.context = new TestContext(this.root);
  }
  zero() {
    this.counts = { tests: 0, suites: 0, passed: 0, failed: 0, cancelled: 0, skipped: 0, todo: 0, topLevel: 0 };
    this.success = true;
  }
  emit(type, data) {
    this.direct?.({ type, data });
    if (!this.stream) return;
    this.stream.emit(type, data);
    this.stream.push({ type, data });
  }
  diagnostic(message, level = 'info', nesting = 0) { this.emit('test:diagnostic', { __proto__: null, nesting, message, level }); }
  count({ suite, skip, todo, failureType, pass, nesting }) {
    const { counts } = this;
    if (nesting === 0) counts.topLevel++;
    if (suite) counts.suites++;
    else { counts.tests++; counts[skip !== undefined ? 'skipped' : todo !== undefined ? 'todo' : CANCELLED.includes(failureType) ? 'cancelled' : pass ? 'passed' : 'failed']++; }
    if (!pass && todo === undefined && skip === undefined) this.success = false;
  }
  // Nothing hides it that a test asked to be the only one: no filter, no `todo`, no `expectFailure`.
  forbid(what) {
    const text = `${what} is not allowed when forbidOnly is enabled`;
    this.success = false;
    this.root.diagnostics.push({ message: text, level: 'info' });
    process.exitCode = 1;
    throw failure(text);
  }
  // Whether a filter leaves the test in: by itself, or for what is in it.
  chooses(test) {
    const { names, skips } = this.options, { tagFilters } = this;
    const matches = (one, list) => { for (let at = one; at?.parent; at = at.parent) if (list.some((re) => new RegExp(re).test(at.name) || new RegExp(re).test(at.path))) return true; return false; };
    const only = () => {
      if (!this.options.only) return true;
      for (let at = test; at.parent; at = at.parent) {
        if (at.only) return !(at === test && test.suite && !test.shown) || !test.hasOnly();
        if (at.parent.context && !at.parent.suite && at.parent.parent && !at.parent.runOnly) return true;
        if (at !== test && at.hasOnly()) return false;
      }
      return false;
    };
    return (!names.length || matches(test, names)) && !(skips.length && matches(test, skips)) && tagFilters.every((one) => one(test.tags)) && only();
  }
  finish() { // when all has run
    const { root, counts } = this, ms = performance.now() - root.startedAt;
    root.flush();
    this.emit('test:plan', { __proto__: null, nesting: 0, count: counts.topLevel, ...(this.file && { file: this.file, line: 1, column: 1 }) });
    for (const { message, level } of root.diagnostics.splice(0)) this.diagnostic(message, level);
    for (const [name, n] of [['tests', counts.tests], ['suites', counts.suites], ['pass', counts.passed], ['fail', counts.failed], ['cancelled', counts.cancelled], ['skipped', counts.skipped], ['todo', counts.todo], ['duration_ms', Number(ms.toFixed(6))]]) this.diagnostic(`${name} ${n}`);
    this.emit('test:summary', { __proto__: null, success: this.success, counts: { ...counts }, duration_ms: ms, file: this.file });
    writeSnapshots();
  }
  end() { this.stream?.push(null); }
}

// `expectFailure`: true, a reason, what the error must match, or { label, match }.
const expectation = (given) => {
  if (given === undefined || given === null || given === false) return undefined;
  if (typeof given === 'string') return { label: given };
  if (typeof given === 'function' || given instanceof RegExp) return { match: given };
  if (typeof given !== 'object') return {};
  return Object.keys(given).every((key) => key === 'label' || key === 'match') ? { label: given.label, match: given.match } : { match: given };
};

class Test {
  children = []; hooks = { before: [], after: [], beforeEach: [], afterEach: [] }; diagnostics = []; passed = false; error = null; shown = 0; order = []; next = 0; runOnly = false;
  #queue = []; #active = 0; #empty = []; #controller; #outer; #begun; #started = false;
  constructor(parent, suite, name, options, body, harness = parent.harness) {
    Object.assign(this, { harness, parent, suite, name, body, only: options.only, todo: options.todo === true || typeof options.todo === 'string' ? options.todo : undefined, skipped: options.skip === true || typeof options.skip === 'string' ? options.skip : undefined,
      timeout: options.timeout ?? (!parent?.parent ? (suite || !parent ? Infinity : harness.options.timeout ?? Infinity) : suite ? Infinity : parent.suite && parent.timeout === Infinity ? harness.options.timeout ?? Infinity : parent.timeout), expected: expectation(options.expectFailure) ?? parent?.expected });
    if (this.todo === undefined && parent?.todo !== undefined) this.todo = true;
    this.tags = tagsOf(options.tags, parent?.tags ?? Object.freeze([]));
    this.nesting = parent?.parent ? parent.nesting + 1 : 0;
    this.id = harness.ids++;
    if (harness.random) this.draw = generator(harness.options.seed);
    this.#outer = options.signal ?? parent?.outer;
    const { concurrency = parent?.limit ?? 1 } = options;
    this.limit = concurrency === true ? (suite ? Infinity : Math.max(require('os').availableParallelism() - 1, 1)) : concurrency === false || concurrency === null ? 1 : concurrency;
    const place = parent ? options.place ?? placeOf() : {};
    this.file = parent?.file ?? place.file ?? process.argv[1];
    this.place = { __proto__: null, line: place.line, column: place.column, file: place.file };
    if (options.plan !== undefined) this.setPlan(options.plan);
    this.done = new Promise((resolve) => { this.finished = resolve; });
  }
  get outer() { return this.#outer; }
  get signal() { return (this.#controller ??= new AbortController()).signal; }
  get fullName() { return this.parent?.parent ? `${this.parent.fullName} > ${this.name}` : this.name; }
  get path() { return this.parent?.parent ? `${this.parent.path} ${this.name}` : this.name; }
  get begun() { return !!this.#begun; }
  hasOnly() { return this.children.some((child) => child.only || child.hasOnly()); }
  get filtered() { return this.harness.filtering && !this.harness.chooses(this) && !this.children.some((child) => !child.filtered); }
  hook(kind, body = () => {}, options = {}) {
    check.function(body, 'fn');
    const place = placeOf(), hook = { name: `hook "${kind}"`, place, timeout: options?.timeout ?? Infinity, signal: options?.signal, body: function (...args) { return inHook.run(hook, () => Reflect.apply(body, this, args)); } };
    Object.defineProperty(hook.body, 'length', { value: body.length });
    this.hooks[kind].push(hook);
    if (kind === 'before' && this.context && !this.suite && (this.parent || this.harness.eager)) hook.early = within(() => call(hook.body, this.context, this.context), hook.timeout, hook.signal, 'hook').catch((error) => { if (!this.parent) this.beforeError = failure(error, 'hookFailed'); this.failWith(failure(error, 'hookFailed')); });
  }
  setPlan(count, options) {
    if (this.plan !== undefined) throw failure('cannot set plan more than once');
    check.uint32(count, 'count');
    if (options !== undefined && (options === null || typeof options !== 'object')) throw check.invalidType('options', 'object', options);
    if (!['undefined', 'boolean', 'number'].includes(typeof options?.wait)) throw check.invalidType('options.wait', ['boolean', 'number'], options.wait);
    this.plan = count;
    this.count = 0;
    this.planWait = options?.wait;
    this.planned = this.asserted;
  }
  asserted() { if (this.plan === undefined) return; this.count++; if (this.count === this.plan) this.reached?.(); }
  add(suite, name, options, body, more) {
    if (typeof name === 'function') [name, options, body] = [undefined, {}, name];
    else if (name !== null && typeof name === 'object') [name, options, body] = [undefined, name, options];
    else if (typeof options === 'function') [options, body] = [{}, options];
    options = { ...options, ...more };
    name = options.name ?? name;
    body = options.fn ?? body;
    if (options.concurrency !== undefined && options.concurrency !== null && typeof options.concurrency !== 'boolean') { if (typeof options.concurrency !== 'number') throw check.invalidType('options.concurrency', ['boolean', 'number'], options.concurrency); check.uint32(options.concurrency, 'options.concurrency', true); }
    if (options.timeout !== undefined && options.timeout !== null && options.timeout !== Infinity) check.number(options.timeout, 'options.timeout', 0, 0x7fffffff);
    check.signal(options.signal, 'options.signal');
    const { expectFailure: expected } = options;
    if (expected !== null && typeof expected === 'object' && !(expected instanceof RegExp) && !Object.keys(expected).length && Object.getPrototypeOf(expected) === Object.prototype) throw check.invalidValue('options.expectFailure', expected, 'must not be an empty object');
    if (body !== undefined && typeof body !== 'function') throw check.invalidType('fn', 'function', body);
    const test = new Test(this, suite, String(name || body?.name || '<anonymous>'), options, body ?? (() => {}));
    return this.take(test);
  }
  take(test) {
    const { harness } = this;
    if (harness.options.forbidOnly && test.only) harness.forbid('The only option');
    if (test.only) harness.onlyUsed = true;
    if (this.over) {
      test.error = failure('test could not be started because its parent finished', 'parentAlreadyFinished');
      test.end();
      return Promise.resolve();
    }
    this.children.push(test);
    if (!harness.random) this.order.push(test);
    if (test.suite && !test.skipped && !test.error) {
      const context = (test.context = new SuiteContext(test));
      // A suite declares its tests at once. They wait until it is its turn.
      try {
        const declared = running.run(test, () => Reflect.apply(test.body, context, [context]));
        test.declared = Promise.resolve(declared).catch((error) => { test.failWith(failure(error)); });
        if (typeof declared?.then !== 'function') test.declared = null;
      } catch (error) { test.failWith(failure(error)); }
    }
    this.#queue.push(test);
    if (this.parent ? !this.suite || this.#begun : this.started) {
      if (!test.declared || !harness.filtering) this.#announce(test);
      if (harness.random) queueMicrotask(() => this.pump()); else this.pump();
    }
    return test.done.then(() => undefined);
  }
  #announce(test) {
    if (test.announced || test.filtered) return;
    test.announced = true;
    this.harness.emit('test:enqueue', test.about());
  }
  about() { return { __proto__: null, nesting: this.nesting, name: this.name, type: this.suite ? 'suite' : 'test', testId: this.id, tags: this.tags, ...this.place }; }
  // The tests of a suite that waits do not begin before it.
  pump() {
    if (this.suite && !this.#begun) return;
    while (this.#queue.length && this.#active < this.limit) {
      const test = this.#queue.splice(this.draw && this.#queue.length > 1 ? Math.floor(this.draw() * this.#queue.length) : 0, 1)[0];
      if (this.harness.random) this.order.push(test);
      if (!test.declared || !this.harness.filtering) this.#announce(test);
      this.#active++;
      this.#launch(test).then(() => { this.#active--; if (this.#queue.length) this.pump(); else if (!this.#active) for (const resolve of this.#empty.splice(0)) resolve(); });
    }
  }
  async #launch(test) {
    if (this.harness.filtering && test.declared) { await test.declared; test.declared = null; this.#announce(test); }
    if (test.filtered) { test.left = test.over = true; test.finished(); this.harness.root.flush(); return; }
    if (this.over) return;
    this.harness.emit('test:dequeue', test.about());
    await test.run();
  }
  async drained() { while (this.#queue.length || this.#active) await new Promise((resolve) => this.#empty.push(resolve)); }
  begin() {
    this.#begun = true;
    if (!this.harness.random && this.limit > 1) for (const test of this.#queue) if (!test.declared || !this.harness.filtering) this.#announce(test);
    this.pump();
  }
  failWith(error) { this.error ??= error; }
  async runHooks(kind, context) { for (const hook of this.hooks[kind]) { if (hook.early) { await hook.early; continue; } await within(() => running.run(this, () => call(hook.body, this.context && !/Each$/.test(kind) ? this.context : context, /Each$/.test(kind) ? context : this.context ?? context)), hook.timeout, hook.signal, 'hook'); } }
  async around(kind) { // outer hooks first
    const all = [];
    for (let at = this.parent; at; at = at.parent) all.unshift(at);
    for (const one of all) { try { await one.runHooks(kind, this.context); } catch (error) { throw error?.failureType ? error : failure(error, 'hookFailed'); } }
  }
  async ready() { // `before` of the suites around this one
    if (this.parent && !this.parent.parent) this.parent.beforeDone ??= this.parent.runHooks('before', undefined);
    await this.parent?.beforeDone;
    if (this.parent && !this.parent.parent && this.parent.beforeError) throw this.parent.beforeError;
  }
  async run() {
    this.startedAt = performance.now();
    this.context ??= this.suite ? new SuiteContext(this) : new TestContext(this);
    this.harness.current.add(this);
    await running.run(this, async () => {
      try {
        if (this.skipped) return;
        await this.ready();
        if (this.suite) {
          await traced(this, async () => {
            await this.declared;
            if (this.error) throw this.error;
            this.beforeDone = this.runHooks('before', this.context).catch((error) => { throw failure(error, 'hookFailed'); });
            await this.beforeDone;
            await within(async () => { this.begin(); await this.drained(); }, this.timeout, this.#outer, 'test');
          });
        } else {
          let hooked = false;
          try {
            await this.around('beforeEach');
            hooked = true;
            if (!this.skipped) await traced(this, () => within(async () => {
              await call(this.body, this.context, this.context);
              await this.drained();
              if (this.planWait && this.count < this.plan) await within(() => new Promise((resolve) => { this.reached = resolve; }), this.planWait === true ? Infinity : this.planWait, undefined, 'plan').catch(() => {});
            }, this.timeout, this.#outer, 'test'));
            if (this.plan !== undefined && this.count !== this.plan) throw failure(`plan expected ${this.plan} assertions but received ${this.count}`, 'testCodeFailure');
          } catch (error) { this.failWith(error?.code === 'ERR_TEST_FAILURE' ? error : failure(error)); }
          this.passed = !this.error;
          if (hooked) await this.around('afterEach');
        }
      } catch (error) { this.failWith(error?.code === 'ERR_TEST_FAILURE' ? error : failure(error)); }
      if (!this.skipped || this.hooks.after.length) {
        this.passed = !this.error;
        try { await this.runHooks('after', this.context); } catch (error) { this.failWith(failure(error, 'hookFailed')); }
      }
    });
    this.end();
  }
  end() {
    if (this.over) return;
    this.over = true;
    this.harness.current.delete(this);
    this.mock?.reset();
    // What it did not wait for.
    this.harness.held++;
    for (const child of this.children) if (!child.over) { if (child.filtered) { child.left = child.over = true; child.finished(); continue; } child.failWith(failure('test did not finish before its parent and was cancelled', 'cancelledByParent')); child.end(); }
    for (const child of this.children) if (!this.order.includes(child)) this.order.push(child);
    this.harness.held--;
    const bad = this.children.filter((child) => !child.left && child.error && !child.todo);
    if (bad.length) this.failWith(failure(`${bad.length} subtest${bad.length > 1 ? 's' : ''} failed`, 'subtestsFailed'));
    this.#expect();
    this.passed = !this.error || !!this.todo;
    this.ms = this.startedAt === undefined ? 0 : performance.now() - this.startedAt;
    this.#controller?.abort();
    this.finished();
    if (this.parent) {
      if (!this.noted) this.harness.emit('test:complete', { ...this.result(), details: { ...this.details(), passed: !this.error } });
      this.harness.root.flush();
    }
  }
  details() { return { __proto__: null, duration_ms: Number((this.ms ?? 0).toFixed(6)), type: this.suite ? 'suite' : 'test', ...(this.error && { error: this.error }) }; }
  result() {
    const { skipped, todo, expected } = this, given = expected?.label;
    return { __proto__: null, name: this.name, nesting: this.nesting, testNumber: this.number, testId: this.id, tags: this.tags, details: this.details(), ...this.place,
      ...(skipped !== undefined ? { skip: skipped } : todo !== undefined ? { todo } : expected && { expectFailure: typeof given === 'string' && given ? given : true }) };
  }
  // Tests are told of in the order they were declared in, each as soon as those before it are over.
  flush() {
    if (this.harness.held) return;
    for (; this.next < this.order.length; this.next++) {
      const test = this.order[this.next];
      if (!test.over) { test.flush(); return; }
      if (!test.left) test.tell();
    }
  }
  begins() {
    if (this.#started || !this.parent) return;
    this.#started = true;
    this.parent.begins();
    this.harness.emit('test:start', { __proto__: null, nesting: this.nesting, name: this.name, testId: this.id, tags: this.tags, ...this.place });
  }
  tell() {
    this.flush();
    this.number = ++this.parent.shown;
    this.begins();
    if (this.shown) this.harness.emit('test:plan', { __proto__: null, nesting: this.nesting + 1, count: this.shown, ...this.place });
    const result = this.result();
    this.harness.count({ suite: this.suite, skip: this.skipped, todo: this.todo, failureType: this.error?.failureType, pass: !this.error, nesting: this.nesting });
    this.harness.emit(this.error ? 'test:fail' : 'test:pass', result);
    for (const { message, level } of this.diagnostics) this.harness.diagnostic(message, level, this.nesting);
  }
  #expect() {
    const { expected } = this;
    if (!expected || this.skipped || !this.parent) return;
    if (!this.error) { if (!this.suite || !this.children.length) this.error = failure('test was expected to fail but passed', 'expectedFailure'); return; }
    const { match } = expected;
    if (match !== undefined) {
      const { cause } = this.error;
      try { assert.throws(() => { throw cause === undefined ? this.error : cause; }, match); } catch (error) { this.error = failure('The test failed, but the error did not match the expected validation', 'testCodeFailure'); this.error.cause = error; return; }
    }
    this.error = null;
  }
}

// ---- A file that is run directly: `bao file.test.mjs`, also by run() in a process of its own

let mine, root = null;
const theRoot = () => {
  if (root) return root;
  mine = new Harness(flags());
  return (root = mine.root);
};
const MARK = Buffer.from('\0\x01bao:test\x01\0');
// Errors go to the process outside with all that reporters show.
const packed = (value, depth = 0) => {
  if (Error.isError(value) && depth < 8) {
    const own = {};
    for (const key of Object.getOwnPropertyNames(value)) if (!['name', 'message', 'stack', 'line', 'column', 'sourceURL'].includes(key) && typeof value[key] !== 'function') own[key] = packed(value[key], depth + 1);
    return { __error: { name: value.name, message: value.message, stack: value.stack, own } };
  }
  try { require('v8').serialize(value); return value; } catch { return inspect(value); }
};
const unpacked = (value) => {
  if (value === null || typeof value !== 'object' || !value.__error) return value;
  const { name, message, stack, own } = value.__error, error = new ({ TypeError, RangeError, SyntaxError, ReferenceError, EvalError, URIError }[name] ?? Error)(message), hidden = (key, value) => Object.defineProperty(error, key, { value, writable: true, configurable: true, enumerable: false });
  hidden('stack', stack);
  if (error.name !== name) hidden('name', name);
  for (const key of Object.keys(own)) if (key === 'cause') hidden(key, unpacked(own[key])); else error[key] = unpacked(own[key]);
  return error;
};
const writeAll = (bytes) => {
  for (let at = 0; at < bytes.length;) try { at += fs.writeSync(1, bytes, at); } catch (error) { if (error.code !== 'EAGAIN') return; Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 1); }
};
const toOutside = ({ type, data }) => {
  data = { ...data };
  if (data.details?.error) data.details = { ...data.details, error: packed(data.details.error) };
  const body = require('v8').serialize({ type, data }), size = Buffer.alloc(4);
  size.writeUInt32LE(body.length);
  writeAll(Buffer.concat([MARK, size, body]));
};
const BUILT_IN = ['spec', 'tap', 'dot', 'junit', 'lcov'];
const reportTo = async (stream, reporters, destinations) => {
  if (!reporters.length && !destinations.length) { reporters = ['spec']; destinations = ['stdout']; }
  if (reporters.length === 1 && !destinations.length) destinations = ['stdout'];
  if (reporters.length !== destinations.length) throw check.make(TypeError, 'ERR_INVALID_ARG_VALUE', `The argument '--test-reporter' must match the number of specified '--test-reporter-destination'. Received ${inspect(reporters)}`);
  const made = [];
  for (const name of reporters) {
    let reporter;
    if (BUILT_IN.includes(name)) reporter = require('node:test/reporters')[name];
    else {
      const from = require('module').createRequire(path.join(process.cwd(), '_'));
      let url = name;
      if (!/^(file|data|node):/.test(name)) try { url = require('url').pathToFileURL(from.resolve(name)).href; } catch (error) { throw check.make(Error, 'ERR_MODULE_NOT_FOUND', `Cannot find package '${name}' imported from ${process.cwd()}/`); }
      const loaded = await import(url);
      reporter = loaded.default ?? loaded;
    }
    if (typeof reporter === 'function' && Object.getOwnPropertyDescriptor(reporter.prototype ?? {}, 'constructor')) reporter = new reporter();
    if (typeof reporter !== 'function' && typeof reporter?.pipe !== 'function') throw check.invalidType('Reporter', ['function', 'stream.Duplex'], reporter);
    made.push(reporter);
  }
  return Promise.all(made.map((reporter, i) => {
    const name = destinations[i], standard = { stdout: process.stdout, stderr: process.stderr }[name], out = standard ?? fs.createWriteStream(name), text = stream.compose(reporter);
    text.on('error', (error) => { process.stderr.write(`Emitted 'error' event on Duplex instance at:\n${inspect(error)}\n`); process.exit(7); });
    text.pipe(out);
    return new Promise((resolve) => { if (standard) text.on('end', resolve); else out.on('close', resolve); });
  }));
};
globalThis.__bao_internal.reportTests = reportTo; // js/bao/runner.js
const fatal = (error) => { process.stderr.write(`${error?.stack && !String(error.stack).startsWith(String(error.name)) ? `${error.name}${error.code ? ` [${error.code}]` : ''}: ${error.message}\n` : ''}${error?.stack ?? inspect(error)}\n`); process.exit(7); };

let summed = false, idle = false, reported = null;
const summary = () => {
  if (summed || root.startedAt === undefined) return;
  summed = true;
  if (!mine.success) process.exitCode = 1;
  mine.finish();
  mine.end();
  if (flags().forceExit) Promise.resolve(reported).then(() => process.exit());
};
const settle = async () => { // the hooks of the file, when all that it declared has run
  if (idle) return;
  idle = true;
  try { await root.beforeDone; await root.runHooks('after', undefined); } catch (error) { outsideOf(root, error); }
  if (channels?.start.hasSubscribers || channels?.end.hasSubscribers) channels.start.runStores({ name: '<root>', nesting: 0, file: root.file, type: 'test' }, () => channels.end.publish({ name: '<root>', nesting: 0, file: root.file, type: 'test' }));
};
// Something failed that is no test's: the file does.
const outsideOf = (root, error) => {
  const { harness } = root, test = new Test(root, false, root.file ?? '<root>', { place: { file: root.file, line: 1, column: 1 } }, null);
  test.error = failure(error, 'hookFailed');
  root.order.push(test);
  harness.success = false;
  test.over = true;
  test.ms = performance.now() - root.startedAt;
  root.flush();
};
const inBaoTest = globalThis.__bao_internal.testFile;
// Errors outside of the functions fail the test that they come from.
const listenForErrors = (harness) => {
  const listener = (event) => (error) => {
    const test = running.getStore() ?? (harness.current.size === 1 ? [...harness.current][0] : undefined);
    if (test?.parent && !test.over) { test.failWith(failure(error, event)); test.stop?.(); return; }
    const from = inHook.getStore() ?? (test?.parent && { name: `"${test.name}"`, place: test.place });
    const text = from ? `Error: Test ${from.name}${from.place.file ? ` at ${path.relative(process.cwd(), from.place.file)}:${from.place.line}:${from.place.column}` : ''} generated asynchronous activity after the test ended. This activity created the error "${error}" and would have caused the test to fail, but instead triggered an ${event} event.`
      : `Error: A resource generated asynchronous activity after the test ended. This activity created the error "${error}" which triggered an ${event} event, caught by the test runner.`;
    harness.root.diagnostics.push({ message: text, level: 'warn' });
    if (!from) process.stderr.write(`${inspect(error)}\n`);
    harness.success = false;
    process.exitCode = 1;
  };
  const all = ['uncaughtException', 'unhandledRejection'].map((event) => [event, listener(event)]);
  for (const [event, run] of all) process.on(event, run);
  return () => { for (const [event, run] of all) process.removeListener(event, run); };
};
const start = () => {
  theRoot();
  if (root.startedAt !== undefined) return;
  root.startedAt = performance.now();
  if (isChild) { mine.file = process.argv[1]; mine.direct = toOutside; } else {
    const { reporters, destinations } = flags();
    if (!destinations.length && (!reporters.length || (reporters.length === 1 && reporters[0] === 'spec'))) {
      // At once, so that it is there before the program can end.
      const { SpecText } = { SpecText: require('node:test/reporters').spec() };
      mine.direct = (event) => { const text = SpecText.text(event); if (text) process.stdout.write(text); };
    } else { mine.stream = new TestsStream(); mine.stream.on('error', () => {}); reported = reportTo(mine.stream, reporters, destinations); reported.catch(fatal); }
  }
  const stopErrors = listenForErrors(mine), idling = () => {
    // Nothing is left that could end these.
    const waiting = [...mine.current].reverse();
    if (waiting.length) for (const test of waiting) { if (test.over) continue; test.failWith(failure('Promise resolution is still pending but the event loop has already resolved', 'cancelledByParent')); test.end(); }
    else if (!idle) settle().then(summary); else summary();
  };
  process.on('beforeExit', idling);
  process.on('exit', () => { stopErrors(); process.removeListener('beforeExit', idling); if (summed) return; for (const test of [...mine.current].reverse()) if (!test.over) { test.failWith(failure('Promise resolution is still pending but the event loop has already resolved', 'cancelledByParent')); test.end(); } summary(); });
  real.setImmediate(async () => {
    root.started = true;
    if (!root.children.length && !root.hooks.before.length && !root.hooks.after.length) { /* only hooks */ }
    root.begin();
    await root.drained();
    if (root.hooks.after.length || flags().forceExit) { await new Promise((resolve) => real.setImmediate(resolve)); await root.drained(); await settle(); if (flags().forceExit) summary(); }
  });
};
let loadingFor = null; // the root of run({ isolation: 'none' }) while it loads files
const here = () => running.getStore() ?? loadingFor ?? theRoot();
const declare = (suite, more) => (...args) => {
  const parent = here();
  if (parent !== root || !inBaoTest) { if (parent === root) start(); return parent.add(suite, args[0], args[1], args[2], more); }
  // One of the tests of `bao test`.
  const [name, options, body] = [args.find((one) => typeof one === 'string'), args.find((one) => one !== null && typeof one === 'object') ?? {}, args.find((one) => typeof one === 'function')];
  const outer = require('bao:test'), all = { ...options, ...more }, kind = all.skip ? outer.test.skip : all.todo && !body ? outer.test.todo : outer.test;
  kind(name ?? body?.name ?? '<anonymous>', async () => {
    root.started = true;
    root.startedAt ??= performance.now();
    const [before] = [root.children.length], done = root.add(suite, name, options, body, more);
    await done;
    const worst = (test) => { for (const child of test.children) { const error = worst(child); if (error && !child.todo) return error; } return test.error && !test.todo ? test.error : null; };
    const error = worst(root.children[before]);
    if (error) throw error.cause instanceof Error ? error.cause : error;
  }, all.timeout);
  return Promise.resolve();
};
const kinds = (suite) => Object.assign(declare(suite), { skip: declare(suite, { skip: true }), todo: declare(suite, { todo: true }), only: declare(suite, { only: true }), expectFailure: declare(suite, { expectFailure: true }) });
// What --import and --require declare for `bao --test --test-isolation=none`, before run() is there.
const early = [], isRunner = !isChild && process.execArgv.includes('--test');
const hook = (kind) => (body, options) => { const at = here(); if (isRunner && at === root) { early.push([kind, body, options]); return; } if (at === root && !inBaoTest) start(); at.hook(kind, body, options); };
const test = kinds(false), suite = kinds(true);

// ---- run(): test files, each in a process of its own or all in this one

// A file in a process of its own. Its tests are told of in place of itself.
class FileTest extends Test {
  items = []; seen = 0; failures = 0; rest = Buffer.alloc(0);
  hear({ type, data }) {
    if (type === 'test:pass' || type === 'test:fail') this.seen++;
    if (type === 'test:fail') this.failures++;
    if (data.details?.error) data.details.error = unpacked(data.details.error);
    this.items.push({ type, data });
    this.harness.root.flush();
  }
  // What the program printed, and between it the events.
  read(bytes) {
    this.rest = this.rest.length ? Buffer.concat([this.rest, bytes]) : bytes;
    const text = (piece) => { if (piece.length) this.hear({ type: 'test:stdout', data: { __proto__: null, file: this.file, message: piece.toString() } }); };
    for (;;) {
      const at = this.rest.indexOf(MARK);
      if (at < 0) {
        // The mark may have begun at the end.
        let keep = Math.min(MARK.length - 1, this.rest.length);
        while (keep && !this.rest.subarray(this.rest.length - keep).equals(MARK.subarray(0, keep))) keep--;
        text(this.rest.subarray(0, this.rest.length - keep));
        this.rest = this.rest.subarray(this.rest.length - keep);
        return;
      }
      text(this.rest.subarray(0, at));
      this.rest = this.rest.subarray(at);
      const from = MARK.length + 4;
      if (this.rest.length < from) return;
      const size = this.rest.readUInt32LE(MARK.length);
      if (this.rest.length < from + size) return;
      const event = require('v8').deserialize(this.rest.subarray(from, from + size));
      this.rest = this.rest.subarray(from + size);
      if (event.data) event.data.entryFile = this.file;
      this.hear(event);
    }
  }
  flush() {
    const { harness, parent } = this;
    for (const { type, data } of this.items.splice(0)) {
      if (data.nesting === 0) {
        if (type === 'test:plan' && this.seen) continue;
        if (type === 'test:diagnostic' && /^(tests|suites|pass|fail|cancelled|skipped|todo|duration_ms) [\d.]+$/.test(data.message)) continue;
      }
      if (type === 'test:pass' || type === 'test:fail') {
        if (data.nesting === 0) data.testNumber = ++parent.shown;
        harness.count({ suite: data.details.type === 'suite', skip: data.skip, todo: data.todo, failureType: data.details.error?.failureType, pass: type === 'test:pass', nesting: data.nesting });
      }
      harness.emit(type, data);
    }
  }
  tell() {
    this.flush();
    if (this.seen && (!this.error || this.error.failureType === 'subtestsFailed')) { if (this.error) this.harness.success = false; return; }
    super.tell();
  }
}
const DEFAULT = '**/{test,test/**/*,test-*,*[._-]test}.{js,mjs,cjs,ts,mts,cts}';
const findFiles = (patterns, cwd) => {
  const given = patterns?.length ? patterns : [DEFAULT], out = new Set();
  for (const pattern of given) {
    const direct = path.resolve(cwd, pattern);
    if (patterns?.length && fs.existsSync(direct) && fs.statSync(direct).isFile()) { out.add(pattern); continue; }
    for (const file of fs.globSync(pattern, { cwd, exclude: (name) => /(^|\/)node_modules$/.test(typeof name === 'string' ? name : name.name) })) out.add(file);
  }
  const files = [...out].filter((file) => { try { return fs.statSync(path.resolve(cwd, file)).isFile(); } catch { return false; } }).sort();
  if (patterns?.length && !files.length) throw Object.assign(new Error(`Could not find '${patterns.join(', ')}'`), { notFound: true });
  return files;
};
const patternsOf = (value, name) => {
  if (value === undefined || value === null) return [];
  return (Array.isArray(value) ? value : [value]).map((one, i) => { if (one instanceof RegExp) return one; if (typeof one !== 'string') throw check.invalidType(Array.isArray(value) ? `${name}[${i}]` : name, ['string', 'RegExp'], one); return asRegExp(one, name); });
};
const loadHooks = async (file) => {
  if (!file) return {};
  const loaded = await import(require('url').pathToFileURL(path.resolve(file)).href), { globalSetup = loaded.default?.globalSetup, globalTeardown = loaded.default?.globalTeardown } = loaded;
  return { globalSetup, globalTeardown };
};

function run(options = {}) {
  check.object(options, 'options');
  let { files, globPatterns, cwd = process.cwd(), env, timeout, signal, concurrency, only, forbidOnly = flags().forbidOnly, watch, setup, shard, isolation = 'process', testTagFilters, argv = [], execArgv = [], globalSetupPath, rerunFailuresFilePath, randomize, randomSeed, coverage, forceExit, inspectPort } = options;
  if (files !== undefined && files !== null) check.array(files, 'options.files');
  if (globPatterns !== undefined && globPatterns !== null) check.array(globPatterns, 'options.globPatterns');
  if (globPatterns?.length > 0 && files?.length > 0) throw check.invalidValue('options.globPatterns', globPatterns, "is not supported when specifying 'options.files'");
  if (watch !== undefined && watch !== null) check.boolean(watch, 'options.watch');
  if (forceExit !== undefined && forceExit !== null) { check.boolean(forceExit, 'options.forceExit'); if (forceExit && watch) throw check.invalidValue('options.forceExit', watch, 'is not supported with watch mode'); }
  if (only !== undefined && only !== null) check.boolean(only, 'options.only');
  check.boolean(forbidOnly, 'options.forbidOnly');
  if (randomize !== undefined && randomize !== null) check.boolean(randomize, 'options.randomize');
  if (randomSeed !== undefined && randomSeed !== null) check.integer(randomSeed, 'options.randomSeed', 0, 0xffffffff);
  for (const [name, value] of [['randomize', randomize || undefined], ['randomSeed', randomSeed]]) if (value !== undefined && value !== null) for (const [with_, what] of [[watch, 'watch mode'], [rerunFailuresFilePath, 'rerun failures mode']]) if (with_) throw check.make(TypeError, 'ERR_INVALID_ARG_VALUE', `The property 'options.${name}' is not supported with ${what}. Received ${inspect(value)}`);
  if (shard !== undefined && shard !== null) {
    check.object(shard, 'options.shard');
    shard = { ...shard };
    check.integer(shard.total, 'options.shard.total', 1);
    check.integer(shard.index, 'options.shard.index', 1, shard.total);
    if (watch) throw check.make(TypeError, 'ERR_INVALID_ARG_VALUE', `The property 'options.shard' shards not supported with watch mode. Received ${inspect(watch)}`);
  }
  check.string(cwd, 'options.cwd');
  if (env !== undefined && env !== null) check.object(env, 'options.env');
  if (setup !== undefined && setup !== null) check.function(setup, 'options.setup');
  if (timeout !== undefined && timeout !== null && timeout !== Infinity) check.number(timeout, 'options.timeout', 0, 0x7fffffff);
  check.signal(signal, 'options.signal');
  check.oneOf(isolation, 'options.isolation', ['process', 'none']);
  if (coverage !== undefined) {
    check.boolean(coverage, 'options.coverage');
    for (const name of ['coverageExcludeGlobs', 'coverageIncludeGlobs']) if (options[name] !== undefined) { const list = Array.isArray(options[name]) ? options[name] : [options[name]]; list.forEach((one, i) => check.string(one, Array.isArray(options[name]) ? `options.${name}[${i}]` : `options.${name}`)); }
    for (const name of ['lineCoverage', 'branchCoverage', 'functionCoverage']) if (options[name] !== undefined) check.integer(options[name], `options.${name}`, 0, 100);
  }
  if (globalSetupPath !== undefined && globalSetupPath !== null) check.string(globalSetupPath, 'options.globalSetupPath');
  functionsOrStrings(argv, 'options.argv');
  functionsOrStrings(execArgv, 'options.execArgv');
  const tagFilters = testTagFilters === undefined || testTagFilters === null ? [] : typeof testTagFilters === 'string' ? [testTagFilters] : testTagFilters;
  functionsOrStrings(tagFilters, 'options.testTagFilters');
  const names = patternsOf(options.testNamePatterns, 'options.testNamePatterns'), skips = patternsOf(options.testSkipPatterns, 'options.testSkipPatterns');
  if (rerunFailuresFilePath) throw check.make(Error, 'ERR_METHOD_NOT_IMPLEMENTED', 'bao has no rerunFailuresFilePath of node:test yet');
  if (env !== undefined && env !== null && isolation === 'none') throw check.make(TypeError, 'ERR_INVALID_ARG_VALUE', `The property 'options.env' is not supported with isolation='none'. Received ${inspect(env)}`);
  if (process.env.NODE_TEST_CONTEXT !== undefined && !options.inside) {
    process.emitWarning('node:test run() is being called recursively within a test file. skipping running files.');
    const nothing = new TestsStream();
    nothing.push(null);
    return nothing;
  }
  const seed = randomSeed ?? (randomize ? Math.floor(Math.random() * 0x100000000) : undefined), alone = isolation === 'none' && !watch;
  if (alone) concurrency = 1;
  // The filters are those of the tests in the files: a file is not a test that they could leave out.
  const harness = new Harness({ names: alone ? names : [], skips: alone ? skips : [], tagFilters: alone ? tagFilters : [], only: alone && !!only, forbidOnly: alone && forbidOnly, timeout: timeout ?? undefined, seed: alone ? seed : undefined, watch });
  if (!alone) for (const one of tagFilters) tagFilter(one, '--experimental-test-tag-filter[0]');
  const { root } = harness, stream = (harness.stream = new TestsStream()), cpus = require('os').availableParallelism();
  root.file = undefined;
  root.limit = alone ? 1 : watch && concurrency === undefined ? Math.max(cpus >> 1, 1) : typeof concurrency === 'number' ? concurrency : concurrency === false ? 1 : Math.max(cpus - 1, 1);
  root.startedAt = performance.now();
  root.started = true;
  const debug = require('util').debuglog('test_runner');
  debug('test runner configuration: %O', { isTestRunner: true, concurrency: alone ? 1 : concurrency ?? true, timeout: timeout ?? Infinity, isolation, only: !!only });
  const list = files ? files.slice() : findFiles(globPatterns, cwd);
  let chosen = shard ? list.filter((_, i) => i % shard.total === shard.index - 1) : list;
  if (seed !== undefined) { const random = generator(seed); chosen = chosen.map((one) => one); for (let i = chosen.length - 1; i > 0; i--) { const j = Math.floor(random() * (i + 1)); [chosen[i], chosen[j]] = [chosen[j], chosen[i]]; } }
  const ids = new Set(), childArgs = [...execArgv];
  for (const one of names) childArgs.push(`--test-name-pattern=${one}`);
  for (const one of skips) childArgs.push(`--test-skip-pattern=${one}`);
  for (const one of tagFilters) childArgs.push(`--experimental-test-tag-filter=${one}`);
  if (only) childArgs.push('--test-only');
  if (forbidOnly) childArgs.push('--test-forbid-only'); else if (options.forbidOnly === false) childArgs.push('--no-test-forbid-only');
  if (timeout !== undefined && timeout !== null && timeout !== Infinity) childArgs.push(`--test-timeout=${timeout}`);
  if (seed !== undefined) childArgs.push(`--test-random-seed=${seed}`);
  if (forceExit || flags().forceExit) childArgs.push('--test-force-exit');
  if (flags().update) childArgs.push('--test-update-snapshots');
  childArgs.push(...process.execArgv.filter((one, i, all) => !/^--(no-)?test\b|^--(experimental-)?test-|^--watch|^-(e|p|pe|-eval|-print)$/.test(one) && !['-e', '-p', '--eval', '--print'].includes(all[i - 1])));
  // The time that a test may take is up to its process: that has to start first.
  const own = (file) => {
    const full = path.resolve(cwd, file), test = new FileTest(root, false, file, { timeout: Infinity, signal, place: { file: full, line: 1, column: 1 } }, null);
    test.file = full;
    test.body = (t) => new Promise((resolve, reject) => {
      let id = 1;
      while (ids.has(id)) id++;
      ids.add(id);
      const child = require('child_process').spawn(process.execPath, [...childArgs, file, ...argv], { cwd, stdio: ['ignore', 'pipe', 'pipe'], env: { ...(env ?? process.env), NODE_TEST_CONTEXT: 'child-v8', NODE_TEST_WORKER_ID: String(id) } });
      let wrong;
      const kill = () => child.kill('SIGTERM');
      t.signal.addEventListener('abort', kill, { once: true });
      (test.children_ ??= []).push(child);
      child.stdout.on('data', (bytes) => test.read(bytes));
      child.stderr.setEncoding('utf8');
      let left = '';
      child.stderr.on('data', (text) => { const lines = (left + text).split('\n'); left = lines.pop(); for (const one of lines) test.hear({ type: 'test:stderr', data: { __proto__: null, file: full, message: `${one}\n` } }); });
      child.on('error', (error) => { wrong = error; });
      child.on('close', (code, by) => {
        ids.delete(id);
        t.signal.removeEventListener('abort', kill);
        if (left) test.hear({ type: 'test:stderr', data: { __proto__: null, file: full, message: `${left}\n` } });
        if (test.rest.length) { const message = test.rest.toString(); test.rest = Buffer.alloc(0); test.hear({ type: 'test:stdout', data: { __proto__: null, file: full, message } }); }
        if (code === 0 && !by && !wrong) { resolve(); return; }
        const error = wrong ? failure(wrong, 'testCodeFailure') : Object.assign(failure('test failed', test.failures ? 'subtestsFailed' : 'testCodeFailure'), { exitCode: code, signal: by, stack: undefined });
        reject(error);
      });
    });
    return root.take(test);
  };
  const load = async (file) => {
    const full = path.resolve(cwd, file);
    try { await running.run(root, () => import(require('url').pathToFileURL(full).href)); } catch (error) {
      const test = new Test(root, false, file, { place: { file: full, line: 1, column: 1 } }, () => { throw error; });
      test.file = full;
      root.take(test);
    }
  };
  let interrupted = false, begun = false, stopErrors, tearDown;
  const cleanUp = async () => { const run = tearDown; tearDown = undefined; if (run) await run({ __proto__: null }); };
  const interrupt = async () => {
    if (interrupted) return;
    interrupted = true;
    // Before the first one has begun, all of them are waiting.
    if (!alone && !begun) harness.emit('test:interrupted', { __proto__: null, tests: chosen.map((file) => ({ __proto__: null, name: file, nesting: 0, file: path.resolve(cwd, file), line: 1, column: 1 })) });
    else if (harness.current.size) harness.emit('test:interrupted', { __proto__: null, tests: [...harness.current].filter((one) => !one.children.length || !alone).map((one) => ({ __proto__: null, name: one.name, nesting: one.nesting, ...one.place })) });
    for (const one of [...harness.current].reverse()) { for (const child of one.children_ ?? []) child.kill('SIGKILL'); if (one.over) continue; one.failWith(failure('test did not finish before its parent and was cancelled', 'cancelledByParent')); one.end(); }
    await cleanUp();
    if (watch) harness.end();
  };
  (async () => {
    if (typeof setup === 'function') await setup(stream);
    await new Promise((resolve) => real.setImmediate(resolve)); // who called it can listen by then
    const { globalSetup, globalTeardown } = await loadHooks(globalSetupPath);
    if (globalSetup) await globalSetup({ __proto__: null });
    tearDown = globalTeardown;
    if (seed !== undefined) harness.diagnostic(`Randomized test order seed: ${seed}`);
    if (alone) {
      stopErrors = listenForErrors(harness);
      harness.eager = true;
      root.started = false;
      loadingFor = root;
      for (const one of early.splice(0)) root.hook(...one);
      process.env.NODE_TEST_WORKER_ID ??= '1';
      try { for (const file of chosen) await load(file); } finally { loadingFor = null; }
      if (harness.onlyUsed) { harness.options = { ...harness.options, only: true }; harness.filtering = true; }
      root.started = true;
      root.begin();
      const stuck = () => { for (const test of [...harness.current].reverse()) if (!test.over) { test.failWith(failure('Promise resolution is still pending but the event loop has already resolved', 'cancelledByParent')); test.end(); } };
      process.on('beforeExit', stuck);
      await root.drained();
      process.removeListener('beforeExit', stuck);
      try { await root.runHooks('after', undefined); } catch (error) { outsideOf(root, error); }
      // `bao --test`: what the files began may still go wrong.
      if (options.inside && !forceExit && !flags().forceExit) await new Promise((resolve) => process.once('beforeExit', resolve));
      stopErrors();
    } else {
      for (const file of interrupted ? [] : chosen) own(file);
      real.setImmediate(() => { begun = true; });
      await root.drained();
    }
    // Each run in watch mode has its own numbers.
    if (watch) harness.finish();
    if (watch) await watching(chosen, cwd, signal, async (changed) => {
      root.order.length = root.next = root.shown = root.children.length = 0;
      root.startedAt = performance.now();
      harness.zero();
      for (const file of changed) own(file);
      await root.drained();
      harness.finish();
    }, () => harness.emit('test:watch:drained', undefined), () => harness.emit('test:watch:restarted', undefined));
    await cleanUp();
    if (!watch) harness.finish();
    harness.end();
  })().catch((error) => { stream.destroy(error); });
  if (options.inside) options.inside({ interrupt, harness });
  return stream;
}
const functionsOrStrings = (list, name) => { check.array(list, name); list.forEach((one, i) => check.string(one, `${name}[${i}]`)); };
// Runs the files again when something below the folder changes, until it is told to stop.
const watching = (files, cwd, signal, again, drained, restarted) => new Promise((resolve) => {
  let timer, busy = false, more = false;
  const over = () => { watcher?.close(); real.clearTimeout(timer); resolve(); };
  let watcher;
  if (signal?.aborted) return over();
  signal?.addEventListener('abort', over, { once: true });
  const go = async () => {
    if (busy) { more = true; return; }
    busy = true;
    restarted();
    await again(files.filter((file) => fs.existsSync(path.resolve(cwd, file))));
    busy = false;
    if (signal?.aborted) return;
    drained();
    if (more) { more = false; go(); }
  };
  watcher = fs.watch(cwd, { recursive: true }, (event, name) => { if (/(^|\/)(node_modules|\.git)(\/|$)/.test(String(name))) return; real.clearTimeout(timer); timer = real.setTimeout(go, 200); });
  drained();
});
// `bao --test [patterns]` (js/bao/nodetest.js)
const main = (patterns) => {
  const { reporters, destinations, isolation, concurrency, timeout, only, forbidOnly, shard, randomize, seed, setup, rerun, tagFilters, watch, names, skips } = flags();
  if (process.env.NODE_TEST_CONTEXT !== undefined) { process.emitWarning('node:test run() is being called recursively within a test file. skipping running files.'); return; }
  let parts, control, printed;
  if (seed !== undefined) try { check.integer(seed, '--test-random-seed', 0, 0xffffffff); } catch (error) { fatalUse(error); }
  if (shard !== undefined) {
    const [, index, total] = /^(\d+)\/(\d+)$/.exec(shard) ?? [];
    if (index === undefined) fatalUse(check.make(TypeError, 'ERR_INVALID_ARG_VALUE', `The argument '--test-shard' must be in the form of <index>/<total>. Received ${inspect(shard)}`));
    parts = { index: Number(index), total: Number(total) };
  }
  try {
    const stream = run({
      globPatterns: patterns, isolation: isolation ?? 'process', concurrency, timeout, only, forbidOnly, shard: parts, testTagFilters: tagFilters, testNamePatterns: names, testSkipPatterns: skips, globalSetupPath: setup, watch, rerunFailuresFilePath: rerun, ...(randomize && { randomize }), ...(seed !== undefined && { randomSeed: seed }),
      inside: (given) => { control = given; }, setup: (stream) => { printed = reportTo(stream, reporters, destinations); printed.catch(fatal); },
    });
    stream.on('error', fatal);
    stream.on('test:summary', ({ success, file }) => { if (file === undefined && !success) process.exitCode = 1; });
    if (flags().forceExit) stream.on('test:summary', ({ file }) => { if (file === undefined) Promise.resolve(printed).then(() => process.exit()); });
    const stop = () => { process.exitCode = 1; control.interrupt().catch(() => {}).then(() => real.setImmediate(() => Promise.resolve(printed).then(() => process.exit(1)))); };
    process.once('SIGINT', stop);
    process.once('SIGTERM', stop);
  } catch (error) {
    if (error.notFound) { process.stderr.write(`${error.message}\n`); process.exit(1); }
    fatalUse(error);
  }
};
const fatalUse = (error) => { process.stderr.write(`${error.name} [${error.code}]: ${error.message}\n${String(error.stack).replace(/^(?=\S)/gm, '    at ')}\n`); process.exit(1); };

const register = (name, run) => { check.string(name, 'name'); check.function(run, 'fn'); customAssertions.set(name, run); };
module.exports = Object.assign(test, {
  test, it: test, suite, describe: suite, before: hook('before'), after: hook('after'), beforeEach: hook('beforeEach'), afterEach: hook('afterEach'),
  mock: new MockTracker(), assert: { register }, getTestContext: () => { const at = running.getStore(); return !at?.parent ? undefined : at.context; }, run,
  snapshot: { setDefaultSnapshotSerializers(list) { serializers = functions(list, 'serializers').slice(); }, setResolveSnapshotPath(fn) { check.function(fn, 'fn'); snapshotPath = fn; } },
});
Object.defineProperty(module.exports, Symbol.for('bao.test.main'), { value: main });
