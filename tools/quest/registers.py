#!/usr/bin/env python3
"""What the card's compiler made of our shaders: tools/quest/registers.py <the log of a run with NMS_REGISTERS=1, or what shader_registers.sh has>, those with the least room first."""
import pathlib, re, sys
here = pathlib.Path(__file__).resolve().parents[2] / 'src/render/shaders/compiled'
names = {}
for f in here.glob('*.h'):
    n = 0xcbf29ce484222325
    for x in re.findall(r'0x([0-9a-f]{2})', f.read_text()): n = (n ^ int(x, 16)) * 0x100000001b3 & 0xffffffffffffffff
    names[f'{n:016x}'] = f.stem
COLUMNS = (('wave', 'size'), ('fits%', 'ALU fiber occupancy percentage'), ('regs', 'Overall register footprint per shader instance'), ('full', 'Full precision register footprint per shader instance'),
           ('half', 'Half precision register footprint per shader instance'), ('all', 'Instruction count all'), ('alu32', 'ALU instruction count 32bit'), ('alu16', 'ALU instruction count 16bit'),
           ('complex', 'Complex instruction count'), ('tex', 'Texture read instruction count'), ('flow', 'Flow control instruction count'), ('waits', 'Long latency sync instruction count'), ('spill', 'Scratch memory usage per shader instance'))
rows = {}
for line in open(sys.argv[1], errors='replace'):
    if not line.startswith('registers: '): continue
    rest = line.strip().split('; ')
    code = pathlib.Path(rest[0].split()[1]).stem
    v = dict(x.rsplit(' ', 1) for x in rest[1:] if ' ' in x)
    if ' size ' in rest[0]: v['size'] = rest[0].rsplit(' ', 1)[1]
    rows.setdefault((names.get(code, code), tuple(int(float(v.get(long, 0))) for _, long in COLUMNS)), 0)
    rows[names.get(code, code), tuple(int(float(v.get(long, 0))) for _, long in COLUMNS)] += 1
print(f'{"":44}' + ''.join(f'{c:>8}' for c, _ in COLUMNS))
for (name, v), n in sorted(rows.items(), key=lambda r: (r[0][1][1], -r[0][1][5])): print(f'{name:44}' + ''.join(f'{x:8}' for x in v) + (f'  x{n}' if n > 1 else ''))
