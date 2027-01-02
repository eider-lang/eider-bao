#!/usr/bin/env python3
"""bao beside Node, Bun and Deno: starting, serving, installing, bundling and work in JavaScript.

  BUN=... DENO=... NODE=... ESBUILD=... H2LOAD=... bench/compare/run.py [start|work|serve|install|bundle]...

After scripts/build.sh --release. Each runtime gets the same program and they take turns, so that what else the machine
does meets all of them. Prints tables in Markdown with medians; `serve` and the rest need nothing else to run meanwhile.
"""
import json, os, re, resource, shutil, signal, statistics, subprocess, sys, tempfile, time, urllib.request
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(os.path.dirname(here))
env = os.environ
tools = {'bao': env.get('BAO', root + '/build/bao'), 'node': env.get('NODE', 'node'), 'bun': env.get('BUN', 'bun'), 'deno': env.get('DENO', 'deno')}
tools = {k: shutil.which(v) or sys.exit(f'there is no {v}') for k, v in tools.items()}
h2load = env.get('H2LOAD', 'h2load'); cpus = os.cpu_count()
tmp = tempfile.mkdtemp(prefix='bao-compare-')
quiet = dict(stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
med = statistics.median
def command(tool, file, *more): return [tools[tool], *(['run', '-A', '--no-check'] if tool == 'deno' else []), file, *more]
def once(args, cwd=tmp):
    "Milliseconds, and the most memory in MB."
    from_ = time.perf_counter(); p = subprocess.Popen(args, cwd=cwd, **quiet); _, status, used = os.wait4(p.pid, 0); took = time.perf_counter() - from_
    p.returncode = os.waitstatus_to_exitcode(status)
    if p.returncode: sys.exit(f'{args} ended with {p.returncode}')
    return took * 1000, used.ru_maxrss / 1024
def turns(rounds, names, job):
    got = {n: [] for n in names}
    for i in range(rounds):
        for n in names[i % len(names):] + names[:i % len(names)]: got[n].append(job(n))
    return got
def table(head, rows): print('| ' + ' | '.join(head) + ' |\n|---|' + '---:|' * (len(head) - 1)); [print('| ' + ' | '.join(map(str, r)) + ' |') for r in rows]; print(flush=True)

def start():
    files = {'hello in JavaScript': ('a.mjs', 'console.log("hello")'), 'hello in TypeScript': ('b.ts', 'const name: string = "hello"; console.log(name)'),
             'a program that imports express, zod and lodash': ('c.mjs', 'import express from "express"; import { z } from "zod"; import _ from "lodash"; console.log(typeof express, typeof z, typeof _)')}
    open(tmp + '/package.json', 'w').write('{"type":"module","dependencies":{"express":"5","zod":"4","lodash":"4"}}')
    subprocess.run([tools['bao'], 'install'], cwd=tmp, check=True, **quiet)
    rows = []
    for name, (file, text) in files.items():
        open(f'{tmp}/{file}', 'w').write(text)
        for t in tools: once(command(t, file))
        got = turns(25, list(tools), lambda t: once(command(t, file)))
        rows.append([name] + [f'{med(x[0] for x in got[t]):.1f} ms, {med(x[1] for x in got[t]):.0f} MB' for t in tools])
    table(['Start to end'] + list(tools), rows)

def work():
    got = turns(3, list(tools), lambda t: json.loads(subprocess.run(command(t, here + '/work.mjs'), cwd=tmp, check=True, capture_output=True).stdout))
    table(['Work'] + list(tools), [[name] + [f'{med(r[name] for r in got[t]):.1f} ms' for t in tools] for name in got['bao'][0]])

def ticks(pid): f = open(f'/proc/{pid}/stat').read().rsplit(')', 1)[1].split(); return (int(f[11]) + int(f[12])) / os.sysconf('SC_CLK_TCK')
def rss(pid): return int(re.search(r'VmRSS:\s+(\d+)', open(f'/proc/{pid}/status').read())[1]) / 1024
def serve():
    body = tmp + '/body.json'; json.dump({'items': [{'id': i, 'name': f'item {i}'} for i in range(20)]}, open(body, 'w'))
    rows = []
    for kind in ('own server', 'node:http'):
        for pinned in (True, False):
            for post in (False, True):
                def one(t):
                    args = command(t, here + '/serve.mjs', *(['node'] if kind == 'node:http' else []))
                    p = subprocess.Popen((['taskset', '-c', '0'] if pinned else []) + args, **quiet)
                    for _ in range(200):
                        try: urllib.request.urlopen('http://127.0.0.1:8087/').read(); break
                        except OSError: time.sleep(0.02)
                    load = ['taskset', '-c', f'2-{cpus - 1}', h2load, '--h1', '-t', '3', '-c', '64'] + (['-d', body, '-H', 'content-type: application/json'] if post else []) + ['http://127.0.0.1:8087/users/42']
                    subprocess.run(load + ['-D', '1'], check=True, **quiet)
                    before = ticks(p.pid); out = subprocess.run(load + ['-D', '2'], check=True, capture_output=True, text=True).stdout; used = ticks(p.pid) - before; memory = rss(p.pid)
                    p.kill(); p.wait()
                    good = int(re.search(r'status codes: (\d+) 2xx', out)[1]); lost = [int(x) for x in re.search(r'(\d+) failed, (\d+) errored', out).groups()]
                    if sum(lost): print(f'{t}: {lost} requests failed', file=sys.stderr)
                    return good / 2, used * 1e6 / good, memory
                got = turns(3, list(tools), one)
                rows.append([f'{kind}, {"one CPU" if pinned else "all CPUs"}, {"JSON in and out" if post else "text"}'] + [f'{med(x[0] for x in got[t]):,.0f}/s, {med(x[1] for x in got[t]):.1f} us, {med(x[2] for x in got[t]):.0f} MB' for t in tools])
    table(['Requests a second, CPU time of each, memory'] + list(tools), rows)

def install():
    npm = os.path.join(os.path.dirname(os.path.realpath(tools['node'])), 'npm')
    how = {'bao': [tools['bao'], 'install'], 'node': [tools['node'], npm, 'install', '--ignore-scripts', '--no-audit', '--no-fund', '--prefer-offline'], 'bun': [tools['bun'], 'install', '--ignore-scripts'], 'deno': [tools['deno'], 'install', '--node-modules-dir=auto']}
    env.update(DENO_DIR=tmp + '/deno', BUN_INSTALL_CACHE_DIR=tmp + '/bun', npm_config_cache=tmp + '/npm', BAO_CACHE=tmp + '/bao')
    def one(t, all_=False):
        d = f'{tmp}/install-{t}'
        shutil.rmtree(d + '/node_modules', ignore_errors=True)
        return once(how[t], d)
    first = {}
    for t in how:
        os.makedirs(f'{tmp}/install-{t}'); shutil.copy(root + '/tests/npm/package.json', f'{tmp}/install-{t}/package.json'); first[t] = one(t)
    got = turns(5, list(how), one)
    table(['Installing the packages of tests/npm'] + [{'node': 'npm'}.get(t, t) for t in how], [['with what is cached, and a lock file'] + [f'{med(x[0] for x in got[t]):,.0f} ms' for t in how], ['the first time, once, from the network'] + [f'{first[t][0]:,.0f} ms' for t in how]])

def bundle():
    d = tmp + '/bundle'; os.makedirs(d); shutil.copy(root + '/tests/npm/package.json', d); shutil.copy(root + '/tests/npm/bao.lock', d); subprocess.run([tools['bao'], 'ci'], cwd=d, check=True, **quiet)
    how = {'bao': lambda f: [tools['bao'], 'build', f, '--outfile', 'out-bao.mjs', '--target', 'node', '--minify'], 'bun': lambda f: [tools['bun'], 'build', f, '--outfile', 'out-bun.mjs', '--target', 'node', '--minify'],
           'deno': lambda f: [tools['deno'], 'bundle', '--node-modules-dir=manual', '--platform', 'deno', '--minify', '-o', 'out-deno.mjs', f], 'esbuild': lambda f: [env.get('ESBUILD', 'esbuild'), f, '--bundle', '--minify', '--platform=node', '--format=esm', '--define:process.env.NODE_ENV="production"', '--banner:js=import { createRequire as r } from "node:module"; const require = r(import.meta.url);', '--outfile=out-esbuild.mjs']}
    programs = {'react-dom': 'import { renderToString } from "react-dom/server"; import { createElement } from "react"; console.log(renderToString(createElement("p", null, "hi")))', 'three': 'import { Vector3, Scene } from "three"; console.log(new Scene().add(new Scene()).children.length, new Vector3(1, 2, 3).length())', 'prettier': 'import * as prettier from "prettier"; console.log(await prettier.format("a {  color : red }", { parser: "css" }))'}
    rows = []
    for name, text in programs.items():
        open(f'{d}/{name}.mjs', 'w').write(text)
        for t in how: once(how[t](name + '.mjs'), d)
        said = {t: subprocess.run([tools['node'], f'out-{t}.mjs'], cwd=d, env={**env, 'NODE_ENV': 'production'}, capture_output=True, text=True).stdout for t in how}
        got = turns(9, list(how), lambda t: once(how[t](name + '.mjs'), d))
        rows.append([name] + [f'{med(x[0] for x in got[t]):.0f} ms, {os.path.getsize(f"{d}/out-{t}.mjs") / 1000:,.0f} KB' + ('' if said[t] and said[t] == said['esbuild'] else ', wrong') for t in how])
    table(['Bundling, minified'] + list(how), rows)

try:
    for t in tools: print(f'{t} {subprocess.run([tools[t], "--version"], capture_output=True, text=True).stdout.split(chr(10))[0]}', end='; ')
    print(f'{cpus} CPUs\n')
    for name in sys.argv[1:] or ['start', 'work', 'serve', 'install', 'bundle']: {'start': start, 'work': work, 'serve': serve, 'install': install, 'bundle': bundle}[name]()
finally: shutil.rmtree(tmp, ignore_errors=True)
