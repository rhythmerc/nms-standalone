#!/bin/sh
# The Quest app on a headset over adb (docs/QUEST.md).
#   tools/quest/quest.sh build                  the app (JDK 17, Android SDK 35, NDK 27)
#   tools/quest/quest.sh install                puts it on the headset
#   tools/quest/quest.sh push <packed scene> [name]  a scene of your own copy (pack.py), into the app's own storage; SCENE=<name> before `run` picks it (scene)
#   tools/quest/quest.sh run [options...]       starts it; the options are headset_view's
#   tools/quest/quest.sh game <slim copy> <record> <libnms.so> <settings>  your own game (docs/QUEST.md) into the app's own storage: only what is new; `code <libnms.so>` that alone
#   tools/quest/quest.sh play [NAME=value...]  starts the game; the values are the runtime's and the renderer's
#   tools/quest/quest.sh log | stop
#   tools/quest/quest.sh why                    after it is gone: what Android says it ended by (too much memory, a crash), and the crash's own words
set -e
cd "$(dirname "$0")/../.."
PKG=org.nmsstandalone.app
DIR=/sdcard/Android/data/$PKG/files
TMP=/data/local/tmp/nms-standalone
case "$1" in
build) sh android/fetch-sdl.sh && cd android && ./gradlew --console=plain assembleDebug ;;
install) adb install -r android/app/build/outputs/apk/debug/app-debug.apk ;;
push)
  [ -f "$2" ] || { echo "usage: tools/quest/quest.sh push <packed scene> [name]" >&2; exit 2; }
  to=$DIR/${3:-scene}.packed
  sum=$(sha256sum < "$2" | cut -d' ' -f1)
  there() { adb shell "sha256sum '$to' 2>/dev/null" | cut -d' ' -f1; }
  if [ "$(there)" = "$sum" ]; then echo "there already"; exit 0; fi
  # (adb push cannot make folders in the app's storage; the shell can, and copies the file in.)
  adb shell "mkdir -p '$TMP' '$DIR'"
  adb push "$2" "$TMP/scene"
  adb shell "cp '$TMP/scene' '$to' && rm '$TMP/scene' && chmod a+r '$to'"
  [ "$(there)" = "$sum" ] || { echo "it did not arrive whole" >&2; exit 1; }
  ;;
run)
  shift
  args=$(mktemp)
  printf '%s\n' "${SCENE:-scene}.packed" "$@" > "$args"
  adb shell am force-stop $PKG
  adb shell "mkdir -p '$DIR' && rm -f '$DIR/viewer.log'"
  adb push "$args" "$DIR/args.txt" > /dev/null
  rm -f "$args"
  adb shell am start -n $PKG/.ViewerActivity
  ;;
game|code)
  if [ "$1" = code ]; then [ -f "$2" ] || { echo "usage: tools/quest/quest.sh code <libnms.so>" >&2; exit 2; }
  else
    [ -f "$2/Binaries/NMS.exe" ] && [ -f "$2/slim" ] && [ -f "$3" ] && [ -f "$4" ] && [ -d "$5" ] || { echo "usage: tools/quest/quest.sh game <slim copy> <record> <libnms.so> <settings>" >&2; exit 2; }
    # (adb push cannot make folders in the app's storage; the shell can.)
    (cd "$2" && find . -type d) | sed "s|^\.|$DIR/game|" | while read -r d; do adb shell "mkdir -p '$d'" < /dev/null; done
    (cd "$2" && find . -type f -printf '%s %P\n') | sort -n | while read -r size name; do
      [ "$(adb shell "stat -c %s '$DIR/game/$name' 2>/dev/null" < /dev/null)" = "$size" ] && continue
      adb push "$2/$name" "$DIR/game/$name.part" < /dev/null && adb shell "mv '$DIR/game/$name.part' '$DIR/game/$name'" < /dev/null || exit 1
    done || { echo "it did not all arrive: run this again to go on" >&2; exit 1; }
    adb push "$3" "$DIR/record"
    # (Settings and saves only the first time: what was played there stays.)
    adb shell "[ -d '$DIR/home' ]" || (cd "$5" && find . -type d | sed "s|^\.|$DIR/home|" | while read -r d; do adb shell "mkdir -p '$d'" < /dev/null; done
      find . -type f | while read -r name; do adb push "$name" "$DIR/home/${name#./}" < /dev/null; done)
    set -- code "$4"
  fi
  adb push "$2" "$DIR/libnms.so.part" && adb shell "mv '$DIR/libnms.so.part' '$DIR/libnms.so' && chmod -R a+rwX '$DIR/game' '$DIR/home' '$DIR/record' '$DIR/libnms.so' 2>/dev/null || true"
  ;;
play)
  shift
  args=$(mktemp)
  printf '%s\n' game "$@" > "$args"
  adb shell am force-stop $PKG
  adb shell "rm -f '$DIR/viewer.log'"
  adb push "$args" "$DIR/args.txt" > /dev/null
  rm -f "$args"
  adb shell am start -n $PKG/.ViewerActivity
  ;;
log) adb shell cat "$DIR/viewer.log" ;;
stop) adb shell am force-stop $PKG ;;
why) adb shell dumpsys activity exit-info $PKG | head -40; adb logcat -d -b crash -t 80 ;;
*) sed -n '2,11p' "$0"; exit 2 ;;
esac
