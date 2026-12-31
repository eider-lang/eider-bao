#!/usr/bin/env bash
# Builds AWS-LC's libssl and libcrypto from its pinned release into tls/out/{include,lib}. The Eider toolchain has a
# libcrypto too, but without the code that uses what a CPU has for hashes and AES: a tenth of the speed.
# Does nothing when tls/out already matches this script and the pin.
#
# Needs: clang clang++ ar curl tar sha256sum.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
. "$here/pin.sh"
stamp=$(cat "$here/pin.sh" "$here/build.sh" | sha256sum | cut -c1-16)
[ "$(cat "$here/out/STAMP" 2>/dev/null)" = "$stamp" ] && exit 0
new=$(mktemp -d "$here/work.XXXXXX")
trap 'rm -rf "$new"' EXIT
mkdir -p "$new/out/lib" "$new/objects" "$new/source"
curl -fsSL --retry 3 -o "$new/source.tar.gz" "$AWSLC_URL"
echo "$AWSLC_SHA256  $new/source.tar.gz" | sha256sum --check --quiet >&2
tar -xzf "$new/source.tar.gz" -C "$new/source" --strip-components=1
mv "$new/source" "$new/crate"; mv "$new/crate/aws-lc" "$new/source"
grep -q "define AWSLC_VERSION_NUMBER_STRING \"$AWSLC_VERSION\"" "$new/source/include/openssl/base.h" || { echo "tls: the source is not AWS-LC $AWSLC_VERSION" >&2; exit 1; }

# Its own list of files, without the tests.
sed -n '/^add_library(/,/^)/p' "$new/source/ssl/CMakeLists.txt" | grep -oE '[a-z0-9_]+\.(cc|c)$' | while read -r name; do
  printf '%s\0%s\0' "$new/source/ssl/$name" "$new/objects/${name%.*}.o"
done | xargs -0 -n 2 -P "${BAO_JOBS:-$(nproc)}" sh -c \
  'exec clang++ -x c++ -std=c++17 -O2 -DNDEBUG -DBORINGSSL_IMPLEMENTATION -DOPENSSL_NO_ASM -fPIC -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -w -I "$1/source/include" -I "$1/source/third_party/fiat" -c "$2" -o "$3"' sh "$new"
ar rcs "$new/out/lib/libssl.a" "$new"/objects/*.o

# The files and options of libcrypto are those of the package's own build, without its source of random numbers for FIPS.
case $(uname -s)-$(uname -m) in
  Linux-x86_64) list=linux_x86_64; options=(-D_XOPEN_SOURCE=700 -DHAVE_LINUX_RANDOM_H=1) ;;
  Linux-aarch64) list=linux_aarch64; options=(-D_XOPEN_SOURCE=700 -DHAVE_LINUX_RANDOM_H=1 -DMY_ASSEMBLER_SUPPORTS_NEON_SHA3_EXTENSION=1) ;;
  Darwin-arm64) list=apple_aarch64; options=(-D_DARWIN_C_SOURCE=1 -DMY_ASSEMBLER_SUPPORTS_NEON_SHA3_EXTENSION=1) ;;
  *) echo "tls: no list of files for $(uname -sm)" >&2; exit 1 ;;
esac
[ "$(uname -s)" = Darwin ] || options+=(-Wa,--noexecstack)
rm -rf "$new/objects"; mkdir "$new/objects"
cat > "$new/compile" <<'END'
out=$1 file=$2; shift 2
case $file in *sha3_keccak*_alt*.S | *sha3_keccak2_f1600.S) [ "$(uname -m)" = x86_64 ] || set -- "$@" -march=armv8.4-a+sha3 ;; esac # chosen when the CPU has it
exec clang -O2 -DNDEBUG -DBORINGSSL_IMPLEMENTATION -DDISABLE_CPU_JITTER_ENTROPY=1 -DAWS_LC_STDALIGN_AVAILABLE=1 -DAWS_LC_BUILTIN_SWAP_SUPPORTED=1 \
  -fPIC -ffunction-sections -fdata-sections -w -I include -I third_party/s2n-bignum/s2n-bignum-imported/include "$@" -c "$file" -o "$out/$(echo "$file" | tr / _).o"
END
(cd "$new/source" && cat "$new"/crate/builder/cc_builder/{universal,$list}.rs | grep -oE '"[^"]+\.(c|S)"' | tr -d '"' | grep -vE '^ssl/|jitterentropy' |
  xargs -P "${BAO_JOBS:-$(nproc)}" -I FILE sh "$new/compile" "$new/objects" FILE "${options[@]}")
ar rcs "$new/out/lib/libcrypto.a" "$new"/objects/*.o
cp -r "$new/source/include" "$new/out/include"
echo "$stamp" > "$new/out/STAMP"
rm -rf "$here/out"
mv "$new/out" "$here/out"
echo "tls: built $stamp"
