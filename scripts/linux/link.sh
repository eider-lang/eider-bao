# How a program is linked on Linux; sourced by scripts/build.sh.
system_flags=()
# Few systems have libatomic installed, so it goes into the program where the compiler has it to link.
atomic=$(clang++ -print-file-name=libatomic.a)
[ -f "$atomic" ] || atomic=-latomic
link() { # program bytecode
  printf '.section .rodata\n.balign 16\n.globl bao_bytecode, bao_bytecode_end\nbao_bytecode:\n.incbin "%s"\nbao_bytecode_end:\n.byte 0\n.section .note.GNU-stack,"",%%progbits\n' "$2" > "$out/bytecode.s"
  clang++ -c "$out/bytecode.s" -o "$out/bytecode.o"
  clang++ "${objects[@]}" "$out/bytecode.o" "$out/libbaocore.a" "$root/tls/out/lib/libssl.a" "${crypto[0]}" "$root/codecs/out/lib/libcodecs.a" \
    -Wl,--start-group "$engine"/lib/libJavaScriptCoreObjects.a "$engine"/lib/libJavaScriptCore.a \
    "$engine"/lib/libWTF.a "$engine"/lib/libbmalloc.a -Wl,--end-group -Wl,--build-id="0x$id" -Wl,--wrap=connect,--wrap=getaddrinfo \
    -Wl,--gc-sections,--export-dynamic-symbol=napi_*,--export-dynamic-symbol=node_api_*,--export-dynamic-symbol=node_module_register "$engine"/lib/libicu{i18n,uc,data}.a -lpthread -ldl "$atomic" -lm -o "$1"
}
