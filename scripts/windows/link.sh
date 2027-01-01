# How a program is linked on Windows, in Git's shell with LLVM-MinGW; sourced by scripts/build.sh. The engine is one that
# engine/windows/build.sh made on Linux.
engine=$root/engine/windows/out
[ -f "$engine/lib/libJavaScriptCore.a" ] || { echo "no engine in $engine: engine/windows/build.sh makes it" >&2; exit 1; }
[ -f "$engine/STAMP" ] || cat "$root/engine/pin.sh" "$root"/engine/patches/*.patch "$root/engine/windows/build.sh" "$root"/engine/windows/*.patch | sha256sum | cut -c1-16 > "$engine/STAMP"
BAO_ENGINE=there
export AR=${AR:-llvm-ar}
# -fms-extensions and the layout of bit fields: as the engine was compiled.
system_flags=(-fms-extensions -mno-ms-bitfields -DU_STATIC_IMPLEMENTATION -DNOMINMAX -DWIN32_LEAN_AND_MEAN -DNOCRYPT)
link() { # program bytecode
  printf '.section .rdata,"dr"\n.balign 16\n.globl bao_bytecode, bao_bytecode_end\nbao_bytecode:\n.incbin "%s"\nbao_bytecode_end:\n.byte 0\n' "$(cygpath -m "$2")" > "$out/bytecode.s"
  clang++ -c "$out/bytecode.s" -o "$out/bytecode.o"
  echo "1 24 \"$(cygpath -m "$root/host/windows/bao.manifest")\"" > "$out/bao.rc" # 24: a manifest
  windres "$out/bao.rc" -O coff -o "$out/manifest.o"
  # As much stack as Linux and macOS give the first thread; Windows gives what the program asks for, 1 MB without this.
  clang++ -static -Wl,--stack,8388608 "${objects[@]}" "$out/bytecode.o" "$out/manifest.o" "$out/libbaocore.a" "$root/tls/out/lib/libssl.a" "${crypto[0]}" "$root/codecs/out/lib/libcodecs.a" \
    -Wl,--start-group "$engine"/lib/lib{JavaScriptCoreObjects,JavaScriptCore,WTF,bmalloc}.a -Wl,--end-group -Wl,--gc-sections,--wrap=connect,--wrap=getaddrinfo "$engine"/lib/libicu{i18n,uc,data}.a \
    -lpthread -lwinmm -ldbghelp -lws2_32 -liphlpapi -lbcrypt -lole32 -ladvapi32 -lshlwapi -lsynchronization -lshell32 -lntdll -o "$1"
}
