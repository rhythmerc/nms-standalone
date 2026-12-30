#!/usr/bin/env python3
"""Makes a captured frame (NMS_SCENE) small enough to send to a headset: only what is drawn of it, compressed. The result is
the game's data as much as the capture is: it goes to out/ and to your own headset, never into the repository or an app.

  NMS_USED=out/used.txt out/render/scene_view out/scene.bin out/a.ppm 1680 1760 4 2     # writes down what is drawn
  python3 tools/quest/pack.py out/scene.bin out/used.txt out/scene.packed
"""
import collections, gzip, struct, sys


def pack(scene, used, to):
    wanted = {tuple(line.split()) for line in open(used)}
    size = collections.Counter()
    # (Each piece: its kind, which it is, its size, its bytes: tools/recomp/runtime/scene.c.)
    with open(scene, 'rb') as f, gzip.GzipFile(to, 'wb', 6, mtime=0) as out:
        while len(head := f.read(24)) == 24:
            kind, which, n = struct.unpack('<8sQQ', head)
            kind = kind.rstrip(b'\0').decode()
            thing = 'image' if kind == 'pixels' else kind
            if thing in ('buffer', 'image') and (thing, str(which)) not in wanted:
                f.seek(n, 1)
                size['left out'] += n
                continue
            data = f.read(n)
            if len(data) != n:
                sys.exit(f'{scene} ends in the middle of a piece')
            out.write(head)
            out.write(data)
            size[kind] += n
    for kind, n in size.most_common():
        print(f'{kind:10} {n / 1e6:8.1f} MB')


if __name__ == '__main__':
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    pack(*sys.argv[1:])
