#!/bin/sh
# The Quest app on a headset over adb (docs/QUEST.md).
#   tools/quest/quest.sh build                  the app (JDK 17, Android SDK 35, NDK 27)
#   tools/quest/quest.sh install                puts it on the headset
#   tools/quest/quest.sh push <packed scene> [name]  a scene of your own copy (pack.py), into the app's own storage; SCENE=<name> before `run` picks it (scene)
#   tools/quest/quest.sh run [options...]       starts it; the options are headset_view's
#   tools/quest/quest.sh log | stop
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
log) adb shell cat "$DIR/viewer.log" ;;
stop) adb shell am force-stop $PKG ;;
*) sed -n '2,8p' "$0"; exit 2 ;;
esac
