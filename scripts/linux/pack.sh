# How a release is packed on Linux; sourced by scripts/pack.sh.
release=bao-linux-$(uname -m)
as_root=(--owner=0 --group=0)
stripped() { strip -o "$2" "$1"; } # from to
