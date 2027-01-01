#!/usr/bin/env bash
# Builds JavaScriptCore for Windows on x86-64, from the pinned WebKit release, on Linux, with LLVM-MinGW: the compiler that Eider
# uses there. Into engine/windows/out/{bin,include,lib,licences}.
#
# Needs: git clang make curl cmake ninja ruby python3 perl (with English, FindBin and JSON::PP), and about 3 GB.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
. "$here/../pin.sh"
MINGW=20261215
MINGW_SHA256=7f4e94c4c3a22644d55d161c15c3c0cb4aae2373a83af87e460bb8c0af7058be
work=${BAO_ENGINE_WORK:-$here/work}; out=$here/out; jobs=${BAO_JOBS:-$(nproc)}; target=x86_64-w64-mingw32
mkdir -p "$work"; cd "$work"

mkdir -p mingw
curl -fsSL --retry 3 -o mingw.tar.xz "https://github.com/mstorsjo/llvm-mingw/releases/download/$MINGW/llvm-mingw-$MINGW-ucrt-ubuntu-22.04-x86_64.tar.xz"
echo "$MINGW_SHA256  mingw.tar.xz" | sha256sum --check --quiet
tar -xJf mingw.tar.xz -C mingw --strip-components=1
export PATH=$work/mingw/bin:$PATH

# ICU twice: its tools run here, and its libraries there.
mkdir -p icu/native icu/windows "$out/lib" "$out/include" "$out/bin"
curl -fsSL --retry 3 -o icu.tgz "$ICU_URL"
echo "$ICU_SHA512  icu.tgz" | sha512sum --check --quiet
tar -xzf icu.tgz -C icu
off=(--enable-static --disable-shared --disable-tests --disable-samples --disable-extras --disable-icuio)
(cd icu/native && CC=clang CXX=clang++ ../icu/source/configure "${off[@]}" && make -j "$jobs") > icu/native.log 2>&1 || { tail -20 icu/native.log; exit 1; }
(cd icu/windows && export CC=$target-clang CXX=$target-clang++ AR=llvm-ar RANLIB=llvm-ranlib CFLAGS="-O2 -ffunction-sections -fdata-sections" CXXFLAGS="-O2 -ffunction-sections -fdata-sections" &&
  ../icu/source/configure --host=$target --with-cross-build="$work/icu/native" --with-data-packaging=static --disable-tools "${off[@]}" && make -j "$jobs") > icu/windows.log 2>&1 || { tail -20 icu/windows.log; exit 1; }
mkdir -p icu/install/{include/unicode,lib}
cp icu/icu/source/{common,i18n}/unicode/*.h icu/install/include/unicode/
# Its names there are others, and a library with nothing in it has the name of the one with the data.
cp "$(find icu/windows -name 'libsicuuc.a' | head -1)" icu/install/lib/libicuuc.a
cp "$(find icu/windows -name 'libsicuin.a' | head -1)" icu/install/lib/libicui18n.a
cp "$(find icu/windows -name 'sicudt*.a' -size +1M | head -1)" icu/install/lib/libicudata.a

git clone -q --depth 1 --filter=blob:none --sparse --branch "$WEBKIT_TAG" "$WEBKIT_REPO" src
[ "$(git -C src rev-parse HEAD)" = "$WEBKIT_COMMIT" ] || { echo "engine: $WEBKIT_TAG is not the pin" >&2; exit 1; }
git -C src sparse-checkout set Source/JavaScriptCore Source/WTF Source/bmalloc Source/cmake Source/ThirdParty/unifdef \
  Source/ThirdParty/capstone Source/ThirdParty/simdutf Source/ThirdParty/gtest Tools/Scripts Tools/cmake Tools/TestWebKitAPI
cat "$here"/../patches/*.patch "$here"/*.patch | git -C src apply

# -fms-extensions: for _AddressOfReturnAddress, with which the engine finds the frame of the script that called it, and in C for
# __declspec(thread), without which the allocator shares one cache among all threads.
cmake -S src -B build -G Ninja -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=AMD64 \
  -DCMAKE_C_COMPILER="$work/mingw/bin/$target-clang" -DCMAKE_CXX_COMPILER="$work/mingw/bin/$target-clang++" -DCMAKE_RC_COMPILER="$work/mingw/bin/$target-windres" \
  -DCMAKE_FIND_ROOT_PATH="$work/mingw/$target" -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER -DPORT=JSCOnly -DCMAKE_BUILD_TYPE=Release -DENABLE_STATIC_JSC=ON \
  -DUSE_THIN_ARCHIVES=OFF -DDEBUG_FISSION=OFF -DENABLE_REMOTE_INSPECTOR=OFF -DICU_ROOT="$work/icu/install" \
  -DCMAKE_CXX_FLAGS="-g0 -fms-extensions -DU_STATIC_IMPLEMENTATION" -DCMAKE_C_FLAGS="-g0 -fms-extensions"
ninja -C build -j "$jobs" jsc

cp build/bin/jsc.exe "$out/bin/"
cp -rL build/JavaScriptCore/PrivateHeaders/JavaScriptCore "$out/include/JavaScriptCore"
cp -rLn build/JavaScriptCore/Headers/JavaScriptCore/. "$out/include/JavaScriptCore/"
cp -rL build/WTF/Headers/wtf "$out/include/wtf"
cp -rL build/bmalloc/Headers/bmalloc "$out/include/bmalloc"
cp build/cmakeconfig.h "$out/include/"
cp -r icu/install/include/unicode "$out/include/unicode"
cp build/lib/lib{JavaScriptCore,WTF,bmalloc}.a icu/install/lib/*.a "$out/lib/"
(cd build && ninja -t commands bin/jsc.exe | tail -1 | tr ' ' '\n' | grep '\.obj$' | grep -v '/shell/CMakeFiles/' | sort -u | xargs llvm-ar qcs "$out/lib/libJavaScriptCoreObjects.a")
mkdir -p "$out/licences" # as engine/build.sh does
cp icu/icu/LICENSE "$out/licences/ICU"
(cd src/Source && for file in JavaScriptCore/COPYING.LIB WTF/LICENSE-*.txt WTF/wtf/{dtoa,fast_float,simdutf}/{LICENSE,COPYING}*; do
  [ ! -f "$file" ] || cp "$file" "$out/licences/${file//\//-}"
done)
echo "engine: built $WEBKIT_TAG for Windows into $out"
