// KERNEL32, as far as the game has asked for it: threads, locks, memory, time, modules.
#define _GNU_SOURCE
#include "windows.h"
#include <fcntl.h>
#include <malloc.h>
#include <sys/uio.h>
#include <errno.h>
#include <limits.h>
#include <linux/futex.h>
#include <sched.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

__thread uint8_t* thread_block;
__thread uint32_t thread_number;
char command_line[512] = "\"C:\\nms\\Binaries\\NMS.exe\"", program_path[] = "C:\\nms\\Binaries\\NMS.exe";
static uint32_t threads = 4;
static uint8_t process_block[4096] __attribute__((aligned(4096)));
static struct { uint64_t start, end, index, callbacks; uint32_t zeros; } storage; // the image's thread-local variables
enum { ERROR_NOT_FOUND = 1168, ERROR_PROC = 127, ERROR_MODULE = 126, ERROR_PARAMETER = 87, ERROR_BUFFER = 122, WAIT_TIMEOUT = 258 };
static void fail(uint32_t error) { *(uint32_t*)(thread_block + 0x68) = error; }

uint64_t call_guest(CPU* c, uint64_t to, uint64_t a, uint64_t b, uint64_t d, uint64_t e) {
    const uint64_t was = c->rsp;
    c->rsp = ((was - 64) & ~15ull) - 8;
    wr64(c->rsp, 0);
    c->rcx = a, c->rdx = b, c->r8 = d, c->r9 = e;
    dispatch(c, to);
    c->rsp = was;
    return c->rax;
}

uint8_t* thread_begin(size_t size) {
    uint8_t* stack = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    uint8_t* block = calloc(1, 0x2000);
    if (stack == MAP_FAILED || !block) abort();
    thread_number = 4 * __atomic_add_fetch(&threads, 1, __ATOMIC_RELAXED);
    const size_t filled = storage.end - storage.start;
    uint8_t* own = NULL;
    if (posix_memalign((void**)&own, 64, filled + storage.zeros + 64)) abort();
    memset(own, 0, filled + storage.zeros + 64);
    if (filled) memcpy(own, (void*)storage.start, filled);
    void** all = calloc(64, sizeof *all);
    all[0] = own;
    *(uint64_t*)(block + 8) = PTR(stack + size), *(uint64_t*)(block + 0x10) = PTR(stack);
    *(uint64_t*)(block + 0x30) = PTR(block), *(uint64_t*)(block + 0x40) = 4, *(uint64_t*)(block + 0x48) = thread_number;
    *(uint64_t*)(block + 0x58) = PTR(all), *(uint64_t*)(block + 0x60) = PTR(process_block);
    thread_block = block;
    return stack;
}

void windows_begin(const char* program, uint32_t pe) {
    files_begin(program);
    cpp_begin();
    *(uint64_t*)(process_block + 0x10) = IMAGE;
    const uint32_t at = *(uint32_t*)(IMAGE + pe + 24 + 112 + 9 * 8);
    if (!at) return;
    const uint64_t* d = (const uint64_t*)(IMAGE + at);
    storage.start = d[0], storage.end = d[1], storage.index = d[2], storage.callbacks = d[3], storage.zeros = (uint32_t)d[4];
    *(uint32_t*)storage.index = 0;
}
static void thread_callbacks(CPU* c, uint32_t why) {
    for (const uint64_t* f = (const uint64_t*)storage.callbacks; f && *f; f++) call_guest(c, *f, IMAGE, why, 0, 0);
}

// ---- Locks: in the game's own structures, sleeping in the system (futex)
static long futex(const void* at, int what, uint32_t value, const struct timespec* most) { return syscall(SYS_futex, at, what | FUTEX_PRIVATE_FLAG, value, most, NULL, 0); }
static struct timespec span(uint32_t ms) { return (struct timespec){ms / 1000, (long)(ms % 1000) * 1000000}; }
static void word_lock(uint32_t* w) {
    for (int i = 0; i < 100; i++) {
        uint32_t free = 0;
        if (__atomic_compare_exchange_n(w, &free, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return;
        guest_pause();
    }
    while (__atomic_exchange_n(w, 2, __ATOMIC_ACQUIRE)) futex(w, FUTEX_WAIT, 2, NULL);
}
static void word_unlock(uint32_t* w) { if (__atomic_exchange_n(w, 0, __ATOMIC_RELEASE) == 2) futex(w, FUTEX_WAKE, 1, NULL); }
typedef struct { uint64_t debug; uint32_t word; int32_t depth; uint64_t owner; } Section;
void lock_enter(uint64_t at) {
    Section* s = (Section*)at;
    if (__atomic_load_n(&s->owner, __ATOMIC_RELAXED) == thread_number) { s->depth++; return; }
    word_lock(&s->word);
    __atomic_store_n(&s->owner, thread_number, __ATOMIC_RELAXED);
    s->depth = 1;
}
int lock_try(uint64_t at) {
    Section* s = (Section*)at;
    uint32_t free = 0;
    if (__atomic_load_n(&s->owner, __ATOMIC_RELAXED) == thread_number) { s->depth++; return 1; }
    if (!__atomic_compare_exchange_n(&s->word, &free, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return 0;
    __atomic_store_n(&s->owner, thread_number, __ATOMIC_RELAXED);
    s->depth = 1;
    return 1;
}
void lock_leave(uint64_t at) {
    Section* s = (Section*)at;
    if (--s->depth) return;
    __atomic_store_n(&s->owner, 0, __ATOMIC_RELAXED);
    word_unlock(&s->word);
}
static void k_InitializeCriticalSection(CPU* c) { memset(P(void, 0), 0, 40); GIVE(1); }
static void k_EnterCriticalSection(CPU* c) { lock_enter(A(0)); }
static void k_TryEnterCriticalSection(CPU* c) { GIVE(lock_try(A(0))); }
static void k_LeaveCriticalSection(CPU* c) { lock_leave(A(0)); }
static void k_nothing(CPU* c) { GIVE(0); }
static void k_yes(CPU* c) { GIVE(1); }

// SRWLOCK: the low word is the number of readers, or ~0 for a writer; the high one counts changes, to sleep on.
static void srw_change(uint32_t* w) { __atomic_add_fetch(w + 1, 1, __ATOMIC_SEQ_CST); futex(w + 1, FUTEX_WAKE, INT_MAX, NULL); }
static void srw_write(uint32_t* w) {
    for (;;) {
        const uint32_t seen = __atomic_load_n(w + 1, __ATOMIC_SEQ_CST);
        uint32_t none = 0;
        if (__atomic_compare_exchange_n(w, &none, ~0u, 0, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED)) return;
        futex(w + 1, FUTEX_WAIT, seen, NULL);
    }
}
static void srw_read(uint32_t* w) {
    for (;;) {
        const uint32_t seen = __atomic_load_n(w + 1, __ATOMIC_SEQ_CST);
        uint32_t n = __atomic_load_n(w, __ATOMIC_RELAXED);
        while (n != ~0u) if (__atomic_compare_exchange_n(w, &n, n + 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED)) return;
        futex(w + 1, FUTEX_WAIT, seen, NULL);
    }
}
static void srw_unwrite(uint32_t* w) { __atomic_store_n(w, 0, __ATOMIC_SEQ_CST); srw_change(w); }
static void srw_unread(uint32_t* w) { if (!__atomic_sub_fetch(w, 1, __ATOMIC_SEQ_CST)) srw_change(w); }
static void k_AcquireSRWLockExclusive(CPU* c) { srw_write(P(uint32_t, 0)); }
static void k_ReleaseSRWLockExclusive(CPU* c) { srw_unwrite(P(uint32_t, 0)); }
static void k_AcquireSRWLockShared(CPU* c) { srw_read(P(uint32_t, 0)); }
static void k_ReleaseSRWLockShared(CPU* c) { srw_unread(P(uint32_t, 0)); }

// CONDITION_VARIABLE: a count of wakes. (WakeConditionVariable wakes one; a sleeper may also wake for nothing, as on Windows.)
static int condition_wait(uint32_t* v, uint32_t seen, uint32_t ms) {
    const struct timespec t = span(ms);
    return !(futex(v, FUTEX_WAIT, seen, ms == ~0u ? NULL : &t) < 0 && errno == ETIMEDOUT);
}
static void k_InitializeConditionVariable(CPU* c) { wr64(A(0), 0); }
static void k_WakeConditionVariable(CPU* c) { __atomic_add_fetch(P(uint32_t, 0), 1, __ATOMIC_SEQ_CST); futex(P(uint32_t, 0), FUTEX_WAKE, 1, NULL); }
static void k_WakeAllConditionVariable(CPU* c) { __atomic_add_fetch(P(uint32_t, 0), 1, __ATOMIC_SEQ_CST); futex(P(uint32_t, 0), FUTEX_WAKE, INT_MAX, NULL); }
static void k_SleepConditionVariableCS(CPU* c) {
    const uint32_t seen = __atomic_load_n(P(uint32_t, 0), __ATOMIC_SEQ_CST);
    const uint64_t section = A(1);
    lock_leave(section);
    const int woken = condition_wait(P(uint32_t, 0), seen, U(2));
    lock_enter(section);
    if (!woken) fail(1460);
    GIVE(woken);
}
static void k_SleepConditionVariableSRW(CPU* c) {
    const uint32_t seen = __atomic_load_n(P(uint32_t, 0), __ATOMIC_SEQ_CST);
    const int shared = U(3) & 1;
    if (shared) srw_unread(P(uint32_t, 1)); else srw_unwrite(P(uint32_t, 1));
    const int woken = condition_wait(P(uint32_t, 0), seen, U(2));
    if (shared) srw_read(P(uint32_t, 1)); else srw_write(P(uint32_t, 1));
    if (!woken) fail(1460);
    GIVE(woken);
}

// ---- What a handle stands for. One lock and one condition for all of them: simple first.
typedef struct { uint32_t magic; enum { EVENT, SEMAPHORE, MUTEX, THREAD } kind; int refs, manual; int64_t count, most; uint32_t owner, code; uint64_t entry, with; int suspended; } Object;
enum { MAGIC = 0x4e4d5348 };
static pthread_mutex_t objects = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed;
__attribute__((constructor)) static void begin(void) {
    pthread_condattr_t a;
    pthread_condattr_init(&a), pthread_condattr_setclock(&a, CLOCK_MONOTONIC), pthread_cond_init(&changed, &a);
}
static Object* object(int kind, int64_t count, int64_t most, int manual) {
    Object* o = calloc(1, sizeof *o);
    o->magic = MAGIC, o->kind = kind, o->refs = 1, o->count = count, o->most = most, o->manual = manual;
    return o;
}
static Object* of(uint64_t handle) {
    Object* o = (Object*)handle;
    return handle > 0x10000 && handle < 1ull << 47 && !(handle & 7) && o->magic == MAGIC ? o : NULL;
}
static void drop(Object* o) { if (!--o->refs) o->magic = 0, free(o); } // (with the lock held)
static int ready(const Object* o) { return o->kind == MUTEX ? !o->count || o->owner == thread_number : o->count > 0; }
static void take(Object* o) {
    if (o->kind == MUTEX) o->owner = thread_number, o->count++;
    else if (o->kind == SEMAPHORE || (o->kind == EVENT && !o->manual)) o->count--;
}
static uint32_t wait_for(const uint64_t* handles, uint32_t n, int all, uint32_t ms) {
    struct timespec until;
    clock_gettime(CLOCK_MONOTONIC, &until);
    until.tv_sec += ms / 1000, until.tv_nsec += (long)(ms % 1000) * 1000000;
    if (until.tv_nsec >= 1000000000) until.tv_sec++, until.tv_nsec -= 1000000000;
    if (!n || n > 64) { fail(ERROR_PARAMETER); return ~0u; }
    for (uint32_t i = 0; i < n; i++) if (!of(handles[i])) { fail(6); return ~0u; }
    pthread_mutex_lock(&objects);
    uint32_t got = WAIT_TIMEOUT;
    for (;;) {
        uint32_t k = 0;
        while (k < n && !ready(of(handles[k])) == !all) k++;
        if (all && k == n) { for (uint32_t i = 0; i < n; i++) take(of(handles[i])); got = 0; break; }
        if (!all && k < n) { take(of(handles[k])); got = k; break; }
        if (!ms) break;
        if (ms == ~0u) pthread_cond_wait(&changed, &objects);
        else if (pthread_cond_timedwait(&changed, &objects, &until) == ETIMEDOUT) ms = 0;
    }
    pthread_mutex_unlock(&objects);
    return got;
}
static void k_WaitForSingleObject(CPU* c) { const uint64_t h = A(0); GIVE(wait_for(&h, 1, 0, U(1))); }
static void k_WaitForMultipleObjects(CPU* c) { GIVE(wait_for(P(uint64_t, 1), U(0), I(2), U(3))); }
static void k_CreateEvent(CPU* c) { GIVE(PTR(object(EVENT, I(2) != 0, 1, I(1) != 0))); }
static void k_CreateSemaphore(CPU* c) { GIVE(PTR(object(SEMAPHORE, I(1), I(2), 0))); }
static void k_CreateMutex(CPU* c) { Object* o = object(MUTEX, 0, 0, 0); if (I(1)) o->count = 1, o->owner = thread_number; GIVE(PTR(o)); }
#define WITH(o) Object* o = of(A(0)); if (!o) { fail(6); GIVE(0); } pthread_mutex_lock(&objects)
#define DONE(v) do { pthread_cond_broadcast(&changed); pthread_mutex_unlock(&objects); GIVE(v); } while (0)
static void k_SetEvent(CPU* c) { WITH(o); o->count = 1; DONE(1); }
static void k_ResetEvent(CPU* c) { WITH(o); o->count = 0; DONE(1); }
static void k_ReleaseSemaphore(CPU* c) {
    WITH(o);
    if (A(2)) *P(int32_t, 2) = (int32_t)o->count;
    const int fits = o->count + I(1) <= o->most;
    if (fits) o->count += I(1); else fail(298);
    DONE(fits);
}
static void k_ReleaseMutex(CPU* c) { WITH(o); const int mine = o->owner == thread_number && o->count; if (mine && !--o->count) o->owner = 0; if (!mine) fail(288); DONE(mine); }
static void k_CloseHandle(CPU* c) { if (file_close(A(0))) GIVE(1); WITH(o); drop(o); DONE(1); }

// ---- Threads
static void* thread_main(void* with) {
    Object* o = with;
    enum { SIZE = 8 << 20 };
    uint8_t* stack = thread_begin(SIZE);
    CPU c = {0};
    c.mxcsr = 0x1f80, c.rsp = PTR(stack + SIZE - 256) - 8;
    pthread_mutex_lock(&objects);
    o->owner = thread_number;
    pthread_cond_broadcast(&changed);
    while (o->suspended) pthread_cond_wait(&changed, &objects);
    pthread_mutex_unlock(&objects);
    thread_callbacks(&c, 2);
    const uint32_t code = (uint32_t)call_guest(&c, o->entry, o->with, 0, 0, 0);
    thread_callbacks(&c, 3);
    pthread_mutex_lock(&objects);
    o->code = code, o->count = 1;
    drop(o);
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&objects);
    munmap(stack, SIZE);
    return NULL;
}
uint64_t start_thread(uint64_t entry, uint64_t with, uint32_t flags, uint32_t* number) {
    Object* o = object(THREAD, 0, 0, 1);
    o->entry = entry, o->with = with, o->refs = 2, o->suspended = flags >> 2 & 1, o->code = 259;
    pthread_attr_t a;
    pthread_attr_init(&a), pthread_attr_setstacksize(&a, 16 << 20), pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    pthread_t t;
    if (pthread_create(&t, &a, thread_main, o)) { free(o); fail(8); return 0; }
    pthread_mutex_lock(&objects);
    while (!o->owner) pthread_cond_wait(&changed, &objects);
    if (number) *number = o->owner;
    pthread_mutex_unlock(&objects);
    return PTR(o);
}
static void k_CreateThread(CPU* c) { GIVE(start_thread(A(2), A(3), U(4), P(uint32_t, 5))); }
static void k_ResumeThread(CPU* c) { WITH(o); const int was = o->suspended; o->suspended = 0; DONE(was); }
static void k_GetCurrentThreadId(CPU* c) { GIVE(thread_number); }
static void k_GetCurrentProcessId(CPU* c) { GIVE(4); }
static void k_GetCurrentThread(CPU* c) { GIVE(-2ll); }
static void k_GetCurrentProcess(CPU* c) { GIVE(-1ll); }
static void k_Sleep(CPU* c) { if (!U(0)) sched_yield(); else { const struct timespec t = span(U(0)); nanosleep(&t, NULL); } GIVE(0); }
static void k_SwitchToThread(CPU* c) { sched_yield(); GIVE(1); }
static int cores(void) { return (int)sysconf(_SC_NPROCESSORS_ONLN); }
static void k_GetProcessAffinityMask(CPU* c) { wr64(A(1), (1ull << cores()) - 1); wr64(A(2), (1ull << cores()) - 1); GIVE(1); }
static void k_SetThreadAffinityMask(CPU* c) { GIVE((1ull << cores()) - 1); }

enum { SLOTS = 1088 };
static __thread uint64_t slots[SLOTS];
static uint8_t slot_used[SLOTS];
static void k_TlsAlloc(CPU* c) { for (int i = 1; i < SLOTS; i++) if (!__atomic_exchange_n(&slot_used[i], 1, __ATOMIC_ACQ_REL)) GIVE(i); GIVE(~0u); }
static void k_TlsFree(CPU* c) { if (U(0) < SLOTS) slot_used[U(0)] = 0; GIVE(1); }
static void k_TlsGetValue(CPU* c) { fail(0); GIVE(U(0) < SLOTS ? slots[U(0)] : 0); }
static void k_TlsSetValue(CPU* c) { if (U(0) >= SLOTS) GIVE(0); slots[U(0)] = A(1); GIVE(1); }

// ---- Time
static uint64_t ticks(clockid_t k) { struct timespec t; clock_gettime(k, &t); return (uint64_t)t.tv_sec * 10000000 + (uint64_t)t.tv_nsec / 100; } // of 100 ns, as Windows counts
int64_t clock_moved(void) { // NMS_CLOCK=<seconds since 1970>: what the clock says when the game starts, to see a planet at the same hour each time
    static int64_t by;
    static int known;
    if (!known) { const char* s = getenv("NMS_CLOCK"); by = s ? atoll(s) - time(NULL) : 0, known = 1; }
    return by;
}
static void k_GetSystemTimeAsFileTime(CPU* c) { wr64(A(0), ticks(CLOCK_REALTIME) + (uint64_t)(clock_moved() * 10000000) + 116444736000000000ull); }
static void k_QueryPerformanceCounter(CPU* c) { wr64(A(0), ticks(CLOCK_MONOTONIC)); GIVE(1); }
static void k_QueryPerformanceFrequency(CPU* c) { wr64(A(0), 10000000); GIVE(1); }
static void k_GetTickCount64(CPU* c) { GIVE(ticks(CLOCK_MONOTONIC) / 10000); }

// ---- Memory
// NMS_MEMORY: what the game takes from the system: every block of 256 KB or more by where in the game it was asked for, and the rest together.
enum { TAKEN = 1 << 14, LARGE = 256 << 10 };
static struct { uint64_t at, size, from[8]; } taken[TAKEN];
static uint64_t small_bytes, small_count;
static pthread_mutex_t taking = PTHREAD_MUTEX_INITIALIZER;
static int counted(void) { static int on = -1; if (on < 0) on = getenv("NMS_MEMORY") != NULL; return on; }
void memory_taken(CPU* c, void* p, uint64_t size) {
    if (!counted() || !p) return;
    if (size < LARGE) { __atomic_fetch_add(&small_bytes, malloc_usable_size(p) + 16, __ATOMIC_RELAXED), __atomic_fetch_add(&small_count, 1, __ATOMIC_RELAXED); return; }
    pthread_mutex_lock(&taking);
    for (int i = 0; i < TAKEN; i++) if (!taken[i].at) {
        taken[i].at = PTR(p), taken[i].size = size;
        memset(taken[i].from, 0, sizeof taken[i].from);
        uint64_t up[512]; // what looks like a return address; the stack may end on the way
        const uint64_t first = 4096 - (c->rsp & 4095);
        const struct iovec to = {up, sizeof up}, from[2] = {{(void*)c->rsp, first < sizeof up ? first : sizeof up}, {(void*)(c->rsp + first), first < sizeof up ? sizeof up - first : 0}};
        const ssize_t there = process_vm_readv(getpid(), &to, 1, from, 2, 0);
        for (int k = 0, n = 0; k < there / 8 && n < 8; k++) if (up[k] > 0x140001000 && up[k] < 0x144b00000 && (rd8(up[k] - 5) == 0xe8 || rd8(up[k] - 6) == 0xff || rd8(up[k] - 3) == 0xff || rd8(up[k] - 2) == 0xff)) taken[i].from[n++] = up[k];
        break;
    }
    pthread_mutex_unlock(&taking);
}
void memory_back(void* p, int whole) { // (before it is freed; `whole`: from VirtualAlloc)
    if (!counted() || !p) return;
    const uint64_t size = whole ? LARGE : malloc_usable_size(p);
    if (size >= LARGE) {
        pthread_mutex_lock(&taking);
        int found = 0;
        for (int i = 0; i < TAKEN && !found; i++) if (taken[i].at == PTR(p)) taken[i].at = 0, found = 1;
        pthread_mutex_unlock(&taking);
        if (found || whole) return;
    }
    __atomic_fetch_sub(&small_bytes, size + 16, __ATOMIC_RELAXED), __atomic_fetch_sub(&small_count, 1, __ATOMIC_RELAXED);
}
static uint64_t there(uint64_t at, uint64_t size) { // how much of it has been written to: in memory or swapped
    static int map = -2;
    static uint64_t pages[4096];
    if (map == -2) map = open("/proc/self/pagemap", O_RDONLY | O_CLOEXEC);
    uint64_t n = 0;
    for (uint64_t p = at >> 12, end = (at + size + 4095) >> 12; p < end; p += 4096) {
        const uint64_t want = end - p < 4096 ? end - p : 4096;
        const ssize_t got = pread(map, pages, want * 8, (off_t)(p * 8));
        for (int64_t k = 0; k < got / 8; k++) n += pages[k] >> 62 != 0;
    }
    return n * 4096;
}
void memory_said(FILE* f) {
    uint64_t all = 0;
    int n = 0;
    pthread_mutex_lock(&taking);
    for (int i = 0; i < TAKEN; i++) if (taken[i].at) {
        all += taken[i].size, n++;
        if (f) { fprintf(f, "taken\t%lu\t%lu\t", taken[i].size, there(taken[i].at, taken[i].size)); for (int k = 0; k < 8 && taken[i].from[k]; k++) fprintf(f, "%lx ", taken[i].from[k]); fprintf(f, "\n"); }
    }
    pthread_mutex_unlock(&taking);
    fprintf(stderr, "memory:   the game's own from the system: %.0f MB in %d blocks of 256 KB or more, %.0f MB in %lu smaller\n", (double)all / 1048576, n, (double)small_bytes / 1048576, small_count);
}
static struct { uint64_t at, size; } regions[4096];
static pthread_mutex_t regions_lock = PTHREAD_MUTEX_INITIALIZER;
static void k_VirtualAlloc(CPU* c) {
    const uint64_t at = A(0), size = (A(1) + (at & 4095) + 4095) & ~4095ull;
    if (!size) { fail(ERROR_PARAMETER); GIVE(0); }
    pthread_mutex_lock(&regions_lock);
    int free = -1;
    for (int i = 0; i < 4096; i++) {
        if (!regions[i].size) { if (free < 0) free = i; }
        else if (at && at >= regions[i].at && at - regions[i].at < regions[i].size) { pthread_mutex_unlock(&regions_lock); GIVE(at & ~4095ull); } // (all of it is there when it is reserved)
    }
    // At a multiple of 64 KB, as Windows gives it.
    const uint64_t more = at ? size : size + 65536;
    uint8_t* p = free < 0 ? MAP_FAILED : mmap((void*)(at & ~4095ull), more, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | (at ? MAP_FIXED_NOREPLACE : 0), -1, 0);
    if (p == MAP_FAILED) { pthread_mutex_unlock(&regions_lock); fail(8); GIVE(0); }
    if (!at) {
        const uint64_t lead = -PTR(p) & 65535;
        if (lead) munmap(p, lead);
        p += lead;
        if (65536 - lead) munmap(p + size, 65536 - lead);
    }
    regions[free].at = PTR(p), regions[free].size = size;
    pthread_mutex_unlock(&regions_lock);
    memory_taken(c, p, size < LARGE ? LARGE : size);
    GIVE(PTR(p));
}
static void k_VirtualFree(CPU* c) {
    if (U(2) & 0x8000) memory_back(P(void, 0), 1);
    if (!(U(2) & 0x8000)) { madvise(P(void, 0), A(1), MADV_DONTNEED); GIVE(1); }
    pthread_mutex_lock(&regions_lock);
    int done = 0;
    for (int i = 0; i < 4096 && !done; i++) if (regions[i].size && regions[i].at == A(0)) munmap(P(void, 0), regions[i].size), regions[i].size = 0, done = 1;
    pthread_mutex_unlock(&regions_lock);
    if (!done) fail(ERROR_PARAMETER);
    GIVE(done);
}
static void k_GetProcessHeap(CPU* c) { GIVE(0x10); }
static void k_HeapFree(CPU* c) { free(P(void, 2)); GIVE(1); }
static void k_LocalAlloc(CPU* c) { GIVE(PTR(U(0) & 0x40 ? calloc(1, A(1) + 1) : malloc(A(1) + 1))); }
static void k_LocalFree(CPU* c) { free(P(void, 0)); GIVE(0); }
static void k_GlobalLock(CPU* c) { GIVE(A(0)); }
static void k_GlobalMemoryStatusEx(CPU* c) {
    uint64_t* m = P(uint64_t, 0);
    const uint64_t all = getenv("NMS_RAM") ? strtoull(getenv("NMS_RAM"), NULL, 10) << 20 : (uint64_t)sysconf(_SC_PHYS_PAGES) * 4096, free = getenv("NMS_RAM") ? all / 2 : (uint64_t)sysconf(_SC_AVPHYS_PAGES) * 4096;
    P(uint32_t, 0)[1] = (uint32_t)(100 - free * 100 / all);
    m[1] = all, m[2] = free, m[3] = all * 2, m[4] = all + free, m[5] = 1ull << 47, m[6] = 1ull << 46, m[7] = 0;
    GIVE(1);
}
static void k_GetSystemInfo(CPU* c) {
    memset(P(void, 0), 0, 48);
    wr16(A(0), 9), wr32(A(0) + 4, 4096), wr64(A(0) + 8, 0x10000), wr64(A(0) + 16, 0x7ffffffeffff), wr64(A(0) + 24, (1ull << cores()) - 1);
    wr32(A(0) + 32, (uint32_t)cores()), wr32(A(0) + 36, 8664), wr32(A(0) + 40, 0x10000), wr16(A(0) + 44, 6);
}

// ---- Modules, and the rest
static const char* const libraries[] = {"kernel32.dll", "ntdll.dll", "kernelbase.dll", "user32.dll", "ucrtbase.dll", "advapi32.dll", "vulkan-1.dll", "winmm.dll", "shcore.dll", "dwmapi.dll"};
static uint64_t module(const char* name) {
    char s[260];
    const char* from = strrchr(name, '\\');
    snprintf(s, sizeof s - 4, "%s", from ? from + 1 : name);
    if (!strchr(s, '.')) strcat(s, ".dll");
    if (!strcasecmp(s, "nms.exe")) return IMAGE;
    for (unsigned i = 0; i < sizeof libraries / sizeof *libraries; i++) if (!strcasecmp(s, libraries[i])) return 0x7ffd00000000ull + 0x10000 * i;
    fprintf(stderr, "(asked for the library %s: not there)\n", name);
    fail(ERROR_MODULE);
    return 0;
}
static void k_GetModuleHandleA(CPU* c) { GIVE(A(0) ? module(P(char, 0)) : IMAGE); }
static void k_GetModuleHandleW(CPU* c) { char s[260]; if (!A(0)) GIVE(IMAGE); narrow(s, sizeof s, P(uint16_t, 0), ~0ull); GIVE(module(s)); }
static void k_GetProcAddress(CPU* c) {
    char number[16];
    const char* name = P(char, 1);
    if (A(1) < 65536) snprintf(number, sizeof number, "#%u", U(1)), name = number;
    const uint64_t at = import_named("GetProcAddress", name, 0);
    if (!at) fprintf(stderr, "(asked for %s: not there)\n", name), fail(ERROR_PROC);
    GIVE(at);
}
static void k_GetModuleFileNameA(CPU* c) { GIVE(snprintf(P(char, 1), U(2), "%s", program_path)); }
static void k_GetModuleFileNameW(CPU* c) { GIVE(widen(P(uint16_t, 1), U(2), program_path, ~0ull)); }
static void k_RtlGetVersion(CPU* c) { const uint64_t v = A(0); wr32(v + 4, 10), wr32(v + 8, 0), wr32(v + 12, 19045), wr32(v + 16, 2), wr16(v + 20, 0); GIVE(0); } // Windows 10 22H2
static void k_GetLastError(CPU* c) { GIVE(*(uint32_t*)(thread_block + 0x68)); }
static void k_SetLastError(CPU* c) { fail(U(0)); }
static void k_IsProcessorFeaturePresent(CPU* c) { const uint32_t f = U(0); GIVE(f == 6 || f == 10 || f == 13 || f == 14 || f == 2 || f == 3 || f == 8 || f == 36 || f == 37 || f == 38); } // SSE to SSE4.2, cx16; not 23 (fastfail), not AVX
static void k_InitializeSListHead(CPU* c) { memset(P(void, 0), 0, 16); }
static void k_OutputDebugStringA(CPU* c) { fprintf(stderr, "debug: %s\n", P(char, 0)); }
static void k_OutputDebugStringW(CPU* c) { char s[2048]; narrow(s, sizeof s, P(uint16_t, 0), ~0ull); fprintf(stderr, "debug: %s\n", s); }
static void k_VerSetConditionMask(CPU* c) { GIVE(A(0) | 1ull << 63); }
static void k_MultiByteToWideChar(CPU* c) {
    const size_t given = I(3) < 0 ? strlen(P(char, 2)) + 1 : (size_t)I(3), all = widen(NULL, 0, P(char, 2), given);
    if (!I(5)) GIVE(all);
    if (all > (size_t)I(5)) { fail(ERROR_BUFFER); GIVE(0); }
    uint16_t* t = malloc(2 * all + 2);
    widen(t, all + 1, P(char, 2), given);
    memcpy(P(void, 4), t, 2 * all);
    free(t);
    GIVE(all);
}
static void k_WideCharToMultiByte(CPU* c) {
    size_t given = (size_t)I(3);
    if (I(3) < 0) { given = 0; while (P(uint16_t, 2)[given]) given++; given++; }
    const size_t all = narrow(NULL, 0, P(uint16_t, 2), given);
    if (!I(5)) GIVE(all);
    if (all > (size_t)I(5)) { fail(ERROR_BUFFER); GIVE(0); }
    char* t = malloc(all + 1);
    narrow(t, all + 1, P(uint16_t, 2), given);
    memcpy(P(void, 4), t, all);
    free(t);
    GIVE(all);
}
static void k_GetEnvironmentVariableA(CPU* c) { fail(203); GIVE(0); }
static void k_TerminateProcess(CPU* c) { fprintf(stderr, "the game ends its process, code %#x\n", U(1)); stop(c, "TerminateProcess", rd64(c->rsp)); }
static void k_RaiseException(CPU* c) {
    if (U(0) == 0x406d1388) return; // (a thread's name, for a debugger)
    fprintf(stderr, "an exception, code %#x\n", U(0)); stop(c, "RaiseException", rd64(c->rsp)); }

#define K(n) {#n, k_##n}
const Entry kernel_imports[] = {
    {"InitializeCriticalSectionEx", k_InitializeCriticalSection}, {"InitializeCriticalSectionAndSpinCount", k_InitializeCriticalSection}, K(InitializeCriticalSection),
    {"DeleteCriticalSection", k_nothing}, K(EnterCriticalSection), K(TryEnterCriticalSection), K(LeaveCriticalSection), K(AcquireSRWLockExclusive), K(ReleaseSRWLockExclusive),
    K(AcquireSRWLockShared), K(ReleaseSRWLockShared), K(InitializeConditionVariable), K(WakeConditionVariable), K(WakeAllConditionVariable), K(SleepConditionVariableCS),
    K(SleepConditionVariableSRW), K(WaitForSingleObject), {"WaitForSingleObjectEx", k_WaitForSingleObject}, K(WaitForMultipleObjects), {"WaitForMultipleObjectsEx", k_WaitForMultipleObjects},
    {"CreateEventA", k_CreateEvent}, {"CreateEventW", k_CreateEvent}, {"CreateSemaphoreA", k_CreateSemaphore}, {"CreateSemaphoreW", k_CreateSemaphore}, {"CreateMutexA", k_CreateMutex},
    K(SetEvent), K(ResetEvent), K(ReleaseSemaphore), K(ReleaseMutex), K(CloseHandle), K(CreateThread), K(ResumeThread), K(GetCurrentThreadId), K(GetCurrentProcessId), K(GetCurrentThread),
    K(GetCurrentProcess), K(Sleep), {"SleepEx", k_Sleep}, K(SwitchToThread), K(GetProcessAffinityMask), K(SetThreadAffinityMask), {"SetThreadPriority", k_yes}, {"SetPriorityClass", k_yes},
    {"SetThreadDescription", k_nothing}, {"SetThreadExecutionState", k_yes}, K(TlsAlloc), K(TlsFree), K(TlsGetValue), K(TlsSetValue), {"FlsAlloc", k_TlsAlloc}, {"FlsFree", k_TlsFree},
    {"FlsGetValue", k_TlsGetValue}, {"FlsSetValue", k_TlsSetValue}, K(GetSystemTimeAsFileTime), {"GetSystemTimePreciseAsFileTime", k_GetSystemTimeAsFileTime}, K(QueryPerformanceCounter),
    K(QueryPerformanceFrequency), K(GetTickCount64), {"timeGetTime", k_GetTickCount64}, K(VirtualAlloc), K(VirtualFree), K(GetProcessHeap), K(HeapFree), K(LocalAlloc), K(LocalFree), {"GlobalAlloc", k_LocalAlloc},
    {"GlobalFree", k_LocalFree}, K(GlobalLock), {"GlobalUnlock", k_yes}, K(GlobalMemoryStatusEx), K(GetSystemInfo), K(GetModuleHandleA), K(GetModuleHandleW), {"LoadLibraryA", k_GetModuleHandleA},
    {"LoadLibraryW", k_GetModuleHandleW}, {"LoadLibraryExW", k_GetModuleHandleW}, {"FreeLibrary", k_yes}, K(GetProcAddress), K(RtlGetVersion), K(GetModuleFileNameA), K(GetModuleFileNameW), K(GetLastError),
    K(SetLastError), K(IsProcessorFeaturePresent), {"IsDebuggerPresent", k_nothing}, {"RtlVerifyVersionInfo", k_nothing}, {"FormatMessageW", k_nothing}, {"SetUnhandledExceptionFilter", k_nothing}, {"SetErrorMode", k_nothing}, {"GetErrorMode", k_nothing},
    K(InitializeSListHead), K(OutputDebugStringA), K(OutputDebugStringW), K(VerSetConditionMask), {"VerifyVersionInfoW", k_yes}, K(MultiByteToWideChar), K(WideCharToMultiByte),
    K(GetEnvironmentVariableA), {"SetEnvironmentVariableA", k_yes}, {"AreFileApisANSI", k_yes}, K(TerminateProcess), K(RaiseException), {0}};
