#!/usr/bin/env bash
# All tests on a Mac of CI, and where bao crashed if it did. Needs build/bao.
set -uo pipefail
cd "$(dirname "$0")/../.."
HOMEBREW_NO_AUTO_UPDATE=1 brew install -q coreutils findutils gnu-sed gnu-tar gawk grep
. scripts/macos/setup.sh
sudo ifconfig lo0 alias 127.0.0.2
chmod +x build/bao
failed=0
timeout -s KILL 900 tests/test.sh || failed=1
tests/nodejs/run.sh --fetch
TMPDIR=$(cd "$(mktemp -d /tmp/bao.XXXX)" && pwd -P); export TMPDIR # short: the path of a Unix socket has 103 bytes at most
while sleep 60; do
  cat "$TMPDIR"/*/results | awk '{ n++ } !/^0 / { bad = bad " " $0 "," } END { print n, "done; not passed:", bad }'
done 2>/dev/null & progress=$!
# Name servers there do not answer one of the tests, which takes 30 s then; and these machines are slow.
LIMIT=60 JOBS=5 tests/nodejs/run.sh || failed=1
kill $progress
JOBS=3 tests/addons/run.sh || failed=1
sleep 5 # the system takes a moment to write its reports
for report in ~/Library/Logs/DiagnosticReports/bao*.ips; do
  [ -e "$report" ] || continue
  echo "== $report"
  tail -n +2 "$report" | python3 -c '
import json, sys
r = json.load(sys.stdin)
print(r["exception"], r.get("termination"))
for frame in r["threads"][r["faultingThread"]]["frames"][:25]: print("  ", frame.get("symbol") or hex(frame["imageOffset"]))'
done | head -300
exit $failed
