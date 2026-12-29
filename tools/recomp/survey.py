"""How much of NMS.exe the lifter covers: every n-th function lifted, what it cannot translate counted.
  python survey.py <Binaries/NMS.exe> [--every 40] [--offset 0]"""
import argparse, collections, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from image import Image
from lift import NmsLifter, Unsupported
ap = argparse.ArgumentParser(); ap.add_argument('binary'); ap.add_argument('--every', type=int, default=40); ap.add_argument('--offset', type=int, default=0)
a = ap.parse_args()
l = NmsLifter(Image(a.binary)); l.whole = True
n = collections.Counter(); missing = collections.Counter(); avx = 0
for va in sorted(l.ranges)[a.offset::a.every]:
    n['functions'] += 1; n['in several pieces'] += len(l.ranges[va]) > 1
    try: insns = l.instructions(va)
    except Unsupported: n['with data among their code'] += 1; continue
    n['instructions'] += len(insns)
    for k, i in enumerate(insns):
        if i.mnemonic == 'jmp' and i.operands[0].type == 1:
            n['jumps by register'] += 1; n['of them switches resolved'] += bool(l.table(insns, k))
        n['gs (threads)'] += 'gs:' in i.op_str
    try: l.body(va)
    except Exception as e: n['failed: ' + type(e).__name__] += 1; continue
    n['lifted whole'] += not l.traps
    for t in l.traps:
        m = t.split()[0]; missing['AVX/BMI' if m[0] == 'v' or m.endswith('x') and m[:2] in ('sh', 'sa', 'ro', 'mu') else m] += 1
for k, v in n.items(): print('%-28s %d' % (k, v))
print('not translated:', missing.most_common(20))
