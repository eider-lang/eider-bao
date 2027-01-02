// Work that programs do, with what all four runtimes have. Prints the best of some runs of each, in milliseconds.
import { createHash, randomBytes } from 'node:crypto';
import { gzipSync, gunzipSync } from 'node:zlib';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { readFile } from 'node:fs/promises';
import { spawnSync } from 'node:child_process';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
const dir = mkdtempSync(join(tmpdir(), 'work-')), file = join(dir, 'a');
writeFileSync(file, 'x'.repeat(4096));
const bytes = randomBytes(32 * 1048576), people = Array.from({ length: 50000 }, (_, id) => ({ id, name: `person ${id}`, tags: ['a', 'b', String(id % 97)], at: { x: id / 3, y: -id } }));
const json = JSON.stringify(people), text = Buffer.from(json), packed = gzipSync(text), words = json.repeat(4);
class Body { constructor(i) { this.x = i; this.y = i * 2; this.z = i * 3; this.vx = this.vy = this.vz = 0; this.m = 1 + (i % 3); } }
const jobs = {
  'numbers (n-body)'() {
    const all = Array.from({ length: 200 }, (_, i) => new Body(i));
    for (let step = 0; step < 50; step++) {
      for (const a of all) for (const b of all) if (a !== b) { const dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z, d = Math.sqrt(dx * dx + dy * dy + dz * dz + 0.01), f = b.m / (d * d * d); a.vx += dx * f; a.vy += dy * f; a.vz += dz * f; }
      for (const a of all) { a.x += a.vx * 0.01; a.y += a.vy * 0.01; a.z += a.vz * 0.01; }
    }
    return all[0].x;
  },
  'sort and group 50,000 objects'() { const by = new Map(); for (const p of [...people].sort((a, b) => (a.name < b.name ? -1 : 1))) { const k = p.tags[2]; by.set(k, (by.get(k) ?? 0) + p.at.x); } return by.size; },
  'regular expressions, 17 MB'() { let n = 0; for (const m of words.matchAll(/"name":"person (\d+)7"/g)) n += m[1].length; return n; },
  'JSON.parse, 4 MB'() { return JSON.parse(json).length; },
  'JSON.stringify, 4 MB'() { return JSON.stringify(people).length; },
  'SHA-256, 32 MB'() { return createHash('sha256').update(bytes).digest('hex').length; },
  'gzip, 4 MB'() { return gzipSync(text).length; },
  'gunzip, 4 MB'() { return gunzipSync(packed).length; },
  'readFileSync, 4 KB, 5,000 times'() { let n = 0; for (let i = 0; i < 5000; i++) n += readFileSync(file).length; return n; },
  async 'readFile, 4 KB, 5,000 times'() { let n = 0; for (let i = 0; i < 100; i++) for (const one of await Promise.all(Array.from({ length: 50 }, () => readFile(file)))) n += one.length; return n; },
  'start a program, 50 times'() { for (let i = 0; i < 50; i++) if (spawnSync('/bin/true').status !== 0) throw new Error('it did not run'); return 1; },
};
const out = {};
for (const [name, job] of Object.entries(jobs)) {
  let best = Infinity;
  const end = performance.now() + 700;
  for (let i = 0; i < 3 || (performance.now() < end && i < 30); i++) { const from = performance.now(); if (!(await job())) throw new Error(name); best = Math.min(best, performance.now() - from); }
  out[name] = best;
}
rmSync(dir, { recursive: true });
console.log(JSON.stringify(out));
