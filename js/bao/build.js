// Bao.build: `bao build` for programs. It runs in a process of its own, so it does not hold up this one.
const { mkdtemp, rm } = require('fs/promises');
const { join, resolve } = require('path');
const list = (value) => (Array.isArray(value) ? value : value === undefined ? [] : [value]).map(String);

const resultOf = async (answer, outdir) => {
  const logs = answer.logs.map((message) => ({ level: answer.success ? 'warning' : 'error', message })), outputs = [];
  for (let i = 0; i < answer.outputs.length; i += 3) {
    for (const [path, kind] of [[answer.outputs[i], answer.outputs[i + 2]], [answer.outputs[i + 1], 'sourcemap']]) {
      if (!path) continue;
      const type = kind === 'sourcemap' ? 'application/json;charset=utf-8' : kind === 'asset' ? 'application/octet-stream' : 'text/javascript;charset=utf-8', file = Bao.file(path, { type });
      outputs.push(Object.assign(outdir === undefined ? new Blob([await file.bytes()], { type }) : file, { path, kind }));
    }
  }
  return { success: answer.success, outputs, logs };
};
// `watch: true`: gives the first result, with `stop()`, and tells `onBuild` of each one.
const watched = async (command, how, read, onBuild, clean) => {
  const child = Bao.spawn(command, how), first = Promise.withResolvers(), lines = (stream, use) => (async () => {
    let rest = '';
    for await (const text of stream.pipeThrough(new TextDecoderStream())) {
      const all = (rest + text).split('\n');
      rest = all.pop();
      for (const line of all) await use(line);
    }
  })();
  let error = '', stopped;
  const stop = () => (stopped ??= (async () => { child.kill(); await child.exited; await clean(); })());
  // What is wrong with the options is not an answer, and nothing will change it.
  const wrong = lines(child.stderr, (line) => {
    if (!line.startsWith('(bao) ')) error += `${line}\n`;
    else if (error) { first.reject(new Error(error.replace(/^error: /, '').trim())); child.kill(); }
  });
  lines(child.stdout, async (line) => {
    if (stopped) return;
    const result = Object.assign(await read(JSON.parse(line)), { stop });
    first.resolve(result);
    await onBuild?.(result);
  }).catch((error) => { first.reject(error); child.kill(); queueMicrotask(() => { throw error; }); });
  child.exited.then(() => wrong).then(() => first.reject(new Error(error.trim() || 'Bao.build: the build stopped')));
  return first.promise;
};

module.exports = async (options) => {
  const { entrypoints, outdir, target = 'browser', format, minify, sourcemap = 'none', external, define = {}, splitting, throw: throws = true, root, watch = false, onBuild, ...unknown } = options ?? {};
  if (!list(entrypoints).length) throw new TypeError('Bao.build: entrypoints must have at least one file');
  for (const name in unknown) throw new TypeError(`Bao.build: there is no option ${name}`);
  if (onBuild !== undefined && typeof onBuild !== 'function') throw new TypeError('Bao.build: onBuild must be a function');
  // Without a directory the files are only in memory.
  const to = outdir === undefined ? await mkdtemp(join(require('os').tmpdir(), 'bao-build-')) : resolve(String(outdir));
  const clean = async () => { if (outdir === undefined) await rm(to, { recursive: true, force: true }); };
  let stays = false;
  try {
    const args = ['build', '--json', ...list(entrypoints).map((file) => resolve(root ?? '', file)), '--outdir', to, '--target', String(target)];
    if (format) args.push('--format', String(format));
    if (minify === true) args.push('--minify');
    else if (minify) for (const part of ['whitespace', 'syntax', 'identifiers']) if (minify[part]) args.push(`--minify-${part}`);
    if (sourcemap && sourcemap !== 'none') args.push(`--sourcemap=${sourcemap === true ? 'linked' : sourcemap}`);
    if (splitting) args.push('--splitting');
    for (const name of list(external)) args.push('--external', name);
    for (const name in define) args.push('--define', `${name}=${define[name]}`);
    const how = { cwd: root, stderr: 'pipe', env: { ...process.env, BAO_AS_BAO: '1' } };
    if (watch) {
      const first = await watched([process.execPath, ...args, '--watch'], how, (answer) => resultOf(answer, outdir), onBuild, clean);
      stays = true;
      return first;
    }
    const child = Bao.spawn([process.execPath, ...args], how);
    const [out, error] = await Promise.all([new Response(child.stdout).text(), new Response(child.stderr).text(), child.exited]);
    let answer;
    try { answer = JSON.parse(out); } catch { throw new Error(error.replace(/^error: /, '').trim() || 'Bao.build: the build stopped'); }
    const result = await resultOf(answer, outdir), { logs } = result;
    if (!result.success && throws) throw Object.assign(new AggregateError(logs.map((l) => new Error(l.message)), `Bundle failed: ${logs[0].message}`), { logs });
    return result;
  } finally { if (!stays) await clean(); }
};
