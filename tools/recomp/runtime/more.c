// The rest of Windows' core and of the C runtime that the game imports: fibers, the processor, folders of the system, registry, dates, scanning.
#define _GNU_SOURCE
#include "windows.h"
#include <errno.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

static void fail(uint32_t error) { *(uint32_t*)(thread_block + 0x68) = error; }
static void m_zero(CPU* c) { GIVE(0); }
static void m_one(CPU* c) { GIVE(1); }
static void m_not_there(CPU* c) { fail(2); GIVE(0); }

// ---- Fibers: each has a stack here, one for the game's code, and registers of its own
typedef struct Fiber { uint64_t with; ucontext_t at; CPU cpu; uint8_t *stack, *game; uint64_t top, end, entry; } Fiber; // (`with` is first: GetFiberData reads it there)
enum { FIBER_STACK = 2 << 20 };
static __thread Fiber* running;
__attribute__((noinline)) static void now(Fiber* f) {
    running = f;
    wr64(PTR(thread_block) + 0x20, PTR(f)), wr64(PTR(thread_block) + 8, f->top), wr64(PTR(thread_block) + 16, f->end);
}
__attribute__((noinline)) static Fiber* current(void) { return running; }
static void fiber_main(uint32_t lo, uint32_t hi) {
    Fiber* f = (Fiber*)((uint64_t)hi << 32 | lo);
    call_guest(&f->cpu, f->entry, f->with, 0, 0, 0);
    stop(&f->cpu, "a fiber's function that returns", f->entry);
}
static void m_ConvertThreadToFiberEx(CPU* c) {
    if (current()) { fail(1280); GIVE(0); }
    Fiber* f = calloc(1, sizeof *f);
    f->with = A(0), f->top = rd64(PTR(thread_block) + 8), f->end = rd64(PTR(thread_block) + 16);
    now(f);
    GIVE(PTR(f));
}
static void m_ConvertFiberToThread(CPU* c) { free(current()); running = NULL; wr64(PTR(thread_block) + 0x20, 0); GIVE(1); }
static void m_CreateFiberEx(CPU* c) { // (commit, reserve, flags, entry, with)
    Fiber* f = calloc(1, sizeof *f);
    size_t room = A(1) < 65536 ? 1 << 20 : (A(1) + 4095) & ~4095ull;
    f->stack = mmap(NULL, FIBER_STACK, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    f->game = mmap(NULL, room, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (f->stack == MAP_FAILED || f->game == MAP_FAILED) { fail(8); GIVE(0); }
    f->with = A(4), f->entry = A(3), f->end = PTR(f->game), f->top = f->end + room;
    f->cpu.mxcsr = c->mxcsr, f->cpu.rsp = f->top - 256 - 8;
    getcontext(&f->at);
    f->at.uc_stack.ss_sp = f->stack, f->at.uc_stack.ss_size = FIBER_STACK, f->at.uc_link = NULL;
    makecontext(&f->at, (void (*)(void))fiber_main, 2, (uint32_t)PTR(f), (uint32_t)(PTR(f) >> 32));
    GIVE(PTR(f));
}
static void m_SwitchToFiber(CPU* c) { Fiber *was = current(), *to = P(Fiber, 0); now(to); swapcontext(&was->at, &to->at); }
static void m_DeleteFiber(CPU* c) { Fiber* f = P(Fiber, 0); if (f->stack) munmap(f->stack, FIBER_STACK), munmap(f->game, f->top - f->end); free(f); }

// ---- The processor and the system
static void m_GetLogicalProcessorInformationEx(CPU* c) { // every core the same, one thread each
    const uint32_t want = U(0), n = (uint32_t)sysconf(_SC_NPROCESSORS_ONLN), rows = want == 0 ? n : want == 0xffff ? n + 1 : want == 3 ? 1 : 0;
    if (!rows) { fail(87); GIVE(0); }
    if (*P(uint32_t, 2) < rows * 48) { *P(uint32_t, 2) = rows * 48; fail(122); GIVE(0); }
    *P(uint32_t, 2) = rows * 48;
    memset(P(void, 1), 0, rows * 48);
    for (uint32_t i = 0; i < rows; i++) {
        const uint64_t r = A(1) + 48 * i;
        const int whole = want == 3 || i == n;
        wr32(r, whole ? 3 : 0), wr32(r + 4, 48), wr16(r + 30, 1), wr64(r + 32, whole ? (1ull << n) - 1 : 1ull << i);
    }
    GIVE(1);
}
static uint32_t say(CPU* c, int at, uint32_t room, const char* s) { const size_t n = strlen(s); if (room <= n) return (uint32_t)n + 1; widen(P(uint16_t, at), room, s, ~0ull); return (uint32_t)n; }
static void m_GetSystemDirectoryW(CPU* c) { GIVE(say(c, 0, U(1), "C:\\Windows\\System32")); }
static void m_GetSystemWindowsDirectoryW(CPU* c) { GIVE(say(c, 0, U(1), "C:\\Windows")); }
static void m_GetVolumePathNameW(CPU* c) { say(c, 1, U(2), "C:\\"); GIVE(1); }
static void m_GetVolumeNameForVolumeMountPointW(CPU* c) { say(c, 1, U(2), "\\\\?\\Volume{00000000-0000-0000-0000-000000000001}\\"); GIVE(1); }
static void m_GetDriveTypeW(CPU* c) { GIVE(3); }
static void m_GetDiskFreeSpaceExW(CPU* c) { for (int i = 1; i < 4; i++) if (A(i)) wr64(A(i), 64ull << 30); GIVE(1); }
static void m_GetComputerNameA(CPU* c) { strcpy(P(char, 0), "PLAYER"); *P(uint32_t, 1) = 6; GIVE(1); }
static void m_GetUserNameA(CPU* c) { strcpy(P(char, 0), "player"); *P(uint32_t, 1) = 7; GIVE(1); }
static void m_GetUserGeoID(CPU* c) { GIVE(244); }
static void m_GetGeoInfoA(CPU* c) { if (A(2) && I(3) >= 3) strcpy(P(char, 2), "US"); GIVE(3); }
static void m_GetUserDefaultUILanguage(CPU* c) { GIVE(0x409); }
static void m_GetLocaleInfoEx(CPU* c) { if (A(2) && I(3) >= 6) widen(P(uint16_t, 2), 6, "en-US", ~0ull); GIVE(6); }
static void m_GetSystemPowerStatus(CPU* c) { uint32_t* s = P(uint32_t, 0); s[0] = 0xff | 128u << 8 | 255u << 16 | 1, s[1] = s[2] = ~0u; GIVE(1); }
static void m_FileTimeToSystemTime(CPU* c) {
    const uint64_t t = rd64(A(0)) - 116444736000000000ull;
    const time_t s = (time_t)(t / 10000000);
    struct tm d;
    gmtime_r(&s, &d);
    const uint16_t v[8] = {(uint16_t)(d.tm_year + 1900), (uint16_t)(d.tm_mon + 1), (uint16_t)d.tm_wday, (uint16_t)d.tm_mday, (uint16_t)d.tm_hour, (uint16_t)d.tm_min, (uint16_t)d.tm_sec, (uint16_t)(t / 10000 % 1000)};
    memcpy(P(void, 1), v, 16);
    GIVE(1);
}
static void m_GetStdHandle(CPU* c) { GIVE(0); }
static void m_WriteConsoleA(CPU* c) { fwrite(P(void, 1), 1, U(2), stderr); if (A(3)) *P(uint32_t, 3) = U(2); GIVE(1); }
static void m_FormatMessageA(CPU* c) { const int n = snprintf(P(char, 4), U(5), "error %u", U(2)); GIVE(n); }
static void m_GetProcessMemoryInfo(CPU* c) {
    long pages = 0, here = 0;
    FILE* f = fopen("/proc/self/statm", "r");
    if (f) { if (fscanf(f, "%ld %ld", &pages, &here) != 2) here = 0; fclose(f); }
    const uint64_t used = (uint64_t)here * 4096;
    memset(P(void, 1) + 4, 0, U(2) - 4);
    wr64(A(1) + 8, used), wr64(A(1) + 16, used), wr64(A(1) + 56, used), wr64(A(1) + 64, used);
    if (U(2) >= 80) wr64(A(1) + 72, used);
    GIVE(1);
}
static void m_RtlCaptureContext(CPU* c) {
    const uint64_t r[] = {c->rax, c->rcx, c->rdx, c->rbx, c->rsp + 8, c->rbp, c->rsi, c->rdi, c->r8, c->r9, c->r10, c->r11, c->r12, c->r13, c->r14, c->r15, rd64(c->rsp)};
    memset(P(void, 0), 0, 1232);
    memcpy(P(uint8_t, 0) + 0x78, r, sizeof r), memcpy(P(uint8_t, 0) + 0x1a0, c->xmm, 256);
    wr32(A(0) + 0x30, 0x10000f);
}
static void m_BCryptGenRandom(CPU* c) { size_t n = 0; while (n < U(2)) { const ssize_t k = getrandom(P(uint8_t, 1) + n, U(2) - n, 0); if (k <= 0) GIVE(0xc0000001); n += (size_t)k; } GIVE(0); }
static void m_CoCreateGuid(CPU* c) { if (getrandom(P(void, 0), 16, 0) != 16) GIVE(0x80004005); P(uint8_t, 0)[7] = (P(uint8_t, 0)[7] & 15) | 0x40; GIVE(0); }
static void m_CoCreateInstance(CPU* c) { if (A(4)) wr64(A(4), 0); GIVE(0x80040154); } // "not registered"
static void m_registry(CPU* c) { GIVE(2); } // no key is there

// ---- The C runtime
static void m_vsscanf(CPU* c) { // (options, text, length, format, locale, args): each word after the format is an address, or in the _s forms the size of the one before
    const uint64_t* args = P(uint64_t, 5);
    const int sized = A(0) & 1;
    char how[1024];
    void* to[32] = {0};
    size_t h = 0;
    int n = 0;
    for (const char* f = P(char, 3); *f && h < 1000; ) {
        if (*f != '%') { how[h++] = *f++; continue; }
        how[h++] = *f++;
        if (*f == '%') { how[h++] = *f++; continue; }
        int kept = 1, wide = 0;
        if (*f == '*') how[h++] = *f++, kept = 0;
        while (*f >= '0' && *f <= '9') wide = wide * 10 + *f++ - '0';
        const char* size = "";
        if (!strncmp(f, "I64", 3)) size = "ll", f += 3; else if (!strncmp(f, "ll", 2)) size = "ll", f += 2; else if (!strncmp(f, "hh", 2)) size = "hh", f += 2;
        else if (*f == 'h') size = "h", f++; else if (*f == 'l') { f++; if (strchr("eEfgGaA", *f)) size = "l"; } else if (*f == 'z' || *f == 'j' || *f == 't') size = "ll", f++; else if (*f == 'L') size = "l", f++;
        const int text = *f == 's' || *f == 'c' || *f == '[';
        if (kept) { if (n == 32) stop(c, "a scanf format with too many parts", A(3)); to[n++] = (void*)*args++; if (sized && text) { const int room = (int)*args++; if (*f != 'c' && (!wide || wide >= room)) wide = room - 1; } }
        if (wide) h += (size_t)sprintf(how + h, "%d", wide);
        h += (size_t)sprintf(how + h, "%s", size);
        if (*f == '[') { how[h++] = *f++; if (*f == '^') how[h++] = *f++; if (*f == ']') how[h++] = *f++; while (*f && *f != ']' && h < 1000) how[h++] = *f++; }
        if (*f) how[h++] = *f++;
    }
    how[h] = 0;
    char* copy = A(2) < 1ull << 31 ? strndup(P(char, 1), A(2)) : NULL;
    #define T(i) to[i], to[i + 1], to[i + 2], to[i + 3], to[i + 4], to[i + 5], to[i + 6], to[i + 7]
    #pragma clang diagnostic ignored "-Wformat-nonliteral"
    const int got = sscanf(copy ? copy : P(char, 1), how, T(0), T(8), T(16), T(24));
    free(copy);
    GIVE((uint32_t)got);
}
static void m_vfwprintf(CPU* c) {
    const int n = format_wide(c, NULL, 0, P(uint16_t, 2), P(uint64_t, 4));
    uint16_t* w = malloc(2 * (size_t)n + 2);
    format_wide(c, w, (size_t)n + 1, P(uint16_t, 2), P(uint64_t, 4));
    char* s = malloc(3 * (size_t)n + 1);
    narrow(s, 3 * (size_t)n + 1, w, (size_t)n);
    fputs(s, P(FILE, 1));
    free(w), free(s);
    GIVE((uint32_t)n);
}
static void digits(CPU* c, uint64_t v, int minus, char* to, uint64_t room, uint32_t base) {
    char t[72];
    int k = 71;
    t[k] = 0;
    do { t[--k] = "0123456789abcdefghijklmnopqrstuvwxyz"[v % base]; v /= base; } while (v);
    if (minus) t[--k] = '-';
    if ((uint64_t)(72 - k) > room) { if (room) *to = 0; GIVE(34); }
    memcpy(to, t + k, (size_t)(72 - k));
    GIVE(0);
}
static void m_itoa(CPU* c) { const int m = I(3) == 10 && I(0) < 0; digits(c, m ? 0ull - (uint64_t)(int64_t)I(0) : U(0), m, P(char, 1), A(2), U(3)); }
static void m_ultoa(CPU* c) { digits(c, U(0), 0, P(char, 1), A(2), U(3)); }
static void m_i64toa(CPU* c) { const int m = I(3) == 10 && (int64_t)A(0) < 0; digits(c, m ? 0 - A(0) : A(0), m, P(char, 1), A(2), U(3)); }
static void m_ui64toa(CPU* c) { digits(c, A(0), 0, P(char, 1), A(2), U(3)); }
static size_t wide_length(const uint16_t* s) { size_t n = 0; while (s[n]) n++; return n; }
static void m_wcstombs(CPU* c) { const size_t n = narrow(NULL, 0, P(uint16_t, 1), ~0ull); if (A(0)) narrow(P(char, 0), A(2), P(uint16_t, 1), ~0ull); GIVE(n < A(2) || !A(0) ? n : A(2)); }
static void m_mbstowcs(CPU* c) { const size_t n = widen(NULL, 0, P(char, 1), ~0ull); if (A(0)) widen(P(uint16_t, 0), A(2), P(char, 1), ~0ull); GIVE(n < A(2) || !A(0) ? n : A(2)); }
static void m_wcstombs_s(CPU* c) { // (&done, to, room, from, most)
    const size_t n = narrow(NULL, 0, P(uint16_t, 3), ~0ull);
    if (A(1)) { if (n >= A(2) && A(4) != ~0ull) { *P(char, 1) = 0; GIVE(34); } narrow(P(char, 1), A(4) < A(2) ? A(4) + 1 : A(2), P(uint16_t, 3), ~0ull); }
    if (A(0)) wr64(A(0), (n < A(4) ? n : A(4)) + 1);
    GIVE(0);
}
static void m_mbstowcs_s(CPU* c) {
    const size_t n = widen(NULL, 0, P(char, 3), ~0ull);
    if (A(1)) { if (n >= A(2) && A(4) != ~0ull) { wr16(A(1), 0); GIVE(34); } widen(P(uint16_t, 1), A(4) < A(2) ? A(4) + 1 : A(2), P(char, 3), ~0ull); }
    if (A(0)) wr64(A(0), (n < A(4) ? n : A(4)) + 1);
    GIVE(0);
}
static void append(CPU* c, uint16_t* to, uint64_t room, const uint16_t* from, uint64_t most, size_t at) {
    size_t n = 0;
    while (n < most && from[n]) n++;
    if (at + n >= room) { if (most != ~0ull || !room) { if (room) *to = 0; GIVE(34); } GIVE(34); }
    memcpy(to + at, from, 2 * n), to[at + n] = 0;
    GIVE(0);
}
static void m_wcscat_s(CPU* c) { append(c, P(uint16_t, 0), A(1), P(uint16_t, 2), ~0ull, wide_length(P(uint16_t, 0))); }
static void m_wcsncat_s(CPU* c) { append(c, P(uint16_t, 0), A(1), P(uint16_t, 2), A(3), wide_length(P(uint16_t, 0))); }
static void m_wcsncpy_s(CPU* c) { append(c, P(uint16_t, 0), A(1), P(uint16_t, 2), A(3), 0); }
static void m_wcsncpy(CPU* c) { uint16_t *to = P(uint16_t, 0), *from = P(uint16_t, 1); size_t i = 0; for (; i < A(2) && from[i]; i++) to[i] = from[i]; for (; i < A(2); i++) to[i] = 0; GIVE(A(0)); }
static void m_wcsrchr(CPU* c) { const uint16_t *s = P(uint16_t, 0), *got = NULL; for (;; s++) { if (*s == (uint16_t)A(1)) got = s; if (!*s) break; } GIVE(PTR(got)); }
static void m_wcsstr(CPU* c) { const size_t n = wide_length(P(uint16_t, 1)); for (const uint16_t* s = P(uint16_t, 0);; s++) { size_t i = 0; while (i < n && s[i] == P(uint16_t, 1)[i]) i++; if (i == n) GIVE(PTR(s)); if (!*s) GIVE(0); } }
static void m_towupper(CPU* c) { const uint32_t x = U(0) & 0xffff; GIVE(x >= 'a' && x <= 'z' ? x - 32 : x); }
static void m_strrev(CPU* c) { char* s = P(char, 0); for (size_t i = 0, j = strlen(s); i + 1 < j; i++) { const char t = s[i]; s[i] = s[--j], s[j] = t; } GIVE(A(0)); }
static void m_strerror_s(CPU* c) { snprintf(P(char, 0), A(1), "%s", strerror(I(2))); GIVE(0); }
static void m_fdpcomp(CPU* c) { const float x = c->xmm[0].f32[0], y = c->xmm[1].f32[0]; GIVE(x < y ? 1 : x == y ? 2 : x > y ? 4 : 0); }
static void m_bsearch(CPU* c) { // (key, base, count, size, compare)
    const uint64_t key = A(0), base = A(1), size = A(3), by = A(4);
    uint64_t lo = 0, hi = A(2);
    while (lo < hi) { const uint64_t mid = (lo + hi) / 2; const int d = (int)call_guest(c, by, key, base + mid * size, 0, 0); if (!d) GIVE(base + mid * size); if (d < 0) hi = mid; else lo = mid + 1; }
    GIVE(0);
}
static void m_type_compare(CPU* c) { GIVE(A(0) == A(1) ? 0 : (uint32_t)strcmp(P(char, 0) + 9, P(char, 1) + 9)); } // (the mangled name is at 8, after a dot at 9)
static void m_create_locale(CPU* c) { static uint64_t one[8]; GIVE(PTR(one)); }
static void m_setlocale(CPU* c) { static char name[] = "C"; GIVE(PTR(name)); }
static void m_code_page(CPU* c) { GIVE(65001); }
static __thread struct tm date;
static void m_localtime64(CPU* c) { const time_t t = (time_t)rd64(A(0)); struct tm d; localtime_r(&t, &d); memcpy(&date, &d, 36); GIVE(PTR(&date)); }
static void m_localtime64_s(CPU* c) { const time_t t = (time_t)rd64(A(1)); struct tm d; localtime_r(&t, &d); memcpy(P(void, 0), &d, 36); GIVE(0); }
static void m_gmtime64_s(CPU* c) { const time_t t = (time_t)rd64(A(1)); struct tm d; gmtime_r(&t, &d); memcpy(P(void, 0), &d, 36); GIVE(0); }
static void m_mkgmtime64(CPU* c) { struct tm d = {0}; memcpy(&d, P(void, 0), 36); GIVE(timegm(&d)); }
static void m_strftime(CPU* c) { struct tm d = {0}; memcpy(&d, P(void, 3), 36); GIVE(strftime(P(char, 0), A(1), P(char, 2), &d)); }
static void m_asctime(CPU* c) { static __thread char s[32]; struct tm d = {0}; memcpy(&d, P(void, 0), 36); GIVE(PTR(asctime_r(&d, s))); }
static void m_lock_file(CPU* c) { flockfile(P(FILE, 0)); }
static void m_unlock_file(CPU* c) { funlockfile(P(FILE, 0)); }
static void m_stream_pointers(CPU* c) { GIVE(22); } // "not to be had": the C++ library's file buffer then has one of its own
static void m_exception_filter(CPU* c) { fprintf(stderr, "a fault in the start, code %#x\n", U(0)); GIVE(1); }

#define M(n) {#n, m_##n}
const Entry more_imports[] = {
    M(ConvertThreadToFiberEx), M(ConvertFiberToThread), M(CreateFiberEx), M(SwitchToFiber), M(DeleteFiber), M(GetLogicalProcessorInformationEx), M(GetSystemDirectoryW), M(GetSystemWindowsDirectoryW),
    M(GetVolumePathNameW), M(GetVolumeNameForVolumeMountPointW), M(GetDriveTypeW), M(GetDiskFreeSpaceExW), M(GetComputerNameA), M(GetUserNameA), M(GetUserGeoID), M(GetGeoInfoA), M(GetUserDefaultUILanguage),
    M(GetLocaleInfoEx), M(GetSystemPowerStatus), M(FileTimeToSystemTime), M(GetStdHandle), M(WriteConsoleA), {"SetConsoleTextAttribute", m_one}, M(FormatMessageA), {"K32GetProcessMemoryInfo", m_GetProcessMemoryInfo},
    M(RtlCaptureContext), M(BCryptGenRandom), M(CoCreateGuid), M(CoCreateInstance), {"CoInitializeEx", m_zero}, {"CoUninitialize", m_zero}, {"PropVariantClear", m_zero}, {"timeBeginPeriod", m_zero}, {"timeEndPeriod", m_zero},
    {"RegOpenKeyExA", m_registry}, {"RegCreateKeyExA", m_registry}, {"RegQueryValueExA", m_registry}, {"RegSetValueExA", m_registry}, {"RegCloseKey", m_zero}, {"CryptAcquireContextA", m_not_there}, {"CryptReleaseContext", m_one},
    {"CreateProcessA", m_not_there}, {"ReadDirectoryChangesW", m_not_there}, {"CancelIo", m_one}, {"SetFileAttributesW", m_one}, {"SetHandleInformation", m_one}, {"DeviceIoControl", m_not_there}, {"K32GetMappedFileNameW", m_not_there},
    {"__stdio_common_vsscanf", m_vsscanf}, {"__stdio_common_vfwprintf", m_vfwprintf}, {"_itoa_s", m_itoa}, {"_ultoa_s", m_ultoa}, {"_i64toa_s", m_i64toa}, {"_ui64toa_s", m_ui64toa}, M(wcstombs), M(mbstowcs), M(wcstombs_s),
    M(mbstowcs_s), M(wcscat_s), M(wcsncat_s), M(wcsncpy_s), M(wcsncpy), M(wcsrchr), M(wcsstr), M(towupper), {"_strrev", m_strrev}, M(strerror_s), {"_fdpcomp", m_fdpcomp}, M(bsearch), {"__std_type_info_compare", m_type_compare},
    {"_create_locale", m_create_locale}, M(setlocale), {"___lc_codepage_func", m_code_page}, {"getenv", m_zero}, {"system", m_zero}, {"_localtime64", m_localtime64}, {"_localtime64_s", m_localtime64_s}, {"_gmtime64_s", m_gmtime64_s},
    {"_mkgmtime64", m_mkgmtime64}, M(strftime), M(asctime), {"_lock_file", m_lock_file}, {"_unlock_file", m_unlock_file}, {"_get_stream_buffer_pointers", m_stream_pointers}, {"_seh_filter_exe", m_exception_filter}, {0}};
