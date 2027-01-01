#!/usr/bin/env bash
# Runs those of Node's own tests that bao passes (tests/nodejs/passing), at a fixed version, and
# fails if one no longer does. The tests are kept in $BAO_NODE_TESTS, or in ~/.cache/bao-node-tests.
#   tests/nodejs/run.sh [regex of names]     only some of them
#   tests/nodejs/run.sh --fetch            only gets the tests
#   LIST=file tests/nodejs/run.sh          only those that are in the file
#   PART=1 PARTS=4 tests/nodejs/run.sh     a quarter of them
#   tests/nodejs/run.sh --all [regex]        every test, those that fail too, and how many pass for
#                                            each module; writes `passing` and RESULTS.md again when
#                                            there is no regex. `left` has the reason for each that fails
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
version=v26.14.0
tests=${BAO_NODE_TESTS:-$HOME/.cache/bao-node-tests}
if [ "$(cat "$tests/version" 2>/dev/null)" != "$version, addons" ]; then
  mkdir -p "$tests"
  git -C "$tests" init -q
  git -C "$tests" config core.longpaths true && git -C "$tests" config core.autocrlf false # for Windows
  # Git's shell on Windows would make `/test` a folder of its own.
  (cd "$tests" && MSYS_NO_PATHCONV=1 git sparse-checkout set --no-cone /test/parallel /test/module-hooks /test/js-native-api /test/node-api /test/common /test/fixtures)
  git -C "$tests" fetch -q --depth 1 --filter=blob:none https://github.com/nodejs/node.git "refs/tags/$version" && git -C "$tests" checkout -q FETCH_HEAD || exit 1
  echo "$version, addons" > "$tests/version"
fi
[ "${1:-}" = --fetch ] && exit 0
all=; [ "${1:-}" = --all ] && { all=1; shift; }
out=$(mktemp -d "${TMPDIR:-/tmp}/XXXXXX"); trap 'rm -rf "$out"' EXIT
export out bao=${BAO:-$here/../../build/bao} lasts=${LIMIT:-20}
[ -f "$bao.exe" ] && bao=$bao.exe
bao=$(realpath "$bao")
cd "$tests/test/parallel" || exit 1
# Those about Node's insides, its options and V8 say nothing of bao.
if [ -n "$all" ]; then
  ls . ../module-hooks | grep -E '^test-.*\.m?js$' | while read -r f; do at=$f; [ -e "$f" ] || at=../module-hooks/$f; grep -qE 'internal/|internalBinding|expose.internals|allow-natives|Flags:.*--(experimental|test|inspect|v8|harmony|stack|max|no-)|%[A-Z][a-zA-Z]+\(|expose_gc|expose-gc|getHeapSnapshot' <(sed "s/--experimental-bench//" "$at") || echo "$f"; done | cat - "$here/passing" | LC_ALL=C sort -u
elif [ -n "${PART:-}" ]; then awk -v part="$PART" -v of="${PARTS:-1}" 'NR % of == part % of' "$here/passing"
elif [ -n "${LIST:-}" ]; then grep -xFf "$LIST" "$here/passing"
else cat "$here/passing"; fi | grep -E "${1:-.}" > "$out/list"
# Each in a process namespace of its own where that is allowed, so that nothing stays behind.
export apart=; unshare -Ur --pid --fork --kill-child --mount-proc true 2>/dev/null && apart="unshare -Ur --pid --fork --kill-child --mount-proc"
one() {
  at=test/parallel/$1; [ -e "$at" ] || at=test/module-hooks/$1
  # A second time alone does not hide a failure, but a busy machine. One that is new to the list
  # has to pass three times.
  known=1; grep -qxF "$1" "$here/passing" || known=
  for try in 1 2 3; do
    mkdir -p "$out/$2"
    NODE_TEST_DIR=$out/$2 TEST_THREAD_ID=$2 TEST_SERIAL_ID=$2 timeout -s KILL "$lasts" $apart sh -c '"$0" "$1"; exit $?' "$bao" "$at" > "$out/$1.log" 2>&1 < /dev/null
    code=$?
    chmod -R u+rwx "$out/$2" 2>/dev/null; rm -rf "$out/$2"
    grep -aq '^1..0 # Skipped' "$out/$1.log" && code=skip
    [ "$code" = skip ] && break
    if [ -n "$known" ]; then { [ "$code" = 0 ] || [ $try = 2 ]; } && break
    else [ "$code" = 0 ] || break; fi
  done
  echo "$code $1" >> "$out/results"
}
export -f one; export here
cd "$tests" # as Node runs them: some list the current folder, or name a socket from there
# Some tests fill the memory until V8's limit stops them, which bao does not have: two of them at once
# have brought a machine down. None that passes needs so much.
most=$((${MOST_MB:-6500} * 1048576 / $(getconf PAGESIZE)))
while sleep 0.5; do
  for p in /proc/[0-9]*; do
    read -r _ pages _ < "$p/statm" && [ "$pages" -gt $most ] && [ "$(readlink "$p/exe")" = "$bao" ] && kill -9 "${p#/proc/}"
  done
done 2>/dev/null &
guard=$!
trap 'kill $guard 2>/dev/null; rm -rf "$out"' EXIT
awk '{ print $0, NR }' "$out/list" | xargs -P "${JOBS:-$(nproc)}" -L 1 bash -c 'one "$0" "$1"' 2>/dev/null
passed=$(grep -c '^0 ' "$out/results") failed=$(grep -vc '^\(0\|skip\) ' "$out/results")
if [ -n "$all" ]; then
  sed -n '/^# They pass/,/^$/p' "$here/left" | grep '^test' > "$out/unsteady"
  [ -z "${1:-}" ] && { grep '^0 ' "$out/results" | cut -d' ' -f2; grep '^skip ' "$out/results" | cut -d' ' -f2 | grep -xFf "$here/passing"; } | grep -vxFf "$out/unsteady" | LC_ALL=C sort > "$here/passing"
  # For each module, by the names of the tests.
  table=$(sort -k2 "$out/results" | awk '
    BEGIN {
      split("assert async_hooks buffer child_process cluster console crypto dgram diagnostics_channel dns domain events fs http http2 https module net os path perf_hooks process querystring readline repl stream string_decoder timers tls url util v8 vm worker_threads zlib", names, " ")
      for (i in names) known[names[i]] = names[i]
      split("async=async_hooks asyncresource=async_hooks child=child_process cli=process stdin=process stdout=process stdio=process signal=process next=process diagnostics=diagnostics_channel event=events eventtarget=events eventemitter=events file=fs filehandle=fs fastutf8stream=fs listen=net socket=net pipe=net perf=perf_hooks performance=perf_hooks promise=process require=module string=string_decoder stream2=stream stream3=stream readable=stream webstream=webstreams webstreams=webstreams whatwg=web_APIs blob=buffer webcrypto=webcrypto worker=worker_threads runner=test", more, " ")
      for (i in more) { split(more[i], pair, "="); known[pair[1]] = pair[2] }
    }
    { name = $2; sub(/^test-(async-loader)?/, "", name); if ($2 ~ /^test-async-loader/) name = "module"; sub(/[^a-z0-9].*/, "", name); m = (name in known) ? known[name] : "~"
      if ($1 == "skip") next; all[m]++; if ($1 == "0") good[m]++ }
    END { for (m in all) printf "%s %d %d %d\n", m, good[m], all[m], 100 * good[m] / all[m] }' | LC_ALL=C sort | sed 's/^~/others/;s/^web_APIs/web APIs/' |
    sed -E 's/^(.*) ([0-9]+) ([0-9]+) ([0-9]+)$/| \1 | \2 | \3 | \4 % |/')
  echo "$table"
  [ -z "${1:-}" ] && printf '# %s\n\n%s\n\n| Module | Pass | Tests | |\n|---|--:|--:|--:|\n%s\n| **all** | %s | %s | %s %% |\n' "Node's own tests on bao" \
    "Node $version's \`test/parallel\` and \`test/module-hooks\`, without the tests that need Node's internals or its experimental options, and those that skip themselves. \`tests/nodejs/run.sh --all\` writes this; the ones that pass are in \`passing\`, and CI runs them. \`left\` has the reason for each of the others." \
    "$table" "$passed" "$((passed + failed))" "$((100 * passed / (passed + failed)))" > "$here/RESULTS.md"
  grep -v '^#' "$here/left" | grep . | LC_ALL=C sort > "$out/left"
  grep -v '^\(0\|skip\) ' "$out/results" | cut -d' ' -f2 | LC_ALL=C sort | LC_ALL=C comm -23 - "$out/left" | sed 's/$/ fails, and has no reason in `left`/'
  grep '^0 ' "$out/results" | cut -d' ' -f2 | LC_ALL=C sort | LC_ALL=C comm -12 - "$out/left" | grep -vxFf "$out/unsteady" | sed 's/$/ passes, but is in `left`/'
  echo "$passed pass, $failed fail, $(grep -c '^skip ' "$out/results") skip themselves"
  exit 0
fi
# These skip themselves where the machine lacks something, as CI's do: an interface with a link-local
# address, and h2load.
# On the other systems also those that are about Linux.
skipping="test-dgram-udp6-link-local-address.js test-http2-tls-disconnect.js"
if [ "$(uname)" != Linux ]; then
  skipping=$(sed -n 's/^skip //p' "$out/results")
  # It wants no trace of a regular expression from before it. Loading its `common` leaves one, which another hides only on Linux.
  sed -i 's/^1 test-startup-empty-regexp-statics.mjs$/skip test-startup-empty-regexp-statics.mjs/' "$out/results"; skipping+=" test-startup-empty-regexp-statics.mjs"
fi
for name in $skipping; do
  grep -qxF "skip $name" "$out/results" || continue
  echo "$name skips itself on this machine"
  sed -i "/^skip $name\$/d" "$out/results"
  sed -i "/^$name\$/d" "$out/list"
done
grep -v '^0 ' "$out/results" | while read -r code name; do echo "FAIL $name ($code)"; head -c 1500 "$out/$name.log"; echo; done
echo "$passed of $(wc -l < "$out/list") pass"
[ "$passed" = "$(wc -l < "$out/list")" ]
