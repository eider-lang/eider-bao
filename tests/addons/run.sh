#!/usr/bin/env bash
# Native addons: Node's own tests of Node-API (but for those in `left`), whose addons it compiles
# with clang; then node:ffi, and files of Eider that are imported; then how addons are bundled and when a program may load them.
#   tests/addons/run.sh [regex of tests]     --all: those in `left` too, and which of them pass
set -uo pipefail
ulimit -c 0 # some end with a fatal error, and writing down all their memory can take minutes
here=$(cd "$(dirname "$0")" && pwd) root=$(cd "$(dirname "$0")/../.." && pwd)
bao=$(realpath "${BAO:-$root/build/bao}")
tests=${BAO_NODE_TESTS:-$HOME/.cache/bao-node-tests}
BAO_NODE_TESTS=$tests "$root/tests/nodejs/run.sh" --fetch || exit 1
all=; [ "${1:-}" = --all ] && { all=1; shift; }
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
python3 "$here/build.py" "$tests/test" > "$tmp/build" || { cat "$tmp/build"; exit 1; }
export bao tmp NODE_SKIP_FLAG_CHECK=1
one() {
  cd "$(dirname "$1")" || exit
  file=$(basename "$1") log=$tmp/${1//\//_}
  # Options of V8, and of what is inside Node
  flags=$(sed -n 's/^\/\/ Flags://p' "$file" | head -1 | sed -E 's/--(gc-global|gc-interval=[0-9]+|no-concurrent-array-buffer-sweeping|expose-internals)//g')
  # shellcheck disable=SC2086
  timeout -s KILL 60 "$bao" $flags "$file" > "$log" 2>&1 < /dev/null && echo "ok $1" || echo "FAIL $1"
}
export -f one
cd "$tests/test" || exit 1
ls js-native-api/*/test*.js node-api/*/test*.js | grep -E "${1:-.}" | { [ -n "$all" ] && cat || grep -vxFf <(grep '\.js$' "$here/left"); } | xargs -P "${JOBS:-$(nproc)}" -I{} bash -c 'one {}' > "$tmp/results"
failed=0
echo "$(grep -c '^ok' "$tmp/results") of $(wc -l < "$tmp/results") tests of Node-API pass"
if [ -n "$all" ]; then sed -n 's/^ok //p' "$tmp/results" | grep -xFf "$here/left" | sed 's/^/passes by now: /'; exit 0; fi
while read -r _ name; do failed=1; echo "FAIL $name"; grep -a -m6 . "$tmp/${name//\//_}"; done < <(grep '^FAIL' "$tmp/results")
[ -n "${1:-}" ] && exit $failed

# Functions of a shared library, without an addon
clang -shared -fPIC -O1 "$here/ffi.c" -o "$tmp/ffi.library" && "$bao" "$here/ffi.mjs" "$tmp/ffi.library" > "$tmp/ffi.log" 2>&1 || { failed=1; echo "FAIL ffi"; head -20 "$tmp/ffi.log"; }

# Files of Eider: run, checked, changed, in a bundle, and held to the permissions
cp -r "$here/eider" "$tmp/eider" && cd "$tmp/eider" || exit 1
check() { local name=$1 wanted=$2 got; shift 2; got=$("$@" 2>&1); [[ $got == *"$wanted"* ]] || { failed=1; echo "FAIL $name: $got" | head -12; }; }
wanted=$(cat expected)
check 'import of Eider' "$wanted" "$bao" main.ts
check 'require of Eider' 5 "$bao" -p "require('./all.ei').add(2, 3)"
if [ -z "${BAO_NO_CHECK:-}" ]; then
  check 'bao check with Eider' 'No mistakes' "$bao" check main.ts
  # An editor has nothing but TypeScript and what is in the folder.
  check 'bao check --editor' 'Editors know' "$bao" check --editor
  echo 'Bao.serve({ port: 0, fetch: () => new Response() }).port satisfies string' > wrong.ts
  tsc=$(ls -d "${BAO_CACHE:-$HOME/.bao}"/check/*/node_modules/typescript/bin/tsc | tail -1)
  got=$("$bao" "$tsc" -p . 2>&1); [[ $got == *wrong.ts* && $got != *main.ts* ]] || { failed=1; echo "FAIL types for editors: $got" | head -12; }
  rm wrong.ts; rm -r .bao
  check 'without the files for editors' "$wanted" "$bao" main.ts
  check 'bao check makes them' 'No mistakes' "$bao" check
  [ -f .bao/eider/all.d.ei.ts ] || { failed=1; echo 'FAIL no types for editors'; }
fi
"$bao" build main.ts --compile --outfile "$tmp/alone/app" > log 2>&1 || { failed=1; cat log; }
check 'an executable with Eider' "$wanted" "$tmp/alone/app"
check 'Eider without permission' '--allow-ffi' "$bao" --permission '--allow-fs-read=*' main.ts
echo 'fn sum(a: i32, b: i32) -> i32 { a * b }' > lib/more.ei
check 'Eider that changed' 42 "$bao" -p "require('./all.ei').add(6, 7)"
echo 'fn sum(a: i32, b: i32) -> i32 { a * "b" }' > lib/more.ei
check 'a mistake in Eider' 'more.ei:1:' "$bao" main.ts

# Packages that look for their addon in the folder they are in. In a bundle it lies beside the output.
addon=$tests/test/js-native-api/2_function_arguments/build/Release/2_function_arguments.node
system=$("$bao" -p 'process.platform + "-" + process.arch')
mkdir -p "$tmp/p" && cd "$tmp/p" || exit 1
package() { # <name> <index.js> [package.json]
  mkdir -p "node_modules/$1"; echo "$2" > "node_modules/$1/index.js"; echo "{\"name\":\"$1\",\"version\":\"1.0.0\"${3:-}}" > "node_modules/$1/package.json"
}
put() { mkdir -p "$(dirname "node_modules/$1")"; cp "$addon" "node_modules/$1"; }
package node-gyp-build "const p = require('path'), fs = require('fs'); module.exports = (dir) => { const at = p.join(dir, 'prebuilds', '$system'); return require(p.join(at, fs.readdirSync(at).find((n) => !n.includes('musl')))); };"
package built "const load = require('node-gyp-build'); module.exports = load(require('path').resolve(__dirname));"
put "built/prebuilds/$system/built.glibc.node"; put "built/prebuilds/$system/built.musl.node"
package chosen "let it; try { it = require(\`chosen-\${process.platform}-\${process.arch}\`); } catch { it = require('./none'); } module.exports = it;" ",\"optionalDependencies\":{\"chosen-$system\":\"1.0.0\",\"chosen-none\":\"1.0.0\"}"
package "chosen-$system" '' ',"main":"it.node"'; put "chosen-$system/it.node"
package flat "module.exports = require(require('path').join(__dirname, 'prebuilds', process.platform + '-' + process.arch + '.node'));"
put "flat/prebuilds/$system.node"
cat > main.mjs <<'J'
import built from 'built'; import chosen from 'chosen'; import flat from 'flat';
console.log(built.add(1, 2), chosen.add(3, 4), flat.add(5, 6));
J
echo '{"name":"app"}' > package.json
check 'packages with addons' '3 7 11' "$bao" main.mjs
"$bao" build main.mjs --outdir "$tmp/out" > log 2>&1 && "$bao" build main.mjs --compile --outfile "$tmp/out/app" >> log 2>&1 || { failed=1; cat log; }
mv node_modules away
check 'a bundle with addons' '3 7 11' "$bao" "$tmp/out/main.js"
check 'an executable with addons' '3 7 11' "$tmp/out/app"
mv away node_modules
check '--outfile -' 'has to lie beside the output' "$bao" build main.mjs --outfile -
check '--target browser' 'browsers cannot load' "$bao" build main.mjs --target browser --outdir "$tmp/web"
check 'addons without permission' 'loading addons is disabled' "$bao" --permission '--allow-fs-read=*' main.mjs
check 'addons with permission' '3 7 11' "$bao" --permission '--allow-fs-read=*' --allow-addons main.mjs
check '--no-addons' 'loading addons is disabled' "$bao" --no-addons main.mjs
check 'bao permissions' 'addons' "$bao" permissions main.mjs
[ $failed = 0 ] && echo "ok   native addons"
exit $failed
