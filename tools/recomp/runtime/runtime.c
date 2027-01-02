// Microsoft's C runtime (ucrt, vcruntime) and the little of its C++ library that is no template, as far as the game has asked for it.
#define _GNU_SOURCE
#include "windows.h"
#include <ctype.h>
#include <errno.h>
#include <malloc.h>
#include <time.h>
#include <unistd.h>

size_t narrow(char* out, size_t room, const uint16_t* in, size_t length) {
    size_t n = 0;
    for (size_t i = 0; i < length && (length != ~0ull || in[i]); i++) {
        uint32_t u = in[i];
        if (u >> 10 == 0x36 && i + 1 < length && in[i + 1] >> 10 == 0x37) u = 0x10000 + ((u & 1023) << 10 | (in[++i] & 1023));
        char b[4];
        const int k = u < 0x80 ? 1 : u < 0x800 ? 2 : u < 0x10000 ? 3 : 4;
        if (k == 1) b[0] = (char)u;
        else for (int j = k - 1; j >= 0; j--, u >>= 6) b[j] = (char)(j ? 0x80 | (u & 63) : (0xf00 >> k & 0xff) | u);
        if (n + (size_t)k < room) memcpy(out + n, b, (size_t)k);
        else if (room) room = n + 1; // (cut off between characters)
        n += (size_t)k;
    }
    if (room) out[n < room ? n : room - 1] = 0;
    return n;
}
size_t widen(uint16_t* out, size_t room, const char* in, size_t length) {
    size_t n = 0;
    const uint8_t* s = (const uint8_t*)in;
    for (size_t i = 0; i < length && (length != ~0ull || s[i]);) {
        uint32_t u = s[i++];
        const int more = u >> 5 == 6 ? 1 : u >> 4 == 14 ? 2 : u >> 3 == 30 ? 3 : 0;
        if (more) u &= 63u >> more;
        else if (u > 127) u = 0xfffd;
        for (int j = 0; j < more; j++) { if (i >= length || s[i] >> 6 != 2) { u = 0xfffd; break; } u = u << 6 | (s[i++] & 63); }
        if (u > 0xffff) { if (n + 1 < room) out[n] = (uint16_t)(0xd7c0 + (u >> 10)); n++; u = 0xdc00 | (u & 1023); }
        if (n + 1 < room) out[n] = (uint16_t)u;
        n++;
    }
    if (room) out[n < room ? n : room - 1] = 0;
    return n;
}

// printf: each part is given to the C library's own, with Windows' sizes (long is 32 bits, wchar_t 16) put in its words.
int format(CPU* c, char* out, size_t room, const char* f, const uint64_t* args) {
    size_t n = 0;
    #define PUT(p, k) do { const char* _p = (p); const size_t _k = (k); for (size_t _i = 0; _i < _k; _i++, n++) if (n + 1 < room) out[n] = _p[_i]; } while (0)
    while (*f) {
        if (*f != '%') { PUT(f, 1); f++; continue; }
        char how[48] = "%";
        size_t h = 1;
        f++;
        while (*f && strchr("-+ #0", *f)) { if (h < 8) how[h++] = *f; f++; }
        int wide = 0, exact = -1;
        if (*f == '*') { wide = (int)*args++; f++; if (wide < 0) { how[h++] = '-'; wide = -wide; } } else while (isdigit((uint8_t)*f)) wide = wide * 10 + *f++ - '0';
        if (*f == '.') { f++; exact = 0; if (*f == '*') { exact = (int)*args++; f++; } else while (isdigit((uint8_t)*f)) exact = exact * 10 + *f++ - '0'; }
        if (wide) h += (size_t)sprintf(how + h, "%d", wide);
        if (exact >= 0) h += (size_t)sprintf(how + h, ".%d", exact);
        int size = 4, is_wide = 0;
        if (!strncmp(f, "I64", 3)) size = 8, f += 3; else if (!strncmp(f, "I32", 3)) f += 3; else if (!strncmp(f, "ll", 2)) size = 8, f += 2; else if (!strncmp(f, "hh", 2)) size = 1, f += 2;
        else if (*f == 'h') size = 2, is_wide = -1, f++; else if (*f == 'l' || *f == 'w') is_wide = 1, f++; else if (*f && strchr("zjtI", *f)) size = 8, f++; else if (*f == 'L') f++;
        const char k = *f;
        if (!k) break;
        f++;
        char small[512], *big = NULL, *text = small;
        int got = 0;
        if (k == '%') { PUT("%", 1); continue; }
        #define WRITE(...) do { got = snprintf(small, sizeof small, how, __VA_ARGS__); if (got >= (int)sizeof small) { big = malloc((size_t)got + 1); snprintf(big, (size_t)got + 1, how, __VA_ARGS__); text = big; } } while (0)
        if (strchr("diuxXoc", k) && !(k == 'c' && is_wide > 0)) {
            const uint64_t v = *args++;
            if (k == 'c') { how[h++] = 'c'; how[h] = 0; WRITE((int)(uint8_t)v); }
            else {
                how[h++] = 'l', how[h++] = 'l', how[h++] = k, how[h] = 0;
                const int sign = k == 'd' || k == 'i';
                WRITE(size == 8 ? (long long)v : size == 4 ? (sign ? (long long)(int32_t)v : (long long)(uint32_t)v) : size == 2 ? (sign ? (long long)(int16_t)v : (long long)(uint16_t)v) : (sign ? (long long)(int8_t)v : (long long)(uint8_t)v));
            }
        } else if (strchr("aAeEfFgG", k)) { double v; memcpy(&v, args++, 8); how[h++] = k, how[h] = 0; WRITE(v); }
        else if (k == 'p') { got = snprintf(small, sizeof small, "%016lX", *args++); }
        else if (strchr("sScC", k)) {
            const uint64_t v = *args++;
            const int w = is_wide > 0 || (!is_wide && (k == 'S' || k == 'C'));
            char* made = NULL;
            const uint16_t one[2] = {(uint16_t)v, 0};
            if (w && v) {
                const uint16_t* s = k == 'c' || k == 'C' ? one : (const uint16_t*)v;
                size_t m = 0;
                while ((exact < 0 || m < (size_t)exact) && s[m]) m++;
                const size_t all = narrow(NULL, 0, s, m);
                made = malloc(all + 1), narrow(made, all + 1, s, m);
            }
            how[h++] = 's', how[h] = 0;
            WRITE(w && v ? made : v ? (const char*)v : "(null)");
            free(made);
        } else stop(c, "a printf format that is not known", (uint8_t)k);
        PUT(text, (size_t)got);
        free(big);
    }
    if (room) out[n < room ? n : room - 1] = 0;
    return (int)n;
}
int format_wide(CPU* c, uint16_t* out, size_t room, const uint16_t* f, const uint64_t* args) {
    char how[4096];
    narrow(how, sizeof how, f, ~0ull);
    for (char* s = how; (s = strchr(s, '%')); ) { // (%s is a wide one here, and %S a narrow one)
        s++;
        while (*s && strchr("-+ #0123456789.*", *s)) s++;
        if (*s == 's') *s = 'S'; else if (*s == 'S') *s = 's';
        if (*s) s++;
    }
    const int all = format(c, NULL, 0, how, args);
    char* t = malloc((size_t)all + 1);
    format(c, t, (size_t)all + 1, how, args);
    const size_t n = widen(out, room, t, ~0ull);
    free(t);
    return (int)n;
}
// (options, out, room, format, locale, args). Without "standard" (2) in the options, what does not fit gives -1.
static uint64_t cut(uint64_t options, int all, uint64_t room) { return (uint64_t)(int64_t)(!(options & 2) && room && (uint64_t)all >= room ? -1 : all); }
static void r_vsprintf(CPU* c) { const int n = format(c, P(char, 1), A(1) ? A(2) : 0, P(char, 3), P(uint64_t, 5)); GIVE((uint32_t)cut(A(0), n, A(2))); }
static void r_vswprintf(CPU* c) { const int n = format_wide(c, P(uint16_t, 1), A(1) ? A(2) : 0, P(uint16_t, 3), P(uint64_t, 5)); GIVE((uint32_t)cut(A(0), n, A(2))); }
static void r_vsnprintf_s(CPU* c) { // (options, out, room, most, format, locale, args)
    const uint64_t room = A(3) < A(2) ? A(3) + 1 : A(2);
    const int n = format(c, P(char, 1), room, P(char, 4), P(uint64_t, 6));
    GIVE((uint32_t)((uint64_t)n >= room ? -1 : n));
}
static void r_vfprintf(CPU* c) { // (options, file, format, locale, args)
    const int n = format(c, NULL, 0, P(char, 2), P(uint64_t, 4));
    char* t = malloc((size_t)n + 1);
    format(c, t, (size_t)n + 1, P(char, 2), P(uint64_t, 4));
    fwrite(t, 1, (size_t)n, P(FILE, 1));
    free(t);
    GIVE((uint32_t)n);
}

// ---- Start and end
static int argument_count = 1;
static char hmd[] = "-HmdEnable", hmd_on[] = "true"; // (the game changes them where they are)
static char* arguments[] = {program_path, hmd, hmd_on, NULL};
static char** argument_list = arguments;
static char* environment[] = {"OS=Windows_NT", "USERNAME=player", NULL};
static int commit_mode;
static __thread int error_number;
static void r_zero(CPU* c) { GIVE(0); }
static void r_initterm(CPU* c) { const uint64_t to = A(1); for (uint64_t at = A(0); at < to; at += 8) if (rd64(at)) call_guest(c, rd64(at), 0, 0, 0, 0); GIVE(0); }
static void r_initterm_e(CPU* c) {
    const uint64_t to = A(1);
    for (uint64_t at = A(0); at < to; at += 8) if (rd64(at)) { const uint32_t bad = (uint32_t)call_guest(c, rd64(at), 0, 0, 0, 0); if (bad) GIVE(bad); }
    GIVE(0);
}
static void r_argc(CPU* c) { argument_count = vr_wanted() ? 3 : 1, arguments[argument_count] = NULL; GIVE(PTR(&argument_count)); }
static void r_argv(CPU* c) { GIVE(PTR(&argument_list)); }
static void r_environ(CPU* c) { GIVE(PTR(environment)); }
static void r_commode(CPU* c) { GIVE(PTR(&commit_mode)); }
static void r_errno(CPU* c) { GIVE(PTR(&error_number)); }
static void r_exit(CPU* c) { fprintf(stderr, "the game ends, code %d\n", I(0)); fflush(NULL); _exit(I(0) & 255); } // (what it registered for its end is not run)
static void r_abort(CPU* c) { stop(c, "abort", rd64(c->rsp)); }
static void r_wassert(CPU* c) { char s[512], f[512]; narrow(s, 512, P(uint16_t, 0), ~0ull), narrow(f, 512, P(uint16_t, 1), ~0ull); fprintf(stderr, "assert: %s, %s:%u\n", s, f, U(2)); stop(c, "assert", rd64(c->rsp)); }
static void r_beginthreadex(CPU* c) { GIVE(start_thread(A(2), A(3), U(4), P(uint32_t, 5))); }

// ---- Memory
static uint64_t some(uint64_t n) { return n ? n : 1; }
static void given(CPU* c, void* p, uint64_t size) { memory_taken(c, p, size); GIVE(PTR(p)); }
static void r_malloc(CPU* c) { given(c, malloc(some(A(0))), A(0)); }
static void r_calloc(CPU* c) { given(c, calloc(some(A(0)), some(A(1))), A(0) * A(1)); }
static void r_realloc(CPU* c) { memory_back(P(void, 0), 0); if (A(0) && !A(1)) { free(P(void, 0)); GIVE(0); } given(c, realloc(P(void, 0), some(A(1))), A(1)); }
static void r_free(CPU* c) { memory_back(P(void, 0), 0); free(P(void, 0)); }
static void r_aligned_malloc(CPU* c) { given(c, memalign(A(1) < 16 ? 16 : A(1), some(A(0))), A(0)); }
static void r_aligned_realloc(CPU* c) {
    void* was = P(void, 0);
    if (was && !A(1)) { r_free(c); GIVE(0); }
    void* p = memalign(A(2) < 16 ? 16 : A(2), some(A(1)));
    if (was && p) { const size_t had = malloc_usable_size(was); memcpy(p, was, had < A(1) ? had : A(1)); r_free(c); }
    given(c, p, A(1));
}
static void r_memmove(CPU* c) { memmove(P(void, 0), P(void, 1), A(2)); GIVE(A(0)); }
static void r_memset(CPU* c) { memset(P(void, 0), I(1), A(2)); GIVE(A(0)); }
static void r_memcmp(CPU* c) { GIVE((uint32_t)memcmp(P(void, 0), P(void, 1), A(2))); }
static void r_memchr(CPU* c) { GIVE(PTR(memchr(P(void, 0), I(1), A(2)))); }

// ---- Strings
#define NUMBER(name, call) static void r_##name(CPU* c) { GIVE((uint32_t)(call)); }
#define ADDRESS(name, call) static void r_##name(CPU* c) { GIVE(PTR(call)); }
#define S(n) P(char, n)
NUMBER(strcmp, strcmp(S(0), S(1))) NUMBER(strncmp, strncmp(S(0), S(1), A(2))) NUMBER(stricmp, strcasecmp(S(0), S(1))) NUMBER(strnicmp, strncasecmp(S(0), S(1), A(2)))
ADDRESS(strchr, strchr(S(0), I(1))) ADDRESS(strrchr, strrchr(S(0), I(1))) ADDRESS(strstr, strstr(S(0), S(1))) ADDRESS(strcpy, strcpy(S(0), S(1))) ADDRESS(strncpy, strncpy(S(0), S(1), A(2)))
ADDRESS(strncat, strncat(S(0), S(1), A(2))) ADDRESS(strpbrk, strpbrk(S(0), S(1))) ADDRESS(strtok, strtok(S(0), S(1))) ADDRESS(strdup, strdup(S(0)))
static void r_strlen(CPU* c) { GIVE(strlen(S(0))); }
static void r_strnlen(CPU* c) { GIVE(strnlen(S(0), A(1))); }
static void r_strspn(CPU* c) { GIVE(strspn(S(0), S(1))); }
static void r_strcspn(CPU* c) { GIVE(strcspn(S(0), S(1))); }
static uint32_t ascii(int ch) { return ch >= 0 && ch < 128 ? (uint32_t)ch : 0; }
NUMBER(tolower, I(0) >= 'A' && I(0) <= 'Z' ? I(0) + 32 : I(0)) NUMBER(toupper, I(0) >= 'a' && I(0) <= 'z' ? I(0) - 32 : I(0))
NUMBER(isalpha, isalpha(ascii(I(0)))) NUMBER(isspace, isspace(ascii(I(0)))) NUMBER(isdigit, isdigit(ascii(I(0)))) NUMBER(isupper, isupper(ascii(I(0)))) NUMBER(isprint, isprint(ascii(I(0)))) NUMBER(isxdigit, isxdigit(ascii(I(0))))
static void r_strlwr(CPU* c) { for (char* s = S(0); *s; s++) if (*s >= 'A' && *s <= 'Z') *s += 32; GIVE(A(0)); }
static void r_strupr(CPU* c) { for (char* s = S(0); *s; s++) if (*s >= 'a' && *s <= 'z') *s -= 32; GIVE(A(0)); }
static void r_strcpy_s(CPU* c) { const size_t n = strlen(S(2)); if (n >= A(1)) { if (A(1)) *S(0) = 0; GIVE(34); } memcpy(S(0), S(2), n + 1); GIVE(0); }
static void r_strcat_s(CPU* c) { const size_t a = strnlen(S(0), A(1)), n = strlen(S(2)); if (a + n >= A(1)) { if (A(1)) *S(0) = 0; GIVE(34); } memcpy(S(0) + a, S(2), n + 1); GIVE(0); }
static void r_strncpy_s(CPU* c) {
    size_t n = A(3) == ~0ull ? strlen(S(2)) : strnlen(S(2), A(3));
    int cut = 0;
    if (n >= A(1)) { if (A(3) != ~0ull) { if (A(1)) *S(0) = 0; GIVE(34); } n = A(1) - 1, cut = 80; }
    memcpy(S(0), S(2), n), S(0)[n] = 0;
    GIVE(cut);
}
static size_t wide_length(const uint16_t* s) { size_t n = 0; while (s[n]) n++; return n; }
static void r_wcslen(CPU* c) { GIVE(wide_length(P(uint16_t, 0))); }
static int wide_compare(const uint16_t* a, const uint16_t* b, uint64_t n, int fold) {
    for (; n; n--, a++, b++) {
        uint32_t x = *a, y = *b;
        if (fold) x += x - 'A' < 26 ? 32 : 0, y += y - 'A' < 26 ? 32 : 0;
        if (x != y || !x) return x < y ? -1 : x > y;
    }
    return 0;
}
NUMBER(wcscmp, wide_compare(P(uint16_t, 0), P(uint16_t, 1), ~0ull, 0)) NUMBER(wcsncmp, wide_compare(P(uint16_t, 0), P(uint16_t, 1), A(2), 0))
NUMBER(wcsicmp, wide_compare(P(uint16_t, 0), P(uint16_t, 1), ~0ull, 1)) NUMBER(wcsnicmp, wide_compare(P(uint16_t, 0), P(uint16_t, 1), A(2), 1))
static void r_wcscpy(CPU* c) { memcpy(P(void, 0), P(void, 1), 2 * wide_length(P(uint16_t, 1)) + 2); GIVE(A(0)); }
static void r_wcscpy_s(CPU* c) { const size_t n = wide_length(P(uint16_t, 2)); if (n >= A(1)) { if (A(1)) wr16(A(0), 0); GIVE(34); } memcpy(P(void, 0), P(void, 2), 2 * n + 2); GIVE(0); }

// ---- Numbers. Windows' long is 32 bits: what does not fit is its largest.
static void r_strtol(CPU* c) { const long v = strtol(S(0), P(char*, 1), I(2)); GIVE((uint32_t)(v > INT32_MAX ? INT32_MAX : v < INT32_MIN ? INT32_MIN : v)); }
static void r_strtoul(CPU* c) { const unsigned long v = strtoul(S(0), P(char*, 1), I(2)); GIVE(v > UINT32_MAX && *S(0) != '-' ? UINT32_MAX : (uint32_t)v); }
static void r_strtoull(CPU* c) { GIVE(strtoull(S(0), P(char*, 1), I(2))); }
static void r_strtoll(CPU* c) { GIVE(strtoll(S(0), P(char*, 1), I(2))); }
NUMBER(atoi, strtol(S(0), NULL, 10))
static void r_atoll(CPU* c) { GIVE(strtoll(S(0), NULL, 10)); }
static void r_atof(CPU* c) { c->xmm[0].f64[0] = strtod(S(0), NULL); c->xmm[0].u64[1] = 0; }
static void r_strtod(CPU* c) { c->xmm[0].f64[0] = strtod(S(0), P(char*, 1)); c->xmm[0].u64[1] = 0; }
static void r_strtof(CPU* c) { const float v = strtof(S(0), P(char*, 1)); memset(&c->xmm[0], 0, 16); c->xmm[0].f32[0] = v; }
#define F1(n) static void r_##n(CPU* c) { const float v = n(c->xmm[0].f32[0]); memset(&c->xmm[0], 0, 16); c->xmm[0].f32[0] = v; }
#define F2(n) static void r_##n(CPU* c) { const float v = n(c->xmm[0].f32[0], c->xmm[1].f32[0]); memset(&c->xmm[0], 0, 16); c->xmm[0].f32[0] = v; }
#define D1(n) static void r_##n(CPU* c) { c->xmm[0].f64[0] = n(c->xmm[0].f64[0]); c->xmm[0].u64[1] = 0; }
#define D2(n) static void r_##n(CPU* c) { c->xmm[0].f64[0] = n(c->xmm[0].f64[0], c->xmm[1].f64[0]); c->xmm[0].u64[1] = 0; }
F2(atan2f) F2(powf) F2(fmodf) F1(atanf) F1(acosf) F1(asinf) F1(exp2f) F1(cosf) F1(sinf) F1(tanf) F1(expf) F1(logf) F1(log2f) F1(log10f) F1(sqrtf) F1(floorf) F1(ceilf) F1(roundf)
D2(pow) D1(round) D1(exp2) D1(sqrt) D1(floor) D1(log2) D1(log) D1(exp) D1(cos) D1(log10)
NUMBER(lroundf, lroundf(c->xmm[0].f32[0]))
static void r_ldexp(CPU* c) { c->xmm[0].f64[0] = ldexp(c->xmm[0].f64[0], I(1)); }
static void r_frexp(CPU* c) { c->xmm[0].f64[0] = frexp(c->xmm[0].f64[0], P(int, 1)); }
static uint32_t class_of(int k) { return (uint32_t)(k == FP_NAN ? 2 : k == FP_INFINITE ? 1 : k == FP_ZERO ? 0 : k == FP_SUBNORMAL ? -2 : -1); }
static void r_fdclass(CPU* c) { GIVE(class_of(fpclassify(c->xmm[0].f32[0]))); }
static void r_dclass(CPU* c) { GIVE(class_of(fpclassify(c->xmm[0].f64[0]))); }
static void r_fdsign(CPU* c) { GIVE(c->xmm[0].u32[0] >> 31 << 15); }

// ---- Time, chance, order
uint64_t clock_now(void);
static void r_time64(CPU* c) { const int64_t t = (int64_t)(clock_now() / 10000000); if (A(0)) wr64(A(0), (uint64_t)t); GIVE(t); }
static void r_clock(CPU* c) { GIVE((uint32_t)(clock() / (CLOCKS_PER_SEC / 1000))); }
static __thread uint32_t chance = 1;
static void r_rand(CPU* c) { chance = chance * 214013 + 2531011; GIVE(chance >> 16 & 32767); }
static __thread struct { CPU* c; uint64_t by; } comparing;
static int compare(const void* a, const void* b) { return (int)call_guest(comparing.c, comparing.by, PTR(a), PTR(b), 0, 0); }
static void r_qsort(CPU* c) { const __typeof__(comparing) was = comparing; const uint64_t rsp = c->rsp; comparing.c = c, comparing.by = A(3); qsort(P(void, 0), A(1), A(2), compare); comparing = was; c->rsp = rsp; }

// ---- The C++ library's locks
static void r_mtx_init(CPU* c) { memset(P(void, 0), 0, 24); }
static void r_mtx_lock(CPU* c) { lock_enter(A(0)); GIVE(0); }
static void r_mtx_unlock(CPU* c) { lock_leave(A(0)); GIVE(0); }
static void r_mtx_trylock(CPU* c) { GIVE(lock_try(A(0)) ? 0 : 3); }
static void r_thread_id(CPU* c) { GIVE(thread_number); }
static void r_iob(CPU* c) { GIVE(PTR(U(0) == 0 ? stdin : U(0) == 1 ? stdout : stderr)); }
static void r_fflush(CPU* c) { GIVE((uint32_t)fflush(P(FILE, 0))); }

#define R(n) {#n, r_##n}
const Entry runtime_imports[] = {
    {"__stdio_common_vsprintf", r_vsprintf}, {"__stdio_common_vsprintf_s", r_vsprintf}, {"__stdio_common_vswprintf", r_vswprintf}, {"__stdio_common_vswprintf_s", r_vswprintf},
    {"__stdio_common_vsnprintf_s", r_vsnprintf_s}, {"__stdio_common_vfprintf", r_vfprintf}, {"__acrt_iob_func", r_iob}, R(fflush),
    {"_set_app_type", r_zero}, {"_set_new_mode", r_zero}, {"_set_fmode", r_zero}, {"__setusermatherr", r_zero}, {"_configure_narrow_argv", r_zero}, {"_initialize_narrow_environment", r_zero},
    {"_configthreadlocale", r_zero}, {"_initialize_onexit_table", r_zero}, {"_register_onexit_function", r_zero}, {"_crt_atexit", r_zero}, {"_register_thread_local_exe_atexit_callback", r_zero},
    {"_set_purecall_handler", r_zero}, {"_cexit", r_zero}, {"_c_exit", r_zero}, {"_initterm", r_initterm}, {"_initterm_e", r_initterm_e}, {"__p___argc", r_argc}, {"__p___argv", r_argv},
    {"_get_initial_narrow_environment", r_environ}, {"__p__commode", r_commode}, {"_errno", r_errno}, R(exit), {"_exit", r_exit}, R(abort), {"terminate", r_abort}, {"_purecall", r_abort},
    {"_invoke_watson", r_abort}, {"_wassert", r_wassert}, {"_beginthreadex", r_beginthreadex}, R(malloc), R(calloc), R(realloc), R(free), {"_aligned_malloc", r_aligned_malloc},
    {"_aligned_free", r_free}, {"_aligned_realloc", r_aligned_realloc}, R(memmove), {"memcpy", r_memmove}, R(memset), R(memcmp), R(memchr), R(strcmp), R(strncmp), {"_stricmp", r_stricmp},
    {"_strnicmp", r_strnicmp}, R(strchr), R(strrchr), R(strstr), R(strcpy), R(strncpy), R(strncat), R(strpbrk), R(strtok), {"_strdup", r_strdup}, R(strlen), R(strnlen), R(strspn), R(strcspn),
    R(tolower), R(toupper), R(isalpha), R(isspace), R(isdigit), R(isupper), R(isprint), R(isxdigit), {"_strlwr", r_strlwr}, {"_strupr", r_strupr}, R(strcpy_s), R(strcat_s), R(strncpy_s),
    R(wcslen), R(wcscmp), R(wcsncmp), {"_wcsicmp", r_wcsicmp}, {"_wcsnicmp", r_wcsnicmp}, R(wcscpy), R(wcscpy_s), R(strtol), R(strtoul), R(strtoull), {"_strtoui64_l", r_strtoull}, {"_strtoi64_l", r_strtoll},
    R(atoi), {"_atoi64", r_atoll}, R(atof), {"_strtod_l", r_strtod}, R(strtof), R(atan2f), R(powf), R(fmodf), R(atanf), R(acosf), R(asinf), R(exp2f), R(cosf), R(sinf), R(tanf), R(expf), R(logf),
    R(log2f), R(log10f), R(sqrtf), R(floorf), R(ceilf), R(roundf), R(pow), R(round), R(exp2), R(sqrt), R(floor), R(log2), R(log), R(exp), R(cos), R(log10), R(lroundf), R(ldexp), R(frexp),
    {"_fdclass", r_fdclass}, {"_dclass", r_dclass}, {"_fdsign", r_fdsign}, {"_time64", r_time64}, R(clock), R(rand), R(qsort), {"_Mtx_init_in_situ", r_mtx_init}, {"_Mtx_lock", r_mtx_lock},
    {"_Mtx_unlock", r_mtx_unlock}, {"_Mtx_trylock", r_mtx_trylock}, {"_Thrd_id", r_thread_id}, {0}};

Import* find_import(const char* name) {
    for (const Entry* e = kernel_imports; e->name; e++) if (!strcmp(e->name, name)) return e->does;
    for (const Entry* e = runtime_imports; e->name; e++) if (!strcmp(e->name, name)) return e->does;
    for (const Entry* e = file_imports; e->name; e++) if (!strcmp(e->name, name)) return e->does;
    for (const Entry* e = window_imports; e->name; e++) if (!strcmp(e->name, name)) return e->does;
    for (const Entry* e = steam_imports; e->name; e++) if (!strcmp(e->name, name)) return e->does;
    for (const Entry* e = more_imports; e->name; e++) if (!strcmp(e->name, name)) return e->does;
    for (const Entry* e = cpp_imports; e->name; e++) if (!strcmp(e->name, name)) return e->does;
    Import* v = find_vulkan(name);
    return v ? v : find_slot(name);
}
uint64_t import_data(const char* name) { return cpp_data(name); }
