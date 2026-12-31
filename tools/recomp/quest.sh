#!/bin/sh
# Links what arm.sh compiled with the runtime, for the Quest: quest.sh <lift_all.py's folder>. Wants ANDROID_NDK_HOME (NDK 27).
#   <its folder>/quest/libnms.so      for the app: nms_run(count, arguments), as pc.c's
#   <its folder>/quest/nms_static     the same as a program without libraries, and so without Vulkan: runs on a PC in qemu-aarch64-static, for tests
set -e
here=$(cd "$(dirname "$0")" && pwd); cd "$1"
cc=$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android29-clang
mkdir -p quest
all="machine kernel runtime files cpplib more steam vulkan frame passes menu scene window offline vr pools quality card pipelines textures sound watch"
for f in pc $all; do
    $cc -O2 -g -Wall -Wno-unused-function -Wno-asm-operand-widths -march=armv8.4-a -fPIC -fvisibility=hidden -fno-strict-aliasing -fno-emulated-tls -I "$here/runtime" -I "$here/../../third_party/vulkan" -c "$here/runtime/$f.c" -o quest/$f.o &
    jobs="$jobs $!"
done
for j in $jobs; do wait "$j"; done
# (pc.o in the middle: its pieces for unaligned.h must be within 128 MB of all code)
ls "$PWD"/arm/*.o | awk '{ a[NR] = $0 } END { for (i = 1; i <= NR; i++) { print a[i]; if (i == int(NR / 2)) print "quest/pc.o" } }' > quest/objects
for f in $all; do echo quest/$f.o; done >> quest/objects
wraps=$(grep -o -e '--wrap=[MN]_[0-9A-F]*' "$here/pc.sh" | sort -u | sed 's/^/-Wl,/' | tr '\n' ' ')
$cc -shared -fuse-ld=lld -Wl,-Bsymbolic -Wl,--no-undefined -Wl,-soname,libnms.so $wraps @quest/objects -lm -ldl -o quest/libnms.so &
$cc -static -fuse-ld=lld $wraps @quest/objects -lm -ldl -o quest/nms_static &
wait $!; wait
ls -l quest/libnms.so quest/nms_static | awk '{ print $5, $9 }'
