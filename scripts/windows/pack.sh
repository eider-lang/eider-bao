# How a release is packed on Windows, in Git's shell; sourced by scripts/pack.sh.
release=bao-windows-x86_64
program=bao.exe engine=$root/engine/windows/out
as_root=(--owner=0 --group=0)
stripped() { llvm-strip -o "$2" "$1"; } # from to
more_licences() { # to: those of the compiler's libraries, which are linked statically
  local mingw; mingw=$(cd "$(dirname "$(command -v clang++)")/.." && pwd)
  cp "$mingw/LICENSE.TXT" "$1/LLVM-MinGW"
  cp "$mingw"/x86_64-w64-mingw32/share/mingw32/COPYING.{MinGW-w64-runtime,winpthreads}.txt "$1/"
}
