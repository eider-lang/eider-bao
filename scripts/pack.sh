#!/usr/bin/env bash
# Packs build/bao for a release: build/release/bao-<system>-<arch>.tar.gz, with the licences of what is in it.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
case $(uname -s) in Darwin) system=macos ;; *) system=linux ;; esac
. "$root/scripts/$system/pack.sh"
name=$release
out=$root/build/release
rm -rf "$out"
mkdir -p "$out/$name/licences"
stripped "$root/build/bao" "$out/$name/bao"
cp "$root/LICENSE" "$root/NOTICE.md" "$root/README.md" "$out/$name/"
cp -R "$root/engine/out/licences/." "$root/codecs/out/licences/." "$root/licences/." "$out/$name/licences/"
tar -C "$out" --format=ustar "${as_root[@]}" -cf - "$name" | gzip -9 > "$out/$name.tar.gz"
rm -r "${out:?}/$name"
echo "packed $out/$name.tar.gz"
