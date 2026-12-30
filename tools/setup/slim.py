"""A smaller copy of the player's game, for the headset: python slim.py <game folder> <record> <out folder> [--most 1024] [--jobs 6] [--only NAME ...]

Left out: levels of textures wider or higher than --most (docs/PLAN.md, "Files"), the package of sounds that are there as files too, and what
the runtime does not read (libraries, Steam's, caches). A note in the copy, `slim`, says so to the runtime, which then has the game ask for none of them.

A texture keeps its size and header, as the game goes by them; the levels are zeros, which take next to no room. So everything stays where it was
in an archive, and chunks without a change are copied as they are. The record (owned.py) says that the copy this is made from is whole and the
player's: without one nothing is made. What is written is the game's: it goes to the player's own headset and nowhere else."""
import argparse, bisect, concurrent.futures, os, shutil, struct, sys, time
from compression import zstd
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets'))
from pak import CHUNK, Pak
PACKAGE = 'AUDIO/WINDOWS/PC_STREAMING.PCK'
WHOLE = ('TEXTURES/EFFECTS/', 'TEXTURES/UI/')  # some of these are loaded in their largest size with any setting
BLOCK = {b'DXT1': 8, b'ATI1': 8, b'BC4U': 8, b'DXT3': 16, b'DXT5': 16, b'ATI2': 16, b'BC5U': 16}
BLOCK_10 = {71: 8, 72: 8, 74: 16, 75: 16, 77: 16, 78: 16, 80: 8, 81: 8, 83: 16, 84: 16, 95: 16, 96: 16, 98: 16, 99: 16}

def blanks(head, size, most):
    """Which bytes of a .DDS file go: [(from, to)]. None of one this does not know in full."""
    if len(head) < 148 or head[:4] != b'DDS ': return []
    high, wide = struct.unpack('<II', head[12:20])
    levels, code = struct.unpack('<I', head[28:32])[0], head[84:88]
    start, layers, block = 128, 1, BLOCK.get(code)
    if struct.unpack('<I', head[112:116])[0] & 0x200200: return []  # (a cube, a volume)
    if code == b'DX10':
        kind, dimension, more, layers = struct.unpack('<4I', head[128:144])
        start, block = 148, BLOCK_10.get(kind)
        if dimension != 3 or more & 4: return []
    if not block or levels < 3: return []  # (with two levels or one it is loaded whole)
    each = [max(1, (wide >> k) + 3 >> 2) * max(1, (high >> k) + 3 >> 2) * block for k in range(levels)]
    if start + sum(each) * layers != size: return []
    gone = 0
    while max(wide >> gone, high >> gone) > most: gone += 1
    return [(start + sum(each) * n, start + sum(each) * n + sum(each[:gone])) for n in range(layers)] if gone else []

def packed(p, to, most):
    first, holes = p.files[0][0], []
    for name, i in p.names.items():
        start, size = p.files[i]
        if name.endswith('.DDS') and not name.startswith(WHOLE):
            at = start - first
            head = (p.chunk(at // CHUNK)[at % CHUNK:] + (p.chunk(at // CHUNK + 1) if at % CHUNK > CHUNK - 148 else b''))[:148]
            holes += [(at + a, at + b) for a, b in blanks(head, size, most)]
    holes = sorted(set(holes))
    if any(a[1] > b[0] for a, b in zip(holes, holes[1:])): raise ValueError('%s: files over one another' % p.f.name)
    ends, nothing, sizes = [b for _, b in holes], zstd.compress(bytes(CHUNK)), []
    p.f.seek(0); to.write(p.f.read(p.data))  # (the table of chunks comes last)
    for k, n in enumerate(p.sizes):
        low, high, h = k * CHUNK, (k + 1) * CHUNK, bisect.bisect_right(ends, k * CHUNK)
        if h < len(holes) and holes[h][0] <= low and holes[h][1] >= high: out = nothing
        elif h == len(holes) or holes[h][0] >= high: p.f.seek(p.at[k]); out = p.f.read(n)
        else:
            raw = bytearray(p.chunk(k))
            while h < len(holes) and holes[h][0] < high:
                a, b = max(holes[h][0], low) - low, min(holes[h][1], high, low + len(raw)) - low
                raw[a:b] = bytes(b - a); h += 1
            out = zstd.compress(bytes(raw), level=12)
            if len(out) >= CHUNK: out = bytes(raw)  # (the game takes a chunk of 64 KB as it is, and has no room for a larger one)
        sizes.append(len(out)); to.write(out + bytes(-len(out) % 16))
    to.seek(48 + 32 * len(p.files)); to.write(struct.pack('<%dQ' % len(sizes), *sizes))

def plain(p, to):  # not compressed: only the package is taken out, and what is behind it moves up
    start, size = p.files[p.names[PACKAGE]] if PACKAGE in p.names else (0, 0)
    by = size & ~4095
    p.f.seek(0); head = bytearray(p.f.read(p.data))
    for i, (at, n) in enumerate(p.files):
        if by and at == start: struct.pack_into('<QQ', head, 48 + 32 * i + 16, at, 0)
        elif by and at > start: struct.pack_into('<QQ', head, 48 + 32 * i + 16, at - by, n)
    to.write(head)
    left = (start if by else os.path.getsize(p.f.name)) - p.data
    for begin, left in ((p.data, left), (start + by, os.path.getsize(p.f.name) - start - by if by else 0)):
        p.f.seek(begin)
        while left > 0:
            part = p.f.read(min(left, 1 << 24)); left -= len(part); to.write(part)
            if not part: raise EOFError(p.f.name)

def one(job):
    source, to, most = job
    if os.path.exists(to): return os.path.basename(source), os.path.getsize(source), os.path.getsize(to)
    with open(to + '.part', 'wb') as f:
        if source.endswith('.pak'):
            p = Pak(source)
            packed(p, f, most) if p.packed else plain(p, f)
        else:
            with open(source, 'rb') as g: shutil.copyfileobj(g, f)
    os.replace(to + '.part', to)
    return os.path.basename(source), os.path.getsize(source), os.path.getsize(to)

if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('game'); ap.add_argument('record'); ap.add_argument('out')
    ap.add_argument('--most', type=int, default=1024); ap.add_argument('--jobs', type=int, default=6); ap.add_argument('--only', nargs='*')
    a = ap.parse_args(); began = time.time()
    with open(a.record) as f:
        if f.read(26).split('\n')[:2] != ['app 275850', 'build 27085133']: sys.exit('no record of a whole copy of the game: run tools/setup/owned.py')
    jobs = [('Binaries/NMS.exe',) * 2]
    for folder in ('GAMEDATA/INPUT', 'GAMEDATA/PCBANKS'):
        for at, _, names in os.walk(os.path.join(a.game, folder)): jobs += [(os.path.relpath(os.path.join(at, n), a.game),) * 2 for n in names]
    jobs = [(os.path.join(a.game, s), os.path.join(a.out, t), a.most) for s, t in jobs if not a.only or os.path.basename(s) in a.only]
    for _, to, _ in jobs: os.makedirs(os.path.dirname(to), exist_ok=True)
    jobs.sort(key=lambda j: -os.path.getsize(j[0]))
    with concurrent.futures.ProcessPoolExecutor(a.jobs) as pool: done = list(pool.map(one, jobs))
    with open(os.path.join(a.out, 'slim'), 'w') as f: f.write('most %d\n' % a.most)  # (the runtime goes by it: quality.c)
    for name, was, now in done[:8]: print('%-36s %6d -> %5d MB' % (name, was / 1e6, now / 1e6))
    print('%d files, %.2f -> %.2f GB, %.0f s' % (len(done), sum(d[1] for d in done) / 1e9, sum(d[2] for d in done) / 1e9, time.time() - began))
