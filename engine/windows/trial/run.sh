#!/usr/bin/env bash
# On Windows, in Git's shell: runs the engine by itself, then builds the trial's program from C++, the engine and an Eider
# library, and runs that. Needs engine/windows/out, and clang++ (LLVM-MinGW) and eider on PATH.
set -euo pipefail
cd "$(dirname "$0")"
engine=../out; out=out
mkdir -p "$out"
# Where a program crashed, and whether it still does without some parts of the engine.
crashed() { # program, arguments
  echo "== crashed: $*"
  for off in useJIT useDFGJIT useFTLJIT useWasm useConcurrentGC useConcurrentJIT useSigillCrashAnalyzer; do
    if JSC_dumpOptions=0 env "JSC_$off=false" "$@" > off.txt 2>&1; then echo "without $off: works"; else echo "without $off: $? $(tail -n 1 off.txt | cut -c1-120)"; fi
  done
  rm -f off.txt
  lldb --batch -o run -k 'register read' -k 'disassemble --pc' -k 'bt 40' -k 'image lookup -a $pc' -k 'thread backtrace all -c 12' -k quit -- "$@" 2>&1 | tail -n 150
  exit 1
}
echo "== jsc.exe"
echo 'print(1 + 1)' > "$out/one.js"; "$engine/bin/jsc.exe" "$out/one.js" || crashed "$engine/bin/jsc.exe" "$out/one.js"
"$engine/bin/jsc.exe" trial.js || crashed "$engine/bin/jsc.exe" trial.js
echo "== the Eider half"; eider build --lib lib.ei -o "$out/trial"
echo "== the C++ half"
clang++ -std=c++23 -O2 -DNDEBUG -fno-exceptions -fno-rtti -fno-strict-aliasing -fms-extensions -mno-ms-bitfields \
  -DBUILDING_JSCONLY__ -DSTATICALLY_LINKED_WITH_JavaScriptCore -DSTATICALLY_LINKED_WITH_WTF -DSTATICALLY_LINKED_WITH_bmalloc \
  -DPAS_BMALLOC=1 -DU_STATIC_IMPLEMENTATION -DNOMINMAX -isystem "$engine/include" -isystem "$engine/include/JavaScriptCore" -I "$out" -c host.cpp -o "$out/host.o"
clang++ -static "$out/host.o" "$out/libtrial.a" -Wl,--start-group "$engine"/lib/lib{JavaScriptCoreObjects,JavaScriptCore,WTF,bmalloc}.a -Wl,--end-group \
  -Wl,--gc-sections "$engine"/lib/libicu{i18n,uc,data}.a -lwinmm -ldbghelp -lws2_32 -lbcrypt -lole32 -ladvapi32 -lshlwapi -lsynchronization -o "$out/trial.exe"
ls -l "$out/trial.exe"
echo "== both"; "$out/trial.exe" trial.js || crashed "$out/trial.exe" trial.js
