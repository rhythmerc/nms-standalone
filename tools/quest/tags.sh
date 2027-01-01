#!/bin/sh
# The places the player marked on the headset (src/render/tags.h: both sticks held down, or the panel's button), over adb.
#   tools/quest/tags.sh list             their names, when and where
#   tools/quest/tags.sh pull [name]      all, or one, to out/tags/<name>: tag.txt, seen.png (both eyes), HelloGames (the saves of then)
#   tools/quest/tags.sh go <name> [n]    makes a fetched one the place that "dev.go=<n>" (1) in a hand script goes to, on the headset
#   tools/quest/tags.sh home <name> <home>  on the PC: a new folder for NMS_HOME with a copy of <home> and the tag's saves in it; says the clock to start with
set -e
cd "$(dirname "$0")/../.."
DIR=/sdcard/Android/data/org.nmsstandalone.app/files/tags
case "$1" in
list)
  adb shell "cd '$DIR' 2>/dev/null && for t in */tag.txt; do [ -f \"\$t\" ] && echo \"\${t%/*} \$(grep -E '^(planet|system|torch|pitch) ' \"\$t\" | tr '\n' ' ')\"; done" < /dev/null || true ;;
pull)
  mkdir -p out/tags
  for t in ${2:-$(adb shell "cd '$DIR' 2>/dev/null && ls -d */" < /dev/null | tr -d '\r/')}; do
    [ -f "out/tags/$t/tag.txt" ] && { echo "$t: there already"; continue; }
    adb pull "$DIR/$t" out/tags/ > /dev/null < /dev/null
    [ ! -f "out/tags/$t/seen.ppm" ] || python3 - "out/tags/$t/seen" <<'P' && rm -f "out/tags/$t/seen.ppm"
import re, struct, sys, zlib
d = open(sys.argv[1] + '.ppm', 'rb').read()
head = re.match(rb'P6\s+(\d+)\s+(\d+)\s+255\s', d)
w, h = (int(head[1]), int(head[2])) if head else (1, 1)
rest = d[head.end():] if head else b''
if len(rest) < 3 * w * h: sys.exit(sys.argv[1] + '.ppm is not whole')
rows = b''.join(b'\0' + rest[3 * w * y:3 * w * (y + 1)] for y in range(h))
part = lambda n, b: struct.pack('>I', len(b)) + n + b + struct.pack('>I', zlib.crc32(n + b))
open(sys.argv[1] + '.png', 'wb').write(b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + part(b'IDAT', zlib.compress(rows, 6)) + part(b'IEND', b''))
P
    echo "out/tags/$t"
  done ;;
go)
  [ -f "out/tags/$2/tag.txt" ] || { echo "no such tag here: pull it first" >&2; exit 2; }
  n=${3:-1}; [ "$n" = 1 ] && n=
  adb shell "mkdir -p '$DIR'" && adb push "out/tags/$2/tag.txt" "$DIR/go$n" > /dev/null && adb shell "chmod a+rw '$DIR/go$n'" ;;
home)
  [ -d "out/tags/$2/HelloGames" ] && [ -d "$3" ] || { echo "usage: tools/quest/tags.sh home <name> <home>" >&2; exit 2; }
  to=out/home-tag-$2
  [ ! -e "$to" ] || { echo "$to is there already" >&2; exit 1; }
  cp -r "$3" "$to"
  at=$(cd "$to" && find . -type d -name HelloGames | head -1)
  cp -r "out/tags/$2/HelloGames/." "$to/$at/"
  echo "NMS_HOME=$to NMS_CLOCK=$(sed -n 's/^clock //p' "out/tags/$2/tag.txt")" ;;
*) sed -n '3,6p' "$0"; exit 2 ;;
esac
