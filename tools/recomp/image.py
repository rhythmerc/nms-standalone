"""The player's Binaries/NMS.exe (PE32+): its sections, and its functions from the unwind tables. Read only."""
import bisect, hashlib, struct

BASE = 0x140000000
KNOWN = {0x7825000: 'Steam build 27085133'}  # SizeOfImage -> the build that addresses here belong to


class Image:
    def __init__(self, path):
        d = self.data = open(path, 'rb').read()
        pe, = struct.unpack_from('<I', d, 0x3C)
        if d[pe:pe + 4] != b'PE\0\0' or struct.unpack_from('<H', d, pe + 24)[0] != 0x20B: raise SystemExit('not a PE32+ file')
        count, optional = struct.unpack_from('<H', d, pe + 6)[0], struct.unpack_from('<H', d, pe + 20)[0]
        base, = struct.unpack_from('<Q', d, pe + 48)
        size, = struct.unpack_from('<I', d, pe + 80)
        if base != BASE or size not in KNOWN: raise SystemExit('not a known build of NMS.exe (SizeOfImage %#x)' % size)
        self.base = 0
        self.directories = [struct.unpack_from('<II', d, pe + 24 + 112 + 8 * i) for i in range(16)]
        self.segments, self.sections, after_data = [], {}, False   # (va, file size, memory size, offset, flags: 1 run, 2 write)
        for i in range(count):
            at = pe + 24 + optional + 40 * i
            name = d[at:at + 8].rstrip(b'\0').decode()
            memsz, va, filesz, off = struct.unpack_from('<IIII', d, at + 8)
            traits, = struct.unpack_from('<I', d, at + 36)
            if name == '.bind' or name.startswith('.debug') or name.startswith('/'): continue  # (.bind: Steam's wrapper, left alone)
            after_data |= name == '.data'
            flags = (traits >> 29 & 1) | (2 if traits >> 31 or after_data else 0)
            self.sections.setdefault(name, (BASE + va, memsz))
            self.segments.append((BASE + va, min(filesz, memsz), memsz, off, flags))
        self.low, self.high = BASE, BASE + size

    def read(self, va, n):
        for lo, filesz, memsz, off, _ in self.segments:
            if lo <= va < lo + memsz:
                got = self.data[off + va - lo:off + max(va - lo, min(filesz, va - lo + n))]
                return got + bytes(min(n, lo + memsz - va) - len(got))
        raise KeyError('%#x is not in the image' % va)

    def is_code(self, va):
        return any(lo <= va < lo + memsz for lo, _, memsz, _, flags in self.segments if flags & 1)

    def unwind(self):
        """{start: [(lo, hi), ...]}: each function with an unwind entry and its ranges, the first the one it starts in. MSVC
        moves rarely run blocks away and chains their entries to the function's own."""
        at, size = self.directories[3]
        table = self.read(BASE + at, size)
        entries = [e for e in struct.iter_unpack('<III', table[:size // 12 * 12]) if e[0]]
        by_start, ranges = {e[0]: e for e in entries}, {}
        def owner(e):
            for _ in range(32):
                if e[2] & 1: up = by_start.get(e[2] & ~1)
                else:
                    head = self.read(BASE + e[2], 4)
                    if not head[0] >> 3 & 4: return e[0]
                    up = struct.unpack('<III', self.read(BASE + e[2] + 4 + 2 * (head[2] + 1 & ~1), 12))
                if not up: return e[0]
                e = by_start.get(up[0], up)
            return e[0]
        for e in entries: ranges.setdefault(owner(e), []).append((BASE + e[0], BASE + e[1]))
        found = {}
        for start, parts in ranges.items():
            joined = []
            for lo, hi in sorted(parts):
                if joined and joined[-1][1] == lo: joined[-1][1] = hi
                else: joined.append([lo, hi])
            va = BASE + start
            first = next((r for r in joined if r[0] <= va < r[1]), None)
            if first is None or first[0] != va: continue
            found[va] = [tuple(first)] + [tuple(r) for r in joined if r is not first]
        return found
