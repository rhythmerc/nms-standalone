"""The lifter that began as the A:I port's (lifter/base.py), with what a Windows x64 program built by MSVC needs in place of
GCC's: functions in several pieces, leaves without unwind entries, switch tables of distances from the image, and the Win64 convention."""
import bisect, functools, os, re, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'lifter'))
from capstone.x86 import X86_OP_IMM, X86_OP_MEM, X86_OP_REG, X86_REG_GS, X86_REG_RIP
import base  # (lifter/base.py)
from image import BASE

Unsupported, RUNTIME = base.Unsupported, base.RUNTIME
PASSING = base.PASSING
PRELUDE = base.PRELUDE + 'uint64_t guest_gs(const CPU *c);\n'

# Win64: rcx rdx r8 r9 in (rax: __chkstk's size; r10, r11: thunks), rax out. rsi and rdi are kept by the function called.
base.ARGUMENTS = 'rcx rdx r8 r9 rax r10 r11 rsp'.split()
base.RESULTS = ['rax']
base.UNORDERED, base.SEEN = [], []
base.PASSED, base.PASSED_VECTORS, base.BESIDE = 'rcx rdx r8 r9'.split(), 4, ('rax', 'r10', 'r11')
base.PLAIN_HELPERS = re.compile(base.PLAIN_HELPERS.pattern.replace('guest_(', 'guest_(gs|'))
KEEPS_RAX = 'keeps rax'
ENDS = ('ret', 'jmp', 'int3', 'ud2', 'hlt')


class NmsLifter(base.GameLifter):
    def __init__(self, image):
        self.ranges = image.unwind()
        image.functions = lambda: [(va, r[0][1] - r[0][0]) for va, r in self.ranges.items()]
        super().__init__(image)
        self.decoded = {}
        self.owned = {}   # pieces that are not a function's start -> whose they are
        for va, parts in self.ranges.items():
            for lo, _ in parts[1:]: self.owned[lo] = va

    def addr_expr(self, insn, op):
        at = super().addr_expr(insn, op)  # (Windows keeps a thread's own block behind gs; the runtime gives its address)
        return '(guest_gs(c) + (uint64_t)(%s))' % at if op.mem.segment == X86_REG_GS else at

    @functools.cached_property
    def stack_check(self):
        """__chkstk: called with a size in rax, and keeps every register, its caller's arguments too."""
        for lo, _, size, _, flags in self.image.segments:
            at = self.image.read(lo, size).find(bytes.fromhex('4883ec104c89142444895c24084d33db'.replace('44895c', '4c895c'))) if flags & 1 else -1
            if at >= 0: return lo + at
        return None

    # Microsoft's compiler knows what each function of the program changes, and lets a caller count on the rest: thousands do. So, unlike with the System V
    # convention: what a function was passed may be read after a call to one that is known, and only rax and xmm0 come back, from those that touch them.
    def after(self, to, state): return state - {'rax'} if to is not None else frozenset()

    def summary(self, va, body, imports={}, whole=False):
        reads, calls, _ = super().summary(va, body, imports, whole)
        others = any(not base.PLAIN_HELPERS.match(h) for h in re.findall(r'(\w+)\(c[,)]', body) if h != 'dispatch')
        return reads, calls, (others or 'xmm[0]' in body, others or 'c->rax' in body)

    @staticmethod
    def signatures(summaries, struct=()):
        """{function: (what it is passed, whether xmm0 comes back)}; KEEPS_RAX is among what it is passed if it and all it calls leave rax alone."""
        passed, touched, callers = {}, {}, {}
        for va, (reads, calls, (vector, number)) in summaries.items():
            passed[va], touched[va] = set(reads) | set(calls.get(None, ())), {k for k, on in (('xmm0', vector or None in calls), ('rax', number or None in calls)) if on}
            for to in calls:
                if to is not None: callers.setdefault(to, []).append(va)
        todo = list(summaries)
        while todo:
            to = todo.pop()
            for va in callers.get(to, ()):
                more = passed[to] & summaries[va][1][to]
                if more <= passed[va] and touched[to] <= touched[va]: continue
                passed[va] |= more
                touched[va] |= touched[to]
                todo.append(va)
        return {va: (frozenset(p) | (frozenset() if 'rax' in touched[va] else {KEEPS_RAX}), 'xmm0' in touched[va]) for va, p in passed.items()}

    def registers(self, va, body, signatures, imports={}, whole=False):
        text, called = super().registers(va, body, signatures, imports, whole)
        text = text.replace(' own.rdx = _b.rdx;', '').replace(' own.xmm[1] = as_xmm(_b.x1);', '')
        for to in called:
            if KEEPS_RAX in signatures[to][0]: text = re.sub(r'(_b = N_%X\([^;]*;) own\.rax = _b\.rax;' % to, r'\1', text)
        return text, called

    def leaf(self, va):
        """A function with no unwind entry (it calls nothing and keeps no register): found by following its jumps."""
        if va in self.sizes: return True
        if va in self.owned or not self.image.is_code(va): return False
        at, kinds, todo, spans, ends = {}, {}, [va], [], ''
        while todo:
            to, run = todo.pop(), []
            while to not in at:
                if not self.image.is_code(to) or (to in self.owned or to in self.sizes) and to != va: break  # (it goes on into another)
                i = next(self.md.disasm(self.image.read(to, 16), to, 1), None)
                if i is None or i.mnemonic == 'int3' and to == va or len(at) > 20000: return False
                at[to], kinds[to] = i.size, i.mnemonic.split()[-1]
                run.append(i)
                to += i.size
                if i.mnemonic[0] == 'j' and i.operands[0].type == X86_OP_IMM:
                    t = i.operands[0].imm
                    if va <= t < va + 65536 and (i.mnemonic != 'jmp' or t < to + 2048): todo.append(t)
                elif i.mnemonic == 'jmp': todo += self.table(run, len(run) - 1, range(va, va + 65536))
                if i.mnemonic in ENDS or i.mnemonic == 'repz ret': break
        for a in sorted(at):  # (padding and tables between its parts are left out)
            if spans and spans[-1][1] == a: spans[-1][1] = a + at[a]
            elif spans and spans[-1][1] > a: return False
            else:
                if spans and ends not in ENDS: return False  # (only what is last may run on into another)
                spans.append([a, a + at[a]])
            ends = kinds[a]
        self.sizes[va], self.ranges[va] = spans[-1][1] - va, [tuple(s) for s in spans]
        return True

    def instructions(self, va):
        if va not in self.decoded:
            if len(self.decoded) >= 64: self.decoded.clear()  # (all of them kept took 5 GB)
            got = []
            for lo, hi in self.ranges[va]:
                part = list(self.md.disasm(self.image.read(lo, hi - lo), lo))
                if not part or part[-1].address + part[-1].size != hi or self.has_table(part, lo, hi): part = self.followed(lo, hi)
                got += part
            self.decoded[va] = got
        return self.decoded[va]

    def has_bytes(self, va):
        """Whether 0F 38 or 0F 3A, or SSE3's opcodes, are anywhere in it: quick to look for."""
        return any(re.search(rb'\x0f[\x38\x3a]|[\xf2\x66]\x44?\x45?\x41?\x0f[\x12\x7c\xd0]|\xf3\x44?\x45?\x41?\x0f[\x12\x16]', self.image.read(lo, hi - lo)) for lo, hi in self.ranges[va])

    @staticmethod
    def has_table(insns, lo, hi):
        """Whether a switch's table is in there: read as code, it may take what follows it along."""
        return any(o.type == X86_OP_MEM and o.mem.index and o.mem.base and lo <= BASE + o.mem.disp < hi for i in insns for o in i.operands)

    def followed(self, lo, hi):
        """The instructions that are reached in [lo, hi), where tables lie among them."""
        code, at, todo = self.image.read(lo, hi - lo), {}, [lo]
        while todo:
            va, run = todo.pop(), []
            while lo <= va < hi and va not in at:
                i = next(self.md.disasm(code[va - lo:va - lo + 16], va, 1), None)
                if i is None: raise Unsupported('data among its code')
                at[va] = i
                run.append(i)
                va += i.size
                if i.mnemonic[0] == 'j':
                    if i.operands[0].type == X86_OP_IMM: todo.append(i.operands[0].imm)
                    else: todo += self.table(run, len(run) - 1, range(lo, hi))
                if i.mnemonic in ENDS: break
        got = [at[va] for va in sorted(at)]
        for a, b in zip(got, got[1:]):
            if a.address + a.size > b.address: raise Unsupported('jumps into the middle of an instruction')
        return got

    def callees(self, va):
        if va in self.known: return self.known[va]
        self.known[va] = None
        try: insns = self.instructions(va)
        except Unsupported: return None
        found, starts = set(), {i.address for i in insns}
        for n, i in enumerate(insns):
            if i.mnemonic.startswith(base.OUTSIDE) and i.mnemonic != 'int3' or 'fs:' in i.op_str or 'gs:' in i.op_str: return None
            if i.mnemonic == 'call' or i.mnemonic[0] == 'j':
                o = i.operands[0]
                if o.type == X86_OP_IMM:
                    if i.mnemonic == 'call' or o.imm not in starts:
                        if not self.leaf(o.imm): return None
                        found.add(o.imm)
                elif i.mnemonic == 'call' or not self.table(insns, n): return None
        self.known[va] = found
        return found

    def table(self, insns, n, among=None):
        """MSVC's: mov r, [image + i*4 + table]; add r, image; jmp r, the entries distances from the image's start."""
        o = insns[n].operands[0]
        if o.type != X86_OP_REG: return []
        for p in reversed(insns[max(0, n - 16):n]):
            if p.mnemonic in ('mov', 'movsxd') and p.operands[1].type == X86_OP_MEM and p.operands[1].mem.scale == 4 and p.operands[1].mem.index:
                starts, targets, table = among or {i.address for i in insns}, [], BASE + p.operands[1].mem.disp
                while len(targets) < 4096:
                    try: to = BASE + int.from_bytes(self.image.read(table + 4 * len(targets), 4), 'little')
                    except KeyError: break
                    if to not in starts: break
                    targets.append(to)
                return targets
        return []

    def translate(self, insn, labels):
        m, ops = insn.mnemonic, insn.operands
        if m == 'int3': return ['abort();']
        if m == 'call' and ops[0].type == X86_OP_IMM and ops[0].imm == self.stack_check: return ['/* __chkstk: all of our stacks are there from the start */']
        if m in ('haddps', 'pabsd', 'dpps') and self._is_xmm(ops[0]):
            k = self._xi(ops[0])
            two = 'XMM _d = c->xmm[%d], _s = %s; ' % (k, self._xm(insn, ops[1]))
            if m == 'haddps': does = ' '.join('c->xmm[%d].f32[%d] = %s.f32[%d] + %s.f32[%d];' % (k, i, v, a, v, a + 1) for i, (v, a) in enumerate((('_d', 0), ('_d', 2), ('_s', 0), ('_s', 2))))
            elif m == 'pabsd': does = ' '.join('c->xmm[%d].u32[%d] = _s.i32[%d] < 0 ? 0u - _s.u32[%d] : _s.u32[%d];' % (k, i, i, i, i) for i in range(4))
            else: # (the processor adds the products in pairs)
                p = ['_d.f32[%d] * _s.f32[%d]' % (i, i) if ops[2].imm >> 4 + i & 1 else '0.0f' for i in range(4)]
                does = 'const float _r = (%s + %s) + (%s + %s); ' % tuple(p) + ' '.join('c->xmm[%d].f32[%d] = %s;' % (k, i, '_r' if ops[2].imm >> i & 1 else '0.0f') for i in range(4))
            return ['{ %s%s }' % (two, does)]
        more = self.sse4(insn)
        if more: return more
        # (the A:I lifter names helpers for lock inc and lock dec that pcrecomp does not have)
        return [l.replace('op_inc(c,', 'flags_incs(c,').replace('op_dec(c,', 'flags_decs(c,') for l in super().translate(insn, labels)]

    def sse4(self, insn):
        """SSE3 to SSE4.1, as far as the game has it and A:I's lifter does not."""
        m, ops = insn.mnemonic, insn.operands
        if m == 'popcnt':
            return ['{ const uint64_t _v = (uint%d_t)(%s); %s c->zf = !_v; c->cf = c->of = c->sf = c->pf = c->af = 0; }' % (ops[1].size * 8, self.src(insn, ops[1]), self.dst_write(insn, ops[0], '__builtin_popcountll(_v)'))]
        if m in ('pextrb', 'pextrd', 'pextrq') and self._is_xmm(ops[1]):
            bits = {'b': 8, 'd': 32, 'q': 64}[m[-1]]
            value = 'c->xmm[%d].u%d[%d]' % (self._xi(ops[1]), bits, ops[2].imm & 128 // bits - 1)
            if ops[0].type == X86_OP_MEM: return ['wr%d(%s, %s);' % (bits, self.addr_expr(insn, ops[0]), value)]
            return [self.dst_write(insn, ops[0], '(uint64_t)' + value)]
        if m in ('pinsrb', 'pinsrd', 'pinsrq') and self._is_xmm(ops[0]):
            bits = {'b': 8, 'd': 32, 'q': 64}[m[-1]]
            value = 'rd%d(%s)' % (bits, self.addr_expr(insn, ops[1])) if ops[1].type == X86_OP_MEM else self.src(insn, ops[1])
            return ['c->xmm[%d].u%d[%d] = (uint%d_t)(%s);' % (self._xi(ops[0]), bits, ops[2].imm & 128 // bits - 1, bits, value)]
        if m == 'lock xadd' and ops[0].size in (1, 2): # (4 and 8 are pcrecomp's)
            size, bits = ops[0].size, ops[0].size * 8
            return ['{ uint%d_t _v = (uint%d_t)(%s), _t = __atomic_fetch_add((uint%d_t*)(uintptr_t)(%s), _v, __ATOMIC_SEQ_CST); %s flags_add(c, _t, _v, %d); }'
                    % (bits, bits, self.src(insn, ops[1]), bits, self.addr_expr(insn, ops[0]), self.dst_write(insn, ops[1], '_t'), size)]
        if not ops or not self._is_xmm(ops[0]): return None
        k = self._xi(ops[0])
        def lanes(field, values): return ' '.join('c->xmm[%d].%s[%d] = %s;' % (k, field, i, v) for i, v in enumerate(values))
        widen = re.fullmatch(r'pmov([sz])x(b|w|d)(w|d|q)', m)
        if widen or m == 'movddup':
            of, to = ({'b': 8, 'w': 16, 'd': 32, 'q': 64}[x] for x in widen.groups()[1:]) if widen else (64, 64)
            sign, count = 'i' if widen and widen[1] == 's' else 'u', 128 // to
            if ops[1].type == X86_OP_MEM: # (it reads no more than it needs)
                size = of * count // 8 if widen else 8
                take = 'XMM _s; _s.u64[0] = rd%d(%s); ' % (size * 8, self.addr_expr(insn, ops[1]))
            else: take = 'const XMM _s = c->xmm[%d]; ' % self._xi(ops[1])
            if not widen: return ['{ %s%s }' % (take, lanes('u64', ['_s.u64[0]'] * 2))]
            # (by type and not by the union's fields, which are not there for every width)
            return ['{ %s%sint%d_t _f[%d]; memcpy(_f, &_s, sizeof _f); %s }' % (take, '' if sign == 'i' else 'u', of, count, lanes('u%d' % to, ['(uint%d_t)(int%d_t)_f[%d]' % (to, to, i) if sign == 'i' else '_f[%d]' % i for i in range(count)]))]
        if m not in ('blendps', 'blendpd', 'pblendw', 'blendvps', 'blendvpd', 'pblendvb', 'pmulld', 'pmuldq', 'dppd', 'ptest', 'haddpd', 'addsubps', 'addsubpd', 'movshdup', 'movsldup',
                     'pminsd', 'pmaxsd', 'pminud', 'pmaxud', 'pminuw', 'pmaxsb', 'pminsb', 'pmaxuw', 'packusdw', 'pcmpeqq', 'pcmpgtq', 'insertps', 'pabsw', 'pabsb', 'phaddd'): return None
        if m == 'insertps':
            by = ops[2].imm
            value = 'rd32(%s)' % self.addr_expr(insn, ops[1]) if ops[1].type == X86_OP_MEM else 'c->xmm[%d].u32[%d]' % (self._xi(ops[1]), by >> 6 & 3)
            return ['c->xmm[%d].u32[%d] = %s; %s' % (k, by >> 4 & 3, value, ' '.join('c->xmm[%d].u32[%d] = 0;' % (k, i) for i in range(4) if by >> i & 1))]
        by = ops[2].imm if len(ops) > 2 and ops[2].type == X86_OP_IMM else 0
        two = 'const XMM _d = c->xmm[%d], _s = %s; ' % (k, self._xm(insn, ops[1]))
        less = lambda f, n, sign: lanes(f, ['_d.%s[%d] %s _s.%s[%d] ? _d.%s[%d] : _s.%s[%d]' % (f, i, sign, f, i, f, i, f, i) for i in range(n)])
        if m == 'blendps': does = lanes('u32', ['_s.u32[%d]' % i if by >> i & 1 else '_d.u32[%d]' % i for i in range(4)])
        elif m == 'blendpd': does = lanes('u64', ['_s.u64[%d]' % i if by >> i & 1 else '_d.u64[%d]' % i for i in range(2)])
        elif m == 'pblendw': does = lanes('u16', ['_s.u16[%d]' % i if by >> i & 1 else '_d.u16[%d]' % i for i in range(8)])
        elif m in ('blendvps', 'blendvpd', 'pblendvb'):
            f, n, top = {'blendvps': ('u32', 4, 31), 'blendvpd': ('u64', 2, 63), 'pblendvb': ('u8', 16, 7)}[m]
            does = 'const XMM _m = c->xmm[0]; ' + lanes(f, ['_m.%s[%d] >> %d ? _s.%s[%d] : _d.%s[%d]' % (f, i, top, f, i, f, i) for i in range(n)])
        elif m == 'phaddd': does = lanes('u32', ['_%s.u32[%d] + _%s.u32[%d]' % (f, i, f, i + 1) for f in 'ds' for i in (0, 2)])
        elif m == 'pmulld': does = lanes('u32', ['_d.u32[%d] * _s.u32[%d]' % (i, i) for i in range(4)])
        elif m == 'pmuldq': does = lanes('i64', ['(int64_t)_d.i32[%d] * _s.i32[%d]' % (i, i) for i in (0, 2)])
        elif m == 'dppd': does = 'const double _r = %s + %s; %s' % (*('_d.f64[%d] * _s.f64[%d]' % (i, i) if by >> 4 + i & 1 else '0.0' for i in range(2)), lanes('f64', ['_r' if by >> i & 1 else '0.0' for i in range(2)]))
        elif m == 'ptest': does = 'c->zf = !((_d.u64[0] & _s.u64[0]) | (_d.u64[1] & _s.u64[1])); c->cf = !((~_d.u64[0] & _s.u64[0]) | (~_d.u64[1] & _s.u64[1])); c->of = c->sf = c->pf = c->af = 0;'
        elif m == 'haddpd': does = lanes('f64', ['_d.f64[0] + _d.f64[1]', '_s.f64[0] + _s.f64[1]'])
        elif m in ('addsubps', 'addsubpd'):
            f, n = ('f32', 4) if m[-2] == 'p' and m[-1] == 's' else ('f64', 2)
            does = lanes(f, ['_d.%s[%d] %s _s.%s[%d]' % (f, i, '+' if i & 1 else '-', f, i) for i in range(n)])
        elif m in ('movshdup', 'movsldup'): does = lanes('u32', ['_s.u32[%d]' % i for i in ((1, 1, 3, 3) if m == 'movshdup' else (0, 0, 2, 2))])
        elif m == 'pcmpeqq': does = lanes('u64', ['_d.u64[%d] == _s.u64[%d] ? ~0ull : 0' % (i, i) for i in range(2)])
        elif m == 'pcmpgtq': does = lanes('u64', ['_d.i64[%d] > _s.i64[%d] ? ~0ull : 0' % (i, i) for i in range(2)])
        elif m == 'packusdw': does = lanes('u16', ['(uint16_t)(%s < 0 ? 0 : %s > 65535 ? 65535 : %s)' % ((v,) * 3) for v in ['_d.i32[%d]' % i for i in range(4)] + ['_s.i32[%d]' % i for i in range(4)]])
        elif m in ('pabsw', 'pabsb'):
            f, n = ('16', 8) if m[-1] == 'w' else ('8', 16)
            does = lanes('u' + f, ['(uint%s_t)(_s.i%s[%d] < 0 ? -_s.i%s[%d] : _s.i%s[%d])' % (f, f, i, f, i, f, i) for i in range(n)])
        else: does = less(('i' if m[-2] == 's' else 'u') + {'d': '32', 'w': '16', 'b': '8'}[m[-1]], {'d': 4, 'w': 8, 'b': 16}[m[-1]], '<' if m[2:4] == 'in' else '>')
        return ['{ %s%s }' % (two, does)]

    def add_unlisted(self):
        """Functions without an unwind entry: what is called or jumped to by address, or pointed to, outside of all that have one."""
        covered = sorted(r for parts in self.ranges.values() for r in parts)
        starts, ends = [r[0] for r in covered], [r[1] for r in covered]
        def outside(va):
            k = bisect.bisect_right(starts, va) - 1
            return self.image.is_code(va) and (k < 0 or va >= ends[k])
        found = set()
        # Pointers: the image's relocations are every absolute address in it.
        at, size = self.image.directories[5]
        table, k = self.image.read(BASE + at, size), 0
        while k + 8 <= size:
            page, length = struct.unpack_from('<II', table, k)
            if length < 8: break
            for entry, in struct.iter_unpack('<H', table[k + 8:k + length]):
                if entry >> 12 == 10:
                    try: to, = struct.unpack('<Q', self.image.read(BASE + page + (entry & 4095), 8))
                    except KeyError: continue  # (the debug sections', which are not loaded)
                    if outside(to): found.add(to)
            k += length
        # Calls, jumps and lea: every four bytes that would be the distance to such a place, then the function around it read to be sure.
        around = set()
        for lo, _, size, _, flags in self.image.segments:
            if not flags & 1: continue
            code = self.image.read(lo, size)
            for pattern in (rb'[\xe8\xe9]', rb'\x0f[\x80-\x8f]', rb'\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]'):  # (apart: one's bytes may be in another)
                for m in re.finditer(pattern, code[:-6]):
                    to = lo + m.end() + struct.unpack_from('<i', code, m.end())[0] + 4
                    if not lo <= to < lo + size or not outside(to): continue
                    k = bisect.bisect_right(starts, lo + m.start()) - 1
                    if k >= 0 and lo + m.start() < ends[k]: around.add(covered[k])
        def named(insns):
            for i in insns:
                if i.mnemonic == 'call' or i.mnemonic[0] == 'j': o = i.operands[0]
                elif i.mnemonic == 'lea' and i.operands[1].mem.base == X86_REG_RIP:
                    yield i.address + i.size + i.operands[1].mem.disp
                    continue
                else: continue
                if o.type == X86_OP_IMM: yield o.imm
        for lo, hi in around: found.update(to for to in named(self.md.disasm(self.image.read(lo, hi - lo), lo)) if outside(to))
        todo, known, not_code = sorted(found), set(), []
        while todo:
            va = todo.pop()
            if va in known: continue
            known.add(va)
            if self.leaf(va): todo += [to for to in named(self.instructions(va)) if outside(to) and not va <= to < va + self.sizes[va]]
            else: not_code.append(va)
        return len(known) - len(not_code), not_code
