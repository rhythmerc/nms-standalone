"""What the game drew in a frame that runtime/frame.c wrote down (NMS_FRAME), by pass, with the shaders' names.
  python frame.py <frame.txt> <NMSARC.Shaders.pak> [--passes] [--used]"""
import argparse, collections, ctypes, itertools, os, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pak import Pak
ap = argparse.ArgumentParser(); ap.add_argument('frame'); ap.add_argument('shaders'); ap.add_argument('--passes', action='store_true'); ap.add_argument('--blends', action='store_true', help='with --passes: source:destination:operation, Vulkan\'s numbers, in the order drawn'); ap.add_argument('--used', action='store_true', help='all pipelines used until then')
a = ap.parse_args()
FORMATS = {9: 'R8', 16: 'RG8', 37: 'RGBA8', 43: 'RGBA8s', 44: 'BGRA8', 64: 'RGB10A2', 70: 'R16', 76: 'R16F', 77: 'RG16', 83: 'RG16F', 91: 'RGBA16', 97: 'RGBA16F', 98: 'R32U', 100: 'R32F', 103: 'RG32F', 109: 'RGBA32F', 122: 'R11G11B10F', 124: 'D16', 126: 'D32F', 129: 'D24S8', 130: 'D32FS8'}
LOAD, STORE = {0: 'load', 1: 'clear', 2: '-'}, {0: 'store', 1: '-'}

def names(want):
    """The shaders by the hash the runtime made of their words; a small C function, as Python is slow at it."""
    lib = os.path.join(os.path.dirname(os.path.abspath(a.frame)), 'fnv.so')
    if not os.path.exists(lib):
        subprocess.run(['clang', '-O2', '-shared', '-fPIC', '-x', 'c', '-', '-o', lib], check=True, text=True,
                       input='#include <stdint.h>\nuint64_t fnv(const uint32_t* w, uint64_t n) { uint64_t h = 14695981039346656037ull; while (n--) h = (h ^ *w++) * 1099511628211ull; return h; }')
    fnv = ctypes.CDLL(os.path.abspath(lib)).fnv
    fnv.restype, fnv.argtypes = ctypes.c_uint64, [ctypes.c_char_p, ctypes.c_uint64]
    pak, sizes, got = Pak(a.shaders), {s for _, s in want}, {}
    for name, i in sorted(pak.names.items(), key=lambda x: x[1]):
        if name.endswith('.SPV') and pak.files[i][1] in sizes:
            raw = pak.read(i); got.setdefault((fnv(raw, len(raw) // 4), len(raw)), os.path.basename(name)[:-4])
    return got

image, view, renderpass, buffer, shader, pipe, used = {}, {}, {}, {}, {}, {}, []
commands, order, at, inside = {}, [], None, False
for line in open(a.frame):
    w = line.split()
    if not w: continue
    if w[0] == 'frame': inside = True
    elif inside:
        if w[0] == 'commands': at = commands.setdefault(w[1], []); del at[:]; (order.append(w[1]) if len(w) == 2 else None)
        elif w[0] not in ('submit', 'end') and at is not None: at.append(line.rstrip('\n').split(' ', 1) if w[0] == 'label' else w)
    elif w[0] == 'used': used.append((w[1], w[2], *map(int, w[3:])))
    elif w[0] == 'image': image[w[1]] = w[2:]
    elif w[0] == 'view': view[w[1]] = w[2:]
    elif w[0] == 'renderpass': renderpass[w[1]] = w[3:]
    elif w[0] == 'framebuffer': buffer[w[1]] = w[2:]
    elif w[0] == 'shader': shader[w[1]] = (int(w[2], 16), int(w[3]))
    elif w[0] in ('graphics', 'compute'): pipe[w[1]] = dict(p.split('=') for p in w[2:])
    # (a shader module may be gone, and its number used again, by the time of the frame: a pipeline's names are taken as it is made)
    if not inside and w[0] in ('graphics', 'compute'): pipe[w[1]] = {k: shader.get(v, v) if v.startswith('0x') else v for k, v in pipe[w[1]].items()}
known = names({v for p in pipe.values() for v in p.values() if isinstance(v, tuple)})
def label(p, stages=('10', '20', '1')):
    p = pipe.get(p, {})
    for s in stages:
        if s in p: return known.get(p[s], '? %016x' % p[s][0] if isinstance(p[s], tuple) else '?')
    return 'nothing' if p else 'unknown'

passes, now, using = [], None, None
def new(kind, size='', targets=''): return {'kind': kind, 'size': size, 'targets': targets, 'draws': 0, 'tris': 0, 'instances': 0, 'indirect': 0, 'jobs': 0, 'shaders': collections.Counter(), 'binds': 0, 'blends': []}
def run(list_):
    global now, using
    for w in list_:
        k = w[0]
        if k == 'pass':
            views, rp = buffer.get(w[2], [])[2:], renderpass.get(w[1], [])
            shown = []
            for n, r in enumerate(rp):
                f, l, s = (int(x) for x in r.split(':'))
                shown.append('%s %s/%s' % (FORMATS.get(f, f), LOAD.get(l, l), STORE.get(s, s)))
            now = new('pass', '%sx%s' % (w[3], w[4]), ', '.join(shown)); passes.append(now)
        elif k == 'rendering': now = new('pass', '%sx%s' % (w[1], w[2]), 'dynamic'); passes.append(now)
        elif k == 'endpass': now = None
        elif k == 'pipeline': using = w[1]
        elif k == 'execute': run(commands.get(w[1], []))
        elif k in ('draw', 'indirect'):
            if now is None: now = new('pass'); passes.append(now)
            if k == 'draw': now['draws'] += 1; now['instances'] += int(w[2]); now['tris'] += int(w[1]) // 3 * int(w[2])
            else: now['indirect'] += int(w[3])
            now['shaders'][label(using)] += 1; now['blends'].append(pipe.get(using, {}).get('factors', '-'))
        elif k.startswith('dispatch'):
            job = new('compute'); job['jobs'] = 1; job['shaders'][label(using, ('20',))] += 1; passes.append(job)
for c in order: run(commands[c])

found = sum(isinstance(v, tuple) and v in known for p in pipe.values() for v in p.values()); every = sum(isinstance(v, tuple) for p in pipe.values() for v in p.values())
print('shaders with a name: %d of %d; pipelines made: %d; images: %d' % (found, every, len(pipe), len(image)))
print('passes %d, draws %d, indirect %d, compute jobs %d, triangles %.2f million (without the indirect)' % (sum(p['kind'] == 'pass' for p in passes), sum(p['draws'] for p in passes), sum(p['indirect'] for p in passes), sum(p['jobs'] for p in passes), sum(p['tris'] for p in passes) / 1e6))
short = lambda s: re.sub(r'_\d+$', '', s)
if a.passes:
    n = 0
    while n < len(passes):
        p = passes[n]; key = p['kind'], p['size'], p['targets'], tuple(sorted({short(s) for s in p['shaders']})); m = n
        while m < len(passes) and (passes[m]['kind'], passes[m]['size'], passes[m]['targets'], tuple(sorted({short(s) for s in passes[m]['shaders']}))) == key: m += 1
        some = passes[n:m]; c = collections.Counter()
        for q in some:
            for s, k in q['shaders'].items(): c[short(s)] += k
        print('%3d%s %-8s %-10s draws %5d ind %3d tris %8d | %s | %s%s' % (n, 'x%d' % (m - n) if m - n > 1 else '', p['kind'], p['size'], sum(q['draws'] for q in some), sum(q['indirect'] for q in some), sum(q['tris'] for q in some), ', '.join('%s %d' % x for x in c.most_common(5)), p['targets'], '' if not a.blends else ' | ' + ', '.join('%s x%d' % (k, len(list(g))) for q in some for k, g in itertools.groupby(q['blends'])))); n = m
if a.used:
    all_ = collections.defaultdict(lambda: [0, 1 << 30, 0])
    for kind, p, w, h, times, first, last in used:
        what = {'r': 'image to memory', 't': 'memory to image', 'b': 'buffer to buffer', 'i': 'image to image'}.get(kind) or short(label(p, ('20',) if kind == 'c' else ('10', '1')))
        e = all_[{'d': 'draws', 'c': 'computes'}.get(kind, 'copies'), what, '%dx%d' % (w, h) if kind == 'd' else '']; e[0] += times; e[1] = min(e[1], first); e[2] = max(e[2], last)
    for (kind, what, size), (times, first, last) in sorted(all_.items(), key=lambda x: (x[0][0], -x[1][0])): print('%-9s %-42s %-10s %8d  frames %d to %d' % (kind, what, size, times, first, last))
