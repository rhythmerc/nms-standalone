"""Single instructions, lifted, against the processor itself: for those no testable function of the game's has.
  python insn_test.py <Binaries/NMS.exe> <out folder>"""
import os, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from image import Image
from lift import NmsLifter, RUNTIME
CASES = {'phaddd xmm0, xmm1': '660f3802c1', 'pcmpgtq xmm0, xmm1': '660f3837c1', 'popcnt rax, rcx': 'f3480fb8c1', 'popcnt eax, ecx': 'f30fb8c1',
         'lock xadd word ptr [rbx], ax': 'f0660fc103', 'lock xadd byte ptr [rbx], al': 'f00fc003'}
lifter = NmsLifter(Image(sys.argv[1])); lifter.whole = True
code = '#include "nms.h"\n#include <stdio.h>\n#include <string.h>\nstatic uint64_t seed = 7, mem;\nstatic uint64_t next(void) { seed ^= seed << 13, seed ^= seed >> 7, seed ^= seed << 17; return seed; }\n'
code += 'uint64_t guest_gs(const CPU* c) { (void)c; return 0; }\nint main(void) {\n  static CPU state; CPU* c = &state; int bad = 0;\n'
for name, hexes in CASES.items():
    insn = next(lifter.md.disasm(bytes.fromhex(hexes), 0x140001000))
    lines = '\n'.join(lifter.translate(insn, set()))
    flags = 'pcmp' not in name and 'phadd' not in name
    code += '''  { int wrong = 0;
    for (int n = 0; n < 200000; n++) {
      XMM a, b; const uint64_t x = n %% 9 ? next() : 0, y = n %% 7 ? next() : 0, m = next();
      a.u64[0] = next(), a.u64[1] = next(), b.u64[0] = n & 1 ? a.u64[0] : next(), b.u64[1] = n & 2 ? a.u64[1] + (uint64_t)(n %% 5) - 2 : next();
      uint64_t rax = x, f, real = m; XMM r = a;
      __asm__ volatile("movups %%2, %%%%xmm0; movups %%5, %%%%xmm1; .byte %s; movups %%%%xmm0, %%2; pushfq; popq %%1" : "+a"(rax), "=&r"(f), "+m"(r), "+m"(real) : "c"(y), "m"(b), "b"(&real) : "xmm0", "xmm1", "cc");
      mem = m; c->rax = x, c->rcx = y, c->rbx = (uint64_t)(uintptr_t)&mem, c->xmm[0] = a, c->xmm[1] = b;
      %s
      if (c->rax != rax || mem != real || memcmp(&c->xmm[0], &r, 16)) wrong++;
      else if (%d && ((f & 1) != c->cf || (f >> 6 & 1) != c->zf || (f >> 7 & 1) != c->sf || (f >> 11 & 1) != c->of)) wrong++;
    }
    printf("%%-32s 200000 runs, %%d differ\\n", "%s", wrong); bad |= wrong; }
''' % (', '.join('0x' + hexes[i:i + 2] for i in range(0, len(hexes), 2)), lines, flags, name)
code += '  return bad != 0;\n}\n'
os.makedirs(sys.argv[2], exist_ok=True)
source, to = os.path.join(sys.argv[2], 'insn_test.c'), os.path.join(sys.argv[2], 'insn_test')
with open(source, 'w') as f: f.write(code)
subprocess.run(['clang', '-O1', '-fwrapv', '-fno-strict-aliasing', '-w', '-I', RUNTIME, source, '-o', to, '-lm'], check=True)
sys.exit(subprocess.run([to]).returncode)
