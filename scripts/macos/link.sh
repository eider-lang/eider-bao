# How a program is linked on macOS; sourced by scripts/build.sh.
system_flags=(-DU_DISABLE_RENAMING=1) # see setup.sh
link() { # program bytecode
  printf '.section __TEXT,__const\n.balign 16\n.globl _bao_bytecode, _bao_bytecode_end\n_bao_bytecode:\n.incbin "%s"\n_bao_bytecode_end:\n.byte 0\n' "$2" > "$out/bytecode.s"
  clang++ -c "$out/bytecode.s" -o "$out/bytecode.o"
  clang++ "${objects[@]}" "$out/bytecode.o" "$out/libbaocore.a" "$root/tls/out/lib/libssl.a" "${crypto[0]}" "$root/codecs/out/lib/libcodecs.a" \
    "$engine"/lib/libJavaScriptCoreObjects.a "$engine"/lib/libJavaScriptCore.a "$engine"/lib/libWTF.a "$engine"/lib/libbmalloc.a \
    "$engine"/lib/libicu{i18n,uc,data}.a -framework CoreServices -framework Foundation -framework Security -lobjc -o "$1"
  # The build id is the UUID there, which the linker takes from the contents. The signature covers it.
  python3 "$root/scripts/macos/uuid.py" "$1" "${id:0:32}"
  codesign --force --sign - "$1"
}
