"""Lifts all of the player's NMS.exe into C and compiles it (after open-isolation's lift_all.py).

  python lift_all.py <Binaries/NMS.exe> <out folder> [--jobs 9] [--cc clang] [--only-files n] [--no-compile]

Everything written is derived from the game: it goes to an ignored folder and stays there.
"""
import argparse, collections, concurrent.futures, multiprocessing, os, pickle, re, shutil, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from image import BASE, Image
from lift import NmsLifter, PASSING, RUNTIME, Unsupported
HERE = os.path.dirname(os.path.abspath(__file__))
EACH = 32768  # bytes of the original's code a file
FLAGS = '-O2 -fPIC -fvisibility=hidden -fwrapv -fno-strict-aliasing -ffp-contract=off -fno-stack-protector -w'.split()
FIRST = {0x142C9C2E0: 'pools_ready', 0x142E1B9C0: 'card_blocks', 0x142E28470: 'card_pool', 0x142F0BF50: 'short_wait'}  # functions that call one of the runtime's before they do anything (runtime/pools.c)
WAITS = {  # jumps back in loops that wait for other threads and do not even pause: they may sleep when it takes long (guest_pause_lock)
    0x142C81710: 'if (c->zf) goto L_142C81800;',    # until the jobs of a kind are all done
    0x142D66160: 'if (!c->zf) goto L_142D661B0;',   # to write, until the last reader has left
    0x14033C660: ') goto L_14033C7B0;'}             # the thread that draws, until it is given a frame
CLAMP = 'static inline int16_t clamp16(int v) { return (int16_t)(v < -32768 ? -32768 : v > 32767 ? 32767 : v); }\n'

def begin(args, by_file, sizes, ranges):
    global a, groups, lifter, known
    a, groups, known = args, by_file, None
    lifter = NmsLifter(Image(a.binary))
    lifter.whole, lifter.sizes, lifter.ranges = True, sizes, ranges

def with_first(va, text):
    if va not in FIRST: return text
    at = text.index('\n', text.index('own.mxcsr = cpu->mxcsr;')) + 1
    return 'void %s(CPU *c);\n' % FIRST[va] + text[:at] + '    %s(c);\n' % FIRST[va] + text[at:]

LOCK = re.compile(r'(L_(\w+):;\n[^\n]*R32\(c->rax\) \^ R32\(c->rax\)[^\n]*\n    \{ uint32_t _old = atomic_cmpxchg32\([^\n]*\n[^\n]*\n[^\n]*\n    if \(c->zf\) goto \w+;\n)    guest_pause\(\);\n(    goto L_\2;)')
def with_locks(text):
    """A loop that does nothing but try for a lock until it has it may sleep when that takes long (runtime/machine.c); one that counts its turns may not."""
    return LOCK.sub(r'\1    guest_pause_lock();\n\3', text) if 'guest_pause();' in text else text

def with_waits(va, text):
    if va not in WAITS: return text
    how, to = WAITS[va].rsplit(' goto ', 1)
    if WAITS[va] not in text: raise ValueError('%X: its loop is not as it was' % va)
    return text.replace(WAITS[va], '%s { guest_pause_lock(); goto %s }' % (how, to))

def bodies_at(k): return os.path.join(a.out, 'bodies', '%04d' % k)

def lift(k):
    """First, each function's statements, left in a file; what those that call it have to know of it is handed back."""
    bodies, traps, summaries, failed = [], collections.Counter(), {}, {}
    for va in groups[k]:
        try:
            body = lifter.body(va)
            traps.update(t.split()[0] for t in lifter.traps)
        except Unsupported as e:  # (as a whole: it stops there if it is reached)
            failed[va] = str(e)
            body = '    guest_trap(c, 0x%Xull, "not lifted");\n    c->rsp += 8; return;' % va
        bodies.append((va, body))
        summaries[va] = lifter.summary(va, body, {}, True)
    with open(bodies_at(k), 'wb') as f: pickle.dump(bodies, f)
    return traps, summaries, failed

def write(k):
    """Then the C, once it is known what every function is passed."""
    global known
    if known is None:
        with open(os.path.join(a.out, 'bodies', 'signatures'), 'rb') as f: known = pickle.load(f)
    with open(bodies_at(k), 'rb') as f: bodies = pickle.load(f)
    out, needed = [], set()
    for va, body in bodies:
        text, called = lifter.registers(va, body, known, {}, True)
        needed |= called
        out.append(with_waits(va, with_first(va, with_locks(text))))
    text = '#include "nms.h"\n' + CLAMP + PASSING + ''.join('%s;\n' % lifter.head(v, known[v]) for v in sorted(needed)) + '\n'.join(out)
    path = os.path.join(a.out, 'src', 'part%04d.c' % k)
    if not os.path.exists(path) or open(path).read() != text:
        with open(path, 'w') as f: f.write(text)

def compile_one(k):
    source, to = os.path.join(a.out, 'src', 'part%04d.c' % k), os.path.join(a.out, 'obj', 'part%04d.o' % k)
    if os.path.exists(to) and os.path.getmtime(to) > os.path.getmtime(source): return 0
    for last in ([], ['-O1']):  # (clang 23 dies on one of the files at -O2, in its register coalescer)
        done = subprocess.run([a.cc, *FLAGS, *last, *MORE, '-I', RUNTIME, '-c', source, '-o', to + '.part'], capture_output=True, text=True)
        if not done.returncode: break
        if 'Stack dump' not in done.stderr: break
        print('part%04d: the compiler died%s' % (k, '' if last else ', again at -O1'), flush=True)
    if done.returncode: print('part%04d: %s' % (k, done.stderr[:600]), flush=True); return 1
    os.replace(to + '.part', to)  # (so that one cut short is not taken for done)
    return 0

if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('binary'); ap.add_argument('out')
    ap.add_argument('--jobs', type=int, default=9); ap.add_argument('--cc', default='clang')
    ap.add_argument('--only-files', type=int, help='compile so many files, spread over the program'); ap.add_argument('--no-compile', action='store_true')
    a = ap.parse_args()
    MORE = ['-march=armv8.4-a'] if 'aarch64' in os.path.basename(a.cc) else []
    began = time.time()
    for d in ('src', 'obj', 'bodies'): os.makedirs(os.path.join(a.out, d), exist_ok=True)
    lifter = NmsLifter(Image(a.binary))
    listed = len(lifter.sizes)
    extra, not_code = lifter.add_unlisted()
    order = sorted(lifter.sizes)
    groups = [[] for _ in range((order[-1] - BASE) // EACH + 1)]
    for va in order: groups[(va - BASE) // EACH].append(va)
    files = [k for k, g in enumerate(groups) if g]
    largest = sorted(files, key=lambda k: -max(lifter.sizes[v] for v in groups[k]))
    print('%d functions (%d not in the unwind tables), %d files; %d places named that are not functions; %.0f s' % (len(order), extra, len(files), len(not_code), time.time() - began), flush=True)
    with multiprocessing.get_context('spawn').Pool(a.jobs, begin, (a, groups, lifter.sizes, lifter.ranges)) as pool:
        traps, summaries, failed = collections.Counter(), {}, {}
        for some, theirs, bad in pool.imap_unordered(lift, largest):
            traps += some; summaries.update(theirs); failed.update(bad)
        straight = {t for _, calls, _ in summaries.values() for t in calls if t is not None}
        signatures = lifter.signatures(summaries)
        with open(os.path.join(a.out, 'bodies', 'signatures'), 'wb') as f: pickle.dump(signatures, f)
        print('lifted, %.0f s; whole functions that are not: %d %s' % (time.time() - began, len(failed), collections.Counter(failed.values()).most_common(4)), flush=True)
        newer = {m: n for m, n in traps.items() if m[0] == 'v' or m in ('shlx', 'shrx', 'sarx', 'rorx', 'mulx', 'andn', 'bzhi', 'pdep', 'pext', 'blsr', 'blsi', 'blsmsk', 'bextr', 'xgetbv')}
        print('not translated (each traps if it is reached): %d of AVX and later, which cpuid is to deny; others: %s' % (sum(newer.values()), {m: n for m, n in traps.most_common() if m not in newer}), flush=True)
        print('called straight: %d, of them unknown: %d' % (len(straight), len(straight - summaries.keys())), flush=True)
        del summaries
        for _ in pool.imap_unordered(write, files): pass
    shutil.rmtree(os.path.join(a.out, 'bodies'))
    with open(os.path.join(a.out, 'src', 'table.c'), 'w') as f:
        f.write('#include <stdint.h>\ntypedef struct CPU CPU;\n' + ''.join('void M_%X();\n' % v for v in order))
        f.write('const uint32_t guest_count = %d;\nconst uint32_t guest_at[] = {%s}; // distances from the image\n' % (len(order), ','.join('%#x' % (v - BASE) for v in order)))
        f.write('void (*const guest_lifted[])() = {%s};\n' % ','.join('M_%X' % v for v in order))
    print('written, %.0f s, %.0f MB of C' % (time.time() - began, sum(os.path.getsize(os.path.join(a.out, 'src', 'part%04d.c' % k)) for k in files) / 1e6), flush=True)
    if a.no_compile: sys.exit()
    some = files[::max(1, len(files) // a.only_files)][:a.only_files] if a.only_files else largest
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool: bad = sum(pool.map(compile_one, some))
    print('compiled %d files, %.0f s; %d failed; %.0f MB' % (len(some), time.time() - began, bad, sum(os.path.getsize(os.path.join(a.out, 'obj', 'part%04d.o' % k)) for k in some if os.path.exists(os.path.join(a.out, 'obj', 'part%04d.o' % k))) / 1e6))
    sys.exit(bad != 0)
