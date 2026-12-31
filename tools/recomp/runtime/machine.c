#define _GNU_SOURCE
#include "machine.h"
#include "windows.h"
#include <dlfcn.h>
#include <unwind.h>
#include <sched.h>
#include <time.h>
#include <sys/prctl.h>

typedef struct { void** at; int n, most; } Up;
static _Unwind_Reason_Code one_up(struct _Unwind_Context* c, void* with) {
    Up* u = with;
    if (u->n == u->most) return _URC_END_OF_STACK;
    u->at[u->n++] = (void*)_Unwind_GetIP(c);
    return _URC_NO_REASON;
}
int stack_up(void** at, int most) { Up u = {at, 0, most}; _Unwind_Backtrace(one_up, &u); return u.n; }
uint64_t code_start(void) { extern const char __executable_start __attribute__((visibility("hidden"))); return (uint64_t)(uintptr_t)&__executable_start; }

#ifdef __x86_64__
int stack_from(const void* context, void** at, int most) { (void)context; return stack_up(at, most); }
static inline void one_pause(void) { __builtin_ia32_pause(); }
static inline uint64_t ticks(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec; }
static uint64_t ticks_a_second(void) { return 1000000000u; }
uint32_t guest_getcsr(void) { return __builtin_ia32_stmxcsr(); }
void guest_mxcsr(CPU* c) { __builtin_ia32_ldmxcsr(c->mxcsr); }
// What the lifter translates and no more: SSE4.2, no AVX, FMA, F16C or BMI, nor what AMD has beside them.
void guest_cpuid(CPU* c) {
    const uint32_t leaf = (uint32_t)c->rax;
    uint32_t a = 0, b = 0, x = 0, d = 0;
    __cpuid_count(leaf, (uint32_t)c->rcx, a, b, x, d);
    if (leaf == 1) x &= ~(1u << 12 | 1u << 25 | 1u << 26 | 1u << 27 | 1u << 28 | 1u << 29 | 1u << 1); // FMA AES XSAVE OSXSAVE AVX F16C PCLMUL
    if (leaf == 7) b = x = d = 0;
    if (leaf == 0xd) a = b = x = d = 0;
    if (leaf == 0x80000001) x &= ~(1u << 5 | 1u << 11 | 1u << 16 | 1u << 21); // LZCNT XOP FMA4 TBM
    c->rax = a, c->rbx = b, c->rcx = x, c->rdx = d;
}
#else
// By the chain of frames, which code for Android has: _Unwind_Backtrace itself faults after a call to nowhere. Each goes through a pipe: the system reads it, and does not mind what is not there.
#include <ucontext.h>
#include <unistd.h>
int stack_from(const void* context, void** at, int most) {
    const mcontext_t* m = &((const ucontext_t*)context)->uc_mcontext;
    uint64_t frame = m->regs[29], pair[2];
    int n = 0, through[2];
    if (n < most) at[n++] = (void*)(uintptr_t)m->regs[30];
    if (pipe(through)) return n;
    while (n < most && frame && !(frame & 7)) {
        if (write(through[1], (const void*)(uintptr_t)frame, sizeof pair) != sizeof pair || read(through[0], pair, sizeof pair) != sizeof pair || !pair[1]) break;
        at[n++] = (void*)(uintptr_t)pair[1];
        if (pair[0] <= frame) break; // (they only go up)
        frame = pair[0];
    }
    close(through[0]), close(through[1]);
    return n;
}
static inline void one_pause(void) { __asm__ volatile("yield"); }
static inline uint64_t ticks(void) { uint64_t t; __asm__ volatile("mrs %0, cntvct_el0" : "=r"(t)); return t; }
static uint64_t ticks_a_second(void) { uint64_t t; __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(t)); return t; }
static __thread uint32_t csr = 0x1f80;
uint32_t guest_getcsr(void) { return csr; }
void guest_mxcsr(CPU* c) {
    csr = c->mxcsr;
    uint64_t v;
    __asm__("mrs %0, fpcr" : "=r"(v));
    static const uint8_t rounding[4] = {0, 2, 1, 3}; // (up and down the other way round)
    v = (v & ~(7ull << 22)) | (uint64_t)rounding[csr >> 13 & 3] << 22 | (csr & 0x8040 ? 1ull << 24 : 0);
    __asm__ volatile("msr fpcr, %0" :: "r"(v));
}
// An Intel with SSE4.2, popcnt and cmpxchg16b, and nothing above that.
void guest_cpuid(CPU* c) {
    const uint32_t leaf = (uint32_t)c->rax;
    c->rax = c->rbx = c->rcx = c->rdx = 0;
    if (leaf == 0) c->rax = 1, c->rbx = 0x756e6547, c->rdx = 0x49656e69, c->rcx = 0x6c65746e;
    if (leaf == 1) c->rax = 0x206a7, c->rcx = 1 | 1 << 9 | 1 << 13 | 1 << 19 | 1 << 20 | 1 << 23, c->rdx = 1 | 1 << 4 | 1 << 8 | 1 << 15 | 1 << 23 | 1 << 24 | 1 << 25 | 1 << 26;
}

// A stack of its own: what a function has to keep is put away, and the other's taken up. (x18 is the system's.)
__asm__(".pushsection .text\n.balign 16\n.hidden stack_switch\n.globl stack_switch\n.type stack_switch, %function\nstack_switch:\n"
    "stp x19, x20, [x0]\nstp x21, x22, [x0, 16]\nstp x23, x24, [x0, 32]\nstp x25, x26, [x0, 48]\nstp x27, x28, [x0, 64]\nstp x29, x30, [x0, 80]\n"
    "stp d8, d9, [x0, 96]\nstp d10, d11, [x0, 112]\nstp d12, d13, [x0, 128]\nstp d14, d15, [x0, 144]\nmov x9, sp\nstr x9, [x0, 160]\n"
    "ldp x19, x20, [x1]\nldp x21, x22, [x1, 16]\nldp x23, x24, [x1, 32]\nldp x25, x26, [x1, 48]\nldp x27, x28, [x1, 64]\nldp x29, x30, [x1, 80]\n"
    "ldp d8, d9, [x1, 96]\nldp d10, d11, [x1, 112]\nldp d12, d13, [x1, 128]\nldp d14, d15, [x1, 144]\nldr x9, [x1, 160]\nmov sp, x9\nret\n.size stack_switch, . - stack_switch\n"
    ".type stack_first, %function\nstack_first:\n.cfi_startproc\n.cfi_undefined x30\nmov x0, x20\nblr x19\nbrk 1\n.cfi_endproc\n.size stack_first, . - stack_first\n.popsection\n");
extern void stack_first(void) __attribute__((visibility("hidden")));
void stack_make(Stack* s, void* memory, size_t size, void (*first)(uint64_t), uint64_t with) {
    memset(s, 0, sizeof *s);
    s->kept[0] = PTR(first), s->kept[1] = with, s->kept[11] = PTR(stack_first), s->kept[20] = (PTR(memory) + size) & ~15ull;
}
#endif

// ---- NMS_PAUSES=1: how long the game's loops wait for other threads, each loop by itself. Pauses of one loop with less than 2 us between them are one wait.
enum { LOOPS = 128, SPANS = 6 };
static struct { _Atomic uint64_t at, ticks, pauses; _Atomic uint32_t waits[SPANS]; } loops[LOOPS];
static __thread struct { uint64_t at, from, last, pauses; } waiting;
static void waited(void) {
    static const uint32_t spans[SPANS - 1] = {1, 5, 20, 100, 1000}; // us
    if (!waiting.at) return;
    const uint64_t t = waiting.last - waiting.from, us = t * 1000000 / ticks_a_second();
    for (int k = 0; k < LOOPS; k++) {
        uint64_t is = loops[k].at;
        if (!is && __atomic_compare_exchange_n((uint64_t*)&loops[k].at, &is, waiting.at, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) is = waiting.at;
        if (is != waiting.at) continue;
        int span = 0;
        while (span < SPANS - 1 && us >= spans[span]) span++;
        loops[k].ticks += t, loops[k].pauses += waiting.pauses, loops[k].waits[span]++;
        return;
    }
}
static void counted(uint64_t at) {
    static int on = -1;
    if (on < 0) on = getenv("NMS_PAUSES") != NULL;
    if (!on) return;
    const uint64_t now = ticks();
    if (at != waiting.at || (now - waiting.last) * 500000 > ticks_a_second()) waited(), waiting.at = at, waiting.from = now, waiting.pauses = 0;
    waiting.last = now, waiting.pauses++;
}
void guest_pause(void) { counted((uint64_t)(uintptr_t)__builtin_return_address(0)), one_pause(); }

// Havok's queue of tasks has a lock of its own that its threads only ever try for. Whoever has it can lose its core, for a millisecond and more, and then the others burned theirs: 8.5 ms of the
// processors' time a frame on the Quest. So who has tried for some time sleeps between tries. NMS_LOCKS=<us>[,<us>...]: after how long, each for 500 frames in turn; 0: never.
static _Atomic uint32_t patience = 20;
void guest_pause_lock(void) {
    static __thread uint64_t from, last;
    static __thread int ready;
    counted((uint64_t)(uintptr_t)__builtin_return_address(0));
    const uint64_t now = ticks(), second = ticks_a_second();
    if ((now - last) * 500000 > second) from = now;
    const uint32_t us = patience;
    if (us && (now - from) * 1000000 > us * second) {
        if (!ready) prctl(PR_SET_TIMERSLACK, 1000), ready = 1; // (else the system adds up to 50 us)
        nanosleep(&(struct timespec){0, 20000}, NULL);
        waiting.last = ticks();
    } else one_pause();
    last = ticks();
}
// The game's own thread waits for its jobs, and for the picture before, in loops that look for a job it could do itself and then whether it is time, some with Sleep(0). A good part of a frame
// can go by in that, on a core that those it waits for could use: the same for it. `yields`: Sleep(0) itself.
void guest_idle(int yields) {
    static __thread uint64_t from, last;
    static __thread int ready;
    const uint64_t now = ticks(), second = ticks_a_second();
    if ((now - last) * 100000 > second) from = now; // (10 us: something was done between them)
    const uint32_t us = patience;
    if (us && (now - from) * 1000000 > us * second) {
        if (!ready) prctl(PR_SET_TIMERSLACK, 1000), ready = 1;
        nanosleep(&(struct timespec){0, 20000}, NULL);
    } else if (yields) sched_yield();
    last = ticks();
}
void short_wait(CPU* c) { if (patience && rd32(c->rcx + 8) > 200) wr32(c->rcx + 8, 200); } // a semaphore of Havok's: how often it looks before it sleeps, some 0.1 us each
void pauses_said(uint32_t frames) { // since it was last said
    struct timespec all;
    static double before, then;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &all);
    const double cpu = (double)all.tv_sec * 1e3 + (double)all.tv_nsec / 1e6, wall = (double)ticks() * 1e3 / (double)ticks_a_second();
    if (getenv("NMS_PAUSES")) fprintf(stderr, "pauses: locks tried for %u us, %.2f ms a frame, %.2f ms of the processors'\n", patience, (wall - then) / frames, (cpu - before) / frames);
    before = cpu, then = wall;
    static int in_turn;
    const char* s = getenv("NMS_LOCKS");
    if (s) {
        for (int k = 0; k < in_turn && s; k++) s = strchr(s, ',') ? strchr(s, ',') + 1 : NULL;
        if (!s) s = getenv("NMS_LOCKS"), in_turn = 0;
        in_turn++, patience = (uint32_t)atoi(s);
    }
    const double ms = 1e3 / (double)ticks_a_second() / (frames ? frames : 1);
    for (int k = 0; k < LOOPS && loops[k].at; k++) {
        const uint64_t t = loops[k].ticks, n = loops[k].pauses;
        uint32_t w[SPANS];
        loops[k].ticks -= t, loops[k].pauses -= n;
        for (int s = 0; s < SPANS; s++) w[s] = loops[k].waits[s], loops[k].waits[s] -= w[s];
        if ((double)t * ms < 0.01) continue;
        Dl_info i = {0};
        dladdr((void*)(uintptr_t)loops[k].at, &i);
        fprintf(stderr, "pauses: %#lx: %.3f ms a frame, %.0f pauses; waits under 1 us %u, 5 us %u, 20 us %u, 100 us %u, 1 ms %u, more %u\n", (unsigned long)(loops[k].at - (uint64_t)(uintptr_t)i.dli_fbase), (double)t * ms, (double)n / (frames ? frames : 1), w[0], w[1], w[2], w[3], w[4], w[5]);
    }
}
