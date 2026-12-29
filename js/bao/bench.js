// Files of benchmarks: `bao --bench [options] files`, and runFile() of node:bench. A file runs in a
// program of its own, which sends each record and waits until it was taken.
const fs = require('fs');
const path = require('path');
const bench = require('node:bench');
const { check, inspect } = globalThis.__bao_internal;
const { BenchmarksStream, aborted, copyOf, unpacked, errorOf, invalidState, messageOf, newId, theRunner, isChild } = bench[Symbol.for('bao.bench')];
const RECORD = 'node:bench:record', ACK = 'node:bench:ack', KILL_AFTER = 1000;
const { setTimeout, clearTimeout } = globalThis;

// ---- What a file's program sends is checked before it is passed on

const isText = (value) => typeof value === 'string', isCount = (value, least = 0) => Number.isInteger(value) && value >= least;
const isPlace = (data) => isText(data.benchId) && isText(data.name) && Array.isArray(data.namePath) && data.namePath.length > 0 && data.namePath.every(isText) && (data.parentId === null || isText(data.parentId))
  && isText(data.file) && isCount(data.line) && isCount(data.column) && Array.isArray(data.tags) && data.tags.every(isText) && data.params !== null && typeof data.params === 'object';
const TYPES = ['plan', 'start', 'sample', 'complete', 'diagnostic', 'summary'].map((name) => `bench:${name}`);
class Records {
  plans = new Map(); planned = 0; counts = { __proto__: null, completed: 0, failed: 0, skipped: 0, total: 0 }; summary = null; started = false;
  constructor(ids) { this.ids = ids; }
  // Throws if the record is wrong, or comes at a wrong time.
  take({ id, record }) {
    const wrong = (what) => invalidState(`the benchmark process sent what is not a valid ${what}`), { ids, plans, counts } = this;
    if (!Number.isSafeInteger(id) || id < 0) throw invalidState('the benchmark process did not send a valid record sequence');
    const type = record?.type, data = record?.data;
    if (!TYPES.includes(type) || data === null || typeof data !== 'object' || data.runId !== ids.runId || data.fileRunId !== ids.fileRunId || (data.entryFile !== null && data.entryFile !== ids.entryFile)) throw wrong('benchmark record');
    const ofBench = data.benchId !== undefined || !['bench:diagnostic', 'bench:summary'].includes(type);
    if (ofBench && !isPlace(data)) throw wrong('benchmark record');
    if (type === 'bench:plan' && !(isCount(data.samples, 1) && isCount(data.warmup) && (data.timeout === null || data.timeout >= 0) && typeof data.selected === 'boolean' && typeof data.yieldBetweenSamples === 'boolean')) throw wrong('benchmark plan');
    if (type === 'bench:sample' && !(isCount(data.index) && isCount(data.operations, 1) && typeof data.duration_ns === 'bigint' && typeof data.rate === 'number')) throw wrong('benchmark sample');
    if (type === 'bench:complete' && !Array.isArray(data.samples)) throw wrong('benchmark record');
    if (type === 'bench:diagnostic' && !(ofBench ? ['info', 'warning'].includes(data.level) && isCount(data.index) && ['warmup', 'measurement'].includes(data.phase) : ['info', 'warning', 'error'].includes(data.level))) throw wrong('benchmark diagnostic');
    if (type === 'bench:summary' && !(typeof data.success === 'boolean' && typeof data.duration_ns === 'bigint' && Object.keys(counts).every((name) => isCount(data.counts?.[name])))) throw wrong('benchmark summary');
    const plan = plans.get(data.benchId);
    if (this.summary || (type === 'bench:plan' ? this.started : ofBench && !(plan?.left > 0)) || (type === 'bench:sample' && !plan.started)) throw invalidState('the benchmark process did not send a valid lifecycle sequence');
    if (type === 'bench:plan') { counts.total++; if (plan) plan.left++; else plans.set(data.benchId, { left: 1 }); }
    if (type === 'bench:start') this.started = plan.started = true;
    if (type === 'bench:complete') { this.started = true; plan.left--; counts['skip' in data ? 'skipped' : 'error' in data ? 'failed' : 'completed']++; }
    if (type === 'bench:summary') this.summary = data;
  }
}

// ---- A file in a program of its own. `tell(type, data)` gives its records on; the answer is its counts.

const runProgram = async ({ file, execPath, execArgv, env, signal, runId, tell, access, onChild }) => {
  const fileRunId = newId(), records = new Records({ runId, fileRunId, entryFile: file });
  let success = true, child, ended = false, gone = false, timer;
  // One after the other, in the order in which they came.
  let last = Promise.resolve();
  const next = (run) => { last = last.then(run); return last; };
  const say = (message, more) => tell('bench:diagnostic', { __proto__: null, runId, fileRunId, entryFile: file, file, message, ...more });
  const problem = (error) => { success = false; return say(messageOf(error), { level: 'error', error }); };
  const end = () => {
    if (ended) return;
    ended = true;
    if (!child || gone) return;
    child.kill('SIGTERM');
    timer = setTimeout(() => child.kill('SIGKILL'), KILL_AFTER);
  };
  const onAbort = () => { if (ended) return; next(() => problem(aborted(signal.reason))); end(); };
  const answer = () => ({ success: success && !!records.summary?.success, counts: records.summary?.counts ?? records.counts, fileRunId });
  if (signal?.aborted) { await problem(aborted(signal.reason)); return answer(); }
  try {
    access?.();
    child = require('child_process').spawn(execPath, [...execArgv, file], { env: { ...env, NODE_BENCH_CONTEXT: 'child', NODE_BENCH_RUN_ID: runId, NODE_BENCH_FILE_RUN_ID: fileRunId }, stdio: ['ignore', 'pipe', 'pipe', 'ipc'], serialization: 'advanced' });
  } catch (error) { await problem(error); return answer(); }
  onChild?.(end);
  signal?.addEventListener('abort', onAbort, { once: true });
  child.on('message', (message) => {
    if (message?.type !== RECORD) return; // the program's own
    next(async () => {
      if (ended) return;
      try { records.take(message); } catch (error) { await problem(error); end(); return; }
      const { type, data } = message.record;
      if (type !== 'bench:summary') await tell(type, unpacked(data));
      if (!gone && child.connected) child.send({ type: ACK, id: message.id }, undefined, undefined, () => {});
    });
  });
  const printed = async (name) => { child[name].setEncoding('utf8'); for await (const text of child[name]) await next(() => say(text, { level: 'info', stream: name })); };
  const outputs = Promise.all(['stdout', 'stderr'].map((name) => printed(name).catch(() => {})));
  const [code, by, failed] = await new Promise((resolve) => { child.once('error', (error) => { if (child.pid === undefined) resolve([null, null, error]); }); child.once('exit', (...how) => { gone = true; resolve(how); }); });
  if (!failed) await Promise.all([outputs, new Promise((resolve) => { if (child.connected) child.once('disconnect', resolve); else resolve(); })]);
  clearTimeout(timer);
  await next(() => {});
  signal?.removeEventListener('abort', onAbort);
  if (failed) await problem(failed);
  else if (!ended && (by || code) && !(code === 1 && records.summary && !records.summary.success)) await problem(new Error(`The benchmark file ${file} failed with ${by ? `signal ${by}` : `exit code ${code}`}`));
  else if (!ended && !records.summary) await problem(new Error(`The benchmark file ${file} ended before its benchmarks`));
  return answer();
};

// ---- runFile()

// Options that start something else, or that are for the runner itself.
const OTHER = /^--(?:bench(?:-.*)?|eval|print|check|interactive|test(?:-.*)?|watch(?:-.*)?|run|prof-process|build-snapshot(?:-config)?|build-sea|experimental-sea-config|version|help|v8-options|completion-bash|env-file.*)$/;
const VALUED = new Set(['--require', '--import', '--conditions', '--loader', '--experimental-loader', '--input-type', '--unhandled-rejections', '--disable-warning', '--redirect-warnings', '--title', '--max-http-header-size', '--allow-fs-read', '--allow-fs-write', '--tls-cipher-list', '--tls-keylog']);
const SHORT = { __proto__: null, '-r': '--require', '-C': '--conditions' };
// Calls `keep(options)` for each option with its value, or `refuse(option)`.
const eachOption = (all, keep, refuse) => {
  for (let i = 0; i < all.length; i++) {
    const given = all[i], [name] = given.split('=', 1), full = SHORT[name] ?? (name.startsWith('--') ? `--${name.slice(2).replaceAll('_', '-')}` : name), hasValue = given.includes('=');
    if (!given.startsWith('--') && !SHORT[given]) { if (refuse(given) && /^-(?:e|p|pe)$/.test(given)) i++; continue; } // and what it runs
    if (OTHER.test(full) || full === '--') { if (refuse(given) && !hasValue && ['--eval', '--print'].includes(full)) i++; continue; }
    if (!VALUED.has(full)) { keep(given); continue; }
    if (hasValue ? given.endsWith('=') : !all[i + 1]) { refuse(given); continue; }
    if (hasValue) keep(given); else keep(given, all[++i]);
  }
};
const runFile = (file, options = {}) => {
  if (Buffer.isBuffer(file)) file = file.toString(); else if (file instanceof URL) file = require('url').fileURLToPath(file); else if (typeof file !== 'string') throw check.invalidType('path', ['string', 'Buffer', 'URL'], file);
  if (file.includes('\0')) throw check.invalidValue('path', file, 'must be a string without null bytes');
  check.object(options, 'options');
  const { env, execArgv, signal } = options, taken = [], variables = {};
  if (env !== undefined) check.object(env, 'options.env');
  for (const [name, value] of Object.entries(env ?? process.env)) {
    if (value === undefined) continue;
    check.string(value, `options.env.${name}`);
    if (value.includes('\0') || name.includes('\0')) throw check.invalidValue(`options.env.${name}`, value, 'must be a string without null bytes');
    if (!['NODE_OPTIONS', 'NODE_CHANNEL_FD', 'NODE_CHANNEL_SERIALIZATION_MODE'].includes(name)) variables[name] = value;
  }
  if (execArgv !== undefined) check.array(execArgv, 'options.execArgv').forEach((one, i) => check.string(one, `options.execArgv[${i}]`));
  eachOption(execArgv ?? process.execArgv, (...kept) => taken.push(...kept), (option) => {
    if (execArgv !== undefined) throw check.invalidValue('options.execArgv', option, 'has an option that a benchmark file cannot have');
    return true;
  });
  if (signal !== undefined && !(signal instanceof AbortSignal)) throw check.invalidType('options.signal', 'AbortSignal', signal);
  const entry = path.resolve(file), { execPath } = process, runId = newId(), from = process.hrtime.bigint();
  let end;
  const stream = new BenchmarksStream(() => end?.()), tell = (type, data) => stream.report(type, data).catch((error) => { stream.destroy(error); });
  process.nextTick(async () => {
    if (stream.destroyed) return;
    const { success, counts, fileRunId } = await runProgram({ file: entry, execPath, execArgv: [...taken, '--bench'], env: variables, signal, runId, tell, access: () => __bao_permission(3, 0, entry), onChild: (stop) => { end = stop; } });
    await tell('bench:summary', { __proto__: null, runId, fileRunId, entryFile: entry, file: entry, success, counts, duration_ns: process.hrtime.bigint() - from });
    if (!stream.destroyed) stream.push(null);
  });
  return stream;
};

// ---- bao --bench

const fatal = (text) => { fs.writeSync(2, `${text}\n`); process.exit(1); };
const readFlags = () => {
  const all = (name) => process.execArgv.filter((one) => one.startsWith(`--bench-${name}=`)).map((one) => one.slice(name.length + 9)), last = (name) => all(name).at(-1);
  const count = (name, least) => {
    const text = last(name);
    if (text === undefined) return undefined;
    if (!/^-?\d+$/.test(text)) fatal(`bao: invalid value for --bench-${name}`);
    if (Number(text) < least) fatal(least ? `bao: --bench-${name} must be greater than 0` : `bao: --bench-${name} is out of range`);
    if (Number(text) > 4294967295) fatal(`bao: the value of --bench-${name} is out of range`);
    return Number(text);
  };
  const isolation = last('isolation') ?? 'process', samples = count('samples', 1), warmup = count('warmup', 0), namePattern = last('name-pattern');
  if (isolation !== 'process' && isolation !== 'none') fatal('bao: invalid value for --bench-isolation');
  try { new RegExp(namePattern ?? ''); } catch (error) { fatal(`bao: --bench-name-pattern has an invalid regular expression: ${error.message}`); }
  let reporters = all('reporter'), destinations = all('reporter-destination');
  if (!reporters.length) reporters = ['spec'];
  if (reporters.length === 1 && !destinations.length) destinations = ['stdout'];
  if (reporters.length !== destinations.length) fatal(`The argument '--bench-reporter' must match the number of specified '--bench-reporter-destination'. Received ${inspect(reporters)}`);
  return { isolation, reporters, destinations, namePattern, samples, warmup };
};
const findFiles = (patterns) => {
  const isFile = (file) => { try { return fs.statSync(file).isFile(); } catch { return false; } };
  if (!patterns.length) fatal('--bench requires at least one file or glob');
  const files = new Set(patterns.flatMap((pattern) => (isFile(pattern) ? [pattern] : fs.globSync(pattern))).map((file) => path.resolve(file)).filter(isFile));
  if (!files.size) fatal(`Could not find '${patterns.join(', ')}'`);
  return [...files].sort();
};
const loadReporter = async (name) => {
  let reporter = require('node:bench/reporters')[name];
  if (!reporter) {
    const url = /^(?:file|data|node):/.test(name) ? name : require('url').pathToFileURL(require('module').createRequire(path.join(process.cwd(), '_')).resolve(name)).href, loaded = await import(url);
    reporter = loaded.default ?? loaded;
  }
  if (typeof reporter === 'function' && /^class\b/.test(Function.prototype.toString.call(reporter))) reporter = new reporter();
  if (typeof reporter !== 'function' && typeof reporter?.pipe !== 'function') throw new TypeError(`'${name}' is not a valid reporter`);
  return reporter;
};
const load = async (runner, file) => {
  const fileRunId = isChild ? process.env.NODE_BENCH_FILE_RUN_ID : newId(), scope = runner.enter(file, fileRunId);
  try { await import(require('url').pathToFileURL(file).href); } catch (error) { runner.loadErrors.push({ error, scope }); }
};
// What the files leave as the exit code is an error, and then the code is that of errors.
const leftCode = (scope) => () => {
  if (!process.exitCode) return undefined;
  const error = new Error(`A benchmark file set exit code ${process.exitCode}`);
  process.exitCode = 1;
  return { error, scope };
};
const main = async (patterns) => {
  const flags = readFlags(), files = findFiles(patterns), runner = theRunner(), { namePattern, samples, warmup } = flags;
  process.argv = [process.argv[0], files[0]];
  if (isChild) { // the records go to the program that started this one
    if (files.length !== 1) fatal('A benchmark child process requires exactly one file');
    const waiting = new Map();
    let id = 0;
    const onMessage = (message) => { if (message?.type !== ACK) return; waiting.get(message.id)?.(); waiting.delete(message.id); };
    const report = (type, data) => new Promise((resolve, reject) => {
      const copy = copyOf(data, new Map(), true);
      if ('error' in data) copy.error = copyOf(errorOf(data.error), new Map(), true);
      waiting.set(id, resolve);
      process.send({ type: RECORD, id: id++, record: { type, data: copy } }, undefined, undefined, (error) => { if (error) reject(error); });
    }).catch((error) => fatal(error?.stack ? `${messageOf(error)}\n${error.stack}` : messageOf(error)));
    process.on('message', onMessage);
    await load(runner, files[0]);
    const { summary } = await runner.start({ report }, { namePattern, samples, warmup }, leftCode(runner.root));
    if (!summary) process.exitCode ??= 1;
    process.off('message', onMessage);
    if (process.connected) process.disconnect();
    return;
  }
  const streams = flags.reporters.map(() => new BenchmarksStream()), failed = (error) => fatal(error?.stack ? `${messageOf(error)}\n${error.stack}` : messageOf(error));
  const reporters = await Promise.all(flags.reporters.map(loadReporter));
  const written = streams.map((stream, i) => new Promise((resolve) => {
    const name = flags.destinations[i], standard = { stdout: process.stdout, stderr: process.stderr }[name], out = standard ?? fs.createWriteStream(name), reporter = reporters[i];
    const text = typeof reporter === 'function' ? require('stream').Readable.from(reporter(stream)) : stream.pipe(reporter);
    for (const one of [stream, text, out]) one.on('error', failed);
    text.pipe(out, { end: !standard });
    if (standard) text.on('end', resolve); else out.on('close', resolve);
  }));
  const tell = async (type, data) => { for (const stream of streams) await stream.report(type, data); };
  let success;
  if (flags.isolation === 'none') {
    for (const file of files) { process.argv[1] = file; await load(runner, file); }
    ({ summary: success } = await runner.start({ report: tell }, { namePattern, samples, warmup }, leftCode()));
  } else {
    const { runId } = runner, from = process.hrtime.bigint(), counts = { __proto__: null, completed: 0, failed: 0, skipped: 0, total: 0 }, execArgv = [], env = { ...process.env }, ids = [];
    // The options that Node would give on; those of the reports stay here.
    for (const option of process.execArgv) if (!/^--bench-(?:reporter|reporter-destination|isolation)=/.test(option)) execArgv.push(option);
    delete env.NODE_OPTIONS;
    success = true;
    for (const file of files) {
      const one = await runProgram({ file, execPath: process.execPath, execArgv, env, runId, tell });
      success &&= one.success;
      ids.push(one.fileRunId);
      for (const name of Object.keys(counts)) counts[name] += one.counts[name];
    }
    const single = files.length === 1;
    await tell('bench:summary', { __proto__: null, runId, fileRunId: single ? ids[0] : null, entryFile: single ? files[0] : null, file: single ? files[0] : null, success, counts, duration_ns: process.hrtime.bigint() - from });
  }
  for (const stream of streams) stream.push(null);
  await Promise.all(written);
  if (!success) process.exitCode ??= 1;
};

module.exports = { runFile, main };
