#!/bin/sh
# What the headset's compiler makes of our shaders, in seconds and without the game (tools/quest/registers/registers.cpp): registers, instructions, how many pixels fit at once.
#   tools/quest/shader_registers.sh <vertex shader> <fragment shader>[:DEFINE...] ...     pairs, as compile.sh names them: ground.vert ground.frag:DARK; EYES and LEAN are added
# SHADERS=<folder>: another version's. Needs glslangValidator (GLSLANG=<command>) and the Android NDK.
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd); S=${SHADERS:-$ROOT/src/render/shaders}; TO=/data/local/tmp/registers; T=$(mktemp -d); trap 'rm -r "$T"' EXIT
NDK=${ANDROID_NDK_HOME:-$(ls -d ~/Android/ndk/* | tail -1)}
[ "$ROOT/out/registers" -nt "$ROOT/tools/quest/registers/registers.cpp" ] || "$NDK"/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android29-clang++ -std=c++20 -O1 -static-libstdc++ -I"$ROOT/third_party/vulkan" "$ROOT/tools/quest/registers/registers.cpp" -lvulkan -o "$ROOT/out/registers"
list=
for f in "$@"; do
    n=$(echo "$f" | tr ':.=' '___').spv; case $f in *.frag*) lean=-DLEAN ;; *) lean=${LEAN_VERTEX:+-DLEAN} ;; esac
    (cd "$S" && ${GLSLANG:-glslangValidator} -V --target-env vulkan1.1 -DEYES $lean $(echo "$f" | tr ':' '\n' | sed '1d; s/^/-D/') -Os "${f%%:*}" -o "$T/$n" > "$T/said" 2>&1) || { cat "$T/said"; exit 1; }
    list="$list $TO/$n"
done
adb shell "mkdir -p $TO" < /dev/null; adb push -q "$T"/*.spv "$ROOT/out/registers" $TO/ > /dev/null; adb shell "chmod 755 $TO/registers; $TO/registers $list" < /dev/null > "$T/log"; python3 "$ROOT/tools/quest/registers.py" "$T/log"
