#!/usr/bin/env bash
# For now: what the tests that fail only on a Mac do there.
cd "$(dirname "$0")/../.."; HOMEBREW_NO_AUTO_UPDATE=1 brew install -q coreutils findutils gnu-sed gnu-tar gawk grep >/dev/null 2>&1; . scripts/macos/setup.sh; chmod +x build/bao; bao=$PWD/build/bao
sw_vers; which -a openssl; openssl version
tests/nodejs/run.sh --fetch
mkdir -p /tmp/ossl; (cd /tmp/ossl; openssl req -x509 -newkey rsa:2048 -nodes -days 3 -subj /CN=ca -keyout ca.key -out ca.crt 2>/dev/null; openssl req -new -newkey rsa:2048 -nodes -subj /CN=old -keyout old.key -out old.csr 2>/dev/null
  for d in "-days 0" "-days -1" "-not_after 20200101000000Z -not_before 20190101000000Z"; do echo "== $d"; openssl x509 -req -in old.csr -CA ca.crt -CAkey ca.key -CAcreateserial -out old.crt $d; echo "exit $?"; openssl x509 -in old.crt -noout -dates; done)
cat > /tmp/one.js <<'E2'
const t = performance.now(); process.on('exit', () => console.log('ms', Math.round(performance.now() - t)));
E2
time "$bao" /tmp/one.js; time "$bao" /tmp/one.js
cd ~/.cache/bao-node-tests/test/parallel || exit 0
export NODE_TEST_DIR=/tmp/ntd TEST_THREAD_ID=1; mkdir -p /tmp/ntd
for t in test-child-process-spawn-typeerror.js test-dns-perf_hooks.js test-process-threadCpuUsage-worker-threads.js test-repl-tab-complete-buffer.js; do
  echo "=== $t"; s=$(date +%s.%N); "$bao" "$t" > /tmp/o 2>&1 < /dev/null & p=$!
  for i in $(seq 600); do kill -0 $p 2>/dev/null || break; sleep 0.1; [ $i = 250 ] && { ps -axo pid,ppid,stat,etime,command | grep -E "build/bao|[ /]ls$| <defunct>" | head -30; sample $p 1 -file /tmp/s >/dev/null 2>&1; sed -n '/Call graph/,/Total number/p' /tmp/s | cut -c1-170 | head -90; }; done
  kill -9 $p 2>/dev/null; wait $p; echo "exit $? after $(echo "$(date +%s.%N) - $s" | bc) s"; head -c 1500 /tmp/o
done
exit 0
