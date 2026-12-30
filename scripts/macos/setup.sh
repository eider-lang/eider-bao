# What the build scripts need on a Mac; they are written for Linux. Sourced by scripts/build.sh and CI.
# Needs Xcode's command line tools, and `brew install bash coreutils cmake ninja`; the tests also findutils, gnu-sed, gawk and grep.
for tool in coreutils findutils gnu-sed gawk grep; do # nproc, sha256sum, cp -n and others; the last four only for the tests
  one=$(brew --prefix)/opt/$tool/libexec/gnubin
  [ ! -d "$one" ] || PATH=$one:$PATH
done
export PATH MACOSX_DEPLOYMENT_TARGET=${MACOSX_DEPLOYMENT_TARGET:-13.3}
# WebKit asks for ICU's functions without the version in their names there, so ICU is built so, too.
export CPPFLAGS="-DU_DISABLE_RENAMING=1"
