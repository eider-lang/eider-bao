#!/usr/bin/env bash
# The command line: options, package.json's scripts, --watch and `bao test`. What `bao test`
# prints is compared with the .out files; `run.sh --update` writes them again.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
bao=$(realpath "${BAO:-$here/../../build/bao}")
tmp=$(mktemp -d); watcher=
trap '[ -n "$watcher" ] && kill "$watcher" 2>/dev/null; rm -rf "$tmp"' EXIT
cp -r "$here/project" "$tmp/project" && cd "$tmp/project" || exit 1
mkdir -p node_modules/.bin && ln -s ../../bin/tool.js node_modules/.bin/tool
unset CI; export NO_COLOR=1
failed=0
check() { if [ "$2" != "$3" ]; then printf 'FAIL cli: %s\n  expected: %s\n  actual:   %s\n' "$1" "$2" "$3"; failed=1; fi; }

check "--version" 0 "$("$bao" --version > /dev/null; echo $?)"
check "an unknown option" "error: unknown option --nope 9" "$("$bao" --nope 2>&1 > /dev/null | head -1) $("$bao" --nope 2> /dev/null; echo $?)"
check "--print with statements" 5 "$("$bao" -p 'let a: number = 2; const { EOL } = require("os"); a + 3;')"
check "--print with a promise" "Promise { <pending> } 4" "$(echo $("$bao" -p 'setTimeout(process.exit, 10, 4); new Promise(() => {})'; echo $?))"
check "--print" 3 "$("$bao" -p '(1 as number) + 2')"
check "--eval with arguments" "7 a b" "$("$bao" -e 'enum E { x = 7 } console.log(E.x, ...process.argv.slice(1))' a b)"
check "--eval imports" "3" "$("$bao" -e 'import { add } from "./math"; console.log(add(1, 2))')"
check "standard input" "from stdin - a" "$(echo 'console.log("from stdin" as string, ...process.argv.slice(1))' | "$bao" - a)"
# Options of Node's
echo 'globalThis.early = module.isPreloading;' > "$tmp/early.cjs"; printf '#!/usr/bin/env bao\nlet n: number = 1;\nreturn;\n' > "$tmp/good.cts"; echo 'let = = 1;' > "$tmp/bad.js"
check "a program from standard input" "piped a" "$(echo 'console.log("piped" as string, process.argv.at(-1))' | "$bao" --no-warnings - a)"
echo 'console.log(early, module.isPreloading)' > "$tmp/late.cjs"
check "--check of standard input" "0 1" "$(echo 'let a: number' | "$bao" --check; echo -n "$? "; echo 'let a =' | "$bao" --check 2> /dev/null; echo $?)"
check "--require" "true false" "$("$bao" -r "$tmp/early.cjs" "$tmp/late.cjs")"
check "--import after --eval" "true" "$("$bao" --print --eval 'early' --import "$tmp/early.cjs" --import 'data:text/javascript,import "node:fs"; globalThis.early &&= import.meta.url.startsWith("data:")')"
mkdir -p "$tmp/node_modules/pick"; echo '{ "exports": { "mine": "./mine.js", "default": "./usual.js" } }' > "$tmp/node_modules/pick/package.json"
echo 'module.exports = "mine"' > "$tmp/node_modules/pick/mine.js"; echo 'module.exports = "usual"' > "$tmp/node_modules/pick/usual.js"
echo 'const one = await import("./early.cjs?1"), { default: pick } = await import("pick"); console.log(pick, (await import("./again%2Emjs?1")).u, (await import("./again.mjs?2")).u);' > "$tmp/pick.mjs"
echo 'export const u = import.meta.url.slice(-1) + (globalThis.times = (globalThis.times ?? 0) + 1);' > "$tmp/again.mjs"
check "--conditions, and imports with a query" "usual 11 22,mine 11 22" "$("$bao" "$tmp/pick.mjs"),$("$bao" -C mine "$tmp/pick.mjs")"
check "--check" "0  1" "$("$bao" --check "$tmp/good.cts" > /dev/null 2>&1; echo $?)  $("$bao" -c "$tmp/bad.js" > /dev/null 2>&1; echo $?)"
for mode in throw:1 strict:1 warn:0 none:0 warn-with-error-codes:1; do
  check "--unhandled-rejections=${mode%:*}" "${mode#*:}" "$("$bao" --unhandled-rejections="${mode%:*}" -e 'Promise.reject(new Error("x"))' > /dev/null 2>&1; echo $?)"
done
check "--unhandled-rejections of another kind" 9 "$("$bao" --unhandled-rejections=no -e 1 2> /dev/null; echo $?)"
check "--no-warnings" "" "$("$bao" --no-warnings -e 'process.emitWarning("x")' 2>&1)"
check "--disable-warning" "(node:N) [B] Warning: y" "$("$bao" --disable-warning=A -e 'process.emitWarning("x", { code: "A" }); process.emitWarning("y", { code: "B" })' 2>&1 | sed -E 's/:[0-9]+/:N/; /^\(Use/d')"
check "--max-old-space-size" "allows 64 MB. 134" "$("$bao" --max-old-space-size=64 -e 'const all = []; for (;;) all.push({})' 2>&1 | grep -o 'allows.*') $("$bao" --max_old_space_size=64 -e 'const all = []; for (;;) all.push({})' 2> /dev/null; echo $?)"
check "--max-old-space-size and buffers" "160000000 67108864" "$(NODE_OPTIONS=--max-old-space-size=64 "$bao" --expose-gc -e 'const all = Array.from({ length: 20 }, () => Buffer.alloc(8e6)); gc(); setTimeout(() => { gc(); setTimeout(() => console.log(all.reduce((n, b) => n + b.length, 0), require("v8").getHeapStatistics().heap_size_limit), 20); }, 20)' 2>&1)"
check "--expose-gc" function "$("$bao" --expose-gc -p 'typeof gc')"
check "--interactive" $'Welcome to bao\nType ".help" for more information.\n> undefined\n> \'/\'\n> 5\n> undefined\n> 5\n> \'object\'\n> ' "$(printf 'import { sep } from "path"\nsep\nlet n: number = await 5; n\nvar process = 1, Buffer = 2, URL = 3\nearly\ntypeof require("http")\n' | "$bao" -i -e 'globalThis.early = 5' | sed 's/ v[0-9.]*$//')"
check "a script with pre and post" $'$ echo pre $npm_lifecycle_event\npre prehello\n$ echo hello \'a b\' \'it\'\\\'\'s\'\nhello a b it\'s\n$ echo post $npm_package_name $npm_package_version\npost cli-test 1.2.3' "$("$bao" run hello 'a b' "it's" 2>&1)"
check "a script's exit code" 4 "$("$bao" run fail 2> /dev/null; echo $?)"
check "a pre script that fails" 3 "$("$bao" run stop 2> /dev/null; echo $?)"
check "from a directory below" project "$(cd tests && "$bao" where 2> /dev/null)"
check "a package's command" "tool 1 2" "$("$bao" tool 1 2 2> /dev/null)"
check "a package's command in a script" "tool from-script" "$("$bao" run use-tool 2> /dev/null)"
check "without Node" "tool x" "$(HOME=$tmp PATH=$(dirname "$(command -v env)") "$bao" ./bin/tool.js x)"
check "no such script" "error: there is no script, command or file nope 1" "$("$bao" run nope 2>&1) $("$bao" run nope 2> /dev/null; echo $?)"

# .env files: what is set stays, .env.local goes before .env, and tests do not read it
mkdir -p "$tmp/env" && pushd "$tmp/env" > /dev/null || exit 1
printf '# comment\nA=1\nB="$A-${NONE:-x}"\nC='"'"'$A'"'"'\nD="two\nlines"\n' > .env; echo 'A=local' > .env.local; echo 'A=staging' > .env.staging; echo 'A=other' > other.env
echo 'const { A, B, C, D } = process.env; console.log(JSON.stringify([A, B, C, D]));' > env.ts
check ".env" '["local","local-x","$A","two\nlines"]' "$("$bao" env.ts)"
check ".env: what is set" '["set","set-x","$A","two\nlines"]' "$(A=set "$bao" env.ts)"
check ".env by NODE_ENV" '["local","local-x","$A","two\nlines"]' "$(NODE_ENV=staging "$bao" env.ts)"
check ".env in tests" '"1"' "$(NODE_ENV=test "$bao" -p 'JSON.stringify(process.env.A)')"
check "--env-file" '["other",null,null,null]' "$("$bao" --env-file other.env env.ts)"
check "--no-env-file" '[null,null,null,null]' "$("$bao" --no-env-file env.ts)"
check "--env-file that is missing" 9 "$("$bao" --env-file=none.env env.ts > /dev/null 2>&1; echo $?)"
check "--env-file-if-exists" '["other",null,null,null]' "$("$bao" --env-file-if-exists=none.env --env-file-if-exists=other.env env.ts 2> /dev/null)"
popd > /dev/null

# NODE_OPTIONS and --test
mkdir nodetest; echo 'globalThis.before = "loaded";' > "nodetest/be fore.cjs"
check "NODE_OPTIONS" loaded "$(NODE_OPTIONS='-r "./nodetest/be fore.cjs" --max_old_space_size=100 --not-known' "$bao" -p before)"
echo 'import { test, suite } from "node:test"; test("a", () => {}); suite("s", () => { test("b", () => { throw new TypeError("wrong"); }); });' > nodetest/one.test.ts
echo 'import test from "node:test"; test("c", { skip: true }); test("d", { todo: "later" }, () => { throw 1; });' > nodetest/two.test.ts
summary() { "$bao" --test --test-reporter=tap "$@" 'nodetest/*.test.ts' | grep -oE '^ *(not )?ok .*|^# (pass|fail) .*' | tr '\n' ';'; echo "${PIPESTATUS[0]}"; }
all='ok 1 - a;    not ok 1 - b;not ok 2 - s;ok 3 - c # SKIP;not ok 4 - d # TODO later;# pass 1;# fail 1;1'
check "--test" "$all" "$(summary)"
check "--test-isolation=none" "$all" "$(summary --test-isolation=none)"
check "--test-name-pattern" 'ok 1 - a;ok 2 - nodetest/two.test.ts;# pass 2;# fail 0;0' "$(summary --test-name-pattern='/^a$/')"

# --permission, for bao's own ways to files, programs, threads and the network; Node's tests are for the others.
cat > "$tmp/denied.mjs" <<'END'
const file = import.meta.filename.replace('denied.mjs', 'secret'), all = {
  read: () => Bao.file(file).text(), write: () => Bao.write(file, ''), copy: () => Bao.write(import.meta.filename, Bao.file(file)), spawn: () => Bao.spawn(['true']),
  spawnSync: () => Bao.spawnSync(['true']), serve: () => Bao.serve({ port: 0, fetch() {} }), fetch: () => fetch('http://127.0.0.1:9/'), Worker: () => new Worker(import.meta.url), native: () => __bao_file(1, file),
};
for (const [name, run] of Object.entries(all)) {
  try { await run(); console.log(name, 'allowed'); } catch (error) { console.log(name, (error.cause ?? error).code, (error.cause ?? error).permission); }
}
process.exit();
END
echo secret > "$tmp/secret"
denied=$(printf '%s ERR_ACCESS_DENIED %s\n' read FileSystemRead write FileSystemWrite copy FileSystemRead spawn ChildProcess spawnSync ChildProcess serve Net fetch Net Worker WorkerThreads native FileSystemRead)
check "--permission" "$denied" "$("$bao" --permission "$tmp/denied.mjs" 2>&1)"
check "--permission: node:os, node:zlib" "true true true" "$("$bao" --permission -e "const os = require('os'), zlib = require('zlib'); zlib.gzip('a', (e, z) => zlib.gunzip(z, (e, a) => console.log([os.hostname(), os.totalmem() && os.cpus().length, String(a) === 'a'].map(Boolean).join(' '))))" 2>&1)"
# A parent that is not bao: the script from standard input, messages over a socket, and the end when the parent hangs up (as Eider Alloy does it).
cat > "$tmp/parent.py" <<'END'
import os, socket, subprocess, sys
ours, theirs = socket.socketpair()
script = b"const fs = require('fs'), may = (name) => { try { return fs.readFileSync(name, 'utf8').trim(); } catch (e) { return e.code; } };" \
         b"process.on('message', (m) => process.send([m, may(process.env.AT + '/open/a'), may(process.env.AT + '/secret')])); process.on('disconnect', () => process.exit(7));"
child = subprocess.Popen([sys.argv[1], '--permission', f'--allow-fs-read={sys.argv[2]}/open', '-'], stdin=subprocess.PIPE, pass_fds=[theirs.fileno()], env={**os.environ, 'AT': sys.argv[2], 'NODE_CHANNEL_FD': str(theirs.fileno())})
theirs.close(); child.stdin.write(script); child.stdin.close()
ours.sendall(b'{"x":1}\n'); print(ours.makefile().readline().strip()); ours.shutdown(socket.SHUT_RDWR); print(child.wait(20))
END
mkdir -p "$tmp/open"; echo open > "$tmp/open/a"
check "a parent that is not bao" '[{"x":1},"open","ERR_ACCESS_DENIED"] 7' "$(timeout 30 python3 -I "$tmp/parent.py" "$bao" "$(realpath "$tmp")" 2>&1 | paste -sd' ')"
check "--allow-fs-read" "read allowed" "$("$bao" --permission --allow-fs-read="$tmp/" "$tmp/denied.mjs" 2>&1 | head -1)"
# Only some of the network: by name, by address, for one port, and no way to the machine's own network by a name
# that only `*` allows, which is the machine's own here.
cat > "$tmp/net.mjs" <<'END'
import dgram from 'node:dgram';
import net from 'node:net';
import { hostname } from 'node:os';
const { P: port, U: path } = process.env, { permission } = process;
const connect = (to) => new Promise((ok, no) => { const socket = net.connect(to, () => ok(socket.destroy())).on('error', no); });
const all = {
  name: () => fetch(`http://localhost:${port}/`), address: () => fetch(`http://127.0.0.1:${port}/`), port: () => fetch(`http://localhost:${port ^ 1}/`),
  redirect: () => fetch(`http://localhost:${port}/away`), own: () => fetch(`http://${hostname()}:${port}/`), 'own net': () => connect({ host: hostname(), port }), net: () => connect({ host: 'localhost', port }),
  socket: () => new Promise((ok, no) => { const socket = new WebSocket(`ws://localhost:${port}/`); socket.onopen = ok; socket.onerror = ({ error }) => no(error); }),
  unix: () => connect({ path, port: 80 }), udp: () => new Promise((ok, no) => { const socket = dgram.createSocket('udp4').on('error', no); socket.send('x', port, '127.0.0.1', (error) => (error ? no(error) : ok())); }),
  serve: () => Bao.serve({ port: 0, fetch() {} }), has: () => permission.has('net', `localhost:${port}`) || Promise.reject({ code: 'ERR_ACCESS_DENIED' }),
};
const allowed = [];
for (const [name, run] of Object.entries(all)) {
  try { await run(); allowed.push(name); } catch (error) { if ((error = error.cause ?? error).code !== 'ERR_ACCESS_DENIED') allowed.push(`${name}: ${error.message}`); }
}
console.log(allowed.join());
process.exit();
END
cat > "$tmp/server.mjs" <<'END'
import net from 'node:net';
const server = Bao.serve({ port: 0, hostname: '0.0.0.0', websocket: { message() {} }, fetch(request, server) {
  return server.upgrade(request) ? undefined : new URL(request.url).pathname === '/away' ? Response.redirect(`http://127.0.0.2:${server.port}/`) : new Response('');
} });
net.createServer((socket) => socket.end()).listen(process.env.U, () => console.log(server.port));
END
exec 8< <(U="$tmp/s" exec "$bao" "$tmp/server.mjs"); server=$!
read -r port <&8
nets() { P=$port U="$tmp/s" "$bao" --permission "$@" "$tmp/net.mjs" 2>&1; }
check "--allow-net=name:port" "name,address,net,socket,udp,has" "$(nets --allow-net="localhost:$port")"
check "--allow-net=range" "address,unix,udp,serve" "$(nets --allow-net=127.0.0.0/8 --allow-net="unix:$tmp/")"
check "--allow-net=*" "" "$(nets '--allow-net=*')"
check "--allow-net=mistake" "9" "$("$bao" --permission --allow-net=a,b -e 1 2>/dev/null; echo $?)"
kill "$server"; exec 8<&-
# Below the runtime. CI has a kernel for it (and sets CI); elsewhere it may be skipped.
kernel=$("$bao" "$here/kernel.mjs" 2>&1); [[ $kernel == ok || (-z ${CI:-} && $kernel == skipped:*) ]] || check "--permission-kernel" ok "$kernel"
# The same from package.json, also for a program that this one starts; options add to it, and it adds nothing to --permission.
mkdir -p "$tmp/granted/part" "$tmp/granted/node_modules/p"
cat > "$tmp/granted/package.json" <<'END'
{ "bao": { "permissions": { "fs-read": ["part", "main.ts"], "net": ["localhost:1"], "child-process": true, "worker": false } } }
END
echo '{ "type": "module" }' > "$tmp/granted/part/package.json"
cat > "$tmp/granted/main.ts" <<'END'
import { spawnSync } from 'node:child_process';
const { permission: p } = process, folder = import.meta.dirname.replace(/.part$/, '');
console.log(p ? [p.has('fs.read', `${folder}/part/x`), p.has('fs.read', `${folder}/secret`), p.has('fs.write', folder), p.has('net', 'localhost:1'), p.has('net', 'localhost:2'), p.has('child'), p.has('worker')].map(Number).join('') : 'all');
if (process.argv[2]) process.stdout.write(spawnSync(process.execPath, [import.meta.filename]).stdout);
END
cp "$tmp/granted/main.ts" "$tmp/granted/part/main.ts"; cp "$tmp/granted/main.ts" "$tmp/granted/node_modules/p/main.ts"
project() { (cd "$tmp/granted" && "$bao" --disable-warning=SecurityWarning "$@" 2>&1); }
check "package.json permissions" "1001010;1001010;" "$(project main.ts again | tr '\n' ';')"
check "package.json permissions: ways to start it" "1001010;1001010;1001010;all;all;1001011;" "$({ project ./main; project run main.ts; project part/main.ts; project node_modules/p/main.ts; project --no-permission main.ts; project --allow-worker main.ts; } | tr '\n' ';')"
check "package.json permissions: --permission" "0000000" "$(project --permission main.ts)"
echo '{ "bao": { "permissions": { "nett": true } } }' > "$tmp/granted/package.json"
check "package.json permissions: mistake" "error: package.json: bao.permissions.nett is not a permission;1" "$(project main.ts | sed "s#$(realpath "$tmp")/granted/##" | tr '\n' ';'; (project main.ts > /dev/null); echo $?)"

# `bao permissions`: what it lists is enough for the program, and only that.
mkdir -p "$tmp/learn/src" "$tmp/learn/public"; for i in 1 2 3 4; do echo "$i" > "$tmp/learn/public/$i"; done
echo '{ "name": "x", "type": "module", "bao": { "other": 1, "permissions": { "worker": false } } }' > "$tmp/learn/package.json"
echo 'export const one: number = 1;' > "$tmp/learn/src/one.ts"
cat > "$tmp/learn/main.ts" <<'END'
import { one } from './src/one.ts'; import fs from 'node:fs'; import net from 'node:net'; import { spawnSync } from 'node:child_process';
for (const i of [1, 2, 3, 4]) fs.readFileSync(`public/${i}`);
fs.mkdirSync('data', { recursive: true }); fs.writeFileSync('data/out', ''); fs.writeFileSync(`${fs.mkdtempSync('data-')}/a`, '');
const server = Bao.serve({ port: 0, fetch: () => new Response('served') });
const text = await (await fetch(`http://localhost:${server.port}/`)).text(); await server.stop(true);
const other = net.createServer((socket) => socket.end()).listen(0, '127.0.0.1', () => net.connect(other.address().port, '127.0.0.1').on('close', () => other.close()).resume());
const child = process.argv[2] ? String(spawnSync(process.execPath, ['-p', 'require("fs").readFileSync("package.json").length > 9']).stdout).trim() : 'none';
console.log(one, text, child, process.env.BAO_PERMISSION_RECORD);
END
learn() { (cd "$tmp/learn" && "$bao" --disable-warning=SecurityWarning "$@" 2>/dev/null); }
check "bao permissions" '1 served none undefined;{"other":1,"permissions":{"worker":false}}' "$(learn permissions main.ts | tr '\n' ';')$(learn -p 'JSON.stringify(require("./package.json").bao)')"
check "bao permissions --write" '1 served none undefined;{"other":1,"permissions":{"worker":false,"fs-read":["data/","public/","src/"],"fs-write":["data-*","data/"],"net":["127.0.0.1","localhost"]}}' "$(learn permissions --write main.ts | tr '\n' ';')$(learn -p 'JSON.stringify(require("./package.json").bao)')"
rm -rf "$tmp"/learn/data*; check "bao permissions: held to them" "1 served none undefined" "$(learn main.ts)"
check "bao permissions: one more" '1 served true undefined;["data/","package.json","public/","src/"] true' "$(learn permissions --write main.ts child | tr '\n' ';')$(learn -p 'const { permissions: p } = require("./package.json").bao; JSON.stringify(p["fs-read"].sort()) + " " + p["child-process"]')"
check "bao permissions: enough with a child" "1 served true undefined" "$(learn main.ts child)"

# --watch: each step waits for the output of the one before.
echo 'export const step: number = 1;' > step.ts
echo 'import { step } from "./step"; console.log(`step ${step}`); setInterval(() => {}, 1000);' > watched.ts
"$bao" --watch watched.ts > "$tmp/watch.log" 2>&1 & watcher=$!
seen() { for _ in $(seq 100); do grep -q "$1" "$tmp/watch.log" && return; sleep 0.05; done; echo "FAIL cli: --watch did not print: $1"; cat "$tmp/watch.log"; failed=1; }
seen "step 1"; sleep 0.2; echo 'export const step = ;' > step.ts
seen "the program ended"; sleep 0.2; echo 'export const step = 3;' > step.ts
seen "step 3"
kill "$watcher"; wait "$watcher"; check "--watch ends with its signal" 143 $?; watcher=

report() { # name arguments...
  local name=$1; shift
  { "$bao" test "$@" 2>&1; echo "exit code $?"; } | sed -E "s/ ?\[[0-9.]+m?s\]//; s#$tmp#TMP#g" > "$tmp/$name.out"
  if [ "${update:-}" ]; then cp "$tmp/$name.out" "$here/$name.out"
  elif diff "$here/$name.out" "$tmp/$name.out"; then echo "ok   bao test: $name"; else echo "FAIL bao test: $name"; failed=1; fi
}
[ "${1:-}" = --update ] && update=1
report passes passes modules --coverage
report hoisted hoisted
report fails fails
report snapshots snapshots
cat tests/snapshots.spec.tsx tests/__snapshots__/* > "$tmp/written.out"
[ "${update:-}" ] && cp "$tmp/written.out" "$here/written.out"
check "written snapshots" "$(cat "$here/written.out")" "$(cat "$tmp/written.out")"
report snapshots-again snapshots --ci
sed -i 's/b: 1/b: 2/' tests/snapshots.spec.tsx
report snapshots-changed snapshots
report snapshots-updated snapshots -u
report names passes -t 'pick|fake'
"$bao" test passes --reporter=junit --reporter-outfile="$tmp/junit.xml" 2> /dev/null
check "junit" "13 1" "$(grep -c '<testcase' "$tmp/junit.xml") $(grep -c '<testsuite ' "$tmp/junit.xml")"
echo 'export default async function* (events) { const all = {}; for await (const { type, data } of events) (all[type] ??= []).push(data.name); yield `${all["test:pass"].length} ${all["test:fail"]} ${all["test:pass"][0]}`; }' > "$tmp/reporter.mjs"
echo 'test("unit", () => {}); test("bad", () => { expect(1).toBe(2); });' > tests/own.unit.ts
check "--files and a reporter" "1 bad unit;1" "$("$bao" test --files '*.unit.ts' --reporter "$tmp/reporter.mjs" 2>&1; echo ";$?")"
sed -i 's/^{/{ "bao": { "test": { "files": "tests\/*.unit.ts", "coverage-exclude": ["{slow,dep,user,step,watched}.ts", "bin\/**"] } },/' package.json
check "bao.test of package.json" "All files,math.ts,ok 1 - unit" "$("$bao" test --coverage 2>&1 | grep -oE '^(All files|[a-z/]+\.[a-z]+) ' | sed 's/ $//' | paste -sd,),$("$bao" test --reporter tap | grep -o '^ok 1 - unit')"
check "no test files" 1 "$("$bao" test nothing-like-this 2> /dev/null; echo $?)"
[ $failed = 0 ] && echo "ok   the command line"
exit $failed
