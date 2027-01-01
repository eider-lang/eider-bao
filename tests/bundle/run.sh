#!/usr/bin/env bash
# Bundles the program of each npm package in tests/npm, readable and minified, and runs the result.
# It must print what the program prints without a bundler. Then all of them again as one build with
# --splitting, where they share files. `run.sh [name...]`; --quick: without packages
set -uo pipefail
# A package that is in the program's own file warns of what is deprecated, in Node too: --no-deprecation.
here=$(cd "$(dirname "$0")" && pwd)
bao=$(realpath "${BAO:-$here/../../build/bao}") npm=$here/../npm
if [ -n "${KEEP:-}" ]; then tmp=$KEEP; mkdir -p "$tmp"; else tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT; fi
failed=0
for dir in "$here"/cases/*/; do
  for options in "" --minify --minify-whitespace --minify-identifiers "--minify --sourcemap=inline"; do
    # shellcheck disable=SC2086
    "$bao" build "$dir/main.mjs" --outfile "$tmp/case.mjs" $options > "$tmp/case.log" 2>&1 && "$bao" "$tmp/case.mjs" 2>&1 | diff "$dir/expected.out" - > "$tmp/case.diff" ||
      { failed=1; echo "FAIL $(basename "$dir") ($options)"; cat "$tmp/case.log" "$tmp/case.diff" | head -12; }
    # What cases/picks says is not used must not be in the output.
    grep -o 'LEFT-OUT-[0-9]*' "$tmp/case.mjs" > "$tmp/case.left" && [[ $options != *sourcemap* ]] && { failed=1; echo "FAIL $(basename "$dir") ($options): holds" $(cat "$tmp/case.left"); }
  done
done
# Two programs that share files. What they print is from Node, without a bundler.
for options in "" --minify "--minify --sourcemap" "--target node"; do
  rm -rf "$tmp/split"
  # shellcheck disable=SC2086
  "$bao" build "$here"/split/{one,two}.mjs --splitting --outdir "$tmp/split" $options > "$tmp/split.log" 2>&1 || { failed=1; cat "$tmp/split.log"; }
  for program in one two; do
    "$bao" "$tmp/split/$program.js" 2>&1 | diff "$here/split/$program.out" - > "$tmp/split.diff" || { failed=1; echo "FAIL split/$program ($options)"; head -12 "$tmp/split.diff"; }
  done
  # A program must not load what only the other one uses.
  grep -q ONLY-BLUE "$tmp/split/one.js" "$tmp"/split/chunk-*.js && { failed=1; echo "FAIL split: blue is not only in two.js ($options)"; }
done
"$bao" "$here/api.mjs" 2>&1 | diff "$here/api.out" - || { failed=1; echo "FAIL Bao.build"; }
# Errors tell the place in the source: for files with either kind of map, a program from standard input, and an executable.
if [ $# = 0 ] || [ "$1" = --quick ]; then
  mkdir -p "$tmp"/places/{src,out} && cp "$here/places.ts" "$tmp/places/src/" && (
    cd "$tmp/places" || exit 1
    wanted='places.ts:6 places.ts:9 6 src/places.ts 0
places.ts:13
false
error: Error: not 2
check@src/places.ts:6
module code@src/places.ts:18'
    told() { # <name> <command>...
      local name=$1 got; shift
      got=$("$@" 2> errors; cat errors); got=$(sed -E "s#@$PWD/#@#; s#^(.*@.*:[0-9]+):[0-9]+\$#\1#" <<< "$got")
      [ "$got" = "$wanted" ] || { echo "FAIL places in errors, $name:"; diff <(echo "$wanted") <(echo "$got"); return 1; }
    }
    s=0
    "$bao" build src/places.ts --outdir out --sourcemap=inline > log && told inline "$bao" out/places.js || s=1
    "$bao" build src/places.ts --outdir out --minify-whitespace --format cjs --sourcemap > log && told linked "$bao" out/places.js || s=1
    "$bao" build src/places.ts --outfile - --sourcemap=inline > in.js && told 'standard input' "$bao" - < in.js || s=1
    "$bao" build src/places.ts --compile --sourcemap --outfile out/app > log && told executable out/app || s=1
    echo 'export const as: string = "zz";' > src/other.ts
    got=$(echo 'import { as } from "./other"; console.log(as); null!.x' | "$bao" --stdin-filename src/given.ts 2>&1 | sort | tr '\n' ' ')
    [[ $got == *"code@$PWD/src/given.ts:1:"*zz* ]] || { echo "FAIL --stdin-filename: $got"; s=1; }
    exit $s
  ) || failed=1
fi
[ "${1:-}" = --quick ] && { [ $failed = 0 ] && echo "ok   bao build"; exit $failed; }
cp "$npm"/{package.json,bao.lock,programs.mjs} "$tmp" && cd "$tmp" || exit 1
timeout 300 "$bao" ci > log 2>&1 || { tail -5 log; echo "cannot install"; exit 1; }
export TZ=UTC NO_COLOR=1; unset DEBUG
# These read files that lie beside them, or refuse to be in a bundle.
outside=(); for p in typescript esbuild rollup '@rollup/*' sql.js; do outside+=(--external "$p"); done
one() { # name, form, options
  local f=${1//\//_} d=out-$2 name=$1; shift 2
  [ "$name ${1:-}" = 'sass --minify' ] && set -- --minify-whitespace # it looks at the names of its functions
  timeout 60 "$bao" build "one/$f.mjs" --outfile "$d/$f.mjs" "${outside[@]}" "$@" > "$d/$f.log" 2>&1 || { cp "$d/$f.log" "$d/$f.out"; return; }
  timeout 60 "$bao" --no-deprecation "$d/$f.mjs" > "$d/$f.out" 2>&1 || echo "exit code $?" >> "$d/$f.out"
}
mapfile -t names < <("$bao" "$here/split.mjs" programs.mjs one)
[ $# -gt 0 ] && names=("$@")
mkdir -p out-plain out-minified out-split
for name in "${names[@]}"; do
  for form in "plain" "minified --minify --sourcemap"; do
    while [ "$(jobs -rp | wc -l)" -ge "${JOBS:-$(nproc)}" ]; do wait -n; done
    # shellcheck disable=SC2086
    one "$name" $form &
  done
done
wait
# sass looks at the names of its functions, which rules out --minify here.
files=(); for name in "${names[@]}"; do files+=("one/${name//\//_}.mjs"); done
timeout 120 "$bao" build "${files[@]}" --splitting --minify-whitespace --sourcemap --outdir out-split "${outside[@]}" > split.log 2>&1 || { failed=1; tail -5 split.log; }
for name in "${names[@]}"; do
  while [ "$(jobs -rp | wc -l)" -ge "${JOBS:-$(nproc)}" ]; do wait -n; done
  f=${name//\//_}
  { timeout 60 "$bao" --no-deprecation "out-split/$f.js" > "out-split/$f.out" 2>&1 || echo "exit code $?" >> "out-split/$f.out"; } &
done
wait
for form in plain minified split; do
  passed=0
  for name in "${names[@]}"; do
    if diff <(awk -v n="== $name" '/^== /{on = $0 == n; next} on' "$npm/expected.out") "out-$form/${name//\//_}.out" > diff.txt; then passed=$((passed + 1)); else
      failed=1; echo "FAIL $name ($form)"; head -"${LINES_SHOWN:-8}" diff.txt | cut -c1-300
    fi
  done
  echo "$passed of ${#names[@]} bundles work ($form), $(cat out-$form/*.*js | wc -c) bytes"
done
for file in express zod vue; do
  [ -f "out-plain/$file.mjs" ] || continue
  "$bao" build "one/$file.mjs" --sourcemap --outfile map.js > log 2>&1 && "$bao" "$here/map.mjs" map.js > map.txt 2>&1; grep -q ^ok map.txt || { failed=1; echo "FAIL the source map of $file: $(cat map.txt)"; }
done
if [ $# = 0 ]; then
  largest=$(ls -S out-split/chunk-*.js | head -1)
  "$bao" "$here/map.mjs" "$largest" > map.txt 2>&1; grep -q ^ok map.txt || { failed=1; echo "FAIL the source map of a shared file: $(cat map.txt)"; }
fi
exit $failed
