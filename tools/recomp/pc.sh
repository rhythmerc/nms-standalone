#!/bin/sh
# Builds the PC program from lift_all.py's output: pc.sh <its folder>. Then: <its folder>/nms_pc <NMS.exe> --start <record>; NMS_TRACE=1 names every import called.
set -e
here=$(cd "$(dirname "$0")" && pwd); out=$1
ls "$PWD/$out"/obj/*.o > "$out/objects"
[ "$out/table.o" -nt "$out/src/table.c" ] || clang -O1 -w -c "$out/src/table.c" -o "$out/table.o"
for f in pc machine kernel runtime files cpplib more steam vulkan frame passes menu scene window offline vr pools quality card pipelines textures sound watch; do
    clang -O2 -g -Wall -Wno-unused-function -fno-strict-aliasing -I "$here/runtime" -I "$here/../../third_party/vulkan" -c "$here/runtime/$f.c" -o "$out/$f.o" &
    jobs="$jobs $!"
done
for j in $jobs; do wait "$j"; done
clang "$out/pc.o" "$out/machine.o" "$out/kernel.o" "$out/runtime.o" "$out/files.o" "$out/cpplib.o" "$out/more.o" "$out/steam.o" "$out/vulkan.o" "$out/frame.o" "$out/passes.o" "$out/menu.o" "$out/scene.o" "$out/window.o" "$out/offline.o" "$out/vr.o" "$out/pools.o" "$out/quality.o" "$out/card.o" "$out/pipelines.o" "$out/sound.o" "$out/textures.o" "$out/watch.o" "$out/table.o" @"$out/objects" -lm -lpthread -ldl -Wl,--wrap=N_1419FCBC0,--wrap=M_14190EF50,--wrap=M_1419E2C60,--wrap=M_141988F70,--wrap=M_141988F80,--wrap=M_14195DAF0,--wrap=M_14196F4B0,--wrap=M_1419C05D0,--wrap=M_1419DF790,--wrap=M_1419EABF0 -Wl,--wrap=M_141994FC0,--wrap=N_141704FF0,--wrap=N_14147A610 -Wl,--wrap=N_142C58D30,--wrap=N_142C585D0,--wrap=N_141884DC0 -o "$out/nms_pc"
