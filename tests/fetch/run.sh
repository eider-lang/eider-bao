#!/usr/bin/env bash
# `fetch` against a server whose answers come slowly. The expected output is Node's
# (`run.sh --node` writes it again). Needs python3.
# Then `fetch` and WebSocket over TLS 1.2 and 1.3 (tls.mjs): the `tls` option is bao's own, so tls.out is not Node's. Needs openssl.
set -uo pipefail
cd "$(dirname "$0")"
bao=$(realpath "${BAO:-../../build/bao}")
tmp=$(mktemp -d)
python3 server.py > "$tmp/port" & server=$!
trap 'kill $server 2>/dev/null; rm -rf "$tmp"' EXIT
for _ in $(seq 100); do [ -s "$tmp/port" ] && break; sleep 0.05; done
PORT=$(cat "$tmp/port"); export PORT
if [ "${1:-}" = --node ]; then timeout 60 node -e 'import("./stream.mjs").then(() => process.exit())' > stream.out; exit; fi
timeout 60 "$bao" stream.mjs > "$tmp/out" 2>&1 || echo "exit code $?" >> "$tmp/out"
timeout 60 "$bao" tls.mjs > "$tmp/tls" 2>&1 || echo "exit code $?" >> "$tmp/tls"
diff stream.out "$tmp/out" && diff tls.out "$tmp/tls" && echo "all fetch tests passed"
