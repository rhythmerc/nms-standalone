// Microsoft's C++ library (MSVCP140), what of it the game takes from outside: locales, stream buffers, streams. Their objects are shared with
// code in the game itself, so each is laid out as in Microsoft's published source (github.com/microsoft/STL). There is one locale here: "C".
#define _GNU_SOURCE
#include "windows.h"
#include <stddef.h>
#include <time.h>

static uint64_t entry(const char* name) { return import_named("MSVCP140.dll", name, 0); }
static void* some(size_t n) { void* p = calloc(1, n); if (!p) abort(); return p; }

// ---- Facets and locales
typedef struct { uint64_t* does; uint32_t refs, _pad; } Facet;
typedef struct { char* text; uint64_t none; } Yarn;
typedef struct { Facet is; Facet** facets; uint64_t count; int32_t categories; uint8_t transparent; Yarn name; } Locale;     // locale::_Locimp
typedef struct { uint64_t _0; Locale* is; } LocaleRef;                                                                         // locale
typedef struct { Facet is; uint32_t page; const int16_t* kinds; int32_t own; uint16_t* name; } Letters;                        // ctype<char>
typedef struct { uint64_t lock; Yarn names[4], was, now; } LocaleInfo;                                                         // _Locinfo
_Static_assert(offsetof(Locale, categories) == 0x20 && offsetof(Locale, name) == 0x28 && offsetof(LocaleInfo, now) == 0x58 && offsetof(Letters, kinds) == 0x18, "layout");
static uint64_t codecvt_id, ctype_id, collate_id, last_id, facet_does[4], base_does[4], letters_does[12], codes_does[12], buffer_does[16], stream_does[2];
static Locale* global;
static uint64_t lock[5];
static int16_t kinds[256];

static void set_yarn(Yarn* y, const char* s) { free(y->text); y->text = s ? strdup(s) : NULL; }
static void hold(Facet* f) { __atomic_add_fetch(&f->refs, 1, __ATOMIC_ACQ_REL); }
static Facet* let_go(Facet* f) { return __atomic_sub_fetch(&f->refs, 1, __ATOMIC_ACQ_REL) ? NULL : f; }
static Locale* new_locale(int transparent) {
    Locale* l = some(sizeof *l);
    l->is.does = facet_does, l->is.refs = 1, l->transparent = transparent != 0;
    set_yarn(&l->name, "*");
    return l;
}
static Locale* start_locale(int keep) {
    lock_enter(PTR(lock));
    if (!global) { global = new_locale(0); global->categories = 0x3f; set_yarn(&global->name, "C"); hold(&global->is); }
    if (keep) hold(&global->is);
    lock_leave(PTR(lock));
    return global;
}
static void c_facet(CPU* c) { Facet* f = P(Facet, 0); f->does = facet_does, f->refs = (uint32_t)A(1); GIVE(A(0)); }
static void c_facet_hold(CPU* c) { hold(P(Facet, 0)); }
static void c_facet_let_go(CPU* c) { GIVE(PTR(let_go(P(Facet, 0)))); }
static void c_facet_end(CPU* c) { if (I(1) & 1) free(P(void, 0)); GIVE(A(0)); } // (a locale's own facets are left: none goes away before the game does)
static void c_global(CPU* c) { GIVE(PTR(global)); }
static void c_locale_init(CPU* c) { GIVE(PTR(start_locale(I(0) & 255))); }
static void c_new_locale(CPU* c) { GIVE(PTR(new_locale(I(0) & 255))); }
static void c_make_locale(CPU* c) { // (its facets are made when they are asked for, by _Getcat)
    Locale* l = P(Locale, 2);
    const LocaleInfo* i = P(LocaleInfo, 0);
    l->categories |= I(1);
    set_yarn(&l->name, i->now.text ? i->now.text : "C");
    GIVE(A(2));
}
static void info(LocaleInfo* i, const char* name) { memset(i, 0, sizeof *i); lock_enter(PTR(lock)); set_yarn(&i->was, "C"), set_yarn(&i->now, name && *name ? name : "C"); }
static void c_info(CPU* c) { info(P(LocaleInfo, 0), P(char, 1)); GIVE(A(0)); }
static void c_info_of(CPU* c) { info(P(LocaleInfo, 0), P(char, 2)); GIVE(A(0)); }
static void c_info_end(CPU* c) { LocaleInfo* i = P(LocaleInfo, 0); for (int k = 0; k < 4; k++) free(i->names[k].text); free(i->was.text), free(i->now.text); lock_leave(PTR(lock)); }
static void c_yarn_set(CPU* c) { set_yarn(P(Yarn, 0), P(char, 1)); GIVE(A(0)); }
static void c_lockit(CPU* c) { lock_enter(PTR(lock)); GIVE(A(0)); }
static void c_unlockit(CPU* c) { lock_leave(PTR(lock)); }

// ctype<char>
static void c_letters(CPU* c) {
    if (A(0) && !rd64(A(0))) {
        Letters* l = some(sizeof *l);
        l->is.does = letters_does, l->kinds = kinds;
        wr64(A(0), PTR(l));
    }
    GIVE(2);
}
static uint8_t lower(uint8_t x) { return x >= 'A' && x <= 'Z' ? x + 32 : x; }
static uint8_t upper(uint8_t x) { return x >= 'a' && x <= 'z' ? x - 32 : x; }
static void c_lower(CPU* c) { GIVE(lower((uint8_t)A(1))); }
static void c_upper(CPU* c) { GIVE(upper((uint8_t)A(1))); }
static void c_lower_all(CPU* c) { for (uint8_t* p = P(uint8_t, 1); p < P(uint8_t, 2); p++) *p = lower(*p); GIVE(A(2)); }
static void c_upper_all(CPU* c) { for (uint8_t* p = P(uint8_t, 1); p < P(uint8_t, 2); p++) *p = upper(*p); GIVE(A(2)); }
static void c_same(CPU* c) { GIVE((uint8_t)A(1)); }
static void c_widen_all(CPU* c) { memcpy(P(void, 3), P(void, 1), A(2) - A(1)); GIVE(A(2)); }
static void c_narrow_all(CPU* c) { memcpy(P(void, 4), P(void, 1), A(2) - A(1)); GIVE(A(2)); }

// codecvt<char, char>: changes nothing (3: "noconv")
static void c_codes(CPU* c) { if (A(0) && !rd64(A(0))) { Facet* f = some(sizeof *f); f->does = codes_does; wr64(A(0), PTR(f)); } GIVE(2); }
static void c_yes(CPU* c) { GIVE(1); }
static void c_zero(CPU* c) { GIVE(0); }
static void c_nothing(CPU* c) { (void)c; }
static void c_convert(CPU* c) { wr64(A(4), A(2)), wr64(A(7), A(5)); GIVE(3); } // (this, state, first, last, &mid, first, last, &mid)
static void c_unshift(CPU* c) { wr64(A(4), A(2)); GIVE(3); }
static void c_length(CPU* c) { const uint64_t n = A(3) - A(2); GIVE((uint32_t)(n < A(4) ? n : A(4))); }

// ---- Stream buffers
typedef struct { uint64_t* does; char *get_first, *put_first, **get_first_at, **put_first_at, *get, *put, **get_at, **put_at; int32_t get_left, put_left, *get_left_at, *put_left_at; LocaleRef* locale; } Buffer;
_Static_assert(offsetof(Buffer, get_left) == 72 && offsetof(Buffer, locale) == 96, "layout");
enum { END, LOCK, UNLOCK, OVERFLOW, PUTBACK, SHOW, UNDERFLOW, UFLOW, GET_MANY, PUT_MANY, SEEK_OFF, SEEK_POS, SET_BUFFER, SYNC, IMBUE };
static uint64_t does(CPU* c, Buffer* b, int what, uint64_t x, uint64_t y) { return call_guest(c, b->does[what], PTR(b), x, y, 0); }
static LocaleRef* new_ref(void) { LocaleRef* r = some(sizeof *r); r->is = start_locale(1); return r; }
static void own_buffers(Buffer* b) {
    b->get_first_at = &b->get_first, b->put_first_at = &b->put_first, b->get_at = &b->get, b->put_at = &b->put, b->get_left_at = &b->get_left, b->put_left_at = &b->put_left;
    b->get_first = b->put_first = b->get = b->put = NULL, b->get_left = b->put_left = 0;
}
static int can_get(const Buffer* b) { return *b->get_at ? *b->get_left_at : 0; }
static int can_put(const Buffer* b) { return *b->put_at ? *b->put_left_at : 0; }
static void c_buffer(CPU* c) { Buffer* b = P(Buffer, 0); memset(b, 0, sizeof *b); b->does = buffer_does, b->locale = new_ref(); own_buffers(b); GIVE(A(0)); }
static void end_buffer(Buffer* b) { b->does = buffer_does; if (b->locale) { let_go(&b->locale->is->is); free(b->locale); b->locale = NULL; } }
static void c_buffer_end(CPU* c) { end_buffer(P(Buffer, 0)); }
static void c_buffer_delete(CPU* c) { end_buffer(P(Buffer, 0)); if (I(1) & 1) free(P(void, 0)); GIVE(A(0)); }
static void c_buffer_init(CPU* c) { own_buffers(P(Buffer, 0)); }
static void c_buffer_init_with(CPU* c) { // (get first, get next, get count, put first, put next, put count)
    Buffer* b = P(Buffer, 0);
    b->get_first_at = P(char*, 1), b->get_at = P(char*, 2), b->get_left_at = P(int32_t, 3), b->put_first_at = P(char*, 4), b->put_at = P(char*, 5), b->put_left_at = P(int32_t, 6);
}
static void c_getloc(CPU* c) { LocaleRef* to = P(LocaleRef, 1); to->is = P(Buffer, 0)->locale->is; hold(&to->is->is); GIVE(A(1)); }
static void c_get_step(CPU* c) { Buffer* b = P(Buffer, 0); --*b->get_left_at; GIVE(PTR((*b->get_at)++)); }
static void c_put_step(CPU* c) { Buffer* b = P(Buffer, 0); --*b->put_left_at; GIVE(PTR((*b->put_at)++)); }
static uint32_t uflow(CPU* c, Buffer* b) {
    if ((uint32_t)does(c, b, UNDERFLOW, 0, 0) == ~0u) return ~0u;
    --*b->get_left_at;
    return (uint8_t)*(*b->get_at)++;
}
static uint32_t take(CPU* c, Buffer* b) { if (can_get(b) > 0) { --*b->get_left_at; return (uint8_t)*(*b->get_at)++; } return (uint32_t)does(c, b, UFLOW, 0, 0); }
static uint32_t peek(CPU* c, Buffer* b) { return can_get(b) > 0 ? (uint8_t)**b->get_at : (uint32_t)does(c, b, UNDERFLOW, 0, 0); }
static uint32_t put(CPU* c, Buffer* b, uint8_t x) { if (can_put(b) > 0) { --*b->put_left_at; *(*b->put_at)++ = (char)x; return x; } return (uint32_t)does(c, b, OVERFLOW, x, 0); }
static void c_uflow(CPU* c) { GIVE(uflow(c, P(Buffer, 0))); }
static void c_sbumpc(CPU* c) { GIVE(take(c, P(Buffer, 0))); }
static void c_sgetc(CPU* c) { GIVE(peek(c, P(Buffer, 0))); }
static uint32_t advance(CPU* c, Buffer* b) { if (can_get(b) > 1) { --*b->get_left_at; return (uint8_t)*++*b->get_at; } return take(c, b) == ~0u ? ~0u : peek(c, b); }
static void c_snextc(CPU* c) { GIVE(advance(c, P(Buffer, 0))); }
static void c_sputc(CPU* c) { GIVE(put(c, P(Buffer, 0), (uint8_t)A(1))); }
static void c_sputn(CPU* c) { GIVE(does(c, P(Buffer, 0), PUT_MANY, A(1), A(2))); }
static void c_get_many(CPU* c) {
    Buffer* b = P(Buffer, 0);
    char* to = P(char, 1);
    const int64_t all = (int64_t)A(2);
    int64_t left = all;
    while (left > 0) {
        int64_t n = can_get(b);
        if (n > 0) { if (n > left) n = left; memcpy(to, *b->get_at, (size_t)n); *b->get_at += n, *b->get_left_at -= (int32_t)n, to += n, left -= n; continue; }
        const uint32_t x = (uint32_t)does(c, b, UFLOW, 0, 0);
        if (x == ~0u) break;
        *to++ = (char)x, left--;
    }
    GIVE(all - left);
}
static void c_put_many(CPU* c) {
    Buffer* b = P(Buffer, 0);
    const char* from = P(char, 1);
    const int64_t all = (int64_t)A(2);
    int64_t left = all;
    while (left > 0) {
        int64_t n = can_put(b);
        if (n > 0) { if (n > left) n = left; memcpy(*b->put_at, from, (size_t)n); *b->put_at += n, *b->put_left_at -= (int32_t)n, from += n, left -= n; continue; }
        if ((uint32_t)does(c, b, OVERFLOW, (uint8_t)*from, 0) == ~0u) break;
        from++, left--;
    }
    GIVE(all - left);
}
static void c_this(CPU* c) { GIVE(A(0)); }
static void c_no_char(CPU* c) { GIVE(~0u); }
static void c_no_place(CPU* c) { uint64_t* to = P(uint64_t, 1); to[0] = ~0ull, to[1] = to[2] = 0; GIVE(A(1)); } // (an fpos: offset, position, state)

// ---- Streams. A stream finds its state (basic_ios) through the table its first word points to.
typedef struct { uint64_t* does; uint64_t standard; int32_t state, except, flags, _0; int64_t exact, wide; uint64_t words, calls; LocaleRef* locale; Buffer* buffer; uint64_t tied; uint8_t fill; } State;
_Static_assert(offsetof(State, locale) == 64 && offsetof(State, fill) == 88, "layout");
static const int32_t out_places[] = {0, 16}, in_places[] = {0, 32}, both_places[] = {0, 16};
static State* state(uint64_t stream) { return (State*)(stream + (uint64_t)(int64_t)((int32_t*)rd64(stream))[1]); }
static void set_state(CPU* c, State* s, int to) {
    s->state = to & 23;
    if (s->state & s->except) stop(c, "a stream that is to throw", PTR(s));
}
static void init_state(CPU* c, State* s, Buffer* b) {
    s->standard = 0, s->except = 0, s->flags = 0x201, s->exact = 6, s->wide = 0, s->words = s->calls = 0, s->locale = new_ref(), s->buffer = b, s->tied = 0, s->fill = ' ';
    set_state(c, s, b ? 0 : 4);
}
static void c_ios(CPU* c) { memset(P(void, 0), 0, sizeof(State)); P(State, 0)->does = stream_does; GIVE(A(0)); }
static void c_ios_end(CPU* c) { State* s = P(State, 0); if (s->locale) let_go(&s->locale->is->is), free(s->locale), s->locale = NULL; }
static void c_clear(CPU* c) { State* s = P(State, 0); set_state(c, s, I(1) | (s->buffer ? 0 : 4)); }
static void c_setstate(CPU* c) { State* s = P(State, 0); set_state(c, s, s->state | I(1) | (s->buffer ? 0 : 4)); }
static void mark(uint64_t stream, int size) { State* s = state(stream); s->does = stream_does; ((int32_t*)s)[-1] = (int32_t)(PTR(s) - stream) - size; }
static void c_ostream(CPU* c) { // (this, buffer, is standard, is the whole object)
    const uint64_t o = A(0);
    if (I(3)) wr64(o, PTR(out_places)), memset((void*)(o + 16), 0, sizeof(State));
    mark(o, 16);
    init_state(c, state(o), P(Buffer, 1));
    GIVE(o);
}
static void c_iostream(CPU* c) { // (this, buffer, is the whole object)
    const uint64_t o = A(0);
    if (I(2)) wr64(o, PTR(in_places)), wr64(o + 16, PTR(both_places)), memset((void*)(o + 32), 0, sizeof(State));
    wr64(o + 8, 0);
    mark(o, 32);
    init_state(c, state(o), P(Buffer, 1));
    GIVE(o);
}
static void flush(CPU* c, uint64_t o) { State* s = state(o); if (s->buffer && !s->state && (uint32_t)does(c, s->buffer, SYNC, 0, 0) == ~0u) set_state(c, s, s->state | 4); }
static void c_flush(CPU* c) { const uint64_t o = A(0); flush(c, o); GIVE(o); }
static void c_osfx(CPU* c) { State* s = state(A(0)); if (!s->state && s->flags & 2 && (uint32_t)does(c, s->buffer, SYNC, 0, 0) == ~0u) set_state(c, s, 4); }
static void write_number(CPU* c, const char* text) {
    const uint64_t o = A(0);
    State* s = state(o);
    if (!s->state && s->tied && s->tied != o) flush(c, s->tied);
    if (s->state) GIVE(o);
    int bad = 0;
    const int64_t n = (int64_t)strlen(text);
    int64_t pad = s->wide > n ? s->wide - n : 0;
    const int left = (s->flags & 0x1c0) == 0x40;
    if (!left) for (; pad; pad--) bad |= put(c, s->buffer, s->fill) == ~0u;
    for (int64_t i = 0; i < n; i++) bad |= put(c, s->buffer, (uint8_t)text[i]) == ~0u;
    for (; pad; pad--) bad |= put(c, s->buffer, s->fill) == ~0u;
    s->wide = 0;
    if (bad) set_state(c, s, 4);
    else if (s->flags & 2) flush(c, o);
    GIVE(o);
}
static void c_put_u64(CPU* c) {
    char t[40];
    const int f = state(A(0))->flags, big = f & 4;
    snprintf(t, sizeof t, (f & 0xe00) == 0x800 ? f & 8 ? big ? "%#lX" : "%#lx" : big ? "%lX" : "%lx" : (f & 0xe00) == 0x400 ? f & 8 ? "%#lo" : "%lo" : f & 0x20 ? "+%lu" : "%lu", A(1));
    write_number(c, t);
}
static void c_put_float(CPU* c) {
    char t[400], how[8] = "%";
    const State* s = state(A(0));
    const int kind = s->flags & 0x3000, n = (int)(s->exact < 0 ? 0 : s->exact > 300 ? 300 : s->exact);
    snprintf(how + 1, sizeof how - 1, "%s%s.*%c", s->flags & 0x20 ? "+" : "", s->flags & 0x10 ? "#" : "", kind == 0x2000 ? 'f' : kind == 0x1000 ? 'e' : 'g');
    snprintf(t, sizeof t, how, n, (double)c->xmm[1].f32[0]);
    write_number(c, t);
}
static void c_ipfx(CPU* c) { // (this, whether spaces are kept)
    const uint64_t i = A(0);
    const int keep = I(1) & 255;
    State* s = state(i);
    if (s->state) { set_state(c, s, s->state | 2); GIVE(0); }
    if (s->tied) flush(c, s->tied);
    if (!keep && s->flags & 1) {
        uint32_t x = peek(c, s->buffer);
        while (x != ~0u && kinds[x & 255] & 8) x = advance(c, s->buffer);
        if (x == ~0u) set_state(c, s, 3);
    }
    GIVE(!s->state);
}

// ---- The rest
static void c_open(CPU* c) { // _Fiopen(name, how, sharing)
    const int how = I(1), binary = how & 32, m = how & 27;
    const char* t = m == 1 ? "r" : m == 2 || m == 18 ? "w" : m == 10 || m == 8 ? "a" : m == 3 ? "r+" : m == 19 ? "w+" : m == 11 || m == 9 ? "a+" : NULL;
    if (!t) GIVE(0);
    char s[8];
    snprintf(s, sizeof s, "%s%s", t, binary ? "b" : "");
    FILE* f = open_file(P(char, 0), s);
    if (f && how & 4) fseek(f, 0, SEEK_END);
    GIVE(PTR(f));
}
static void c_collate(CPU* c) { memset(P(void, 1), 0, 16); GIVE(A(1)); }
static void c_strcoll(CPU* c) {
    const uint64_t a = A(1) - A(0), b = A(3) - A(2);
    const int d = memcmp(P(void, 0), P(void, 2), a < b ? a : b);
    GIVE((uint32_t)(d ? d < 0 ? -1 : 1 : a < b ? -1 : a > b));
}
static void c_strxfrm(CPU* c) { const uint64_t n = A(3) - A(2); if (n <= A(1) - A(0)) memcpy(P(void, 0), P(void, 2), n); GIVE(n); }
static void c_error_text(CPU* c) { GIVE(PTR(strerror(I(0)))); }
static void c_error_map(CPU* c) { const int e = I(0); GIVE(e == 2 || e == 3 ? 2 : e == 5 ? 13 : e == 80 || e == 183 ? 17 : e == 8 ? 12 : e == 87 ? 22 : 0); }
static void c_clock(CPU* c) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); GIVE((uint64_t)t.tv_sec * 10000000 + (uint64_t)t.tv_nsec / 100); }
static void c_clock_rate(CPU* c) { GIVE(10000000); }

#define B_ "@?$basic_streambuf@DU?$char_traits@D@std@@@std@@"
#define O_ "@?$basic_ostream@DU?$char_traits@D@std@@@std@@"
#define V_ "@?$codecvt@DDU_Mbstatet@@@std@@"
const Entry cpp_imports[] = {
    {"??0facet@locale@std@@IEAA@_K@Z", c_facet}, {"?_Incref@facet@locale@std@@UEAAXXZ", c_facet_hold}, {"?_Decref@facet@locale@std@@UEAAPEAV_Facet_base@3@XZ", c_facet_let_go}, {"~facet", c_facet_end},
    {"?_Getgloballocale@locale@std@@CAPEAV_Locimp@12@XZ", c_global}, {"?_Init@locale@std@@CAPEAV_Locimp@12@_N@Z", c_locale_init}, {"?_New_Locimp@_Locimp@locale@std@@CAPEAV123@_N@Z", c_new_locale},
    {"?_Makeloc@_Locimp@locale@std@@CAPEAV123@AEBV_Locinfo@3@HPEAV123@PEBV23@@Z", c_make_locale}, {"??0_Locinfo@std@@QEAA@PEBD@Z", c_info}, {"??0_Locinfo@std@@QEAA@HPEBD@Z", c_info_of},
    {"??1_Locinfo@std@@QEAA@XZ", c_info_end}, {"??4?$_Yarn@D@std@@QEAAAEAV01@PEBD@Z", c_yarn_set}, {"??0_Lockit@std@@QEAA@H@Z", c_lockit}, {"??1_Lockit@std@@QEAA@XZ", c_unlockit},
    {"?_Getcat@?$ctype@D@std@@SA_KPEAPEBVfacet@locale@2@PEBV42@@Z", c_letters}, {"?tolower@?$ctype@D@std@@QEBADD@Z", c_lower}, {"?tolower@?$ctype@D@std@@QEBAPEBDPEADPEBD@Z", c_lower_all},
    {"do_toupper", c_upper}, {"do_toupper_all", c_upper_all}, {"do_same", c_same}, {"do_widen_all", c_widen_all}, {"do_narrow_all", c_narrow_all},
    {"?_Getcat" V_ "SA_KPEAPEBVfacet@locale@2@PEBV42@@Z", c_codes}, {"?always_noconv@codecvt_base@std@@QEBA_NXZ", c_yes}, {"do_yes", c_yes}, {"do_zero", c_zero},
    {"?out" V_ "QEBAHAEAU_Mbstatet@@PEBD1AEAPEBDPEAD3AEAPEAD@Z", c_convert}, {"?in" V_ "QEBAHAEAU_Mbstatet@@PEBD1AEAPEBDPEAD3AEAPEAD@Z", c_convert}, {"?unshift" V_ "QEBAHAEAU_Mbstatet@@PEAD1AEAPEAD@Z", c_unshift},
    {"do_length", c_length}, {"??0?$basic_streambuf@DU?$char_traits@D@std@@@std@@IEAA@XZ", c_buffer}, {"??1?$basic_streambuf@DU?$char_traits@D@std@@@std@@UEAA@XZ", c_buffer_end}, {"~streambuf", c_buffer_delete},
    {"?_Init" B_ "IEAAXXZ", c_buffer_init}, {"?_Init" B_ "IEAAXPEAPEAD0PEAH001@Z", c_buffer_init_with}, {"?getloc" B_ "QEBA?AVlocale@2@XZ", c_getloc}, {"?_Gninc" B_ "IEAAPEADXZ", c_get_step},
    {"?_Pninc" B_ "IEAAPEADXZ", c_put_step}, {"?uflow" B_ "MEAAHXZ", c_uflow}, {"?sbumpc" B_ "QEAAHXZ", c_sbumpc}, {"?sgetc" B_ "QEAAHXZ", c_sgetc}, {"?snextc" B_ "QEAAHXZ", c_snextc},
    {"?sputc" B_ "QEAAHD@Z", c_sputc}, {"?sputn" B_ "QEAA_JPEBD_J@Z", c_sputn}, {"?xsgetn" B_ "MEAA_JPEAD_J@Z", c_get_many}, {"?xsputn" B_ "MEAA_JPEBD_J@Z", c_put_many},
    {"?setbuf" B_ "MEAAPEAV12@PEAD_J@Z", c_this}, {"?sync" B_ "MEAAHXZ", c_zero}, {"?showmanyc" B_ "MEAA_JXZ", c_zero}, {"?imbue" B_ "MEAAXAEBVlocale@2@@Z", c_nothing}, {"?_Lock" B_ "UEAAXXZ", c_nothing},
    {"?_Unlock" B_ "UEAAXXZ", c_nothing}, {"do_no_char", c_no_char}, {"do_no_place", c_no_place}, {"??0?$basic_ios@DU?$char_traits@D@std@@@std@@IEAA@XZ", c_ios}, {"??1?$basic_ios@DU?$char_traits@D@std@@@std@@UEAA@XZ", c_ios_end},
    {"?clear@?$basic_ios@DU?$char_traits@D@std@@@std@@QEAAXH_N@Z", c_clear}, {"?setstate@?$basic_ios@DU?$char_traits@D@std@@@std@@QEAAXH_N@Z", c_setstate},
    {"??0?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAA@PEAV?$basic_streambuf@DU?$char_traits@D@std@@@1@_N@Z", c_ostream}, {"??1?$basic_ostream@DU?$char_traits@D@std@@@std@@UEAA@XZ", c_nothing},
    {"??0?$basic_iostream@DU?$char_traits@D@std@@@std@@QEAA@PEAV?$basic_streambuf@DU?$char_traits@D@std@@@1@@Z", c_iostream}, {"??1?$basic_iostream@DU?$char_traits@D@std@@@std@@UEAA@XZ", c_nothing},
    {"?flush" O_ "QEAAAEAV12@XZ", c_flush}, {"?_Osfx" O_ "QEAAXXZ", c_osfx}, {"??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@_K@Z", c_put_u64},
    {"??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@M@Z", c_put_float}, {"?_Ipfx@?$basic_istream@DU?$char_traits@D@std@@@std@@QEAA_N_N@Z", c_ipfx}, {"?_Fiopen@std@@YAPEAU_iobuf@@PEBDHH@Z", c_open},
    {"?_Getcoll@_Locinfo@std@@QEBA?AU_Collvec@@XZ", c_collate}, {"_Strcoll", c_strcoll}, {"_Strxfrm", c_strxfrm}, {"?_Syserror_map@std@@YAPEBDH@Z", c_error_text}, {"?_Winerror_map@std@@YAHH@Z", c_error_map},
    {"_Query_perf_counter", c_clock}, {"_Query_perf_frequency", c_clock_rate}, {"_Thrd_detach", c_zero}, {"_Thrd_yield", c_nothing}, {"_Cnd_do_broadcast_at_thread_exit", c_nothing}, {0}};

uint64_t cpp_data(const char* name) {
    static const struct { const char* name; void* at; } all[] = {{"?id@?$codecvt@DDU_Mbstatet@@@std@@2V0locale@2@A", &codecvt_id}, {"?id@?$ctype@D@std@@2V0locale@2@A", &ctype_id},
        {"?id@?$collate@D@std@@2V0locale@2@A", &collate_id}, {"?_Id_cnt@id@locale@std@@0HA", &last_id}, {"??_7facet@locale@std@@6B@", facet_does}, {"??_7_Facet_base@std@@6B@", base_does}};
    for (int i = 0; i < 6; i++) if (!strcmp(all[i].name, name)) return PTR(all[i].at);
    return 0;
}
static void fill(uint64_t* table, const char* const* names) { for (; *names; names++) *table++ = entry(*names); }
void cpp_begin(void) {
    #define FACET "~facet", "?_Incref@facet@locale@std@@UEAAXXZ", "?_Decref@facet@locale@std@@UEAAPEAV_Facet_base@3@XZ"
    // (functions of one name that are virtual are in the table the last one first)
    fill(facet_does, (const char*[]){FACET, NULL}), fill(base_does, (const char*[]){FACET, NULL});
    fill(letters_does, (const char*[]){FACET, "?tolower@?$ctype@D@std@@QEBAPEBDPEADPEBD@Z", "?tolower@?$ctype@D@std@@QEBADD@Z", "do_toupper_all", "do_toupper", "do_widen_all", "do_same", "do_narrow_all", "do_same", NULL});
    fill(codes_does, (const char*[]){FACET, "do_yes", "do_yes", "do_yes", "?in" V_ "QEBAHAEAU_Mbstatet@@PEBD1AEAPEBDPEAD3AEAPEAD@Z", "?out" V_ "QEBAHAEAU_Mbstatet@@PEBD1AEAPEBDPEAD3AEAPEAD@Z",
        "?unshift" V_ "QEBAHAEAU_Mbstatet@@PEAD1AEAPEAD@Z", "do_length", NULL});
    fill(buffer_does, (const char*[]){"~streambuf", "?_Lock" B_ "UEAAXXZ", "?_Unlock" B_ "UEAAXXZ", "do_no_char", "do_no_char", "?showmanyc" B_ "MEAA_JXZ", "do_no_char", "?uflow" B_ "MEAAHXZ", "?xsgetn" B_ "MEAA_JPEAD_J@Z",
        "?xsputn" B_ "MEAA_JPEBD_J@Z", "do_no_place", "do_no_place", "?setbuf" B_ "MEAAPEAV12@PEAD_J@Z", "?sync" B_ "MEAAHXZ", "?imbue" B_ "MEAAXAEBVlocale@2@@Z", NULL});
    fill(stream_does, (const char*[]){"do_zero", NULL});
    for (int i = 0; i < 128; i++)
        kinds[i] = (int16_t)((i < 32 || i == 127 ? 0x20 : 0) | (i >= 9 && i <= 13 ? 8 : 0) | (i == 9 ? 0x40 : 0) | (i == ' ' ? 0x48 : 0) | (i >= '0' && i <= '9' ? 0x84 : 0) | (i >= 'A' && i <= 'Z' ? 0x101 : 0) |
            (i >= 'a' && i <= 'z' ? 0x102 : 0) | ((i | 32) >= 'a' && (i | 32) <= 'f' ? 0x80 : 0));
    for (int i = 33; i < 127; i++) if (!kinds[i]) kinds[i] = 0x10;
}
