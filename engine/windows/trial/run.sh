#!/usr/bin/env bash
# On Windows, in Git's shell: runs the engine by itself, then builds the trial's program from C++, the engine and an Eider
# library, and runs that. Needs engine/windows/out, and clang++ (LLVM-MinGW) and eider on PATH.
set -euo pipefail
cd "$(dirname "$0")"
engine=../out; out=out
mkdir -p "$out"
echo "== jsc.exe"; "$engine/bin/jsc.exe" trial.js
echo "== the Eider half"; eider build --lib lib.ei -o "$out/trial"
echo "== the C++ half"
clang++ -std=c++23 -O2 -DNDEBUG -fno-exceptions -fno-rtti -fno-strict-aliasing -fms-extensions -mno-ms-bitfields \
  -DBUILDING_JSCONLY__ -DSTATICALLY_LINKED_WITH_JavaScriptCore -DSTATICALLY_LINKED_WITH_WTF -DSTATICALLY_LINKED_WITH_bmalloc \
  -DPAS_BMALLOC=1 -DU_STATIC_IMPLEMENTATION -DNOMINMAX -isystem "$engine/include" -isystem "$engine/include/JavaScriptCore" -I "$out" -c host.cpp -o "$out/host.o"
clang++ -static "$out/host.o" "$out/libtrial.a" -Wl,--start-group "$engine"/lib/lib{JavaScriptCoreObjects,JavaScriptCore,WTF,bmalloc}.a -Wl,--end-group \
  -Wl,--gc-sections "$engine"/lib/libicu{i18n,uc,data}.a -lwinmm -ldbghelp -lws2_32 -lbcrypt -lole32 -ladvapi32 -lshlwapi -lsynchronization -o "$out/trial.exe"
ls -l "$out/trial.exe"
echo "== both"; "$out/trial.exe" trial.js
