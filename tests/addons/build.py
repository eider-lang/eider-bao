#!/usr/bin/env python3
"""Compiles Node's own test addons, where they are, as node-gyp would: build.py <node's test folder> [<regex of folders>]"""
import ast, concurrent.futures, pathlib, re, subprocess, sys, sysconfig, os
here = pathlib.Path(__file__).resolve().parent
tests = pathlib.Path(sys.argv[1]).resolve()
wanted = re.compile(sys.argv[2] if len(sys.argv) > 2 else '.')
mac, windows = sys.platform == 'darwin', sys.platform == 'win32'
def compile(job):
    folder, target = job
    out = folder / 'build' / 'Release' / f"{target['target_name']}.node"
    sources = [folder / s for s in target.get('sources', []) if not s.endswith('.h')]
    headers = [here, here.parent.parent / 'host' / 'node-api', tests / 'js-native-api']
    if not sources or out.exists() and out.stat().st_mtime > max(s.stat().st_mtime for s in sources): return None
    out.parent.mkdir(parents=True, exist_ok=True)
    flags = [f"-D{d}" for d in target.get('defines', [])] + ['-DBUILDING_NODE_EXTENSION', f"-DNODE_GYP_MODULE_NAME={target['target_name']}"]
    flags += [f'-I{h}' for h in headers] + ['-w', '-O1']
    how = ['-undefined', 'dynamic_lookup', '-bundle'] if mac else ['-shared', '-fPIC']
    parts = []
    for i, source in enumerate(sources):
        part = out.with_suffix(f'.{i}.o')
        cpp = source.suffix != '.c'
        run = subprocess.run(['clang++' if cpp else 'clang', *(['-std=c++20'] if cpp else []), '-fPIC', *flags, '-c', str(source), '-o', str(part)], capture_output=True, text=True)
        if run.returncode: return f"{folder.name}/{target['target_name']}: {run.stderr[:600]}"
        parts.append(str(part))
    run = subprocess.run(['clang++', *how, *parts, '-o', str(out), '-lpthread'], capture_output=True, text=True)
    return f"{folder.name}: {run.stderr[:600]}" if run.returncode else None
jobs = []
for gyp in sorted(tests.glob('js-native-api/*/binding.gyp')) + sorted(tests.glob('node-api/*/binding.gyp')):
    if not wanted.search(f'{gyp.parent.parent.name}/{gyp.parent.name}'): continue
    text = re.sub(r'(?m)^\s*#.*$', '', gyp.read_text())
    try: targets = ast.literal_eval(text.strip())['targets']
    except Exception as e: print(f'{gyp}: {e}'); continue
    jobs += [(gyp.parent, t) for t in targets]
with concurrent.futures.ThreadPoolExecutor(int(os.environ.get('BAO_JOBS', 4))) as all:
    bad = [b for b in all.map(compile, jobs) if b]
print('\n'.join(bad)); print(f'{len(jobs) - len(bad)} of {len(jobs)} addons')
