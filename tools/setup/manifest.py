"""The files of Steam's version, from the manifest Steam keeps of a depot: path, size and SHA-1 of each. Made once a build, for owned.py.

  python manifest.py <depotcache/275851_<manifest>.manifest> > files-<build>.txt
"""
import struct, sys

def number(b, at):
    value = shift = 0
    while True:
        value |= (b[at] & 127) << shift
        shift += 7; at += 1
        if b[at - 1] < 128: return value, at

def fields(b):
    at = 0
    while at < len(b):
        key, at = number(b, at)
        if key & 7 == 0: value, at = number(b, at)
        elif key & 7 == 2:
            size, at = number(b, at)
            value, at = b[at:at + size], at + size
        elif key & 7 == 5: value, at = b[at:at + 4], at + 4
        elif key & 7 == 1: value, at = b[at:at + 8], at + 8
        else: raise SystemExit('not a manifest')
        yield key >> 3, value

data, at, parts = open(sys.argv[1], 'rb').read(), 0, {}
while at + 8 <= len(data):
    magic, size = struct.unpack_from('<II', data, at)
    if magic == 0x32C415AB: break
    parts[magic] = data[at + 8:at + 8 + size]
    at += 8 + size
if 0x71F617D0 not in parts: raise SystemExit('not a manifest')
if dict(fields(parts[0x1F4812BE])).get(4): raise SystemExit('its names are encrypted')
rows = []
for kind, one in fields(parts[0x71F617D0]):
    if kind != 1: continue
    f = dict(fields(one))
    if f.get(3, 0) & 64: continue  # (a folder)
    rows.append((f[1].decode().rstrip('\0').replace('\\', '/'), f.get(2, 0), f[5].hex()))
for row in sorted(rows): print('%s\t%d\t%s' % row)
