// node:bench: benchmarks, one after the other, each with samples of its own. What a run tells of is a
// stream of { type, data }. `bao --bench files` (js/bao/bench.js) runs each file in a program of its own.
const { AsyncLocalStorage } = require('async_hooks');
const { Readable } = require('stream');
const path = require('path');
const fs = require('fs');
const { check, system } = globalThis.__bao_internal;
const { setTimeout, clearTimeout, setImmediate } = globalThis, now = process.hrtime.bigint;
const invalidState = (text) => check.make(Error, 'ERR_INVALID_STATE', `Invalid state: ${text}`);
const aborted = (cause) => Object.assign(new Error('The operation was aborted', { cause }), { name: 'AbortError', code: 'ABORT_ERR' });
const MOST = Number.MAX_SAFE_INTEGER;
const newId = () => globalThis.crypto.randomUUID();
const messageOf = (error) => { try { return error !== null && typeof error === 'object' && typeof error.message === 'string' ? error.message : String(error); } catch { return 'an error that cannot be shown'; } };

// ---- Copies: each receiver of a record has one, and none can stop the run. What cannot be copied
// is undefined, getters are left out, and errors keep what was added to them.
const ERRORS = [EvalError, RangeError, ReferenceError, SyntaxError, TypeError, URIError, AggregateError, Error];
const copyOf = (value, seen = new Map(), pack = false) => {
  if (value === null || (typeof value !== 'object' && typeof value !== 'function' && typeof value !== 'symbol')) return value;
  if (typeof value !== 'object') return undefined;
  if (seen.has(value)) return seen.get(value);
  try {
    const kept = (to, from, all) => {
      for (const name of all) {
        const own = Object.getOwnPropertyDescriptor(from, name);
        if (own && 'value' in own) Object.defineProperty(to, name, { value: copyOf(own.value, seen, pack), enumerable: own.enumerable, writable: true, configurable: true });
      }
      return to;
    };
    if (require('util').types.isNativeError(value)) {
      const Kind = ERRORS.find((one) => value instanceof one) ?? Error, own = Object.getOwnPropertyNames(value).filter((name) => !['line', 'column', 'sourceURL', 'stack'].includes(name));
      let stack;
      try { stack = value.stack; } catch { /* a getter of its own */ }
      const out = pack ? { [PACKED]: Kind.name } : Kind === AggregateError ? new AggregateError([]) : new Kind();
      seen.set(value, out);
      if (typeof stack === 'string') Object.defineProperty(out, 'stack', { value: stack, enumerable: pack, writable: true, configurable: true });
      let name;
      try { name = value.name; } catch { /* the same */ }
      if (typeof name === 'string' && name !== Kind.name) Object.defineProperty(out, 'name', { value: name, enumerable: pack, writable: true, configurable: true });
      kept(out, value, own.filter((one) => one !== 'name'));
      if (pack) for (const one of own) if (one in out) Object.defineProperty(out, one, { enumerable: true });
      return out;
    }
    if (Array.isArray(value)) { const out = new Array(value.length); seen.set(value, out); for (let i = 0; i < value.length; i++) out[i] = copyOf(value[i], seen, pack); return out; }
    if (value instanceof Map) { const out = new Map(); seen.set(value, out); for (const [key, one] of value) out.set(copyOf(key, seen, pack), copyOf(one, seen, pack)); return out; }
    if (value instanceof Set) { const out = new Set(); seen.set(value, out); for (const one of value) out.add(copyOf(one, seen, pack)); return out; }
    if (Object.prototype.toString.call(value) === '[object Object]' && !(value instanceof WeakMap)) {
      const out = Object.getPrototypeOf(value) === null ? { __proto__: null } : {};
      seen.set(value, out);
      return kept(out, value, Object.keys(value));
    }
    const out = structuredClone(value);
    seen.set(value, out);
    return out;
  } catch { return undefined; }
};
// Between programs an error is an object with this, as the bytes of one have only its text.
const PACKED = 'node:bench:error';
const unpacked = (value, seen = new Map()) => {
  if (value === null || typeof value !== 'object') return value;
  if (seen.has(value)) return seen.get(value);
  if (Array.isArray(value)) { seen.set(value, value); value.forEach((one, i) => { value[i] = unpacked(one, seen); }); return value; }
  if (value instanceof Map) { const out = new Map(); seen.set(value, out); for (const [key, one] of value) out.set(unpacked(key, seen), unpacked(one, seen)); return out; }
  if (value instanceof Set) { const out = new Set(); seen.set(value, out); for (const one of value) out.add(unpacked(one, seen)); return out; }
  if (typeof value[PACKED] === 'string') {
    const Kind = ERRORS.find((one) => one.name === value[PACKED]) ?? Error, out = Kind === AggregateError ? new AggregateError([]) : new Kind();
    seen.set(value, out);
    for (const name of Object.keys(value)) if (name !== PACKED) Object.defineProperty(out, name, { value: unpacked(value[name], seen), enumerable: !['stack', 'message', 'cause', 'errors', 'name'].includes(name), writable: true, configurable: true });
    return out;
  }
  seen.set(value, value);
  if (Object.prototype.toString.call(value) === '[object Object]') for (const name of Object.keys(value)) value[name] = unpacked(value[name], seen);
  return value;
};
// An error that was thrown is never `undefined` for those who hear of it.
const errorOf = (error) => copyOf(error) ?? (error === null ? null : new Error(`${messageOf(error)} (thrown, and it cannot be copied)`));

// ---- The stream

class BenchmarksStream extends Readable {
  #reading = false; #waiting = []; #stop;
  constructor(stop) { super({ objectMode: true }); this.#stop = stop; }
  _read() {}
  read(n) {
    // Until someone reads, all is kept: who only listens to the events must not stop the run.
    if (n !== 0) this.#reading = true;
    const record = super.read(n);
    if (this.readableLength < this.readableHighWaterMark) for (const { resolve } of this.#waiting.splice(0)) resolve();
    return record;
  }
  waitForDrain() {
    if (this.destroyed) return Promise.reject(invalidState('the stream of benchmarks was destroyed'));
    if (!this.#reading || this.readableLength < this.readableHighWaterMark) return Promise.resolve();
    return new Promise((resolve, reject) => { this.#waiting.push({ resolve, reject }); });
  }
  _destroy(error, done) {
    for (const { reject } of this.#waiting.splice(0)) reject(invalidState('the stream of benchmarks was destroyed'));
    this.#stop?.();
    done(error);
  }
  // Gives a record to those who read, and to those who listen. What a listener throws is thrown.
  async report(type, data) {
    const copy = () => { const out = Object.setPrototypeOf(copyOf(data), null); if ('error' in data) out.error = errorOf(data.error); return out; };
    if (!this.destroyed) this.push({ type, data: copy() });
    if (this.listenerCount(type)) this.emit(type, copy());
    if (!this.destroyed) await this.waitForDrain().catch(() => {});
  }
}

// ---- Numbers

// Student's t for 95% on both sides, by the degrees of freedom; the series is exact enough above 30.
const T = [12.7062, 4.30265, 3.18245, 2.77645, 2.57058, 2.44691, 2.36462, 2.306, 2.26216, 2.22814, 2.20099, 2.17881, 2.16037, 2.14479, 2.13145, 2.11991, 2.10982, 2.10092, 2.09302, 2.08596, 2.07961, 2.07387, 2.06866, 2.0639, 2.05954, 2.05553, 2.05183, 2.04841, 2.04523, 2.04227];
const studentT = (df) => { const z = 1.959963985; return T[df - 1] ?? z + (z ** 3 + z) / (4 * df) + (5 * z ** 5 + 16 * z ** 3 + 3 * z) / (96 * df ** 2); };
const summaryOf = (samples) => {
  const rates = samples.map(({ rate }) => rate).sort((a, b) => a - b), n = rates.length;
  const mean = samples.reduce((sum, { rate }) => sum + rate, 0) / n, median = n % 2 ? rates[(n - 1) / 2] : (rates[n / 2 - 1] + rates[n / 2]) / 2;
  const moment = (power) => rates.reduce((sum, rate) => sum + (rate - mean) ** power, 0) / n, stddev = Math.sqrt(moment(2));
  const half = n > 1 ? studentT(n - 1) * stddev / Math.sqrt(n - 1) : 0;
  // Of the median: the outermost samples between which it is with 95%, by the binomial distribution.
  let first = 0;
  for (let chance = 0.5 ** n, below = chance; below <= 0.025 && chance; ) { first++; chance = chance * (n - first + 1) / first; below += chance; }
  first = Math.max(0, first - 1);
  return {
    __proto__: null, mean, median, min: rates[0], max: rates[n - 1], stddev, coefficientOfVariation: stddev / mean,
    confidenceInterval: { __proto__: null, lower: mean - half, upper: mean + half },
    medianConfidenceInterval: { __proto__: null, lower: rates[first], upper: rates[n - 1 - first] },
    skewness: stddev ? moment(3) / stddev ** 3 : 0,
  };
};

// ---- What a benchmark's function gets

class BenchContext {
  #state = 'idle'; #from; #sample; #wrong; #done = false; #diagnostics = [];
  constructor(bench, phase, index, signal) {
    for (const [name, value] of Object.entries({ index, name: bench.name, params: bench.params, phase, signal })) Object.defineProperty(this, name, { value, enumerable: true });
  }
  // Runs one of the functions below. One that is used in a wrong way fails the benchmark, also if the error is caught.
  #do(name, run) {
    if (this.#state === 'closed') throw invalidState(`${name}() was called after the benchmark's function had ended`);
    try { return run(); } catch (error) { this.#wrong ??= error; throw error; }
  }
  #keep(operations, duration, detail) {
    this.#sample = { __proto__: null, operations, duration_ns: duration, rate: operations * 1e9 / Number(duration), ...(detail !== undefined && { detail }) };
    this.#state = 'measured';
    return copyOf(this.#sample);
  }
  start() {
    this.#do('start', () => {
      if (this.#state !== 'idle') throw invalidState(this.#state === 'started' ? 'start() was called more than once' : 'start() was called after the sample was measured');
      this.#state = 'started';
    });
    this.#from = now();
  }
  end(operations, options) {
    const to = now();
    return this.#do('end', () => {
      if (this.#state === 'idle') throw invalidState('end() was called before start()');
      if (this.#state !== 'started') throw invalidState('end() was called after the sample was measured');
      check.integer(operations, 'operations', 1);
      if (options !== undefined) check.object(options, 'options');
      const duration = to - this.#from;
      if (duration <= 0n) throw invalidState('the sample has no duration: insufficient clock precision');
      return this.#keep(operations, duration, structuredClone(options?.detail));
    });
  }
  record(sample) {
    return this.#do('record', () => {
      if (this.#state !== 'idle') throw invalidState(this.#state === 'started' ? 'record() was called after start()' : 'record() was called after the sample was measured');
      this.#state = 'recording';
      check.object(sample, 'sample');
      const { operations, duration_ns: duration, detail } = sample;
      check.integer(operations, 'sample.operations', 1);
      if (typeof duration !== 'bigint') throw check.invalidType('sample.duration_ns', 'bigint', duration);
      if (duration < 1n || duration > BigInt(MOST)) throw check.outOfRange('sample.duration_ns', `>= 1n && <= ${MOST}n`, duration);
      return this.#keep(operations, duration, structuredClone(detail));
    });
  }
  diagnostic(message, options) {
    this.#do('diagnostic', () => {
      if (options !== undefined) check.object(options, 'options');
      const level = check.oneOf(options?.level ?? 'info', 'options.level', ['info', 'warning']), detail = structuredClone(options?.detail);
      this.#diagnostics.push({ message: structuredClone(message), level, ...(detail !== undefined && { detail }) });
    });
  }
  done() {
    this.#do('done', () => {
      if (this.phase === 'warmup') throw invalidState('done() was called in a warmup');
      this.#done = true;
    });
  }
  // For the runner alone.
  static close(context) { context.#state = 'closed'; }
  static results(context) {
    let error = context.#wrong && Object.assign(invalidState('the benchmark violated the context method contract'), { cause: context.#wrong });
    if (!error && !context.#sample) error = invalidState(context.#state === 'started' ? 'the benchmark did not call end()' : 'the benchmark did not call start() or record()');
    return { error, sample: context.#sample, done: context.#done, diagnostics: context.#diagnostics };
  }
}
const { close: closeContext, results: resultsOf } = BenchContext;
delete BenchContext.close; delete BenchContext.results;

// ---- Declarations

// Where a function of this module was called.
const placeOf = () => {
  for (const line of new Error().stack.split('\n')) { const found = /@?(?:file:\/\/(?:\/(?=[A-Za-z]:))?)?((?:[A-Za-z]:[/\\]|\/).*):(\d+):(\d+)$/.exec(line); if (found) return { file: system.native(found[1]), line: Number(found[2]), column: Number(found[3]) }; }
  return { file: process.argv[1] ?? '', line: 1, column: 1 };
};
const readOptions = (given, isBench) => {
  check.object(given, 'options');
  const out = { only: check.boolean(given.only ?? false, 'options.only'), skip: given.skip ?? false, tags: [], channels: [] };
  if (typeof out.skip !== 'boolean' && typeof out.skip !== 'string') throw check.invalidType('options.skip', ['boolean', 'string'], out.skip);
  if (given.tags !== undefined) check.array(given.tags, 'options.tags').forEach((tag, i) => {
    if (!check.string(tag, `options.tags[${i}]`)) throw check.invalidValue(`options.tags[${i}]`, tag, 'must not be empty');
    out.tags.push(tag.toLowerCase());
  });
  if (given.diagnosticChannels !== undefined) check.array(given.diagnosticChannels, 'options.diagnosticChannels').forEach((name, i) => {
    if (typeof name !== 'symbol') out.channels.push(check.string(name, `options.diagnosticChannels[${i}]`));
  });
  if (!isBench) return out;
  out.samples = check.uint32(given.samples ?? 30, 'options.samples', true);
  out.warmup = check.uint32(given.warmup ?? 10, 'options.warmup');
  out.timeout = check.number(given.timeout ?? Infinity, 'options.timeout', 0);
  out.signal = check.signal(given.signal, 'options.signal');
  out.params = { __proto__: null };
  if (given.params !== undefined) for (const name of Object.keys(check.object(given.params, 'options.params')).sort()) {
    const value = given.params[name];
    if (!['string', 'number', 'boolean'].includes(typeof value)) throw check.invalidType(`options.params.${name}`, ['string', 'number', 'boolean'], value);
    if (typeof value === 'number' && !Number.isFinite(value)) throw check.outOfRange(`options.params.${name}`, 'a finite number', value);
    out.params[name] = value;
  }
  return out;
};
const HOOKS = ['before', 'after', 'beforeEach', 'afterEach'];
const newHooks = () => Object.fromEntries(HOOKS.map((kind) => [kind, []]));
const withoutDoubles = (...lists) => [...new Set(lists.flat())];

class Runner {
  roots = []; root; building = new AsyncLocalStorage(); state = 'declaring'; loadErrors = [];
  // `shared` is the one that the functions of the module use: it starts by itself.
  constructor({ yields = true, shared = false, runId = newId() }) { Object.assign(this, { yields, shared, runId }); }
  // What is declared from now on belongs to this file.
  enter(entryFile, fileRunId) { this.root = { isRoot: true, entryFile, fileRunId, children: [], hooks: newHooks(), namePath: [], tags: [], channels: [] }; this.roots.push(this.root); return this.root; }
  here(what) {
    if (!this.root) this.enter(process.argv[1] ?? null, this.runId);
    const inside = this.building.getStore();
    if (this.state === 'closed' || (this.state === 'running' && !inside)) throw invalidState(`${what} was called after the benchmarks were started`);
    if (this.shared && this.state === 'declaring' && !this.byItself) { this.byItself = true; setImmediate(() => { if (this.state === 'declaring') this.run().resume(); }); }
    return inside ?? this.root;
  }
  declare(isBench, args, more) {
    const what = isBench ? 'bench()' : 'suite()';
    let [name, options, fn] = args;
    if (typeof name === 'function') [name, options, fn] = [undefined, {}, name];
    else if (name !== null && typeof name === 'object') [name, options, fn] = [undefined, name, options];
    else if (typeof options === 'function') [options, fn] = [{}, options];
    else if (fn === undefined && (options === null || typeof options !== 'object')) [options, fn] = [{}, options];
    check.function(fn, 'fn');
    if (name === undefined) name = fn.name || '<anonymous>';
    if (!check.string(name, 'name')) throw check.invalidValue('name', name, 'must not be empty');
    const read = readOptions({ ...check.object(options ?? {}, 'options'), ...more }, isBench), parent = this.here(what), scope = parent.scope ?? parent;
    const item = {
      isBench, name, fn, parent, scope, ...read, ...placeOf(), children: [], hooks: newHooks(), namePath: [...parent.namePath, name],
      tags: withoutDoubles(parent.tags, read.tags), channels: withoutDoubles(parent.channels, read.channels), skip: read.skip || parent.skip || false, only: read.only || !!parent.only,
    };
    item.id = JSON.stringify(isBench ? [item.file, item.namePath, item.params] : [item.file, item.namePath]);
    parent.children.push(item);
    const over = new Promise((resolve) => { item.settle = resolve; });
    if (!isBench) item.built = this.building.run(item, async () => { try { await fn(); } catch (error) { item.wrong = { error }; } });
    return parent.isRoot ? over : Promise.resolve();
  }
  hook(kind, fn) { check.function(fn, 'fn'); this.here(`${kind}()`).hooks[kind].push({ fn, ...placeOf() }); }
  run(options = {}) {
    check.object(options, 'options');
    if (this.state !== 'declaring' || this.reading) throw invalidState('run() was called before');
    this.reading = true; // getters of the options could call it again
    let namePattern, samples, warmup, signal, yields;
    try { ({ namePattern, samples, warmup, signal, yieldBetweenSamples: yields } = options); } finally { this.reading = false; }
    if (namePattern !== undefined) {
      if (typeof namePattern !== 'string' && !(namePattern instanceof RegExp)) throw check.invalidType('options.namePattern', ['string', 'RegExp'], namePattern);
      namePattern = typeof namePattern === 'string' ? new RegExp(namePattern) : new RegExp(namePattern.source, namePattern.flags.replace(/[gy]/g, ''));
    }
    if (samples !== undefined) check.uint32(samples, 'options.samples', true);
    if (warmup !== undefined) check.uint32(warmup, 'options.warmup');
    check.signal(signal, 'options.signal');
    if (yields !== undefined) check.boolean(yields, 'options.yieldBetweenSamples');
    if (!this.root) this.enter(process.argv[1] ?? null, this.runId);
    const stream = new BenchmarksStream();
    this.start(stream, { namePattern, samples, warmup, signal, yields: yields ?? this.yields }).then(({ summary }) => {
      if (this.shared && !summary) process.exitCode ??= 1;
      stream.push(null);
    });
    return stream;
  }
  // To anything with `report(type, data)`. `afterwards` gives an error that is no benchmark's, if there is one.
  async start(stream, { namePattern, yields = this.yields, ...options }, afterwards) {
    this.state = 'running';
    return { summary: await new Run(this, stream, { ...options, yields, namePattern: typeof namePattern === 'string' ? new RegExp(namePattern) : namePattern, afterwards }).all() };
  }
}

// ---- A run

class Run {
  counts = { __proto__: null, completed: 0, failed: 0, skipped: 0, total: 0 }; success = true; seen = new Set(); benches = [];
  constructor(runner, stream, options) { Object.assign(this, { runner, stream, options }); }
  about(item) {
    const { scope, id, parent, name, namePath, file, line, column, tags, params } = item;
    return { __proto__: null, runId: this.runner.runId, fileRunId: scope.fileRunId, entryFile: scope.entryFile, benchId: id, parentId: parent.isRoot ? null : parent.id, name, namePath, file, line, column, tags, params };
  }
  // Tells of an error that is no benchmark's own.
  async problem(error, scope, place) {
    this.success = false;
    await this.stream.report('bench:diagnostic', { __proto__: null, runId: this.runner.runId, fileRunId: scope?.fileRunId ?? null, entryFile: scope?.entryFile ?? null, message: messageOf(error), level: 'error', error, ...(place && { file: place.file, line: place.line, column: place.column }) });
  }
  async all() {
    const { runner, stream } = this;
    let from;
    try {
      // The suites declare more suites while they are built.
      const built = async (item) => { await item.built; for (let i = 0; i < item.children.length; i++) await built(item.children[i]); };
      for (const root of runner.roots) await built(root);
      runner.state = 'closed';
      const collect = (item) => { for (const child of item.children) if (child.isBench) this.benches.push(child); else collect(child); };
      runner.roots.forEach(collect);
      const { namePattern, samples, warmup, yields } = this.options, only = this.benches.some((bench) => bench.only);
      this.counts.total = this.benches.length;
      for (const bench of this.benches) {
        bench.samples = samples ?? bench.samples;
        bench.warmup = warmup ?? bench.warmup;
        bench.reason = bench.skip || (only && !bench.only && 'only') || (namePattern && !namePattern.test(bench.namePath.join(' ')) && 'name pattern') || undefined;
        for (let at = bench; !bench.reason && at; at = at.parent) at.wanted = true;
      }
      for (const { error, scope } of runner.loadErrors) await this.problem(error, scope, { file: scope.entryFile });
      for (const bench of this.benches) {
        await stream.report('bench:plan', {
          ...this.about(bench), diagnosticChannels: bench.channels, samples: bench.samples, warmup: bench.warmup, timeout: bench.timeout === Infinity ? null : bench.timeout, yieldBetweenSamples: yields,
          selected: bench.reason === undefined, ...(bench.reason !== undefined && { skip: bench.reason }),
        });
      }
      from = now();
      for (const root of runner.roots) await this.group(root, []);
      const wrong = this.options.afterwards?.();
      if (wrong) await this.problem(wrong.error, wrong.scope, { file: wrong.scope?.entryFile ?? null });
      await this.summary(now() - from);
    } catch (error) { // of a listener: the rest does not run
      runner.state = 'closed';
      this.success = false;
      for (const bench of this.benches) if (!bench.over) { this.counts.failed++; this.settle(bench, { ...this.about(bench), samples: [], error }); }
      const settle = (item) => { for (const child of item.children) if (!child.isBench) { settle(child); child.settle(); } };
      runner.roots.forEach(settle);
      if (!this.summed) { try { await this.problem(error); } catch { /* it throws again */ } }
      try { if (!this.summed) await this.summary(0n); else await this.problem(error); } catch (again) { try { await this.problem(again); } catch { /* and again */ } }
    }
    return this.success;
  }
  async summary(duration) {
    const { runner: { runId, roots } } = this, files = roots.filter((root) => root.entryFile !== null || root.children.length), one = files.length <= 1 || files.every(({ entryFile }) => entryFile === null || entryFile === files.at(-1).entryFile) ? files.at(-1) ?? roots.at(-1) : undefined;
    this.summed = true;
    await this.stream.report('bench:summary', { __proto__: null, runId, fileRunId: one?.fileRunId ?? null, entryFile: one?.entryFile ?? null, file: one?.entryFile ?? null, success: this.success && !this.counts.failed, counts: this.counts, duration_ns: duration });
    if (this.counts.failed) this.success = false;
  }
  settle(bench, result) {
    bench.over = true;
    const { error, ...rest } = result, out = copyOf({ __proto__: null, ...rest });
    if ('error' in result) out.error = error === undefined ? new Error('the benchmark threw undefined') : error; // the one that was thrown
    bench.settle(out);
  }
  async complete(bench, more) {
    this.counts[more.skip !== undefined ? 'skipped' : 'error' in more ? 'failed' : 'completed']++;
    const result = { ...this.about(bench), samples: [], ...more };
    this.settle(bench, result);
    await this.stream.report('bench:complete', result);
  }
  // A suite, or all that a file has declared.
  async group(item, outer, wrong = item.wrong) {
    const around = [...outer, item];
    if (item.wrong) await this.problem(item.wrong.error, item.scope, item);
    if (item.wanted && !wrong) {
      for (const hook of item.hooks.before) try { await hook.fn(); } catch (error) { wrong = { error }; await this.problem(error, item.scope ?? item, hook); break; }
    }
    for (const child of item.children) {
      if (!child.isBench) { await this.group(child, around, wrong ?? child.wrong); child.settle(); } else await this.bench(child, around, wrong);
    }
    if (item.wanted) for (const hook of item.hooks.after) try { await hook.fn(); } catch (error) { await this.problem(error, item.scope ?? item, hook); }
  }
  async bench(bench, around, wrong) {
    const { stream, options } = this;
    if (bench.reason !== undefined) return this.complete(bench, { skip: bench.reason });
    if (wrong) return this.complete(bench, { error: wrong.error });
    if (this.stuck) return this.complete(bench, { error: aborted(this.stuck.error) }); // it could still be at work
    const identity = `${bench.scope.fileRunId} ${bench.id}`;
    if (this.seen.has(identity)) return this.complete(bench, { error: invalidState(`duplicate benchmark identity ${bench.id}`) });
    this.seen.add(identity);

    const controller = new AbortController(), samples = [], signals = [bench.signal, options.signal].filter(Boolean);
    let stopped, tellStop, left = bench.timeout, onStop;
    const stopping = new Promise((_, reject) => { tellStop = reject; });
    stopping.catch(() => {});
    const stop = (error) => { if (stopped) return; stopped = { error }; onStop?.(); tellStop(error); controller.abort(error); };
    const listeners = signals.map((signal) => { const listener = () => stop(aborted(signal.reason)); if (signal.aborted) listener(); else signal.addEventListener('abort', listener, { once: true }); return [signal, listener]; });
    const late = () => check.make(Error, 'ERR_OPERATION_FAILED', `Operation failed: the benchmark timed out after ${bench.timeout}ms`);
    // Runs a function on the benchmark's time, which does not go on while records are given to their readers.
    const timed = async (run) => {
      if (!stopped && left <= 0) stop(late());
      if (stopped) throw stopped.error;
      const start = now(), timer = left < 2 ** 31 ? setTimeout(() => stop(late()), Math.ceil(left)) : undefined;
      let pending, over = false;
      try {
        pending = (async () => run())().finally(() => { over = true; });
        return await Promise.race([pending, stopping]);
      } catch (error) {
        if (stopped && !over) {
          // It gets a moment to end; what runs on would be in the way of all that follow.
          let wait;
          await Promise.race([pending.catch(() => {}), new Promise((resolve) => { wait = setTimeout(resolve, 250); })]);
          clearTimeout(wait);
          if (!over) this.stuck = stopped;
        }
        throw error;
      } finally {
        clearTimeout(timer);
        left -= Number(now() - start) / 1e6;
        if (left <= 0) stop(late());
      }
    };
    const about = this.about(bench), forHooks = { name: bench.name, params: bench.params, signal: controller.signal };
    // One call of the function. True if the benchmark is done with it.
    const once = async (phase, index) => {
      const context = new BenchContext(bench, phase, index, controller.signal), names = bench.channels, { channel } = names.length ? require('diagnostics_channel') : {};
      let unheard;
      const heard = (message, name) => { try { context.diagnostic({ name, message }); } catch (error) { unheard ??= { error }; } };
      onStop = () => { for (const name of names) channel(name).unsubscribe(heard); };
      for (const name of names) channel(name).subscribe(heard);
      let failed;
      try { await timed(() => bench.fn(context)); } catch (error) { failed = { error }; } finally { onStop(); onStop = undefined; }
      const { error, sample, done, diagnostics } = resultsOf(context), ended = !stopped;
      closeContext(context);
      if (!failed) failed = unheard ?? (error && { error });
      if (!failed && phase === 'measurement') samples.push(sample);
      if (ended || !failed) for (const diagnostic of diagnostics) {
        try { await stream.report('bench:diagnostic', { ...about, phase, index, ...diagnostic }); } catch (thrown) { failed ??= { error: thrown }; break; }
      }
      if (failed) throw failed.error;
      if (phase === 'measurement') await stream.report('bench:sample', { ...about, index, ...sample });
      if (stopped) throw stopped.error;
      return phase === 'measurement' && done;
    };
    await stream.report('bench:start', about);
    let failed;
    const hooks = async (kind, list) => { for (const { hooks } of list) for (const { fn } of hooks[kind]) await (kind === 'afterEach' && failed ? fn(forHooks) : timed(() => fn(forHooks))); };
    try {
      await hooks('beforeEach', around);
      for (let i = 0; i < bench.warmup + bench.samples; i++) {
        if (i && options.yields) { await new Promise((resolve) => { setImmediate(resolve); }); if (stopped) throw stopped.error; }
        if (i < bench.warmup) await once('warmup', i); else if (await once('measurement', i - bench.warmup)) break;
      }
    } catch (error) { failed = { error }; }
    if (!this.stuck) {
      try { await hooks('afterEach', around.toReversed()); if (stopped && !failed) failed = stopped; } catch (error) { failed = { error }; }
    }
    for (const [signal, listener] of listeners) signal.removeEventListener('abort', listener);
    if (!stopped) controller.abort();
    return this.complete(bench, { samples, ...(samples.length && { summary: summaryOf(samples) }), ...(failed && { error: failed.error }) });
  }
}

// ---- The functions of the module, and those of a runner

const functionsOf = (runner, run) => {
  const declare = (isBench, more) => (...args) => runner().declare(isBench, args, more);
  const all = (isBench) => Object.assign(declare(isBench), { skip: declare(isBench, { skip: true }), only: declare(isBench, { only: true }) });
  const suite = all(false);
  return { ...Object.fromEntries(HOOKS.map((kind) => [kind, (fn) => runner().hook(kind, fn)])), bench: all(true), suite, describe: suite, run };
};
const createRunner = (options = {}) => {
  const runner = new Runner({ yields: check.boolean(check.object(options, 'options').yieldBetweenSamples === undefined ? true : options.yieldBetweenSamples, 'options.yieldBetweenSamples') });
  return functionsOf(() => runner, (given) => runner.run(given));
};
// With `bao --bench` the files only declare, and js/bao/bench.js starts the run.
const inFile = process.execArgv.includes('--bench'), isChild = inFile && process.env.NODE_BENCH_CONTEXT === 'child' && typeof process.send === 'function';
let shared;
const theRunner = () => {
  if (shared) return shared;
  shared = new Runner({ shared: !inFile, runId: (isChild && process.env.NODE_BENCH_RUN_ID) || newId() });
  if (inFile) shared.enter(null, (isChild && process.env.NODE_BENCH_FILE_RUN_ID) || newId()); // of --require and --import
  return shared;
};
const run = (options) => {
  if (inFile) throw invalidState('run() cannot be called from a file run with --bench');
  return theRunner().run(options);
};
const functions = functionsOf(theRunner, run);
module.exports = Object.assign(functions.bench, functions, {
  createRunner,
  runFile(file, options = {}) { return require('bao:bench').runFile(file, options); },
});
Object.defineProperty(module.exports, Symbol.for('bao.bench'), { value: { BenchmarksStream, aborted, copyOf, unpacked, errorOf, invalidState, messageOf, newId, theRunner, isChild } });
