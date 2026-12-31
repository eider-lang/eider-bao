// The kernel's part of --permission (host/landlock.cpp): with --permission-kernel=only the runtime refuses nothing itself.
// Says "ok", or what is wrong. Where the kernel has no Landlock it says so, which CI does not accept.
import { spawn } from 'node:child_process';
import { mkdirSync, mkdtempSync, realpathSync, rmSync, symlinkSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:net';
import { tmpdir } from 'node:os';

const root = realpathSync(mkdtempSync(`${tmpdir()}/bao-kernel-`)), servers = [createServer((s) => s.end()), createServer((s) => s.end())];
const [open, shut] = await Promise.all(servers.map((s) => new Promise((done) => s.listen(0, '127.0.0.1', () => done(s.address().port)))));
const run = (options, file = 'probe.ts', extra = {}) => new Promise((done) => {
  const child = spawn(process.execPath, [...options, file], { cwd: root, env: { ...process.env, OPEN: open, SHUT: shut, ...extra } });
  let out = '';
  child.stdout.on('data', (text) => { out += text; }); child.stderr.on('data', (text) => { out += text; });
  child.on('close', (code) => done(`${out.trim()}${code ? ` (${code})` : ''}`));
});
let wrong = 0;
const same = (name, actual, expected) => { if (actual !== expected) { wrong++; console.log(`${name}\n  expected: ${expected}\n  actual:   ${actual}`); } };
try {
  const reset = () => {
    for (const name of ['in', 'out']) { rmSync(`${root}/${name}`, { recursive: true, force: true }); mkdirSync(`${root}/${name}`); writeFileSync(`${root}/${name}/a.txt`, name); }
    symlinkSync('../out/a.txt', `${root}/in/link`);
  };
  writeFileSync(`${root}/package.json`, '{ "type": "module" }');
  writeFileSync(`${root}/tsconfig.json`, '{ "extends": "./tsconfig.base.json" }');
  writeFileSync(`${root}/tsconfig.base.json`, '{ "compilerOptions": { "jsx": "react-jsx" } }');
  writeFileSync(`${root}/.env`, 'FROM_FILE=yes');
  // A letter for each thing that goes, and a dash for each that the kernel refuses.
  writeFileSync(`${root}/probe.ts`, `
import * as fs from 'node:fs'; import * as net from 'node:net'; import { spawnSync } from 'node:child_process'; import { Worker } from 'node:worker_threads';
let out = '';
const go = async (letter: string, what: () => unknown) => { try { await what(); out += letter; } catch (error: any) { out += ['EACCES', 'EPERM', 'EXDEV'].includes(error.code) ? '-' : \`[\${letter} \${error.code ?? error}]\`; } };
const connect = (port: unknown) => new Promise<void>((done, no) => { const s = net.connect(Number(port), '127.0.0.1', () => { s.destroy(); done(); }).on('error', no); });
// A port that another program has is one that the kernel did not refuse, which it does before it looks.
const listen = (port: number) => new Promise<void>((done, no) => { const s = net.createServer().listen(port, '127.0.0.1', () => s.close(() => done())).on('error', (error: any) => error.code === 'EADDRINUSE' ? done() : no(error)); });
await go('r', () => fs.readFileSync('in/a.txt')); await go('l', () => fs.readdirSync('in')); await go('R', () => fs.readFileSync('out/a.txt')); await go('L', () => fs.readdirSync('out')); await go('S', () => fs.readFileSync('in/link'));
await go('T', () => new Promise((done, no) => { new Worker("try { require('fs').readFileSync('out/a.txt'); postMessage(''); } catch (error) { require('worker_threads').parentPort.postMessage(error.code); }", { eval: true }).on('message', (code) => code ? no({ code }) : done(0)).on('error', (error) => no({ code: String(error) })); }));
await go('w', () => fs.writeFileSync('in/new', '1')); await go('m', () => { fs.mkdirSync('in/dir'); fs.renameSync('in/new', 'in/dir/new'); fs.rmSync('in/dir', { recursive: true }); });
await go('W', () => fs.writeFileSync('out/new', '1')); await go('A', () => fs.appendFileSync('out/a.txt', '')); await go('C', () => fs.truncateSync('out/a.txt', 1)); await go('M', () => fs.mkdirSync('out/dir')); await go('D', () => fs.unlinkSync('out/a.txt')); await go('V', () => fs.renameSync('in/a.txt', 'out/moved'));
await go('X', () => { const { error } = spawnSync('/bin/sh', ['-c', 'true']); if (error) throw error; });
await go('c', () => connect(process.env.OPEN)); await go('N', () => connect(process.env.SHUT)); await go('b', () => listen(0)); await go('B', () => listen(Number(process.env.SHUT) + 1 & 65535 || 2000));
console.log(out, process.env.FROM_FILE);`);
  reset();
  const { holds, reason } = JSON.parse(await run(['--permission', '-p'], 'JSON.stringify(process.permission.kernel)'));
  if (!holds.length) { console.log(`skipped: ${reason}`); process.exitCode = process.env.CI ? 1 : 0; } else {
    const tcp = holds.includes('net');
    same('holds', holds.join(), `child-process,fs-read,fs-write${tcp ? ',net' : ''}`);
    const only = ['--permission', '--permission-kernel=only'], cases = [
      ['nothing', [], `${'-'.repeat(15)}${tcp ? '----' : 'cNbB'}`],
      ['one folder and port', ['--allow-fs-read=in', '--allow-fs-write=in', `--allow-net=127.0.0.1:${open}`], `rl----wm-------${tcp ? 'c-b-' : 'cNbB'}`],
      ['all reading', ['--allow-fs-read=*'], `rlRLST---------${tcp ? '----' : 'cNbB'}`],
      ['all writing and hosts', ['--allow-fs-write=*', '--allow-net=*'], '------w-WA-MDV-cNbB'], // truncate and rm read, too
      ['a file, and one to come', ['--allow-fs-read=in/a.txt', '--allow-fs-write=in/new'], `r-----w--------${tcp ? '----' : 'cNbB'}`],
    ];
    for (const [name, options, expected] of cases) { reset(); same(name, await run([...only, ...options]), `${expected} yes`); }
    // With both, where a link leads out of what is allowed only the kernel refuses.
    reset();
    writeFileSync(`${root}/link.tsx`, "import { readFileSync } from 'node:fs'; for (const name of ['in/a.txt', 'in/link', 'out/a.txt']) try { console.log(readFileSync(name, 'utf8')); } catch (error) { console.log(error.code); }");
    same('a link', await run(['--permission', '--permission-kernel=require', '--allow-fs-read=in'], 'link.tsx'), 'in\nEACCES\nERR_ACCESS_DENIED');
    same('off', await run(['--permission', '--permission-kernel=off', '--allow-fs-read=in'], 'link.tsx'), 'in\nout\nERR_ACCESS_DENIED');
    writeFileSync(`${root}/package.json`, '{ "bao": { "permissions": { "fs-read": ["in"], "kernel": "require" } } }');
    same('package.json', await run([], 'link.tsx'), 'in\nEACCES\nERR_ACCESS_DENIED');
    same('programs', await run(['--permission', '--allow-child-process', '--no-warnings', '-p'], 'process.permission.kernel.holds.length'), '0');
    same('require with programs', await run(['--allow-child-process'], 'link.tsx'), 'error: the kernel cannot hold the permissions: programs that are started would be held to the same, so not with --allow-child-process (1)');
    if (!wrong) console.log('ok');
  }
} finally { servers.forEach((s) => s.close()); rmSync(root, { recursive: true, force: true }); }
if (wrong) process.exitCode = 1;
