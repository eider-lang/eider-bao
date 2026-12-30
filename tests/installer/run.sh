#!/usr/bin/env bash
# install.sh and `bao upgrade`, with releases made here of a program that only says its version.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
tmp=$(cd "$(mktemp -d)" && pwd -P)
trap 'rm -rf "$tmp"' EXIT
failed=0
check() { [ "$2" = "$3" ] || { printf 'FAIL installer: %s\n  expected: %s\n  actual:   %s\n' "$1" "$2" "$3"; failed=1; }; }
has() { [[ $3 == *"$2"* ]] || { printf 'FAIL installer: %s\n  expected: ... %s ...\n  actual:   %s\n' "$1" "$2" "$3"; failed=1; }; }
case $(uname -s) in Darwin) name=bao-macos-aarch64 ;; *) name=bao-linux-$(uname -m) ;; esac

release() { # version directory what the program does
  local dir=$tmp/releases/$2
  mkdir -p "$dir" "$tmp/pack/$name/licences"
  printf '#!/bin/sh\n%s\n' "$3" > "$tmp/pack/$name/bao"; chmod +x "$tmp/pack/$name/bao"
  echo "$1" > "$tmp/pack/$name/licences/some"
  tar -C "$tmp/pack" -czf "$dir/$name.tar.gz" "$name"
  (cd "$dir" && sha256sum "$name.tar.gz" > SHA256SUMS)
}
release 0.0.1 download/v0.0.1 'echo 0.0.1'
release 0.0.2 latest/download 'echo 0.0.2'
release 0.0.3 download/v0.0.3 'echo no such library >&2; exit 127'
release 0.0.4 download/v0.0.4 'echo 0.0.4'
echo more >> "$tmp/releases/download/v0.0.4/$name.tar.gz"

export BAO_RELEASES=file://$tmp/releases HOME="$tmp/a home"
unset BAO_INSTALL
mkdir "$HOME"
install() { sh "$root/install.sh" "$@" 2>&1; }

text=$(install --version v0.0.1); check 'a version' 0 $?
has 'says where' "Installed bao 0.0.1 as $HOME/.bao/bin/bao" "$text"
has 'says how to reach it' "export PATH=\"$HOME/.bao/bin:\$PATH\"" "$text"
check 'is there' 0.0.1 "$("$HOME/.bao/bin/bao" -v)"
mkdir "$HOME/.bao/cache"
text=$(PATH="$HOME/.bao/bin:$PATH" install); check 'the newest, over it' 0 $?
check 'needs no more to be said' "Installed bao 0.0.2 as $HOME/.bao/bin/bao" "$(tail -1 <<< "$text")"
check 'is the newest' 0.0.2 "$("$HOME/.bao/bin/bao" -v)"
check 'has its licences' 0.0.2 "$(cat "$HOME/.bao/doc/licences/some")"
text=$(install --version 0.0.3); check 'one that does not start' 1 $?
has 'says why' 'no such library' "$text"
text=$(install --version 0.0.4); check 'a damaged one' 1 $?
has 'says so' 'the download is damaged' "$text"
text=$(install --version 9.9.9); check 'one there is not' 1 $?
has 'asks about it' 'is there a version 9.9.9?' "$text"
check 'leaves what was there' 0.0.2 "$("$HOME/.bao/bin/bao" -v)"
check 'and nothing else' 'bin cache doc' "$(ls "$HOME/.bao" | xargs)"
text=$(install --dir "$tmp/other"); check 'another directory' 0 $?
check 'is in it' 0.0.2 "$("$tmp/other/bin/bao" -v)"
text=$(install --prefix /x); check 'an unknown option' 1 $?

# `bao upgrade` asks a server, where /latest leads to the newest version.
bao=$(realpath "${BAO:-$root/build/bao}")
release 99.0.0 download/v99.0.0 'echo 99.0.0'
release 99.0.1 download/v99.0.1 'echo no such library >&2; exit 127'
release 99.0.2 download/v99.0.2 'echo 99.0.2'
echo more >> "$tmp/releases/download/v99.0.2/$name.tar.gz"
cat > "$tmp/server.mjs" <<'JS'
import fs from 'node:fs';
const server = Bao.serve({ port: 0, fetch(request) {
  const { pathname } = new URL(request.url), file = process.argv[2] + pathname;
  if (pathname === '/latest') return new Response(null, { status: 302, headers: { Location: `/tag/v${fs.readFileSync(process.argv[2] + '/newest', 'utf8').trim()}` } });
  return fs.existsSync(file) ? new Response(fs.readFileSync(file)) : new Response('', { status: 404 });
} });
fs.writeFileSync(process.argv[3], String(server.port));
JS
"$bao" "$tmp/server.mjs" "$tmp/releases" "$tmp/port" & server=$!
trap 'kill $server; rm -rf "$tmp"' EXIT
for i in $(seq 100); do [ -s "$tmp/port" ] && break; sleep 0.1; done
export BAO_RELEASES=http://127.0.0.1:$(cat "$tmp/port")
mkdir -p "$tmp/up/bin" "$tmp/up/doc/licences"; cp "$bao" "$tmp/up/bin/bao"; own=$("$bao" -v)
upgrade() { "$tmp/up/bin/bao" upgrade "$@" 2>&1; }
echo 0.0.1 > "$tmp/releases/newest"
check 'upgrade: nothing newer' "bao $own is the newest version" "$(upgrade)"
text=$(upgrade 99.0.1); check 'upgrade: one that does not start' 1 $?
has 'upgrade: says why' 'version 99.0.1 does not start on this system: no such library' "$text"
text=$(upgrade 99.0.2); check 'upgrade: a damaged one' 1 $?
has 'upgrade: says so' 'the download is damaged' "$text"
has 'upgrade: one there is not' 'there is no version 99.9.9' "$(upgrade 99.9.9)"
has 'upgrade: a package' 'for packages there is bao update' "$(upgrade react)"
check 'upgrade: leaves what was there' "$own bao" "$("$tmp/up/bin/bao" -v) $(ls "$tmp/up/bin" | xargs)"
mkdir -p "$tmp/installs/github-eider-lang-eider-bao/1"; ln "$tmp/up/bin/bao" "$tmp/installs/github-eider-lang-eider-bao/1/bao"
has "upgrade: mise's own" 'mise upgrade' "$("$tmp/installs/github-eider-lang-eider-bao/1/bao" upgrade 2>&1)"
echo 99.0.0 > "$tmp/releases/newest"
text=$(upgrade); check 'upgrade: the newest' 0 $?
has 'upgrade: says what it did' "from bao $own to 99.0.0" "$text"
check 'upgrade: is in its place' "99.0.0 bao 99.0.0" "$("$tmp/up/bin/bao" -v) $(ls "$tmp/up/bin" | xargs) $(cat "$tmp/up/doc/licences/some")"
exit $failed
