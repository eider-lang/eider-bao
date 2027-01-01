#!/usr/bin/env bash
# Packs build/bao for a release: build/release/bao-<system>-<arch>.tar.gz, with the licences of what is in it.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
case $(uname -s) in Darwin) system=macos ;; MINGW*|MSYS*) system=windows ;; *) system=linux ;; esac
program=bao engine=$root/engine/out
. "$root/scripts/$system/pack.sh"
name=$release
out=$root/build/release
rm -rf "$out"
mkdir -p "$out/$name/licences"
stripped "$root/build/$program" "$out/$name/$program"
cp "$root/LICENSE" "$root/NOTICE.md" "$root/README.md" "$out/$name/"
cp -R "$engine/licences/." "$root/codecs/out/licences/." "$root/licences/." "$out/$name/licences/"
if declare -F more_licences > /dev/null; then more_licences "$out/$name/licences"; fi
tar -C "$out" --format=ustar "${as_root[@]}" -cf - "$name" | gzip -9 > "$out/$name.tar.gz"
rm -r "${out:?}/$name"
echo "packed $out/$name.tar.gz"
