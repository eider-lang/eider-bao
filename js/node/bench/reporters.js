// node:bench/reporters. Each makes text of the records of a run (node:bench).
const short = (rate) => {
  if (!Number.isFinite(rate)) return `${rate} ops/s`;
  const [size, unit] = [[1e9, 'G'], [1e6, 'M'], [1e3, 'k'], [1, '']].find(([size]) => Math.abs(rate) >= size) ?? [1, ''];
  return `${unit || Math.abs(rate) >= 1 ? (rate / size).toFixed(2) : rate.toPrecision(3)}${unit} ops/s`;
};
const textOf = (error) => (error !== null && typeof error === 'object' && 'message' in error ? error.message : String(error));
async function* spec(source) {
  const lines = [], diagnostics = [];
  let counts;
  for await (const { type, data } of source) {
    if (type === 'bench:diagnostic') diagnostics.push(`diagnostic: ${typeof data.message === 'string' ? data.message : require('util').inspect(data.message)}`);
    if (type === 'bench:summary') ({ counts } = data);
    if (type !== 'bench:complete') continue;
    const { params, samples, summary, skip } = data, given = Object.entries(params).map(([name, value]) => `${name}=${JSON.stringify(value)}`).join(', ');
    const name = `${(data.namePath ?? [data.name]).join(' > ')}${given ? ` [${given}]` : ''}`;
    let numbers = ['-', '-', '-'], warning = '-';
    if (skip !== undefined) warning = typeof skip === 'string' ? `skipped: ${skip}` : 'skipped';
    else if ('error' in data && data.error !== undefined) warning = `error: ${textOf(data.error)}`;
    else if (summary) {
      const { mean, median, coefficientOfVariation: varies, confidenceInterval: { lower, upper }, skewness } = summary;
      numbers = [short(mean), `[${short(lower)}, ${short(upper)}]`, short(median)];
      warning = [varies > 0.05 && 'noisy', Math.abs(skewness) > 1 && 'skewed'].filter(Boolean).join(', ') || '-';
    }
    lines.push([name, samples.length, ...numbers, warning].join(' | '));
  }
  if (!lines.length && !diagnostics.length && !counts) return;
  yield `${['benchmark | samples | mean rate | 95% CI | median rate | warning', ...lines, ...diagnostics].join('\n')}\n`;
  if (counts) yield `\n${counts.completed} completed, ${counts.failed} failed, ${counts.skipped} skipped\n`;
}
// What JSON has no form for: large integers and errors, and what has itself inside.
const plain = (value, above = []) => {
  if (typeof value === 'bigint') return String(value);
  if (value === null || typeof value !== 'object') return value;
  if (above.includes(value)) return '[Circular]';
  const inside = [...above, value];
  if (value instanceof Error) {
    const out = Object.fromEntries(['name', 'message', 'stack', 'code', 'cause', 'errors'].filter((name) => value[name] !== undefined).map((name) => [name, plain(value[name], inside)]));
    if (typeof out.stack === 'string' && !out.stack.includes(out.message)) out.stack = `${out.name}: ${out.message}\n${out.stack}`; // the engine's has only the calls
    return out;
  }
  if (Array.isArray(value)) return value.map((one) => plain(one, inside) ?? null);
  if (typeof value.toJSON === 'function') return value.toJSON();
  if (value instanceof Map) return [...value].map((pair) => plain(pair, inside));
  if (value instanceof Set) return [...value].map((one) => plain(one, inside));
  return Object.fromEntries(Object.keys(value).map((name) => [name, plain(value[name], inside)]));
};
async function* json(source) { for await (const record of source) yield `${JSON.stringify(plain(record)) ?? 'null'}\n`; }

module.exports = { json, spec };
