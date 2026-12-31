// Sound for the lifted game: the parts of Windows' audio (MMDevice, WASAPI) that its Wwise asks for, answered here. One device, shared, that takes 32-bit floats; what is written to it goes to our
// renderer's library, which has SDL. As on Windows, the game's thread sleeps until the event it gave is set: here whenever there is room for some 5 ms more.
//   NMS_SOUND=0      without: no device is there, as before
//   NMS_SOUND_CALLS=1 what the game asks of it
//   NMS_SOUND=<file> also into that file: 32-bit floats, as they are mixed
#define _GNU_SOURCE
#include "windows.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define VK_NO_PROTOTYPES
#include "../../../src/render/render.h"
extern const NmsRender* vulkan_open(void); // vulkan.c

enum { HZ = 48000, CHANNELS = 2, NO_INTERFACE = 0x80004002u, NOT_FOUND = 0x80070490u, UNSUPPORTED = 0x88890008u, TOO_LARGE = 0x88890006u };
// (an interface: the address of its table of methods, and what it is to us)
typedef struct { uint64_t table; int kind; _Atomic int refs; } Thing;
enum { ENUMERATOR, DEVICES, DEVICE, PROPERTIES, CLIENT, WRITER, KINDS };
static struct {
    pthread_mutex_t lock;
    Thing thing;
    uint64_t event;
    uint32_t hz, channels, room; // room: of the buffer, in frames
    _Atomic int on;
    int opened, thread;
    float* buffer;
    FILE* file;
} client = {.lock = PTHREAD_MUTEX_INITIALIZER};

static const char* const methods[KINDS][20] = {
    [ENUMERATOR] = {"QueryInterface", "AddRef", "Release", "EnumAudioEndpoints", "GetDefaultAudioEndpoint", "GetDevice", "ok", "ok"},
    [DEVICES] = {"QueryInterface", "AddRef", "Release", "GetCount", "Item"},
    [DEVICE] = {"QueryInterface", "AddRef", "Release", "Activate", "OpenPropertyStore", "GetId", "GetState"},
    [PROPERTIES] = {"QueryInterface", "AddRef", "Release", "GetCount", "no", "GetValue", "no", "ok"},
    [CLIENT] = {"QueryInterface", "AddRef", "Release", "Initialize", "GetBufferSize", "GetStreamLatency", "GetCurrentPadding", "IsFormatSupported", "GetMixFormat", "GetDevicePeriod", "Start", "Stop", "Reset", "SetEventHandle", "GetService"},
    [WRITER] = {"QueryInterface", "AddRef", "Release", "GetBuffer", "ReleaseBuffer"}};
static uint64_t thing(int kind, Thing* fixed) {
    static uint64_t tables[KINDS][20];
    static pthread_mutex_t making = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&making);
    for (int k = 0; methods[kind][k]; k++) if (!tables[kind][k]) { char* name; if (asprintf(&name, "Sound.%s", methods[kind][k]) < 0) abort(); tables[kind][k] = import_named("sound", name, 1); }
    pthread_mutex_unlock(&making);
    Thing* t = fixed ? fixed : calloc(1, sizeof *t);
    t->table = PTR(tables[kind]), t->kind = kind, t->refs++;
    return PTR(t);
}
static int same(uint64_t id, const char* text) { // {xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx} as it is in memory
    uint32_t a; uint16_t b, c; unsigned d[8], w, x, y;
    if (!id || sscanf(text, "%8x-%4x-%4x-%2x%2x-%2x%2x%2x%2x%2x%2x", &w, &x, &y, &d[0], &d[1], &d[2], &d[3], &d[4], &d[5], &d[6], &d[7]) != 11) return 0;
    const uint8_t* p = (const uint8_t*)id;
    memcpy(&a, p, 4), memcpy(&b, p + 4, 2), memcpy(&c, p + 6, 2);
    for (int k = 0; k < 8; k++) if (p[8 + k] != d[k]) return 0;
    return a == w && b == x && c == y;
}
static uint64_t text(const char* s) { const size_t n = strlen(s); uint16_t* t = malloc(2 * n + 2); for (size_t k = 0; k <= n; k++) t[k] = (uint8_t)s[k]; return PTR(t); }
static const NmsRender* player(void) { const NmsRender* r = vulkan_open(); return r && r->sound_open ? r : NULL; }

// ---- All of them
static void s_ask(CPU* c) { // (what it is itself, or nothing: what the game asks for beyond, it does without)
    static const char* const ids[KINDS] = {"A95664D2-9614-4F35-A746-DE8DB63617E6", "0BD7A1BE-7A1A-44DB-8397-CC5392387B5E", "D666063F-1587-4E43-81F1-B948E807363F", "886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99", "1CB9AD4C-DBFA-4C32-B178-C2F568A703B2", "F294ACFC-3146-4483-A7BF-ADDCA7C260E2"};
    Thing* t = P(Thing, 0);
    if (same(A(1), ids[t->kind]) || same(A(1), "00000000-0000-0000-C000-000000000046")) { t->refs++; wr64(A(2), PTR(t)); GIVE(0); }
    if (A(2)) wr64(A(2), 0);
    GIVE(NO_INTERFACE);
}
static void s_more(CPU* c) { GIVE(++P(Thing, 0)->refs); }
static void s_stop(CPU* c);
static void s_less(CPU* c) {
    Thing* t = P(Thing, 0);
    const int left = --t->refs;
    if (!left && t == &client.thing) s_stop(c); else if (!left) free(t);
    GIVE(left);
}
static void s_ok(CPU* c) { GIVE(0); }
static void s_no(CPU* c) { GIVE(0x80004001u); }

static uint64_t device_format(void) { // what the device takes, WAVEFORMATEXTENSIBLE
    uint8_t* f = calloc(1, 40);
    const uint16_t head[] = {0xfffe, CHANNELS, HZ & 0xffff, HZ >> 16, (HZ * 4 * CHANNELS) & 0xffff, (HZ * 4 * CHANNELS) >> 16, 4 * CHANNELS, 32, 22, 32, 3, 0}; // (left and right)
    memcpy(f, head, sizeof head);
    memcpy(f + 24, "\x03\0\0\0\0\0\x10\0\x80\0\0\xaa\0\x38\x9b\x71", 16); // KSDATAFORMAT_SUBTYPE_IEEE_FLOAT
    return PTR(f);
}

// ---- The devices: one
static void s_devices(CPU* c) { wr64(A(3), thing(DEVICES, NULL)); GIVE(0); }
static void s_default(CPU* c) { if (U(1) == 1) { wr64(A(3), 0); GIVE(NOT_FOUND); } wr64(A(3), thing(DEVICE, NULL)); GIVE(0); } // (1: a microphone)
static void s_device(CPU* c) { wr64(A(2), thing(DEVICE, NULL)); GIVE(0); }
static void s_count(CPU* c) { wr32(A(1), P(Thing, 0)->kind == DEVICES); GIVE(0); }
static void s_item(CPU* c) { if (U(1)) { wr64(A(2), 0); GIVE(0x80070057u); } wr64(A(2), thing(DEVICE, NULL)); GIVE(0); }
static void s_properties(CPU* c) { wr64(A(2), thing(PROPERTIES, NULL)); GIVE(0); }
static void s_id(CPU* c) { wr64(A(1), text("{0.0.0.00000000}.{nms-standalone}")); GIVE(0); }
static void s_state(CPU* c) { wr32(A(1), 1); GIVE(0); }
static void s_value(CPU* c) { // (its names, its format, its kind)
    memset(P(void, 2), 0, 24);
    if (same(A(1), "A45C254E-DF1C-4EFD-8020-67D146A850E0") || same(A(1), "026E516E-B814-414B-83CD-856D6FEF4822")) { static uint64_t name; if (!name) name = text("Headset"); wr16(A(2), 31), wr64(A(2) + 8, name); }
    if (same(A(1), "F19F064D-082C-4E27-BC73-6882A1BB8E4C")) { static uint64_t is; if (!is) is = device_format(); wr16(A(2), 65), wr32(A(2) + 8, 40), wr64(A(2) + 16, is); }
    if (same(A(1), "1DA5D803-D492-4EDD-8C23-E0C0FFEE7F0E") && rd32(A(1) + 16) == 0) wr16(A(2), 19), wr32(A(2) + 8, 3); // (what it is: headphones; the headset's own are beside the ears too)
    GIVE(0);
}
static void s_activate(CPU* c) { // (what it is to be, -, -, where to)
    wr64(A(4), 0);
    if (!same(A(1), "1CB9AD4C-DBFA-4C32-B178-C2F568A703B2")) GIVE(NO_INTERFACE);
    wr64(A(4), thing(CLIENT, &client.thing));
    GIVE(0);
}

// ---- The one stream
static void s_format(CPU* c) { wr64(A(1), device_format()); GIVE(0); }
static int fits(uint64_t f) { return f && (rd16(f) == 3 || (rd16(f) == 0xfffe && rd32(f + 24) == 3)) && rd16(f + 14) == 32 && rd16(f + 2) >= 1 && rd16(f + 2) <= 8; }
static void s_supported(CPU* c) { if (A(3)) wr64(A(3), 0); GIVE(fits(A(2)) ? 0 : UNSUPPORTED); }
static void s_period(CPU* c) { if (A(1)) wr64(A(1), 100000); if (A(2)) wr64(A(2), 50000); GIVE(0); } // (in 100 ns)
static void* wake(void* x) { // sets the game's event while there is room
    Import* const set = find_import("SetEvent");
    static CPU c;
    for (;;) {
        nanosleep(&(struct timespec){0, 2500000}, NULL);
        const NmsRender* r = player();
        const uint64_t event = client.event;
        if (!client.on || !r || !event || r->sound_waiting() + client.hz / 200 > client.room) continue;
        c.rcx = event;
        set(&c);
    }
    return x;
}
static void s_initialize(CPU* c) { // (shared or not, flags, how much, period, format, -)
    const uint64_t f = A(5);
    const NmsRender* r = player();
    if (!fits(f)) GIVE(UNSUPPORTED);
    if (!r) GIVE(0x88890004u); // (the device is gone)
    pthread_mutex_lock(&client.lock);
    client.hz = rd32(f + 4), client.channels = rd16(f + 2), client.room = (uint32_t)(A(3) * client.hz / 10000000);
    if (client.room < client.hz / 50) client.room = client.hz / 50;
    if (client.room > client.hz) client.room = client.hz;
    client.buffer = realloc(client.buffer, (size_t)client.room * client.channels * sizeof(float));
    client.opened = r->sound_open((int)client.hz, (int)client.channels);
    const char* file = getenv("NMS_SOUND");
    if (file && strchr(file, '/') && !client.file) client.file = fopen(file, "wb");
    if (client.opened && !client.thread) { pthread_t t; client.thread = !pthread_create(&t, NULL, wake, NULL); if (client.thread) pthread_detach(t); }
    fprintf(stderr, "sound: %u Hz, %u channels, a buffer of %u frames%s\n", client.hz, client.channels, client.room, client.opened ? "" : ": it did not open");
    pthread_mutex_unlock(&client.lock);
    GIVE(client.opened ? 0 : 0x88890004u);
}
static uint32_t waiting(void) { const NmsRender* r = player(); const uint32_t n = r ? r->sound_waiting() : 0; return n < client.room ? n : client.room; }
static void s_size(CPU* c) { wr32(A(1), client.room); GIVE(0); }
static void s_latency(CPU* c) { wr64(A(1), 200000); GIVE(0); }
static void s_padding(CPU* c) { wr32(A(1), waiting()); GIVE(0); }
static void s_start(CPU* c) { client.on = 1; GIVE(0); }
static void s_stop(CPU* c) { client.on = 0; GIVE(0); }
static void s_event(CPU* c) { client.event = A(1); GIVE(0); }
static void s_service(CPU* c) {
    wr64(A(2), 0);
    if (!same(A(1), "F294ACFC-3146-4483-A7BF-ADDCA7C260E2")) GIVE(NO_INTERFACE);
    wr64(A(2), thing(WRITER, NULL));
    GIVE(0);
}
static void s_buffer(CPU* c) { if (U(1) > client.room - waiting()) { wr64(A(2), 0); GIVE(TOO_LARGE); } wr64(A(2), PTR(client.buffer)); GIVE(0); }
static void s_written(CPU* c) { // (frames, 2: they are silent)
    const uint32_t n = U(1) < client.room ? U(1) : client.room;
    const size_t samples = (size_t)n * client.channels;
    if (!n) GIVE(0);
    if (U(2) & 2) memset(client.buffer, 0, samples * sizeof(float));
    const NmsRender* r = player();
    if (r) r->sound_put(client.buffer, n);
    if (client.file) fwrite(client.buffer, sizeof(float), samples, client.file);
    static uint64_t all, loud, said; // (once a minute: whether anything is heard)
    float most = 0;
    for (size_t k = 0; k < samples; k++) { const float v = client.buffer[k] < 0 ? -client.buffer[k] : client.buffer[k]; if (v > most) most = v; }
    all += n, loud += most > 0.001f ? n : 0;
    if (all / client.hz / 60 != said || all == n) said = all / client.hz / 60, fprintf(stderr, "sound: %lu s played, %lu of them not silent\n", all / client.hz, loud / client.hz);
    GIVE(0);
}
static const Entry own[] = {{"QueryInterface", s_ask}, {"AddRef", s_more}, {"Release", s_less}, {"ok", s_ok}, {"no", s_no}, {"EnumAudioEndpoints", s_devices}, {"GetDefaultAudioEndpoint", s_default}, {"GetDevice", s_device}, {"GetCount", s_count}, {"Item", s_item},
    {"Activate", s_activate}, {"OpenPropertyStore", s_properties}, {"GetId", s_id}, {"GetState", s_state}, {"GetValue", s_value}, {"Initialize", s_initialize}, {"GetBufferSize", s_size}, {"GetStreamLatency", s_latency}, {"GetCurrentPadding", s_padding},
    {"IsFormatSupported", s_supported}, {"GetMixFormat", s_format}, {"GetDevicePeriod", s_period}, {"Start", s_start}, {"Stop", s_stop}, {"Reset", s_ok}, {"SetEventHandle", s_event}, {"GetService", s_service}, {"GetBuffer", s_buffer}, {"ReleaseBuffer", s_written}, {0}};
static Import* does(const char* name) { if (!strncmp(name, "Sound.", 6)) for (const Entry* e = own; e->name; e++) if (!strcmp(e->name, name + 6)) return e->does; return NULL; }
static void s_noted(CPU* c) { // NMS_SOUND_CALLS=1: the first 200 calls, with their answers
    static _Atomic int n;
    const uint64_t a = A(0), b = A(1), from = rd64(c->rsp);
    does(import_name(import_now()))(c);
    if (n++ < 200) fprintf(stderr, "sound: %s(%#lx, %#lx) from %#lx: %#lx\n", import_name(import_now()), a, b, from, c->rax);
}
Import* find_sound(const char* name) { return does(name) && getenv("NMS_SOUND_CALLS") ? s_noted : does(name); }
int sound_create(uint64_t kind, uint64_t to) { // CoCreateInstance, of the one kind that is here
    const char* s = getenv("NMS_SOUND");
    if ((s && !strcmp(s, "0")) || !player() || !same(kind, "BCDE0395-E52F-467C-8E3D-C4579291692E")) return 0;
    wr64(to, thing(ENUMERATOR, NULL));
    static int said;
    if (!said++) fprintf(stderr, "sound: the game asks for its devices\n");
    return 1;
}
