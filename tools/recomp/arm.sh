#!/bin/sh
# Compiles lift_all.py's C for the Quest: arm.sh <its folder> [jobs]. Only what is newer than its object. Wants ANDROID_NDK_HOME (NDK 27).
set -e
here=$(cd "$(dirname "$0")" && pwd); cd "$1"
export CC=$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android29-clang RUNTIME=$here/runtime
export FLAGS="-O2 -march=armv8.4-a -fPIC -fvisibility=hidden -fwrapv -fno-strict-aliasing -ffp-contract=off -fno-stack-protector -fno-emulated-tls -w"
mkdir -p arm
ls -S src/*.c | xargs -P "${2:-8}" -I{} sh -c '
    to=arm/$(basename "$1" .c).o
    [ "$to" -nt "$1" ] && exit 0
    $CC $FLAGS -I "$RUNTIME" -c "$1" -o "$to.part" 2> "$to.said" || $CC $FLAGS -O1 -I "$RUNTIME" -c "$1" -o "$to.part" 2> "$to.said" || { echo "$1 failed"; head -5 "$to.said"; exit 1; }
    rm -f "$to.said"; mv "$to.part" "$to"' _ {}
echo "$(ls arm/*.o | wc -l) of $(ls src/*.c | wc -l) compiled"
