# How a release is packed on macOS; sourced by scripts/pack.sh.
release=bao-macos-aarch64
as_root=(--uid 0 --gid 0 --no-mac-metadata)
stripped() { # from to
  strip -o "$2" "$1"
  codesign --force --sign - "$2" # the one it had was for the whole of it
}
tar() { /usr/bin/tar "$@"; } # not GNU's, which setup.sh may have put first
