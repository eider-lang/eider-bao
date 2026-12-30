# What the build scripts need on a Mac; they are written for Linux. Sourced by scripts/build.sh and CI.
# Needs Xcode's command line tools, and `brew install bash coreutils cmake ninja`.
if [ "$(uname -s)" = Darwin ]; then
  PATH="$(brew --prefix coreutils)/libexec/gnubin:$PATH" # nproc, sha256sum, cp -n and others
  export PATH MACOSX_DEPLOYMENT_TARGET=${MACOSX_DEPLOYMENT_TARGET:-13.3}
  # WebKit asks for ICU's functions without the version in their names there, so ICU is built so, too.
  export CPPFLAGS="-DU_DISABLE_RENAMING=1"
fi
