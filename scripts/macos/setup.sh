# What the build scripts need on a Mac; they are written for Linux. Sourced by scripts/build.sh and CI.
# Needs Xcode's command line tools, and `brew install bash coreutils cmake ninja`; the tests also findutils, gnu-sed, gnu-tar, gawk and grep.
for tool in coreutils findutils gnu-sed gnu-tar gawk grep; do # nproc, sha256sum, cp -n and others; the last five only for the tests
  one=$(brew --prefix)/opt/$tool/libexec/gnubin
  [ ! -d "$one" ] || PATH=$one:$PATH
done
export PATH MACOSX_DEPLOYMENT_TARGET=${MACOSX_DEPLOYMENT_TARGET:-15.0} # the engine's allocator calls a lock of 15
# WebKit asks for ICU's functions without the version in their names there, so ICU is built so, too.
export CPPFLAGS="-DU_DISABLE_RENAMING=1"
# WebKit puts its headers into a framework there, and engine/build.sh takes them from where they are on Linux.
tree=${BAO_ENGINE_WORK:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/engine/work}/build
for kind in Headers PrivateHeaders; do
  mkdir -p "$tree/JavaScriptCore/$kind"
  ln -sfn "../../JavaScriptCore.framework/$kind" "$tree/JavaScriptCore/$kind/JavaScriptCore"
done
