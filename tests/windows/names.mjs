// A program that may read one folder only, and the other names that files have on Windows.
import fs from 'node:fs';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';

const windows = process.platform === 'win32';
if (!process.env.BaoAt) {
  const at = fs.realpathSync(fs.mkdtempSync(path.join(os.tmpdir(), 'bao-')));
  for (const folder of ['Open Folder', 'Open Folder2', 'secret']) {
    fs.mkdirSync(path.join(at, folder));
    fs.writeFileSync(path.join(at, folder, 'file.txt'), folder);
  }
  for (const name of ['pre.a', 'pre2']) fs.writeFileSync(path.join(at, name), name);
  const allowed = ['Open Folder', 'pre.*'].map((name) => `--allow-fs-read=${path.join(at, name)}`);
  const { stdout, stderr } = spawnSync(process.execPath, ['--permission', ...allowed, '--allow-net=localhost:1', import.meta.filename], { env: { ...process.env, BaoAt: at }, encoding: 'utf8' });
  fs.rmSync(at, { recursive: true });
  process.stdout.write(stdout + stderr);
} else {
  const at = process.env.BaoAt, open = path.join(at, 'Open Folder', 'file.txt'), secret = path.join(at, 'secret', 'file.txt');
  const wrong = [];
  const reads = (name, may) => {
    let result;
    try { result = fs.readFileSync(name, 'utf8'); } catch (e) { result = e.code; }
    if (may ? result === 'ERR_ACCESS_DENIED' || result === 'ENOENT' : result !== 'ERR_ACCESS_DENIED') wrong.push(`${name}: ${result}`);
  };
  reads(open, true);
  reads(path.join(at, 'pre.a'), true);
  reads(path.join(at, 'pre2'), false);
  reads(secret, false);
  reads(path.join(at, 'Open Folder2', 'file.txt'), false);
  reads(`${at}/Open Folder/../secret/file.txt`, false);
  if (windows) {
    const raw = (name) => '\\\\?\\' + name;
    for (const name of [open.toUpperCase(), open.toLowerCase(), open.replaceAll('\\', '/'), raw(open), raw(open).toLowerCase(), open.replace('file.txt', '.\\file.txt. .')]) reads(name, true);
    for (const name of [secret.toUpperCase(), raw(secret), raw(`${at}\\Open Folder\\..\\secret\\file.txt`), `${secret}::$DATA`, `${open}:stream`, `\\\\.\\${secret}`, '\\\\?\\GLOBALROOT' + secret.slice(2),
      `\\\\localhost\\${secret[0]}$${secret.slice(2)}`, `${secret[0]}:${path.relative(process.cwd(), secret)}`]) reads(name, false);
  }
  for (const type of ['junction', 'dir', undefined]) {
    let code = 'made';
    try { fs.symlinkSync(path.join(at, 'secret'), path.join(at, 'Open Folder', 'link'), type); } catch (e) { code = e.code; }
    if (code !== 'ERR_ACCESS_DENIED') wrong.push(`a link, ${type}: ${code}`);
  }
  // Another program may listen there, and the name leads to an address that no rule has.
  const code = await new Promise((done) => net.connect(2, '127.0.0.1').on('error', (e) => done(e.code)).on('connect', () => done('connected')));
  if (code !== 'ERR_ACCESS_DENIED') wrong.push(`net: ${code}`);
  const other = await fetch('http://localhost:1').then(() => 'answered', (e) => e.cause?.code ?? e.code);
  if (other === 'ERR_ACCESS_DENIED') wrong.push(`fetch: ${other}`);
  console.log(wrong.length ? wrong.join('\n') : 'held');
}
