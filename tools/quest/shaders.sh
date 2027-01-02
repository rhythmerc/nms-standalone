#!/bin/sh
# Shaders changed while the game runs on the headset (src/render/swapped.h), in seconds; only in a session with NMS_TUNE.
#   tools/quest/shaders.sh keep    what is built in now: right after an install
#   tools/quest/shaders.sh         compiles them, sends those that differ, and has them made again
#   tools/quest/shaders.sh clear   the built-in ones again
set -e
cd "$(dirname "$0")/../.."
HAD=out/shaders-built-in; NEW=src/render/shaders/compiled; DIR=/sdcard/Android/data/org.nmsstandalone.app/files/swap
case "$1" in
keep) # (what an earlier session left there would stand for the new ones, too)
  mkdir -p $HAD; cp $NEW/*.h $HAD/; adb shell "rm -f $DIR/*.spv $DIR/now" < /dev/null; exit ;;
clear) adb shell "rm -f $DIR/*.spv; mkdir -p $DIR; touch $DIR/now; chmod -R a+rwX $DIR" < /dev/null; exit ;;
esac
[ -d $HAD ] || { echo "first: tools/quest/shaders.sh keep" >&2; exit 2; }
${COMPILE:-sh src/render/shaders/compile.sh} < /dev/null
T=$(mktemp -d); trap 'rm -r "$T"' EXIT
python3 - "$HAD" "$NEW" "$T" << 'P'
import pathlib, re, sys
had, new, to = map(pathlib.Path, sys.argv[1:])
code = lambda f: bytes(int(x, 16) for x in re.findall(r'0x([0-9a-f]{2})', f.read_text()))
for f in sorted(had.glob('*.h')):
    if not (new / f.name).exists(): continue # (made no more)
    a, b = code(f), code(new / f.name)
    if a == b: continue
    n = 0xcbf29ce484222325
    for x in a: n = (n ^ x) * 0x100000001b3 & 0xffffffffffffffff
    (to / f'{n:016x}.spv').write_bytes(b)
    print(f.stem)
P
adb shell "mkdir -p $DIR; rm -f $DIR/*.spv" < /dev/null
ls "$T"/*.spv > /dev/null 2>&1 && adb push "$T"/*.spv $DIR/ > /dev/null
adb shell "touch $DIR/now; chmod -R a+rwX $DIR" < /dev/null
