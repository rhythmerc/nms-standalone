// What the engine hands to its draw functions, above Vulkan: our renderer's way in (docs/PLAN.md, "The cut").
//   NMS_SCENE=<n>:<file>   everything frame n's mesh lists hold, what it points to, and the meshes and textures as the card has them: tools/assets/scene.py
// The functions stand in the lifted code's table; the linker puts ours there (pc.sh, --wrap), which call the game's own.
#define _GNU_SOURCE
#include "windows.h"
#include <unistd.h>
#include <sys/uio.h>
#include <unistd.h>
#include "scene.h"
#include <stdatomic.h>
#define PASSING __attribute__((swiftcall)) // (as the lifter writes functions that pass registers)
typedef struct { uint64_t rax, rdx; VF x0, x1; } Vectors;

enum { ENTRY = 256, STATE = 0x250, HASH = 1 << 20, BATCH = 256 << 20 };
static uint32_t wanted;
static FILE* out;
static int state = -1; // -1 not looked, 0 off, 1 before the frame, 2 in it, 3 done
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static const NmsRender* render;
void scene_render(const NmsRender* r) { render = r; }

int scene_wanted(void) {
    if (state < 0) {
        pthread_mutex_lock(&lock);
        const char *s = getenv("NMS_SCENE"), *file = s ? strchr(s, ':') : NULL;
        if (state < 0) { if (file) wanted = (uint32_t)atoi(s), out = fopen(file + 1, "wb"); state = out != NULL; }
        pthread_mutex_unlock(&lock);
    }
    return state && state < 3;
}

// ---- What was made, by handle; and which of it the frame uses
typedef struct { uint64_t of; int is_image, used; uint64_t size; VkImageCreateInfo image; } Made;
static Made made[HASH];
static Made* find(uint64_t h, int add) {
    uint32_t i = (uint32_t)((h >> 4) * 2654435761u) % HASH;
    while (made[i].of && made[i].of != h) i = (i + 1) % HASH;
    if (!made[i].of && add) made[i].of = h;
    return made[i].of ? &made[i] : NULL;
}
void scene_buffer(VkBuffer b, const VkBufferCreateInfo* i) { pthread_mutex_lock(&lock); *find((uint64_t)b, 1) = (Made){(uint64_t)b, 0, 0, i->size, {0}}; pthread_mutex_unlock(&lock); }
void scene_image(VkImage m, const VkImageCreateInfo* i) { pthread_mutex_lock(&lock); *find((uint64_t)m, 1) = (Made){(uint64_t)m, 1, 0, 0, *i}; pthread_mutex_unlock(&lock); }

void scene_gone(uint64_t h) { pthread_mutex_lock(&lock); Made* m = find(h, 0); if (m) m->size = 0, m->used = -1; pthread_mutex_unlock(&lock); }

// ---- The file: records of a tag, a number (an address or a handle), a size, and so many bytes
static int here(uint64_t at, void* to, uint32_t size) { // (says no where a plain read would fault)
    const struct iovec t = {to, size}, from = {(void*)at, size};
    return (int)process_vm_readv(getpid(), &t, 1, &from, 1, 0);
}
static void put(const char* tag, uint64_t what, const void* data, uint64_t size) { fwrite(tag, 8, 1, out), fwrite(&what, 8, 1, out), fwrite(&size, 8, 1, out), fwrite(data, 1, size, out); }

static uint64_t seen[HASH];
static uint32_t seen_count;
static int first_time(uint64_t at) {
    uint32_t i = (uint32_t)((at >> 3) * 2654435761u) % HASH;
    while (seen[i] && seen[i] != at) i = (i + 1) % HASH;
    if (seen[i] || seen_count > HASH / 2) return 0;
    seen[i] = at, seen_count++;
    return 1;
}
static void follow(uint64_t at, uint32_t size, int deep) { // the memory there, and what it seems to point to
    uint8_t bytes[2048];
    if (at < 0x10000 || at & 3 || at >> 47 || !first_time(at)) return;
    const int got = here(at, bytes, size);
    if (got < 8) return;
    put("memory\0", at, bytes, (uint64_t)got);
    for (int i = 0; i + 8 <= got; i += 8) {
        uint64_t v;
        memcpy(&v, bytes + i, 8);
        Made* m = v ? find(v, 0) : NULL;
        if (m && m->used >= 0) m->used = 1;
        else if (deep) follow(v, 1280, deep - 1);
    }
}

typedef struct { char context[32]; uint32_t order, more, stereo, count; uint64_t function, call; } Call;
static uint64_t buffer_of(uint32_t n) { // the engine's own number for one: from its table of them (cTkBuffer, 48 bytes each)
    const uint64_t all = rd64(0x146f08f40);
    if (!n || n > rd32(all + 0xaa4)) return 0;
    const uint32_t first = rd32(all + 0xaa0);
    return rd64((n - 1 < first ? rd64(all + 0x210) + 48ull * (n - 1) : rd64(all + 0x220 + 16 * (uint64_t)((n - 1 - first) >> 10)) + 48ull * ((n - 1 - first) & 1023)) + 8);
}
typedef struct { uint64_t vertices, indices, second; uint32_t stride, second_stride, found, pad; } Geometry;

// Plants and rocks: one entry for all of a kind near by. The card chooses which are seen: how many it writes into arguments of draws, which into a list
// of numbers, both read by the draw; where they are is a third buffer's. Each is one of three, by the frame, unless a byte says it is not.
typedef NmsMany Many;
static uint64_t of_frame(uint32_t table, uint32_t each) { const uint64_t all = 0x146febee0; return buffer_of(rd32(all + table + (rd8(all + each) ? 4 * (rd64(0x14724a010) % 3) : 0))); }
static Many many_of(uint64_t e, uint64_t group, uint64_t call) {
    const uint32_t view = rd32(call + 0x228) + 1, n = rd32(0x146febee0);
    Many m = {of_frame(0x1f0, 0x218), of_frame(0x1a8, 0x1d0), of_frame(0x270, 0x298), 4 * (rd32(e + 0xf4) + 5 * view * n), 32 * (rd32(e + 0xf0) + (view << 13)), {0}, 0};
    memcpy(m.moved, (void*)(rd64(call + 0x110) + 0x100), sizeof m.moved);
    uint64_t node = rd64(group + 0x48);
    while (rd64(node + 0x390)) node = rd64(node + 0x390);
    m.flags = (rd8(group + 0xcc) == 0xff) | (rd8(node + 0x42b) != 0) << 1;
    return m;
}

static Many moved_by(uint64_t call) { Many m = {.which = 1}; memcpy(m.moved, (void*)(rd64(call + 0x110) + 0x100), sizeof m.moved); return m; } // (the frame's own middle, for what is kept where it is in the world)

static void write_material(uint64_t material) { // all of its own, however it was reached before
    if (!material || !first_time(material + 1)) return;
    const uint64_t lists[][2] = {{material, material + 0x400}, {rd64(material + 0x1f8), rd64(material + 0x200)}, {rd64(material + 0x268), rd64(material + 0x270)}};
    uint8_t whole[4096];
    for (int k = 0; k < 3; k++) if (lists[k][1] > lists[k][0] && lists[k][1] - lists[k][0] <= sizeof whole && here(lists[k][0], whole, (uint32_t)(lists[k][1] - lists[k][0])) > 0) put("memory\0", lists[k][0], whole, lists[k][1] - lists[k][0]);
    if (lists[1][1] - lists[1][0] <= sizeof whole) for (uint64_t u = lists[1][0]; u < lists[1][1]; u += 0x40) { // (a row of values is elsewhere)
        if (here(rd64(u + 0x30), whole, 64) == 64) put("memory\0", rd64(u + 0x30), whole, 64); // (its name)
        const uint64_t more = rd64(u + 0x20), size = 16ull * rd32(u + 0x28);
        if (more && size && size <= sizeof whole && here(more, whole, (uint32_t)size) > 0) put("memory\0", more, whole, size);
    }
    const uint64_t numbers = rd64(material + 0x230), end = rd64(material + 0x238); // (whole numbers)
    if (end > numbers && end - numbers <= sizeof whole && here(numbers, whole, (uint32_t)(end - numbers)) > 0) {
        put("memory\0", numbers, whole, end - numbers);
        for (uint64_t u = numbers; u < end; u += 0x38) for (int k = 8; k < 0x38; k += 8) if (rd64(u + k) > 1ull << 40 && here(rd64(u + k), whole, 64) == 64) put("memory\0", rd64(u + k), whole, 64);
    }
    for (uint64_t t = lists[2][0]; t < lists[2][1]; t += 0x68) {
        const uint64_t texture = rd64(t + 0x48);
        if (rd64(t + 0x10) > 15 && here(rd64(t), whole, 64) == 64) put("memory\0", rd64(t), whole, 64); // (a long name)
        if (!texture || here(texture, whole, 0x300) != 0x300) continue;
        put("memory\0", texture, whole, 0x300);
        Made* m = find(rd64(texture + 0x268), 0);
        if (m && m->used >= 0) m->used = 1;
    }
}
static uint64_t frame_of_call; // what a call's memory points to
static void write_lamps(void) { // as the engine packed them for this frame (src/scene/lamps.cpp)
    static uint8_t whole[0x4000];
    const uint64_t renderer = frame_of_call ? rd64(frame_of_call + 0x13d0) : 0, all = renderer ? rd64(renderer + 0x310) : 0;
    if (!all || here(all, whole, 0x100) != 0x100) return;
    put("memory\0", frame_of_call + 0x13d0, &renderer, 8), put("memory\0", renderer + 0x310, &all, 8), put("memory\0", all, whole, 0x100), put("memory\0", 0x14724a010, (void*)0x14724a010, 8);
    for (int k = 0; k < 2; k++) for (int i = 0; i < 3; i++) {
        const uint64_t at = rd64(all + 0x30 * k + 0x10 + 8 * i);
        const int size = k ? 0x2000 : 0x4000;
        if (at) put("memory\0", at, (void*)at, size); // (mapped from the card: here() cannot read that)
    }
}
static _Atomic uint64_t seas[8]; // the materials of this system's planets that hold their water's numbers: copies that no list of the engine's names
static void write_passes(void) { // the materials that hold the sky's colors and the last pass's color tables: among the engine's resources, by name
    const uint64_t all = rd64(0x1459fce10), table = rd64(all + 0x60);
    for (uint32_t i = 0, n = rd32(all + 0x5c); i < n; i++) {
        const uint64_t r = rd64(table + 8ull * i);
        char name[64] = "";
        if (!r || r & 7 || here(r + 0xc, name, 63) != 63) continue;
        static const char* const pictures[] = {"TEXTURES/SHADER/COVERAGE_SDF.DDS", "TEXTURES/SHADER/SQUASHED_PERLIN_WORLEY.DDS", "TEXTURES/SHADER/DETAILWORLEY3D.DDS", "TEXTURES/SHADER/CLOUDSHIGHRGB.DDS", "TEXTURES/LUT/MIE_LUT_CUSTOM.DDS", "TEXTURES/LUT/HEIGHT_GRADIENTS_LUT.DDS", "TEXTURES/SHADER/CLOUDNOISE.DDS", "TEXTURES/SHADER/NOISEHALF.DDS"};
        for (int k = 0; k < 8; k++) if (!strcmp(name, pictures[k])) { // the clouds', the nebulae's, the ground's
            uint8_t whole[0x300];
            if (here(r, whole, sizeof whole) != sizeof whole) continue;
            put("pass\0\0\0", r, name, sizeof name), put("memory\0", r, whole, sizeof whole);
            Made* m = find(rd64(r + 0x268), 0);
            if (m && m->used >= 0) m->used = 1;
        }
        if (strcmp(name, "MATERIALS/POSTPROCESS.MATERIAL.MBIN") && strcmp(name, "MATERIALS/NEWCLOUD.MATERIAL.MBIN") && strcmp(name, "MATERIALS/MESHWATER.MATERIAL.MBIN") && (strncmp(name, "PLANET", 6) || strncmp(name + 7, "ATMOS.", 6))) continue;
        put("pass\0\0\0", r, name, sizeof name);
        write_material(r);
    }
}

enum { MESHES = NMS_MESHES, GROUND = NMS_GROUND, MANY_OF_ONE = NMS_MANY_OF_ONE, STARS = NMS_STARS, PARTICLES = NMS_PARTICLES, EMITTERS = NMS_EMITTERS, LINES = NMS_LINES, PATHS = NMS_PATHS, GRIDS = NMS_GRIDS };
static int no_mesh(int kind) { return kind == GROUND || kind == STARS || kind == PARTICLES || kind == EMITTERS || kind == LINES || kind == PATHS || kind == GRIDS; }
static int has_many(uint64_t e) { return rd8(e + 0xf8) && rd32(e + 0xf0) < 0x2000 && rd32(e + 0xf4) != ~0u; }
static Geometry geometry_of(const CPU* c, uint64_t e, uint64_t geometry, uint64_t piece) { // (geometry 0: the ground)
    Geometry g = {0};
    if (!geometry) { g.vertices = buffer_of(rd32(e + 0x74)), g.indices = buffer_of(rd32(piece + 0x5c)), g.stride = rd32(0x14519c654), g.found = g.vertices != 0; return g; }
    // The game's own way to a mesh's buffers for this level of detail, which puts them into a call's state: into one of ours.
    uint8_t ours[0xc00] = {0};
    CPU t = *c;
    t.rsp = (t.rsp - 0x400) & ~15ull;
    g.found = call_guest(&t, 0x14190d090, rd32(e + 0x6c), e + 0x70, geometry, PTR(ours)) & 0xff;
    const uint64_t v = rd64(PTR(ours) + 0x840), w = rd64(PTR(ours) + 0x860);
    g.vertices = v ? rd64(v + 8) : 0, g.second = w ? rd64(w + 8) : 0, g.indices = rd64(PTR(ours) + 0x828);
    g.stride = rd32(PTR(ours) + 0x84c), g.second_stride = rd32(PTR(ours) + 0x86c);
    return g;
}
static Geometry stars_of(uint64_t node) { return (Geometry){.vertices = buffer_of(rd32(node + 0x50)), .second = buffer_of(rd32(node + 0x54)), .indices = buffer_of(rd32(node + 0x58)), .stride = rd32(0x145193e94), .found = 1}; } // (an entry's node keeps their buffer, and at +0x5c how many; the galaxy's two more)
static Geometry grid_of(uint64_t node) { return (Geometry){.vertices = buffer_of(rd32(node + 0x60)), .indices = buffer_of(rd32(node + 0x5c)), .stride = 24, .found = 1}; } // (an engine's node of lines: 18 numbers and eight corners each, how many numbers at +0x58)
int game_draws(void); // vulkan.c: now
static int dropping(void) { static int on = -1; if (on < 0) on = getenv("NMS_VR") && !getenv("NMS_GAME_DRAWS"); return on && render; } // the game's own drawing of the world: unseen(), below

// The game loads a texture's larger sizes once pixels were drawn with it, which it counts on the card. So for what we draw in its place we ask: the textures of a list's materials
// are noted here, and asked for with the game's own function (141885130: which one, how many pixels, which size, -1 as the settings have it) when a frame is shown, on the thread that
// draws, as the game's own round does (1418DB0D0).
enum { NOTED = 4096, NUMBERS = 1 << 18 };
static struct { _Atomic uint64_t materials[NOTED]; _Atomic uint8_t is[NUMBERS]; uint8_t ever[NUMBERS]; uint32_t textures[NOTED], count; pthread_mutex_t lock; } noted = {.lock = PTHREAD_MUTEX_INITIALIZER};
static void note_texture(uint64_t texture) {
    const uint32_t number = texture && rd32(texture + 8) == 7 ? rd32(texture + 0x130) : 0;
    if (!number || number >= NUMBERS || atomic_exchange(&noted.is[number], 1)) return;
    noted.ever[number] = 1;
    pthread_mutex_lock(&noted.lock);
    if (noted.count < NOTED) noted.textures[noted.count++] = number;
    pthread_mutex_unlock(&noted.lock);
}
static void note_textures(uint64_t material) {
    if (!dropping() || !material) return;
    _Atomic uint64_t* const had = &noted.materials[(uint32_t)((material >> 4) * 2654435761u) % NOTED];
    if (atomic_load_explicit(had, memory_order_relaxed) == material || atomic_exchange(had, material) == material) return; // (or another took its place: then it is only looked at again)
    const uint64_t from = rd64(material + 0x268), end = rd64(material + 0x270);
    if (end - from > 0x68 * 32) return;
    for (uint64_t s = from; s < end; s += 0x68) note_texture(rd64(s + 0x48));
}
static uint64_t texture_at(uint32_t number) { // its resource
    const uint64_t all = rd64(0x146f08f20), t = number && number - 1 < rd32(all + 0x5c) ? rd64(rd64(all + 0x60) + 8 * (uint64_t)(number - 1)) : 0;
    return t && rd32(t + 8) == 7 && rd32(t + 0x130) == number ? t : 0;
}
int textures_here(uint64_t image); // textures.c
void textures_said(FILE* f) { // for NMS_MEMORY: all of the game's: bytes, the size loaded and the smallest there is (0: the largest), whether our lists held it, the frame the game last used it in, name, on the card and why (textures.c)
    const uint64_t all = rd64(0x146f08f20);
    for (uint32_t n = 1; f && all && n <= rd32(all + 0x5c); n++) {
        const uint64_t t = texture_at(n);
        if (t) fprintf(f, "named\t%lu\t%d of %d\t%d\t%u\t%.200s\t%d\n", image_bytes(rd64(t + 0x268)), (int16_t)rd16(t + 0x25a), (int16_t)rd16(t + 0x258), n < NUMBERS && noted.ever[n], rd32(t + 0x234), (const char*)(t + 0xc), textures_here(rd64(t + 0x268)));
    }
}
// A request is needed until the size is there: while its loader is busy the game turns it down. After that each one loads the same file again: asked for each frame all the same, it read 200 MB
// a second from the archives for as long as one stood still. One the game paints itself is painted anew, some twenty passes each time.
// So as long as a texture has less than it should, every 16th frame, and after some seconds without a change (there is no more of it) hardly ever.
extern int quality_left_out; // quality.c
static int worth_asking(uint32_t number, uint32_t round) {
    static struct { uint64_t is; uint32_t since; int16_t had; } asked[NUMBERS];
    const uint64_t t = texture_at(number);
    if (!t) return 0;
    const int has = (int16_t)rd16(t + 0x25a), should = (int16_t)rd16(t + 0x3e8) + quality_left_out; // (levels left out)
    if (asked[number].is != t || asked[number].had != has) asked[number].is = t, asked[number].had = (int16_t)has, asked[number].since = round;
    const uint32_t waited = round - asked[number].since;
    return has > (should > 0 ? should : 0) && !((waited + number) % (waited < 600 ? 16 : 1024));
}
void scene_textures(const CPU* c) {
    static uint32_t textures[NOTED], from, round;
    for (uint32_t k = 0; render && k < NMS_ASKS; k++) { const uint64_t of = render->asks(k); if (of && rd32(of + 8) == 7) note_texture(of); else note_textures(of); }
    pthread_mutex_lock(&noted.lock);
    const uint32_t n = noted.count;
    memcpy(textures, noted.textures, n * sizeof *textures), noted.count = 0;
    for (uint32_t i = 0; i < n; i++) atomic_store(&noted.is[textures[i]], 0);
    for (int i = 0; i < NOTED; i++) atomic_store(&noted.materials[i], 0);
    pthread_mutex_unlock(&noted.lock);
    from += 61; // (it takes only some at a time: not always the same first)
    round++;
    for (uint32_t i = 0; i < n; i++) if (!worth_asking(textures[(i + from) % n], round)) textures[(i + from) % n] = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (!textures[(i + from) % n]) continue;
        CPU t = *c;
        t.rsp = (t.rsp - 0x400) & ~15ull;
        call_guest(&t, 0x141885130, textures[(i + from) % n], 0x10000, ~0u, 0);
    }
}

// The plants' lists have an entry for each patch of ground they stand on, all with the same draw: by what tells draws apart, the first of each. (In the renderer they would be found alike only
// after most of the work.) NMS_ALIKE=1 does the work for all, and says which was not alike after all.
typedef struct { uint32_t round, first; uint64_t e; uint8_t flat; } Alike;
static int alike(uint64_t e, uint64_t group, uint32_t n, uint32_t* first) {
    enum { ROOM = 4096 };
    static __thread Alike* seen;
    static __thread uint32_t round;
    if (!seen && !(seen = calloc(ROOM, sizeof *seen))) return 0;
    if (!n) round++;
    const uint8_t flat = rd8(group + 0xcc) == 0xff;
    for (uint32_t k = (rd32(e + 0xf4) * 2654435761u ^ rd32(e + 0xf0) * 40503u) >> 20, left = 64; left; k = (k + 1) % ROOM, left--) {
        Alike* const s = &seen[k];
        if (s->round != round) { *s = (Alike){round, n, e, flat}; return 0; }
        if (rd64(s->e + 0xf0) == rd64(e + 0xf0) && s->flat == flat && rd64(s->e + 0xc0) == rd64(e + 0xc0) && rd64(s->e + 0x60) == rd64(e + 0x60) && rd64(s->e + 0x6c) == rd64(e + 0x6c) && !memcmp((void*)s->e, (void*)e, 64)) { *first = s->first; return 1; }
    }
    return 0;
}
static void hand_over(CPU* c, int kind) { // to our renderer, on the thread that draws the list
    static __thread NmsEntry* entries;
    static __thread uint32_t room;
    char context[33] = "";
    memcpy(context, P(void, 1), 32);
    if (!render->wants(kind, context, A(7))) return;
    const uint64_t list = c->rcx, call = A(7), order = rd64(list), chunks = rd64(list + 0x48);
    const uint32_t count = rd32(list + 0x50);
    if (count > room) { room = count + count / 2, entries = realloc(entries, room * sizeof *entries); if (!entries) stop(c, "no memory for a list", count); }
    static int check = -1;
    if (check < 0) check = getenv("NMS_ALIKE") != NULL;
    const uint8_t only = kind == MESHES && call ? rd8(call + 0x23a) : 0; // (not 0: of the list only the entries with this number)
    uint32_t n = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t k = order ? rd32(order + 4 * i) : i;
        const uint64_t chunk = rd64(chunks + 8 * (uint64_t)(k >> 7)), e = chunk + 0x400 + ENTRY * (uint64_t)(k & 127), more = rd64(chunk + 8 * (uint64_t)(k & 127)), geometry = no_mesh(kind) ? 0 : rd64(e + 0xc0);
        if (!no_mesh(kind) && !geometry) continue;
        if (only && only != rd8(chunk + 0x8400 + (k & 127))) continue;
        uint32_t first = 0;
        const int again = kind == MANY_OF_ONE && (!has_many(e) || alike(e, more, n, &first));
        if (again && !(check && has_many(e))) continue;
        const Geometry g = kind == PARTICLES || kind == EMITTERS || kind == LINES || kind == PATHS ? (Geometry){0} : kind == STARS ? stars_of(more) : kind == GRIDS ? grid_of(more) : geometry_of(c, e, geometry, more);
        note_textures(rd64(kind == PARTICLES ? more + 0xe0 : kind == EMITTERS ? more + 0x190 : kind == LINES || kind == PATHS || kind == STARS || kind == GRIDS ? more + 0x40 : e + 0x60));
        entries[n] = (NmsEntry){e, more, g.vertices, g.second, g.indices, {0}};
        if (kind == MANY_OF_ONE) entries[n].many = many_of(e, more, call);
        if (again) {
            static _Atomic uint32_t same, other;
            const int is = !memcmp(&entries[n].many, &entries[first].many, sizeof entries->many) && entries[n].vertices == entries[first].vertices && entries[n].indices == entries[first].indices && entries[n].places == entries[first].places;
            if ((is ? ++same + other : ++other + same) % 100000 == 0) fprintf(stderr, "scene: %u alike, %u not\n", same, other);
            continue;
        }
        if (kind == EMITTERS || kind == LINES || kind == PATHS) entries[n].many = moved_by(call);
        n++;
    }
    render->list(kind, context, call, entries, n);
}
static void write_emitter(uint64_t node) { // (src/scene/items.cpp, emitter_node)
    uint8_t whole[0x10000];
    write_material(rd64(node + 0x190));
    if (!first_time(node + 2) || here(node, whole, 0x380) != 0x380) return;
    put("memory\0", node, whole, 0x380);
    const uint64_t data = rd64(node + 0x178);
    if (data && here(data, whole, 0x600) == 0x600) put("memory\0", data, whole, 0x600);
    const uint32_t size = 16 * rd32(node + 0x1a0);
    for (int k = 0; size && size <= sizeof whole && k < 4; k++) {
        const uint64_t at = rd64(node + 0x350 + 8 * k);
        if (at && here(at, whole, size) == (int)size) put("memory\0", at, whole, size);
    }
}
static void write_particles(uint64_t emitter) { // how many at +0x50; at +0x60, +0x70 and +0x80 their places, sizes and colors, 16 bytes each, two of each: +0x94 says which
    uint8_t whole[0x20000];
    write_material(rd64(emitter + 0xe0));
    if (!first_time(emitter + 2) || here(emitter, whole, 0x180) <= 0) return;
    put("memory\0", emitter, whole, 0x180);
    const uint64_t more_ = rd64(emitter + 0xd0);
    if (more_ && here(more_, whole, 0x100) == 0x100) put("memory\0", more_, whole, 0x100);
    const uint32_t which = rd32(emitter + 0x94), size = 16 * rd32(emitter + 0x50);
    for (int k = 0; which < 2 && size <= sizeof whole && k < 3; k++) {
        const uint64_t at = rd64(emitter + 0x60 + 0x10 * k + 8 * which);
        if (at && here(at, whole, size) == (int)size) put("memory\0", at, whole, size);
    }
}
static void take(CPU* c, uint64_t function, int kind) {
    const int ground = kind == GROUND; // (list, context, order, order, order, stereo, frustum, call)
    pthread_mutex_lock(&lock);
    if (state != 2) { pthread_mutex_unlock(&lock); return; }
    if (first_time(8)) for (int k = 0; k < 8; k++) if (seas[k]) put("pass\0\0\0", seas[k], (char[]){'S', 'E', 'A', (char)('0' + k), 0}, 5), write_material(seas[k]);
    if (first_time(9)) write_passes(), put("clock\0\0", 0x14724a004, (void*)0x14724a004, 4);
    const uint64_t list = c->rcx, call = A(7), order = rd64(list), chunks = rd64(list + 0x48);
    frame_of_call = rd64(call + 0x110);
    Call about = {.order = U(2), .more = U(3), .stereo = U(5) & 0xff, .count = rd32(list + 0x50), .function = function, .call = call};
    memcpy(about.context, P(void, 1), 32);
    put("call\0\0\0", list, &about, sizeof about);
    put("state\0\0", call, (void*)call, STATE + 0xc00);
    for (uint32_t i = 0; i < about.count; i++) {
        const uint32_t n = order ? rd32(order + 4 * i) : i;
        const uint64_t e = rd64(chunks + 8 * (uint64_t)(n >> 7)) + 0x400 + ENTRY * (uint64_t)(n & 127), more = rd64(rd64(chunks + 8 * (uint64_t)(n >> 7)) + 8 * (uint64_t)(n & 127));
        const uint64_t geometry = no_mesh(kind) ? 0 : rd64(e + 0xc0);
        uint8_t bytes[0x700];
        put("extra\0\0", e, &more, 8); // (before the entry it is of; for the ground, its piece)
        if (ground) follow(more, 1280, 2);
        put("entry\0\0", e, (void*)e, ENTRY);
        follow(rd64(e + 0x60), 1280, 3);
        const uint64_t material = rd64(e + 0x60);
        write_material(material);
        if (kind == STARS) write_material(rd64(more + 0x40)), put("memory\0", more, (void*)more, 0xb0);
        else if (kind == PARTICLES) write_particles(more);
        else if (kind == EMITTERS) write_emitter(more);
        else if (kind == LINES) write_material(rd64(more + 0x40)), put("memory\0", more, (void*)more, 0x260);
        else if (kind == GRIDS) write_material(rd64(more + 0x40)), put("memory\0", more, (void*)more, 0x80);
        else if (kind == PATHS) write_material(rd64(more + 0x40)), put("memory\0", more, (void*)more, 0x100);
        else if (!ground && rd64(e + 0xc8) && rd16(e + 0xdc)) { // its bones, three rows each; and the last frame's
            uint8_t bones[0x8000];
            const int got = here(rd64(e + 0xc8), bones, rd16(e + 0xdc) > 0x400 ? sizeof bones : 32u * rd16(e + 0xdc));
            if (got > 0) put("memory\0", rd64(e + 0xc8), bones, (uint64_t)got);
        }
        Geometry g = {0};
        if (geometry && here(geometry, bytes, sizeof bytes) == sizeof bytes) {
            put("geometry", geometry, bytes, sizeof bytes);
            g = geometry_of(c, e, geometry, more);
        }
        if (ground) g = geometry_of(c, e, 0, more);
        if (kind == STARS) g = stars_of(more);
        if (kind == GRIDS) g = grid_of(more);
        for (int k = 0; k < 3; k++) { Made* m = find(k == 0 ? g.vertices : k == 1 ? g.second : g.indices, 0); if (m && !m->is_image && m->used >= 0) m->used = 1; }
        put("buffers", e, &g, sizeof g);
        if (kind == EMITTERS || kind == LINES || kind == PATHS) { const Many m = moved_by(call); put("many\0\0\0", e, &m, sizeof m); }
        if (kind == MANY_OF_ONE && has_many(e)) {
            const Many m = many_of(e, more, call);
            const uint64_t all[] = {m.which, m.numbers, m.arguments};
            for (int k = 0; k < 3; k++) { Made* b = find(all[k], 0); if (b && !b->is_image && b->used >= 0) b->used = 1; }
            put("many\0\0\0", e, &m, sizeof m);
        }
    }
    pthread_mutex_unlock(&lock);
}
static void after(uint64_t call) { // the constants its last draw was given: what is before where the state's next go
    static uint8_t bytes[0x4000];
    pthread_mutex_lock(&lock);
    if (state == 2) {
        put("after\0\0", call, (void*)(call + STATE), 0xc00 - STATE);
        const uint64_t next = rd64(call + STATE + 0x800); // (where the next draw's go)
        const int got = next > 0x10000 ? here(next - sizeof bytes, bytes, sizeof bytes) : 0;
        if (got > 0) put("bound\0\0", next, bytes, (uint64_t)got);
        put("layout\0", 0x14519c650, (void*)0x14519c650, 0x80);
    }
    pthread_mutex_unlock(&lock);
}
enum { SPACE = 19 * 16 };
static void space_of(uint64_t call) { // what the sky behind the air was just drawn with: among the constants of its draw, which begin where the state's next went
    float v[SPACE / 4];
    const uint64_t next = rd64(call + STATE + 0x800);
    if (next <= 0x10000 || here(next + 0x5f0, v, sizeof v) != sizeof v) return;
    if (render) render->space(v);
    pthread_mutex_lock(&lock);
    if (state == 2) put("space\0\0", call, v, sizeof v);
    pthread_mutex_unlock(&lock);
}
// With our renderer in VR nobody sees what the game itself would draw of the world: its large lists are read and then not drawn, which spares the processor most.
// What other pictures are made from (the ground's cache, what is seen from above) it still draws, and all that is small. NMS_GAME_DRAWS=1: all of it, for comparing.
// Neither what it draws of a thing alone (a creature found, a ship or tool in a menu), which is a picture of the display: such a call's camera looks straight ahead,
// while an eye's sees more to one side and what is for both eyes has none.
uint32_t vulkan_frame(void);
static _Atomic uint32_t previewed; // the last frame with one, plus 1
static _Atomic uint32_t late; // the last frame that drew one among the world's passes, plus 1: then those are carried out, too
int vulkan_in_world(void);
void vulkan_pass_size(uint32_t* w, uint32_t* h);
int previews_late(void) { const uint32_t l = late; return l && vulkan_frame() < l + 4; }
int previews_on(void) { const uint32_t p = previewed; return p && vulkan_frame() < p + 4; }
static int preview(uint64_t call) {
    const float* p = (const float*)(uintptr_t)(call + 0x250 + 0x8e0); // (src/scene/items.cpp: view_of)
    return call && p[11] == -1 && p[8] == 0 && p[0] > 0.01f; // (what is reflected: next to 0)
}
static int unseen(CPU* c) {
    if (!dropping() || game_draws()) return 0;
    if (getenv("NMS_ALONE")) { // which cameras look straight ahead, into what, how often
        static struct { float x, y; uint32_t w, h, times, first, last; char list[33]; } told[64]; static int n; static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
        const float* p = (const float*)(uintptr_t)(A(7) + 0x250 + 0x8e0);
        if (A(7) && p[11] == -1 && p[8] == 0 && p[0] > 0) {
            pthread_mutex_lock(&one);
            uint32_t w, h; vulkan_pass_size(&w, &h);
            int k = 0; while (k < n && (told[k].x != p[0] || told[k].w != w || strncmp(told[k].list, P(char, 1), 32))) k++;
            if (k == n && n < 64) { told[n].x = p[0], told[n].y = p[5], told[n].w = w, told[n].h = h, told[n].first = vulkan_frame(); snprintf(told[n].list, 33, "%.32s", P(char, 1)); n++; fprintf(stderr, "scene: frame %u: a camera straight ahead, %.4f %.4f, into %ux%u, for %.32s%s\n", vulkan_frame(), p[0], p[5], w, h, P(char, 1), preview(A(7)) ? "" : ": not taken for a thing alone"); }
            if (k < n) told[k].times++, told[k].last = vulkan_frame();
            static uint32_t said; if (vulkan_frame() >= said + 500) { said = vulkan_frame(); for (int q = 0; q < n; q++) fprintf(stderr, "scene: alone, to frame %u: %.4f %.4f into %ux%u for %s: %u times, frames %u to %u\n", said, told[q].x, told[q].y, told[q].w, told[q].h, told[q].list, told[q].times, told[q].first, told[q].last); }
            pthread_mutex_unlock(&one);
        }
    }
    if (preview(A(7))) {
        previewed = vulkan_frame() + 1;
        if (vulkan_in_world()) {
            // Carrying out the world's passes costs a Quest's card 10 ms and more a frame, so only for a figure that is drawn in each: those have the picture's shape. A square one
            // (what the visor found) is drawn once, before the world; the next frames' passes are too late for it, and other square ones go on for as long as one plays.
            const float* p = (const float*)(uintptr_t)(A(7) + 0x250 + 0x8e0);
            const int square = p[0] == p[5];
            static _Atomic uint32_t seen[2], said;
            if (seen[square] + 60 < previewed && said++ < 200) {
                uint32_t w, h; vulkan_pass_size(&w, &h);
                fprintf(stderr, "scene: frame %u: a thing alone among the world's passes, camera %.4f %.4f, into %ux%u, for %.32s%s\n", vulkan_frame(), p[0], p[5], w, h, P(char, 1), square ? ": left out" : "");
            }
            seen[square] = previewed;
            if (!square) late = previewed;
        }
        return 0;
    }
    static const char* const lists[] = {"LIT_DEFER", "LIT_DEFER_ZE", "LIT_DEFER_INSTANCE", "LIT_DEFER_ZE_INSTANCE", "LIT_DEFER_N_FACING", "LIT_DEFER_STC_T_SPLIT", "LIT_DEF_F_STC_T_SPLIT", "SHADOW_FADE", "SHADOW_INSTANCE_FADE",
        "DEPTHONLY_DEFER", "DEPTHONLY_DEFER_INSTANCE", "DEPTHONLY_FRWRD", "LIT_FORWARD", "LIT_FRWD_REFR", "LIT_FRWD_NS_NP", "REFL_DUALP_GGX", "HEAVYAIR_SOFT", "TRANSLUCENT_SOFT", "TRNSLCNT_ADDITIVE", "SUBSTANCES"};
    for (size_t i = 0; i < sizeof lists / sizeof *lists; i++) if (!strncmp(P(char, 1), lists[i], 32)) return 1;
    return 0;
}

#define WRAP(at, ground) void __real_M_##at(CPU*); void __wrap_M_##at(CPU* c) { \
    const uint64_t call = state == 2 ? A(7) : 0, space = ground == MESHES && (render || call) && !strcmp(P(char, 1), "LIGHTING") ? A(7) : 0; if (call) take(c, 0x##at, ground); if (render) hand_over(c, ground); if (call || !unseen(c)) __real_M_##at(c); if (call) after(call); if (space) space_of(space); }
WRAP(14190EF50, MESHES) // cEgMeshNode::RenderAsync
WRAP(1419E2C60, GROUND)
WRAP(141988F70, MANY_OF_ONE)
WRAP(141988F80, MANY_OF_ONE) // (the same for both eyes at once)
WRAP(14195DAF0, STARS)
WRAP(14196F4B0, PARTICLES) // the planet's own weather ("HEAVYAIR")
WRAP(1419DF790, LINES) // beams
WRAP(1419EABF0, GRIDS) // the edges of what a scan found in the ground
WRAP(141994FC0, PATHS) // the galaxy's
WRAP(1419C05D0, EMITTERS) // TkParticle::cTkEmitterNode::DrawParticles

// The game keeps the water's numbers up to date, for each planet in turn: into its materials, the first of them at +0x68.
PASSING Vectors __real_N_141704FF0(CPU*, uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9, VF, VF, VF, VF);
PASSING Vectors __wrap_N_141704FF0(CPU* c, uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9, VF a, VF b, VF d, VF e) {
    const Vectors r = __real_N_141704FF0(c, rsp, rcx, rdx, r8, r9, a, b, d, e);
    const uint64_t sea = rd64(rcx + 0x68);
    static _Atomic uint32_t next;
    int k = 0;
    while (k < 8 && seas[k] != sea) k++;
    if (k == 8) seas[next++ % 8] = sea;
    if (render) render->sea(sea);
    return r;
}

// A planet's waves, as the game is about to add them up for the card: 2048 of them in r8, what src/scene/sky.h calls Wave.
PASSING Vectors __real_N_1419FCBC0(CPU*, uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9, VF);
PASSING Vectors __wrap_N_1419FCBC0(CPU* c, uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9, VF a) {
    if (render && r8) render->waves((const float*)r8, 2048);
    return __real_N_1419FCBC0(c, rsp, rcx, rdx, r8, r9, a);
}

// To put the player somewhere (src/render/tags.cpp): as they are about to be moved, by the game's own way of doing that, cGcPlayer::SetToPosition(where: two vectors whose sum it is, facing, speed).
static struct { _Alignas(16) float at[8], facing[4], speed[4]; _Atomic int wanted; } going;
void player_go(const float at[3], const float facing[3]) { memcpy(going.at, at, 12), memcpy(going.facing, facing, 12), going.wanted = 1; }
PASSING Vectors __real_N_14147A610(CPU*, uint64_t rsp, uint64_t rcx, uint64_t r9, VF, VF, VF);
PASSING Vectors __wrap_N_14147A610(CPU* c, uint64_t rsp, uint64_t rcx, uint64_t r9, VF a, VF b, VF d) { // cGcPlayer::Update
    if (atomic_exchange(&going.wanted, 0)) {
        CPU t = *c;
        t.rsp = (rsp - 0x400) & ~15ull;
        call_guest(&t, 0x14149b4c0, rcx, PTR(going.at), PTR(going.facing), PTR(going.speed));
    }
    return __real_N_14147A610(c, rsp, rcx, r9, a, b, d);
}

// ---- The meshes and textures themselves, read back once the frame is submitted; everything is waited for
static uint32_t block(VkFormat f, uint32_t* side) { // bytes of one, and how wide
    *side = f >= VK_FORMAT_BC1_RGB_UNORM_BLOCK && f <= VK_FORMAT_BC7_SRGB_BLOCK ? 4 : 1;
    if (*side == 4) return f <= VK_FORMAT_BC1_RGBA_SRGB_BLOCK || f == VK_FORMAT_BC4_UNORM_BLOCK || f == VK_FORMAT_BC4_SNORM_BLOCK ? 8 : 16;
    switch ((int)f) {
        case VK_FORMAT_R8_UNORM: return 1;
        case VK_FORMAT_R8G8_UNORM: case VK_FORMAT_R16_UNORM: case VK_FORMAT_R16_SFLOAT: return 2;
        case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SRGB: case VK_FORMAT_B8G8R8A8_UNORM: case VK_FORMAT_B8G8R8A8_SRGB: case VK_FORMAT_A2B10G10R10_UNORM_PACK32: case VK_FORMAT_B10G11R11_UFLOAT_PACK32: case VK_FORMAT_R16G16_SFLOAT: case VK_FORMAT_R16G16_UNORM: case VK_FORMAT_R32_SFLOAT: return 4;
        case VK_FORMAT_R16G16B16A16_SFLOAT: case VK_FORMAT_R16G16B16A16_UNORM: return 8;
        case VK_FORMAT_R32G32B32A32_SFLOAT: return 16;
    }
    return 0;
}
void scene_shown(uint32_t frame, VkDevice device, VkQueue queue, uint32_t kind, void* (*host)(const char*)) {
    if (!scene_wanted()) return;
    if (state == 1) { if (frame + 1 >= wanted) state = 2; return; }
    pthread_mutex_lock(&lock);
    write_lamps();
    state = 3;
#define VK(name) const PFN_##name name = (PFN_##name)host(#name)
    VK(vkCreateBuffer); VK(vkAllocateMemory); VK(vkBindBufferMemory); VK(vkMapMemory); VK(vkCreateCommandPool); VK(vkAllocateCommandBuffers); VK(vkBeginCommandBuffer); VK(vkEndCommandBuffer);
    VK(vkCmdCopyBuffer); VK(vkCmdCopyImageToBuffer); VK(vkCmdPipelineBarrier); VK(vkQueueSubmit); VK(vkQueueWaitIdle); VK(vkDeviceWaitIdle); VK(vkResetCommandPool);
    VkBuffer to; VkDeviceMemory memory; VkCommandPool pool; VkCommandBuffer b; uint8_t* at;
    vkDeviceWaitIdle(device);
    vkCreateBuffer(device, &(VkBufferCreateInfo){VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = BATCH, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT}, NULL, &to);
    if (vkAllocateMemory(device, &(VkMemoryAllocateInfo){VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, BATCH, kind}, NULL, &memory)) stop(NULL, "no memory for the scene", 0);
    vkBindBufferMemory(device, to, memory, 0);
    vkMapMemory(device, memory, 0, BATCH, 0, (void**)&at);
    vkCreateCommandPool(device, &(VkCommandPoolCreateInfo){VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}, NULL, &pool);
    vkAllocateCommandBuffers(device, &(VkCommandBufferAllocateInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1}, &b);
    uint32_t count[2] = {0, 0}, left = 0;
    uint64_t total = 0;
    for (int images = 0; images < 2; images++) for (uint32_t k = 0; k < HASH; k++) {
        const Made* m = &made[k];
        if (m->used <= 0 || m->is_image != images) continue;
        VkBufferImageCopy parts[16];
        uint64_t size = m->size;
        uint32_t side = 1, n = 0;
        const VkImageCreateInfo* i = &m->image;
        if (m->is_image) {
            const uint32_t each = block(i->format, &side);
            if (!each || i->imageType == VK_IMAGE_TYPE_1D || i->samples != VK_SAMPLE_COUNT_1_BIT || !(i->usage & VK_IMAGE_USAGE_SAMPLED_BIT) || (i->usage & VK_IMAGE_USAGE_STORAGE_BIT && i->extent.depth == 1) || i->extent.width == 1280) { left++; continue; }
            for (size = 0; n < i->mipLevels && n < 16; n++) {
                const uint32_t w = i->extent.width >> n ? i->extent.width >> n : 1, h = i->extent.height >> n ? i->extent.height >> n : 1;
                parts[n] = (VkBufferImageCopy){.bufferOffset = size, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, n, 0, i->arrayLayers}, .imageExtent = {w, h, i->extent.depth >> n ? i->extent.depth >> n : 1}};
                size += (uint64_t)((w + side - 1) / side) * ((h + side - 1) / side) * each * i->arrayLayers * parts[n].imageExtent.depth;
                size = (size + 15) & ~15ull;
            }
        }
        if (!size || size > (m->is_image ? BATCH : BATCH / 4)) { left++; continue; }
        vkResetCommandPool(device, pool, 0);
        vkBeginCommandBuffer(b, &(VkCommandBufferBeginInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO});
        if (!m->is_image) vkCmdCopyBuffer(b, (VkBuffer)m->of, to, 1, &(VkBufferCopy){0, 0, size});
        else for (int back = 0; back < 2; back++) {
            const VkImageLayout is = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, copy = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            const VkImageMemoryBarrier r = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT, back ? copy : is, back ? is : copy, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
                (VkImage)m->of, {VK_IMAGE_ASPECT_COLOR_BIT, 0, i->mipLevels, 0, i->arrayLayers}};
            vkCmdPipelineBarrier(b, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &r);
            if (!back) vkCmdCopyImageToBuffer(b, (VkImage)m->of, copy, to, n, parts);
        }
        vkEndCommandBuffer(b);
        if (vkQueueSubmit(queue, 1, &(VkSubmitInfo){VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &b}, VK_NULL_HANDLE) || vkQueueWaitIdle(queue)) { fprintf(stderr, "scene: the card gave up at %s %#lx, format %d, %ux%u, use %#x, flags %#x\n", images ? "image" : "buffer", m->of, i->format, i->extent.width, i->extent.height, i->usage, i->flags); images = 2; break; }
        if (m->is_image) { const uint32_t about[8] = {(uint32_t)i->format, i->extent.width, i->extent.height, i->mipLevels, i->arrayLayers, i->usage, i->flags, i->extent.depth}; put("image\0\0", m->of, about, sizeof about); }
        put(m->is_image ? "pixels\0" : "buffer\0", m->of, at, size);
        count[m->is_image]++, total += size;
    }
    fclose(out);
    fprintf(stderr, "scene: written: %u buffers, %u images, %.0f MB; %u images left out; %u pieces of memory\n", count[0], count[1], (double)total / 1e6, left, seen_count);
    pthread_mutex_unlock(&lock);
}
