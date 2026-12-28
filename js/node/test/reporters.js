// node:test/reporters. Each makes text of the events of a run (node:test).
const { Transform } = require('stream');
const { inspect } = globalThis.__bao_internal;
const path = require('path');

const forced = () => { const { FORCE_COLOR: force, NO_COLOR: no, NODE_DISABLE_COLORS: off } = process.env; return force !== undefined ? force !== '0' && force !== 'false' : no || off ? false : undefined; };
const colored = () => forced() ?? !!process.stdout.isTTY;
const codes = { blue: 34, green: 32, white: 39, yellow: 33, red: 31, gray: 90, reset: 0 };
const paint = (name) => (colored() ? `\x1b[${codes[name]}m` : '');
const shown = (value, colors) => { const options = { colors, breakLength: Infinity }; try { return inspect(value, options); } catch { return inspect(value, { ...options, customInspect: false }); } };

const SIGNS = { 'test:fail': '✖ ', 'test:pass': '✔ ', 'test:diagnostic': 'ℹ ' }, COLORS = { 'test:fail': 'red', 'test:pass': 'green', 'test:diagnostic': 'blue', info: 'blue', warn: 'yellow', error: 'red' };
const inner = (error) => (error?.code === 'ERR_TEST_FAILURE' && error.cause !== undefined ? error.cause : error);
const line = (type, data, details, indent = '') => {
  const { skip, todo, expectFailure } = data;
  let color = COLORS[type], sign = SIGNS[type], title = data.name;
  if (data.details?.duration_ms) title += ` ${paint('gray')}(${data.details.duration_ms}ms)${paint('white')}`;
  if (data.details?.passed_on_attempt !== undefined) title += ` ${paint('gray')}(passed on attempt ${data.details.passed_on_attempt})${paint('white')}`;
  const note = (value, name) => ` # ${typeof value === 'string' && value ? value : name}`;
  if (skip !== undefined) { title += note(skip, 'SKIP'); color = 'gray'; sign = '﹣ '; } else if (todo !== undefined) { title += note(todo, 'TODO'); if (type === 'test:fail') { color = 'yellow'; sign = '⚠ '; } } else if (expectFailure !== undefined) title += note(expectFailure, 'EXPECTED FAILURE');
  const error = details && data.details?.error ? `\n${shown(inner(data.details.error), colored()).replace(/^/gm, `${indent}  `).replace(/^ +$/gm, '')}` : '';
  return `${indent}${paint(color)}${sign}${title}${paint('white')}${error}`;
};

class SpecReporter extends Transform {
  #open = []; #failed = [];
  constructor() { super({ __proto__: null, writableObjectMode: true }); }
  _transform(event, encoding, done) { done(null, this.text(event)); }
  text({ type, data }) {
    const pad = '  '.repeat(data?.nesting ?? 0);
    switch (type) {
      case 'test:fail': case 'test:pass': {
        if (type === 'test:fail' && data.details?.error?.failureType !== 'subtestsFailed') this.#failed.push(data);
        // Those around it that have not been named yet.
        let out = '';
        if (this.#open.at(-1)?.nesting === data.nesting) this.#open.pop();
        for (const one of this.#open.splice(0)) out += `${'  '.repeat(one.nesting)}▶ ${one.name}\n`;
        return `${out}${line(type, data, false, pad)}\n`;
      }
      case 'test:start': this.#open.push(data); return undefined;
      case 'test:stdout': case 'test:stderr': return data.message;
      case 'test:diagnostic': return `${paint(COLORS[data.level] ?? 'blue')}${pad}ℹ ${data.message}${paint('white')}\n`;
      case 'test:interrupted': return `\n${paint('yellow')}Interrupted while running:${paint('white')}\n${data.tests.map((one) => `${'  '.repeat(one.nesting)}⚠ ${one.name}\n`).join('')}`;
      case 'test:summary': {
        if (data.file !== undefined || !this.#failed.length) return undefined;
        let out = `\n${paint('red')}✖ failing tests:${paint('white')}\n`;
        for (const one of this.#failed.splice(0)) out += `\n${one.file ? `test at ${path.relative(process.cwd(), one.file)}:${one.line}:${one.column}\n` : ''}${line('test:fail', one, true)}\n`;
        return out;
      }
    }
    return undefined;
  }
}
function spec(...args) { return Reflect.construct(SpecReporter, args); }

const tapText = (text) => String(text).replaceAll('\\', '\\\\').replaceAll('#', '\\#').replace(/[\b\f\t\n\r\v]/g, (c) => ({ '\b': '\\b', '\f': '\\f', '\t': '\\t', '\n': '\\n', '\r': '\\r', '\v': '\\v' })[c]);
const isAssertion = (value) => value !== null && typeof value === 'object' && 'expected' in value && 'actual' in value;
const UNWRAPPED = ['uncaughtException', 'testCodeFailure', 'hookFailed', 'unhandledRejection', 'subtestsFailed'];
const yaml = (pad, name, value, seen) => {
  if (value === undefined) return '';
  const head = `${pad}  ${name}:`;
  if (value === null) return `${head} ~\n`;
  if (typeof value === 'string' && /\r?\n/.test(value)) return `${head} |-\n${value.split(/\r?\n/).map((one) => `${pad}    ${one}\n`).join('')}`;
  if (typeof value !== 'object') return `${head} ${shown(value, false)}\n`;
  seen.add(value);
  let out = '', within = pad;
  if (name !== null) {
    if (value instanceof Date) return `${head} ${value.toISOString()}\n`;
    out = `${head}\n`;
    within += '  ';
  }
  const isError = Error.isError(value) || (typeof value.message === 'string' && typeof value.stack === 'string');
  for (const [key, one] of Object.entries(value)) {
    if (isError && (['cause', 'code', 'message', 'stack', 'name'].includes(key) || (isAssertion(value) && ['expected', 'actual', 'operator', 'generatedMessage', 'diff'].includes(key)))) continue;
    out += seen.has(one) ? `${within}  ${key}: <Circular>\n` : yaml(within, key, one, seen);
  }
  if (!isError) return out;
  let { message = '<unknown error>', name: kind, stack, code } = value, source = value;
  if (code === 'ERR_TEST_FAILURE' && UNWRAPPED.includes(value.failureType)) {
    const { cause } = value;
    stack = cause?.stack; code = cause?.code ?? code; kind = cause?.name ?? kind; message = cause?.message ?? message;
    source = cause;
  } else if (code === 'ERR_TEST_FAILURE') stack = undefined;
  out += yaml(within, 'error', message, seen);
  if (code) out += yaml(within, 'code', code, seen);
  if (kind && kind !== 'Error') out += yaml(within, 'name', kind, seen);
  if (isAssertion(source)) {
    out += yaml(within, 'expected', source.expected, seen) + yaml(within, 'actual', source.actual, seen);
    if (source.operator) out += yaml(within, 'operator', source.operator, seen);
  }
  const frames = typeof stack === 'string' ? stack.split('\n').filter((one) => one && /^\s+at |@/.test(one)).map((one) => one.trim().replace(/^at /, '')) : [];
  if (frames.length) out += `${within}  stack: |-\n${frames.map((one) => `${within}    ${one}\n`).join('')}`;
  return out;
};
const plain = (error) => (Error.isError(error) ? error : { failureType: error.failureType, error: error.message, code: error.code });
async function* tap(source) {
  yield 'TAP version 13\n';
  for await (const { type, data } of source) {
    const pad = '    '.repeat(data?.nesting ?? 0);
    switch (type) {
      case 'test:fail': case 'test:pass': {
        const note = (value, name) => (value === undefined ? '' : ` # ${name}${typeof value === 'string' && value ? ` ${tapText(value)}` : ''}`);
        yield `${pad}${type === 'test:fail' ? 'not ok' : 'ok'} ${data.testNumber}${data.name ? ` ${tapText(`- ${data.name}`)}` : ''}${data.skip !== undefined ? note(data.skip, 'SKIP') : data.todo !== undefined ? note(data.todo, 'TODO') : note(data.expectFailure, 'EXPECTED FAILURE')}\n`;
        const { duration_ms: ms, type: kind, error } = data.details, seen = new Set();
        yield `${pad}  ---\n${yaml(pad, 'duration_ms', ms, seen)}${yaml(pad, 'type', kind, seen)}${type === 'test:fail' && data.file ? yaml(pad, 'location', `${data.file}:${data.line}:${data.column}`, seen) : ''}${error ? yaml(pad, null, plain(error), seen) : ''}${pad}  ...\n`;
        break;
      }
      case 'test:plan': yield `${pad}1..${data.count}\n`; break;
      case 'test:start': yield `${pad}# Subtest: ${tapText(data.name)}\n`; break;
      case 'test:stdout': case 'test:stderr': for (const one of data.message.split(/\r?\n/)) if (one) yield `# ${tapText(one)}\n`; break;
      case 'test:diagnostic': yield `${pad}# ${tapText(data.message)}\n`; break;
      case 'test:interrupted': for (const one of data.tests) yield `# Interrupted while running: ${tapText(one.name)}\n`; break;
    }
  }
}

async function* dot(source) {
  const width = Math.max(process.stdout.columns ?? 20, 20), failed = [];
  let count = 0;
  for await (const { type, data } of source) {
    if (type === 'test:pass') yield `${paint('green')}.${paint('reset')}`;
    else if (type === 'test:fail') { yield `${paint('red')}X${paint('reset')}`; failed.push(data); } else continue;
    if (++count === width) { yield '\n'; count = 0; }
  }
  yield '\n';
  if (!failed.length) return;
  yield `\n${paint('red')}Failed tests:${paint('white')}\n\n`;
  for (const one of failed) yield `${line('test:fail', one, true)}\n`;
}

const forXML = (text, more = {}) => String(text).replace(/[&<"\n]/g, (c) => ({ '&': '&amp;', '<': '&lt;', ...more })[c] ?? c);
const treeText = (tree) => {
  if (typeof tree === 'string') return `${forXML(tree)}\n`;
  const { tag, attrs, nesting = 0, children = [], comment } = tree, pad = '\t'.repeat(nesting + 1);
  if (comment !== undefined) return `${pad}<!-- ${String(comment).replaceAll('--', '&#45;&#45;')} -->\n`;
  const head = `${pad}<${tag} ${Object.entries(attrs).map(([name, value]) => `${name}="${forXML(value, { '"': '&quot;', '\n': '&#10;' })}"`).join(' ')}`;
  return children.length ? `${head}>\n${children.map(treeText).join('')}${pad}</${tag}>\n` : `${head}/>\n`;
};
async function* junit(source) {
  yield '<?xml version="1.0" encoding="utf-8"?>\n<testsuites>\n';
  const roots = [];
  let at = null;
  const open = (data) => { const next = { attrs: { name: data.name }, nesting: data.nesting, parent: at, children: [], since: new Date() }; (at?.children ?? roots).push(next); at = next; };
  for await (const { type, data } of source) {
    if (type === 'test:start') open(data);
    else if (type === 'test:diagnostic') (at?.children ?? roots).push({ nesting: data.nesting, comment: data.message });
    else if (type === 'test:pass' || type === 'test:fail') {
      if (!at) open({ name: 'root', nesting: 0 });
      if (at.attrs.name !== data.name || at.nesting !== data.nesting) open(data);
      const test = at;
      at = at.parent;
      test.attrs.time = (data.details.duration_ms / 1000).toFixed(6);
      const cases = test.children.filter((one) => one.comment === undefined);
      if (cases.length) {
        test.tag = 'testsuite';
        const some = (tag) => cases.filter((one) => one.children.some((child) => child.tag === tag)).length;
        Object.assign(test.attrs, { disabled: 0, errors: 0, tests: cases.length, failures: cases.filter((one) => one.attrs.failures > 0 || one.children.some((child) => child.tag === 'failure')).length, skipped: some('skipped'), hostname: require('os').hostname(), timestamp: test.since.toISOString() });
        continue;
      }
      test.tag = 'testcase';
      const names = [];
      for (let one = test.parent; one; one = one.parent) names.unshift(one.attrs.name);
      test.attrs.classname = data.classname ?? (names.join(' > ') || 'test');
      if (data.file) test.attrs.file = data.file;
      if (data.skip !== undefined) test.children.push({ tag: 'skipped', nesting: data.nesting + 1, attrs: { type: 'skipped', message: data.skip } });
      if (data.todo !== undefined) test.children.push({ tag: 'skipped', nesting: data.nesting + 1, attrs: { type: 'todo', message: data.todo } });
      if (type === 'test:fail') {
        const { error } = data.details;
        test.children.push({ tag: 'failure', nesting: data.nesting + 1, attrs: { type: error?.failureType || error?.code, message: error?.message ?? '' }, children: [`${shown(error, false)}`] });
        test.attrs.failure = error?.message ?? '';
      }
    }
  }
  for (const one of roots) yield treeText(one);
  yield '</testsuites>\n';
}

// The lines that ran, for `run({ coverage })`: bao has them of `bao test --coverage` only.
class LcovReporter extends Transform {
  constructor(options) { super({ ...options, writableObjectMode: true, __proto__: null }); }
  _transform(event, encoding, done) { done(null); }
}
function lcov(...args) { return Reflect.construct(LcovReporter, args); }

module.exports = { dot, junit, spec, tap, lcov };
