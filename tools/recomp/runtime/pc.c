// The lifted NMS.exe on a PC (Linux), as far as it goes: the player's image at its own address (data only: none of its code can run), calls to
// any address, imports that say their names, and a cpuid without AVX.
//   nms_pc <Binaries/NMS.exe> --start <record>        the game, from its own start; the record is tools/setup/owned.py's, which wants a whole copy
//   nms_pc <Binaries/NMS.exe> [address in hex ...]    each address: that function called with nothing, and what it gave
#define _GNU_SOURCE
#include "nms.h"
#include "windows.h"
#include <cpuid.h>
#include <execinfo.h>
#include <signal.h>
#include <ucontext.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

extern const uint32_t guest_count, guest_at[];
extern void (*const guest_lifted[])(CPU*);
enum { STACK = 8 << 20, MOST = 4096, SIZE = 0x7825000 };
#define BASE 0x140000000ull
#define START 0x14349919cull // the C runtime's (mainCRTStartup), which Steam's wrapper goes to after its own check
#define MISSING 0x7ffe00000000ull
static struct { char library[48], name[128]; Import* does; uint64_t slot; } imports[MOST];
static int import_count, trace, loose;
static __thread int last[16], last_at; // the imports this thread called last
static pthread_mutex_t adding = PTHREAD_MUTEX_INITIALIZER;
__thread uint16_t guest_x87_control = 0x27F;

// The lifted functions this thread is in: names.sh turns them into the game's addresses.
static void where(void) {
    void* at[48];
    extern const char __executable_start;
    const int n = backtrace(at, 48);
    fprintf(stderr, "[%u] frames:", thread_number);
    for (int i = 0; i < n; i++) fprintf(stderr, " +%#lx", (uintptr_t)at[i] - (uintptr_t)&__executable_start);
    fprintf(stderr, "\n");
}
static pthread_mutex_t reporting = PTHREAD_MUTEX_INITIALIZER; // (the first to stop is the one that says why)
static __thread int faulted;
static void fault(int number, siginfo_t* info, void* context) {
    if (faulted++) { fprintf(stderr, "(and again while saying so)\n"); _exit(139); }
    pthread_mutex_lock(&reporting);
    fprintf(stderr, "[%u] signal %d, address %p\n", thread_number, number, info->si_addr);
    const uint64_t pc = (uint64_t)((ucontext_t*)context)->uc_mcontext.gregs[REG_RIP];
    extern const char __executable_start;
    fprintf(stderr, "[%u] frames: +%#lx\n", thread_number, pc - (uintptr_t)&__executable_start);
    fprintf(stderr, "imports called before it, the last one first:");
    for (int i = 1; i <= 16 && i <= last_at; i++) fprintf(stderr, " %s", imports[last[(last_at - i) & 15]].name);
    fprintf(stderr, "\n");
    where();
    _exit(139);
}
__attribute__((noreturn)) void stop(const CPU* c, const char* what, uint64_t at) {
    pthread_mutex_lock(&reporting);
    fprintf(stderr, "%s at %#lx (rcx %#lx, rdx %#lx, returns to %#lx)\n", what, at, c->rcx, c->rdx, *(const uint64_t*)c->rsp);
    fprintf(stderr, "imports called before it, the last one first:");
    for (int i = 1; i <= 16 && i <= last_at; i++) fprintf(stderr, " %s", imports[last[(last_at - i) & 15]].name);
    // What looks like return addresses on the game's stack: not all of them are.
    fprintf(stderr, "\nperhaps called from:");
    const uint64_t* up = (const uint64_t*)c->rsp;
    for (int i = 0, n = 0; i < 400 && n < 12 && ((uintptr_t)(up + i) & 0xfff || i == 0); i++)
        if (up[i] - BASE - 0x1000 < 0x3500000) fprintf(stderr, " %#lx", up[i]), n++;
    fprintf(stderr, "\n");
    where();
    fflush(NULL);
    _exit(134);
}
void guest_trap(CPU* c, uint64_t at, const char* what) { stop(c, what, at); }
void guest_pause(void) { __builtin_ia32_pause(); }
void guest_syscall(CPU* c) { stop(c, "a system call", 0); }
uint32_t guest_getcsr(void) { return __builtin_ia32_stmxcsr(); }
void guest_mxcsr(CPU* c) { __builtin_ia32_ldmxcsr(c->mxcsr); }
GuestJump* guest_jump(CPU* c) { stop(c, "setjmp", 0); }
__attribute__((noinline)) uint64_t guest_gs(const CPU* c) { (void)c; return (uint64_t)(uintptr_t)thread_block; }

// A number that stands for an import, by its name: for its slot, and for GetProcAddress. Without `known`, only one that is there.
uint64_t import_named(const char* library, const char* name, int known) {
    Import* does = find_offline(library, name);
    if (!does) does = find_import(name);
    if (!does && !known) return 0;
    pthread_mutex_lock(&adding);
    int i = 0;
    while (i < import_count && (strcmp(imports[i].name, name) || strcasecmp(imports[i].library, library))) i++;
    if (i == import_count) {
        if (i == MOST) abort();
        snprintf(imports[i].library, 48, "%s", library), snprintf(imports[i].name, 128, "%s", name);
        imports[i].does = does;
        __atomic_store_n(&import_count, i + 1, __ATOMIC_RELEASE);
    }
    pthread_mutex_unlock(&adding);
    return MISSING + (uint64_t)i;
}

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

static int first_from(int i, uint64_t from) { // NMS_TRACE=<library>: its functions alone, once from each place
    static uint64_t seen[8192];
    if (strcasecmp(imports[i].library, getenv("NMS_TRACE"))) return 0;
    const uint64_t key = from << 12 | (uint64_t)i;
    for (uint64_t k = key * 0x9e3779b97f4a7c15ull >> 51, n = 0; n < 8192; k = (k + 1) & 8191, n++) if (seen[k] == key) return 0; else if (!seen[k]) { seen[k] = key; return 1; }
    return 0;
}
void dispatch(CPU* c, uint64_t to) {
    if (to - BASE < SIZE) {
        const uint32_t at = (uint32_t)(to - BASE);
        uint32_t lo = 0, hi = guest_count;
        while (hi - lo > 1) { const uint32_t mid = (lo + hi) / 2; if (guest_at[mid] <= at) lo = mid; else hi = mid; }
        if (guest_at[lo] != at) stop(c, "no function starts", to);
        guest_lifted[lo](c);
        return;
    }
    if (to - MISSING < (uint64_t)import_count) {
        const int i = (int)(to - MISSING);
        if (imports[i].does) {
            if (trace && (trace == 1 || first_from(i, *(uint64_t*)c->rsp))) fprintf(stderr, "[%u] %s(%#lx, %#lx, %#lx, %#lx) from %#lx\n", thread_number, imports[i].name, c->rcx, c->rdx, c->r8, c->r9, *(uint64_t*)c->rsp);
            last[last_at++ & 15] = i;
            const uint64_t was = c->rsp;
            imports[i].does(c);
            c->rsp = was + 8;
            return;
        }
        fprintf(stderr, "import %s!%s\n", imports[i].library, imports[i].name);
        if (loose) { c->rax = 0; c->rsp += 8; return; } // (to see what else it asks for: not for playing)
        stop(c, "an import that is not there yet", to);
    }
    stop(c, "a call to nowhere", to);
}
int import_now(void) { return last[(last_at - 1) & 15]; }
const char* import_name(int which) { return imports[which].name; }
void call_import(CPU* c, uint64_t slot) { dispatch(c, *(uint64_t*)(uintptr_t)slot); }

#define AT(T, rva) ((T*)(uintptr_t)(BASE + (rva)))
static int load(const char* path) {
    const int fd = open(path, O_RDONLY);
    uint8_t h[4096];
    if (fd < 0 || pread(fd, h, sizeof h, 0) != sizeof h) return 0;
    const uint32_t pe = *(uint32_t*)(h + 0x3c);
    if (pe > 2048 || memcmp(h + pe, "PE\0\0", 4) || *(uint64_t*)(h + pe + 48) != BASE || *(uint32_t*)(h + pe + 80) != SIZE) return 0;
    if (mmap((void*)BASE, SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != (void*)BASE) return 0;
    memcpy((void*)BASE, h, sizeof h);
    const uint8_t* s = h + pe + 24 + *(uint16_t*)(h + pe + 20);
    for (int i = 0; i < *(uint16_t*)(h + pe + 6); i++, s += 40) {
        const uint32_t memory = *(uint32_t*)(s + 8), at = *(uint32_t*)(s + 12), size = *(uint32_t*)(s + 16), from = *(uint32_t*)(s + 20);
        if (!memcmp(s, ".bind", 6)) continue; // (Steam's: left alone)
        const uint32_t take = size < memory ? size : memory;
        if (pread(fd, (void*)(BASE + at), take, from) != (ssize_t)take) return 0;
    }
    close(fd);
    // Each import's slot: a number of ours that stands for its name.
    for (const uint32_t* d = AT(uint32_t, *(uint32_t*)(h + pe + 24 + 112 + 8)); d[3]; d += 5) {
        const uint64_t* names = AT(uint64_t, d[0] ? d[0] : d[4]);
        uint64_t* slots = AT(uint64_t, d[4]);
        for (int i = 0; names[i]; i++) {
            char number[16];
            snprintf(number, sizeof number, "#%u", (unsigned)(names[i] & 0xffff));
            const char* name = names[i] >> 63 ? number : AT(char, (uint32_t)names[i] + 2);
            const uint64_t data = import_data(name);
            slots[i] = data ? data : import_named(AT(char, d[3]), name, 1);
        }
    }
    return 1;
}

static int owned(const char* record) {
    char text[1024] = {0};
    FILE* f = fopen(record, "r");
    if (!f) return 0;
    const size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    static const char must[] = "app 275850\nbuild 27085133\n";
    if (!n || strncmp(text, must, sizeof must - 1)) return 0;
    for (char* line = strtok(text + sizeof must - 1, "\n"); line; line = strtok(NULL, "\n")) if (!strncmp(line, "has ", 4) && steam_count < 64) steam_has[steam_count++] = (uint32_t)strtoul(line + 4, NULL, 10);
    return 1;
}

int main(int argc, char** argv) {
    const int start = argc == 4 && !strcmp(argv[2], "--start");
    if (start && !owned(argv[3])) return fprintf(stderr, "no record of a whole copy of the game: run tools/setup/owned.py\n"), 3;
    if (argc < 2 || !load(argv[1])) return fprintf(stderr, "nms_pc <Binaries/NMS.exe, build 27085133> [address ...]\n"), 2;
    trace = !getenv("NMS_TRACE") ? 0 : strcmp(getenv("NMS_TRACE"), "1") ? 2 : 1, loose = getenv("NMS_LOOSE") != NULL;
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (vr_wanted()) strcat(command_line, " -HmdEnable true");
    windows_begin(argv[1], *AT(uint32_t, 0x3c));
    struct sigaction a = {0};
    a.sa_sigaction = fault, a.sa_flags = SA_SIGINFO | SA_NODEFER | SA_ONSTACK;
    for (int k = 0; k < 5; k++) sigaction((int[]){SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}[k], &a, NULL);
    void* warm[1];
    backtrace(warm, 1); // (its first call loads a library)
    uint8_t* stack = thread_begin(STACK);
    printf("loaded: %u functions, %d imports\n", guest_count, import_count);
    for (int i = 2; i < argc; i++) {
        if (start && i == 3) break;
        const uint64_t to = start ? START : strtoull(argv[i], NULL, 16);
        if (to == START && !start) return fprintf(stderr, "the game is started with --start <record>\n"), 3;
        CPU c = {0};
        c.mxcsr = 0x1f80, c.rsp = (uint64_t)(uintptr_t)(stack + STACK - 256) - 8;
        const uint64_t was = c.rsp;
        dispatch(&c, to);
        printf("%#lx gave %#lx%s\n", to, c.rax, c.rsp == was + 8 ? "" : ", and its stack is off");
        if (to == 0x1434995e0) printf("  __isa_available %u (5 and up: AVX2), __isa_enabled %#x\n", *AT(uint32_t, 0x515f4f8), *AT(uint32_t, 0x515f4fc));
    }
    return 0;
}
