"""Reads the game's archives (HGPAK, version 2). What is taken out is the game's: it goes to an ignored folder and stays there.
  python pak.py <a .pak> [--list] [--get PATTERN --to FOLDER]

HGPAK: "HGPAK\\0\\0\\0", then u64 each: version, files, chunks, whether compressed, where the data starts. Then for each file 16 bytes of hash, u64 start,
u64 size, as if nothing were compressed; then each chunk's u64 compressed size. Chunks are 64 KB each before compression (zstd), and start at multiples
of 16. The first file is the list of the others' names."""
import argparse, fnmatch, os, struct
from compression import zstd
CHUNK = 0x10000

class Pak:
    def __init__(self, path):
        self.f = open(path, 'rb')
        magic, version, files, chunks, self.packed, self.data = struct.unpack('<8s5Q', self.f.read(48))
        if magic[:5] != b'HGPAK' or version != 2: raise ValueError('%s is not an archive this knows' % path)
        self.files = [struct.unpack('<16xQQ', self.f.read(32)) for _ in range(files)]
        self.sizes, self.at, at = struct.unpack('<%dQ' % chunks, self.f.read(8 * chunks)), [], self.data
        for n in self.sizes: self.at.append(at); at += n + 15 & ~15
        self.last = None, None
        self.names = {n.strip().upper(): i + 1 for i, n in enumerate(self.read(0).decode().splitlines()) if n.strip()}

    def chunk(self, k):
        if self.last[0] == k: return self.last[1]
        self.f.seek(self.at[k]); raw = self.f.read(self.sizes[k])
        if len(raw) != CHUNK:
            try: raw = zstd.decompress(raw)
            except zstd.ZstdError: pass  # (kept as it was)
        self.last = k, raw
        return raw

    def read(self, i):
        start, size = self.files[i]
        if not self.packed: self.f.seek(start); return self.f.read(size)
        start -= self.files[0][0]
        got = b''.join(self.chunk(k) for k in range(start // CHUNK, (start + size + CHUNK - 1) // CHUNK)) if size else b''
        return got[start % CHUNK:start % CHUNK + size]

    def get(self, name): return self.read(self.names[name.upper()])

def write(pak, to, changed, level=9):
    """A copy of `pak` at `to` with some files' contents changed: {name: bytes}."""
    by = {pak.names[n.upper()]: b for n, b in changed.items()}
    all_ = [by.get(i, None) if i in by else pak.read(i) for i in range(len(pak.files))]
    with open(pak.f.name, 'rb') as f: f.seek(48); hashes = [f.read(32)[:16] for _ in all_]
    joined, places, had = bytearray(), [], {}  # (a file that is there under several names is kept once, as in the game's)
    for b in all_:
        if (at := had.get(b)) is None: at = had[b] = len(joined); joined += b; joined += bytes(-len(joined) % 16)
        places.append((at, len(b)))
    joined += bytes(-len(joined) % CHUNK)
    parts = []
    for k in range(0, len(joined), CHUNK):
        raw = bytes(joined[k:k + CHUNK]); small = zstd.compress(raw, level=level)
        parts.append(small if len(small) < CHUNK else raw)  # (the game takes a chunk of 64 KB as it is, and has no room for a larger one)
    data = 48 + 32 * len(all_) + 8 * len(parts); data += -data % 16
    with open(to, 'wb') as f:
        f.write(struct.pack('<8s5Q', b'HGPAK', 2, len(all_), len(parts), 1, data))
        for h, (start, size) in zip(hashes, places): f.write(h + struct.pack('<QQ', data + start, size))
        f.write(struct.pack('<%dQ' % len(parts), *(len(x) for x in parts))); f.write(bytes(data - f.tell()))
        for x in parts: f.write(x + bytes(-len(x) % 16))

if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('pak'); ap.add_argument('--list', action='store_true'); ap.add_argument('--get'); ap.add_argument('--to', default='out/assets')
    a = ap.parse_args(); p = Pak(a.pak)
    if a.list:
        for n, i in p.names.items(): print(p.files[i][1], n)
    if a.get:
        for n in p.names:
            if fnmatch.fnmatch(n, a.get.upper()):
                to = os.path.normpath(os.path.join(a.to, n))
                if not to.startswith(os.path.normpath(a.to) + os.sep): raise ValueError(n)
                os.makedirs(os.path.dirname(to), exist_ok=True)
                with open(to, 'wb') as f: f.write(p.get(n))
