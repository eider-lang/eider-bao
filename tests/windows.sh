#!/usr/bin/env bash
# What works of bao on Windows so far, in Git's shell; to be replaced by the tests for all systems (tests/test.sh) as more does.
cd "$(dirname "$0")/.." || exit 1
bao=$PWD/build/bao; [ -f "$bao.exe" ] && bao=$bao.exe
bad=0
try() { # what is expected, then bao's arguments
  local want=$1 got code; shift
  got=$(timeout 30 "$bao" "$@" 2>&1); code=$?
  got=${got//$'\r'/}
  if [ "$got" = "$want" ] && [ $code = 0 ]; then echo "ok   $*"; else echo "FAIL $* ($code): $(head -c 1500 <<< "$got")"; bad=1; fi
}
try "$(sed -n 's/^version = "\(.*\)"/\1/p' core/eider.toml | head -1)" -p 'process.versions.bao'
try 2 -p '1 + 1'
try win32 -p 'process.platform'
try 'later' -e 'setTimeout(() => console.log("later"), 20)'
try 'a promise' -e 'console.log(await new Promise((done) => setImmediate(done, "a promise")))'
try '5891b5b522d5df086d0ff0b110fbd9d21bb4fc7163af34d08286a2e846f6be03' -p 'require("crypto").createHash("sha256").update("hello\n").digest("hex")'
try hello -p 'require("zlib").gunzipSync(require("zlib").gzipSync("hello")).toString()'
try true -p 'os.cpus().length > 0 && os.totalmem() > os.freemem() && os.uptime() > 0 && os.hostname().length > 0'
try '{"a":1}' -e 'const s = require("http").createServer((q, r) => r.end(`{"a":1}`)).listen(0, async () => { console.log(await (await fetch(`http://127.0.0.1:${s.address().port}`)).text()); s.close(); })'
try hello tests/windows/hello.ts
try "$(cygpath -w "$PWD" 2>/dev/null || pwd)" -p 'process.cwd()'
try true -p 'const at = require("path").join(os.tmpdir(), "bao-try"); fs.rmSync(at, { recursive: true, force: true }); fs.mkdirSync(at); fs.writeFileSync(at + "/a", "text"); fs.appendFileSync(at + "/a", "more"); fs.renameSync(at + "/a", at + "/b"); fs.cpSync(at + "/b", at + "/c"); const all = fs.readdirSync(at) + fs.readFileSync(at + "/c", "utf8") + fs.statSync(at + "/b").size; fs.rmSync(at, { recursive: true }); all === "b,ctextmore8" && !fs.existsSync(at)'
try true -p 'os.homedir().length > 3 && os.userInfo().username.length > 0 && path.isAbsolute(os.homedir())'
try 'true true' -p 'const { execSync, spawnSync } = require("child_process"); process.env.BaoTry = "a b"; `${process.platform !== "win32" || execSync("echo %BaoTry%x%nothing%").toString().trim() === "a bx%nothing%"} ${spawnSync(process.execPath, ["-p", "process.env.BaoTry"]).stdout.toString().trim() === "a b"}`'
try 'true index.js true' -p 'const at = fs.mkdtempSync(path.join(os.tmpdir(), "bao-")); fs.symlinkSync("real", at + "/before", "dir"); fs.symlinkSync(at + "/real", at + "/junction", "junction"); fs.mkdirSync(at + "/real"); fs.writeFileSync(at + "/real/index.js", ""); const all = `${fs.statSync(at + "/before").isDirectory()} ${fs.readdirSync(at + "/junction")} ${path.resolve(at, fs.readlinkSync(at + "/junction")).replace(/\\\\$/, "") === path.join(at, "real")}`; fs.rmSync(at, { recursive: true }); all'
try 'rename new' -e 'const at = fs.mkdtempSync(path.join(os.tmpdir(), "bao-")), w = fs.watch(at, (kind, name) => { console.log(kind, name); w.close(); fs.rmSync(at, { recursive: true }); }); setTimeout(() => fs.writeFileSync(at + "/new", "1"), 200)'
try held tests/windows/names.mjs
try $'on 4\n{"back":{"text":"é\\n"}}\nhanded over\n1 2\nEADDRINUSE 100 1 2' tests/windows/programs.cjs
# node:ffi, and what is left for the other side when a program ends at once
library=$(mktemp -d)/ffi.dll; clang -shared -O1 tests/addons/ffi.c -o "$library" && try $'ok\nok' tests/addons/ffi.mjs "$library"
# a file of Eider that is imported
cp -r tests/addons/eider "$(dirname "$library")/eider"; try "$(tr -d '\r' < tests/addons/eider/expected)" "$(cygpath -m "$(dirname "$library")" 2>/dev/null || dirname "$library")/eider/main.ts"
try 'all of it' -e 'const { spawn } = require("child_process"), net = require("net"); net.createServer((s) => { let n = 0; s.on("data", (d) => { s.pause(); n += d.length; setTimeout(() => s.resume(), 20); }).on("end", () => { console.log(n === 300000 ? "all of it" : n); process.exit(); }); }).listen(0, "127.0.0.1", function () { spawn(process.execPath, ["-e", `require("net").connect(${this.address().port}, "127.0.0.1").write("x".repeat(300000), () => process.exit())`]); })'
# Named pipes, with a permission for some; `..` would lead to other devices
[ -z "${OS:-}" ] || try 'hello over http ERR_ACCESS_DENIED' --permission '--allow-net=unix:\\.\pipe\bao-try*' -e 'const http = require("http"), net = require("net"), at = "//./pipe/bao-try"; const code = (path) => new Promise((done) => net.connect(path).on("error", (e) => done(e.code))); const s = http.createServer((q, r) => r.end("hello")).listen(at, () => http.get({ socketPath: at }, async (r) => { console.log(String((await r.toArray()).join("")), "over http", await code("//./pipe/other")); process.exit(); }))'
[ -z "${OS:-}" ] || try EINVAL -e 'require("net").connect("//./pipe/a/../../C:/x").on("error", (e) => console.log(e.code))'
for k in quiet both half; do echo "ending: $k"; timeout 15 "$bao" tests/windows/ending.cjs $k; done # TEMPORARY
# https, by each of the two ways in bao
try '200 200' -e 'const https = require("https"), at = "https://registry.npmjs.org/is-number/latest"; const one = (await fetch(at)).status; https.get(at, (r) => { console.log(one, r.statusCode); r.destroy(); })'
# package.json's scripts, and --watch
at=$(mktemp -d); cd "$at" || exit 1
echo '{ "name": "tried", "version": "1.2.3", "scripts": { "pretell": "echo before", "tell": "echo %npm_package_name% %npm_lifecycle_event%", "node": "node tell.js", "bad": "exit 3" } }' > package.json
[ -n "${OS:-}" ] || sed -i 's/%npm_package_name% %npm_lifecycle_event%/$npm_package_name $npm_lifecycle_event/' package.json
echo 'console.log(JSON.stringify(process.argv.slice(2)), process.env.npm_package_version)' > tell.js
ran() { timeout 30 "$bao" "$@" 2> said | tr -d '\r' | sed 's/ *$//'; }
same() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: $3"; cat said; bad=1; fi; }
same 'bao run tell' $'before\ntried tell' "$(ran run tell)"
same 'bao run node, with arguments' '["a b","c"] 1.2.3' "$(ran run node 'a b' c)"
same 'bao --run node' '["a b"] undefined' "$(ran --run node -- 'a b')"
timeout 30 "$bao" run bad > /dev/null 2>&1; same 'the code of a script' 3 $?
mkdir 'é 吉'; echo '{ "scripts": { "where": "node where.js" } }' > 'é 吉/package.json'; echo 'console.log(require("path").basename(process.cwd()), process.env.BaoName)' > 'é 吉/where.js'
same 'bao run in a folder with such a name' 'é 吉 ü' "$(cd 'é 吉' && BaoName=ü timeout 30 "$bao" run where 2> ../said | tr -d '\r')"
mkdir -p tool/bin; echo '{ "name": "tool", "version": "1.0.0", "bin": "bin/tool.js" }' > tool/package.json
printf '#!/usr/bin/env node\nconsole.log("tool", process.argv.slice(2).join("|"));\n' > tool/bin/tool.js
echo '{ "name": "tried", "dependencies": { "tool": "file:./tool" }, "scripts": { "tell": "tool x" } }' > package.json
timeout 60 "$bao" install > log 2>&1 || cat log
head -c 300 node_modules/.bin/tool*
same "a package's command" 'tool a b|c' "$(ran run tool 'a b' c)"
same "a package's command in a script" 'tool x|y' "$(ran run tell y)"
# An executable keeps to the permissions of package.json, and its errors tell the place in the source.
mkdir -p alone/data alone/src; echo '{ "bao": { "permissions": { "fs-read": ["./data/"] } } }' > alone/package.json; echo yes > alone/data/a; echo no > alone/b
printf 'type Name = string;\nconst read = (name: Name) => { try { return require("fs").readFileSync(require("path").join(require("path").dirname(process.execPath), name), "utf8").trim(); } catch (e: any) { return e.code; } };\nconsole.log(read("data/a"), read("b"));\nconst told = new Error("x").stack!;\nconsole.log(/src.main\\.ts:4:/.test(told) || told);\n' > alone/src/main.ts
(cd alone && timeout 60 "$bao" build src/main.ts --compile --sourcemap --outfile app > ../log 2>&1) || cat log
same 'bao build --compile' 'yes ERR_ACCESS_DENIED true' "$(timeout 30 alone/app 2> said | tr -d '\r' | paste -sd' ')"
# Native addons of packages that bring one for each system, found in two ways; and beside an executable.
mkdir addons; echo '{ "type": "module" }' > addons/package.json
echo 'import bcrypt from "bcrypt"; import { transform } from "lightningcss"; console.log(await bcrypt.compare("a", await bcrypt.hash("a", 4)), String(transform({ filename: "a.css", code: Buffer.from("a { color: #ff0000 }"), minify: true }).code));' > addons/main.mjs
(cd addons && timeout 120 "$bao" add bcrypt@6.0.0 lightningcss@1.33.0 > ../log 2>&1) || cat log
same 'native addons' 'true a{color:red}' "$(cd addons && ran main.mjs)"
(cd addons && timeout 60 "$bao" build main.mjs --compile --outfile out/app > ../log 2>&1 && mv node_modules away) || cat log
same 'native addons beside an executable' 'true a{color:red}' "$(timeout 30 addons/out/app 2> said | tr -d '\r')"
# What a program needs is found, is enough for it, and is the same text as on other systems.
mkdir -p learn/src; echo '{ "type": "module" }' > learn/package.json; echo 'export const one: number = 1;' > learn/src/one.ts
echo 'import { one } from "./src/one.ts"; import fs from "node:fs"; fs.mkdirSync("out", { recursive: true }); fs.writeFileSync("out/a", ""); const s = Bao.serve({ port: 0, fetch: () => new Response("x") }); console.log(one, await (await fetch(`http://localhost:${s.port}/`)).text()); await s.stop(true);' > learn/main.ts
same 'bao permissions' '1 x {"fs-read":["src/"],"fs-write":["out/"],"net":["127.0.0.1","localhost"]} 1 x' "$(cd learn && { ran permissions --write main.ts; cat said >&2; ran -p 'JSON.stringify(require("./package.json").bao.permissions)'; rm -rf out; ran main.ts; } | paste -sd' ')"
same 'bao check' "No mistakes in types wrong.ts(1,14): error TS2322: Type 'number' is not assignable to type 'string'." "$(cd learn && { ran check | tail -1; echo 'export const wrong: string = process.pid;' > wrong.ts; ran check wrong.ts; } | paste -sd' ')"
same 'bao check --editor' 'tsconfig.json 0' "$(cd learn && rm wrong.ts && { ran check --editor | grep -o 'tsconfig.json'; "$bao" "$(ls -d ~/.bao/check/*/node_modules/typescript/bin/tsc | tail -1)" -p . >&2; echo $?; } | paste -sd' ')"
echo 'console.log("first"); setInterval(() => {}, 1000)' > watched.js
timeout 30 "$bao" --watch watched.js > log 2>&1 & watcher=$!
seen() { for _ in $(seq 100); do grep -q "$1" log && return; sleep 0.1; done; }
seen first; echo 'console.log("second")' > watched.js; seen 'the program ended'
same 'bao --watch' 'first (bao) changed second (bao) the program ended; waiting for changes' "$(sed 's/(bao).*changed/(bao) changed/' log | tr -d '\r' | paste -sd' ')"
kill $watcher; wait $watcher; cd / && rm -rf "$at" || true
exit $bad
