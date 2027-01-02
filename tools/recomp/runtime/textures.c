// The game loads far more textures than it draws with: standing on a planet 1.4 GB of them, 124 MB of which anything drawn used. So a texture is on the card only from its first use on. Until
// then its image has no memory, and what the game fills it with is in a file without a name in NMS_HOME. A use is a view of it in a descriptor set of the game's, or our renderer
// looking it up. Then it gets memory of ours, and is filled before what is submitted next. Its views are made at that time too (a view may only be made of an image with
// memory): the game holds addresses of ours for them, which are changed for the real ones where it writes them into descriptor sets, the only place it uses a texture's view.
// Only with our renderer in VR. NMS_ALL_TEXTURES=1: without this.
#define _GNU_SOURCE
#include "windows.h"
#include <fcntl.h>
#include <linux/falloc.h>
#include <stdatomic.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include "textures.h"
extern void* vulkan_host(const char* name);
void player_go(const float at[3], const float facing[3]); // scene.c
#define HOST(name) ({ static PFN_##name f; if (!f) f = (PFN_##name)vulkan_host(#name); f; })

static VkDevice device;
static VkPhysicalDevice card;
static const NmsRender* render;
static int on;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; // (inside the queue's, never around it)

typedef struct { VkBufferImageCopy copy; uint64_t at, bytes; } Part; // at: in the file
typedef struct Block Block;
typedef struct {
    VkImage image;
    VkImageCreateInfo info;
    _Atomic int here; // on the card; 1: a descriptor set of the game's was the first use, 2: our renderer, 3: a copy from or to it
    VkImageLayout layout; // that the game has it in
    Part* parts;
    uint32_t count, waiting; // waiting: copies of commands not yet submitted
    Block* block;
    uint64_t at, bytes;
} Texture;
typedef struct { Texture* of; VkImageViewCreateInfo info; VkImageView real; } View;

// ---- Tables: handles to what is ours. Read without the lock; a place once taken by a handle is only given to another when it holds nothing.
enum { ROOM = 1 << 18 };
typedef struct { _Atomic uint64_t key[ROOM]; void* _Atomic is[ROOM]; } Table;
static Table images, buffers, memories;
static uint32_t place(uint64_t h) { return (uint32_t)((h ^ h >> 21) * 2654435761u) >> 14; }
static void* find(Table* t, uint64_t h) { for (uint32_t i = place(h);; i = (i + 1) % ROOM) { const uint64_t k = t->key[i]; if (k == h) return t->is[i]; if (!k) return NULL; } }
static void put(Table* t, uint64_t h, void* is) { // (with the lock)
    uint32_t empty = ~0u;
    for (uint32_t i = place(h);; i = (i + 1) % ROOM) {
        const uint64_t k = t->key[i];
        if (k == h) { t->is[i] = is; return; }
        if (k && !t->is[i] && empty == ~0u) empty = i;
        if (k) continue;
        if (!is) return;
        if (empty == ~0u) empty = i;
        t->is[empty] = is, t->key[empty] = h;
        return;
    }
}

// ---- The views the game holds: addresses within here
enum { VIEWS = 1 << 18 };
static View* views; // [VIEWS], reserved
static uint32_t next_view, free_views; // free: the first of those given back, + 1; each says the next in info.flags
static View* view_of(uint64_t h) { return h >= PTR(views) && h < PTR(views + VIEWS) ? (View*)h : NULL; }

// ---- The file
static int file = -2;
static uint64_t file_end;
static int opened(void) {
    if (file != -2) return file;
    char at[512];
    snprintf(at, sizeof at, "%s/textures.XXXXXX", getenv("NMS_HOME") ? getenv("NMS_HOME") : ".");
    file = mkstemp(at);
    if (file >= 0) unlink(at); else fprintf(stderr, "textures: no file for them, all go to the card\n");
    return file;
}
static uint32_t block_bytes(VkFormat f, uint32_t* side) { // of a block and how wide it is; 0: a format not known here
    *side = 1;
    switch ((int)f) {
    case VK_FORMAT_R8_UNORM: return 1;
    case VK_FORMAT_R8G8_UNORM: case VK_FORMAT_R16_UNORM: case VK_FORMAT_R16_SFLOAT: return 2;
    case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SRGB: case VK_FORMAT_B8G8R8A8_UNORM: case VK_FORMAT_B8G8R8A8_SRGB: case VK_FORMAT_B10G11R11_UFLOAT_PACK32: case VK_FORMAT_A2B10G10R10_UNORM_PACK32: case VK_FORMAT_R16G16_SFLOAT: case VK_FORMAT_R32_SFLOAT: return 4;
    case VK_FORMAT_R16G16B16A16_SFLOAT: case VK_FORMAT_R16G16B16A16_UNORM: return 8;
    case VK_FORMAT_R32G32B32A32_SFLOAT: return 16;
    }
    if (f < VK_FORMAT_BC1_RGB_UNORM_BLOCK || f > VK_FORMAT_BC7_SRGB_BLOCK) return 0;
    *side = 4;
    return f <= VK_FORMAT_BC1_RGBA_SRGB_BLOCK || f == VK_FORMAT_BC4_UNORM_BLOCK || f == VK_FORMAT_BC4_SNORM_BLOCK ? 8 : 16;
}
static uint64_t part_bytes(VkFormat f, const VkBufferImageCopy* c) { // from bufferOffset on
    uint32_t side;
    const uint64_t each = block_bytes(f, &side), row = c->bufferRowLength ? c->bufferRowLength : c->imageExtent.width, rows = c->bufferImageHeight ? c->bufferImageHeight : c->imageExtent.height;
    const uint64_t across = (row + side - 1) / side, down = (rows + side - 1) / side, wide = (c->imageExtent.width + side - 1) / side, high = (c->imageExtent.height + side - 1) / side;
    return (across * down * (c->imageSubresource.layerCount - 1) + across * (high - 1) + wide) * each;
}

// ---- What the game copies from: where its buffers are in memory
typedef struct { uint64_t memory, offset; } Bound;
typedef struct { uint8_t* base; uint64_t offset; } Mapped; // base: of `offset`
static const uint8_t* bytes_of(uint64_t buffer) {
    const Bound* b = find(&buffers, buffer);
    if (!b || !b->memory) return NULL;
    Mapped* m = find(&memories, b->memory);
    if (!m) { // (not mapped now: by us then, until the game does)
        void* at;
        if (HOST(vkMapMemory)(device, (VkDeviceMemory)b->memory, 0, VK_WHOLE_SIZE, 0, &at)) return NULL;
        static int said;
        if (!said++) fprintf(stderr, "textures: a buffer that is not mapped\n");
        static __thread uint64_t mapped; // (it stays mapped: unmapped by whoever is next)
        mapped = b->memory;
        m = calloc(1, sizeof *m), m->base = at, m->offset = 0;
        put(&memories, mapped, m);
    }
    return m->base - m->offset + b->offset;
}
typedef struct { uint64_t commands, buffer; Texture *to, *from; union { VkBufferImageCopy fill; VkImageCopy copy; }; } Copy; // recorded, not yet submitted: from a buffer, or of one level and layer of another of ours
static Copy* copies;
static _Atomic uint32_t copies_count;
static uint32_t copies_room;
static struct { uint64_t made, made_bytes, used, used_bytes, reads; double seconds; uint64_t written; uint32_t missed, empty; } sums;
static uint64_t now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec; }
static void use(Texture* t, int why);
static void take(const Copy* c); // carries it out: in the file, or if the texture is on the card by commands of ours (with the lock)

// ---- Memory for those that are used: blocks, the first gap that is large enough
enum { BLOCK = 32 << 20, GAPS = 4096 };
struct Block { VkDeviceMemory memory; uint64_t size; uint32_t kind, gaps; struct { uint64_t at, size; } gap[GAPS]; Block* next; };
static Block* blocks;
static uint64_t blocks_bytes;
static uint32_t memory_kind(uint32_t bits, uint32_t flags) {
    VkPhysicalDeviceMemoryProperties kinds;
    HOST(vkGetPhysicalDeviceMemoryProperties)(card, &kinds);
    for (uint32_t k = 0; k < kinds.memoryTypeCount; k++) if (bits >> k & 1 && (kinds.memoryTypes[k].propertyFlags & flags) == flags) return k;
    return ~0u;
}
static int fit(Block* b, const VkMemoryRequirements* need, uint64_t* at) {
    for (uint32_t g = 0; g < b->gaps; g++) {
        const uint64_t from = b->gap[g].at, end = from + b->gap[g].size, a = (from + need->alignment - 1) & ~(need->alignment - 1);
        if (a + need->size > end || (a > from && b->gaps == GAPS)) continue;
        const uint64_t left = end - a - need->size;
        if (a > from) { b->gap[g].size = a - from; if (left) b->gap[b->gaps].at = a + need->size, b->gap[b->gaps++].size = left; }
        else if (left) b->gap[g].at = a + need->size, b->gap[g].size = left;
        else b->gap[g] = b->gap[--b->gaps];
        *at = a;
        return 1;
    }
    return 0;
}
static VkResult memory_for(Texture* t) {
    VkMemoryRequirements need;
    HOST(vkGetImageMemoryRequirements)(device, t->image, &need);
    const uint32_t kind = memory_kind(need.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    Block* b = blocks;
    while (b && (b->kind != kind || !fit(b, &need, &t->at))) b = b->next;
    if (!b) {
        b = calloc(1, sizeof *b);
        b->size = need.size > BLOCK / 4 ? need.size : BLOCK, b->kind = kind;
        const VkResult r = HOST(vkAllocateMemory)(device, &(VkMemoryAllocateInfo){VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, b->size, kind}, NULL, &b->memory);
        if (r) { free(b); return r; }
        b->gaps = 1, b->gap[0].at = 0, b->gap[0].size = b->size, b->next = blocks, blocks = b, blocks_bytes += b->size;
        fit(b, &need, &t->at);
    }
    t->block = b, t->bytes = need.size;
    return HOST(vkBindImageMemory)(device, t->image, b->memory, t->at);
}
static void give_back(Texture* t) {
    Block* b = t->block;
    uint64_t at = t->at, size = t->bytes;
    for (uint32_t g = 0; g < b->gaps;) { // (with those beside it)
        if (b->gap[g].at + b->gap[g].size == at) at = b->gap[g].at; else if (b->gap[g].at != at + size) { g++; continue; }
        size += b->gap[g].size, b->gap[g] = b->gap[--b->gaps], g = 0;
    }
    if (b->gaps < GAPS) b->gap[b->gaps].at = at, b->gap[b->gaps++].size = size;
    if (size != b->size) return;
    HOST(vkFreeMemory)(device, b->memory, NULL), blocks_bytes -= b->size;
    for (Block** p = &blocks; *p; p = &(*p)->next) if (*p == b) { *p = b->next; break; }
    free(b);
}

// ---- Filling them: commands of ours, submitted before the next of anybody's
enum { STAGE = 8 << 20 };
typedef struct Load { VkCommandBuffer commands; VkFence fence; VkBuffer buffer; VkDeviceMemory memory; uint8_t* at; uint64_t size, used; int state; struct Load* next; } Load; // state: 0 free, 1 being filled, 2 submitted
static Load* loads;
static _Atomic int loading; // some are being filled
static VkCommandPool pool;
static Load* load_with(uint64_t bytes) {
    for (Load* l = loads; l; l = l->next) if (l->state == 1 && l->used + bytes <= l->size) return l;
    for (Load* l = loads; l; l = l->next) if (l->state == 2 && !HOST(vkGetFenceStatus)(device, l->fence)) {
        l->state = 0;
        if (l->size > STAGE) HOST(vkDestroyBuffer)(device, l->buffer, NULL), HOST(vkFreeMemory)(device, l->memory, NULL), l->buffer = 0, l->size = 0;
    }
    Load* l = loads;
    while (l && !(l->state == 0 && (!l->size || l->size >= bytes))) l = l->next;
    if (!l) {
        l = calloc(1, sizeof *l);
        if (!pool && HOST(vkCreateCommandPool)(device, &(VkCommandPoolCreateInfo){VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, 0}, NULL, &pool)) return NULL;
        if (HOST(vkAllocateCommandBuffers)(device, &(VkCommandBufferAllocateInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1}, &l->commands)) return NULL;
        HOST(vkCreateFence)(device, &(VkFenceCreateInfo){VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}, NULL, &l->fence);
        l->next = loads, loads = l;
    } else HOST(vkResetFences)(device, 1, &l->fence);
    if (!l->size) {
        VkMemoryRequirements need;
        l->size = bytes > STAGE ? bytes : STAGE;
        if (HOST(vkCreateBuffer)(device, &(VkBufferCreateInfo){VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = l->size, .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT}, NULL, &l->buffer)) return NULL;
        HOST(vkGetBufferMemoryRequirements)(device, l->buffer, &need);
        const VkMemoryAllocateInfo a = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, need.size, memory_kind(need.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
        void* at;
        if (HOST(vkAllocateMemory)(device, &a, NULL, &l->memory) || HOST(vkBindBufferMemory)(device, l->buffer, l->memory, 0) || HOST(vkMapMemory)(device, l->memory, 0, VK_WHOLE_SIZE, 0, &at)) return NULL;
        l->at = at;
    }
    HOST(vkBeginCommandBuffer)(l->commands, &(VkCommandBufferBeginInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT});
    l->state = 1, l->used = 0, loading = 1;
    return l;
}
static void turn(VkCommandBuffer b, VkImage image, VkImageLayout from, VkImageLayout to) {
    const VkImageMemoryBarrier m = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, from, to, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
        image, {VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS}};
    HOST(vkCmdPipelineBarrier)(b, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &m);
}
static void forget(Texture* t) { // its part of the file
    for (uint32_t k = 0; k < t->count; k++) if (t->parts[k].at != ~0ull) fallocate(file, FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE, (off_t)t->parts[k].at, (off_t)((t->parts[k].bytes + 4095) & ~4095ull));
    free(t->parts), t->parts = NULL, t->count = 0;
}
static void drop_copies(Texture* t, uint64_t commands, int taken) { // those into it, or of these commands
    Copy few[64], *some = few;
    uint32_t kept = 0, n = 0;
    if (copies_count > 64 && !(some = malloc(copies_count * sizeof *some))) abort();
    for (uint32_t k = 0; k < copies_count; k++) if ((t && copies[k].to == t) || (commands && copies[k].commands == commands)) some[n++] = copies[k]; else copies[kept++] = copies[k];
    copies_count = kept;
    for (uint32_t k = 0; k < n; k++) { some[k].to->waiting--; if (taken) take(&some[k]); }
    if (some != few) free(some);
}
static void use(Texture* t, int why) { // (with the lock)
    if (t->here) return;
    const uint64_t from = now_ns();
    if (t->waiting) drop_copies(t, 0, 1);
    const VkResult r = memory_for(t);
    if (r) { static int said; if (!said++) fprintf(stderr, "textures: no memory for one: %d\n", r); }
    uint64_t bytes = 0;
    for (uint32_t k = 0; k < t->count; k++) if (t->parts[k].at != ~0ull) bytes += (t->parts[k].bytes + 15) & ~15ull;
    if (!r && (bytes || t->layout != VK_IMAGE_LAYOUT_UNDEFINED)) {
        Load* l = load_with(bytes);
        if (l) {
            turn(l->commands, t->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            for (uint32_t k = 0; k < t->count; k++) {
                const Part* p = &t->parts[k];
                if (p->at == ~0ull) continue;
                for (uint64_t n = 0; n < p->bytes;) { const ssize_t got = pread(file, l->at + l->used + n, p->bytes - n, (off_t)(p->at + n)); if (got <= 0) { sums.missed++; break; } n += (uint64_t)got; }
                VkBufferImageCopy c = p->copy;
                c.bufferOffset = l->used;
                HOST(vkCmdCopyBufferToImage)(l->commands, l->buffer, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
                l->used += (p->bytes + 15) & ~15ull;
            }
            if (t->layout != VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && t->layout != VK_IMAGE_LAYOUT_UNDEFINED) turn(l->commands, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, t->layout);
        }
    }
    forget(t);
    sums.used++, sums.used_bytes += t->bytes, sums.seconds += (double)(now_ns() - from) / 1e9;
    t->here = why;
}
static Part* new_part(Texture* t, const VkBufferImageCopy* c) {
    t->parts = realloc(t->parts, (t->count + 1) * sizeof *t->parts);
    if (!t->parts) abort();
    Part* p = &t->parts[t->count++];
    *p = (Part){*c, file_end, part_bytes(t->info.format, c)};
    file_end += (p->bytes + 4095) & ~4095ull, sums.written += p->bytes;
    return p;
}
static int written(const uint8_t* from, uint64_t at, uint64_t bytes) {
    for (uint64_t n = 0; n < bytes;) {
        const ssize_t w = pwrite(file, from + n, bytes - n, (off_t)(at + n));
        if (w <= 0) { fprintf(stderr, "textures: the file is full\n"); sums.missed++; return 0; }
        n += (uint64_t)w;
    }
    return 1;
}
static const Part* part_with(const Texture* t, const VkImageCopy* c, uint64_t* skip) { // the last that filled just that part of one level and layer; skip: to that layer in it
    const VkImageSubresourceLayers* b = &c->srcSubresource;
    for (uint32_t k = t->count; k--;) {
        const Part* p = &t->parts[k];
        const VkImageSubresourceLayers* a = &p->copy.imageSubresource;
        if (a->mipLevel != b->mipLevel || b->baseArrayLayer < a->baseArrayLayer || b->baseArrayLayer >= a->baseArrayLayer + a->layerCount) continue;
        if (memcmp(&p->copy.imageOffset, &c->srcOffset, sizeof c->srcOffset) || memcmp(&p->copy.imageExtent, &c->extent, sizeof c->extent)) return NULL;
        VkBufferImageCopy one = p->copy, two = one;
        one.imageSubresource.layerCount = 1, two.imageSubresource.layerCount = 2;
        *skip = (part_bytes(t->info.format, &two) - part_bytes(t->info.format, &one)) * (b->baseArrayLayer - a->baseArrayLayer);
        return p;
    }
    return NULL;
}
static void take(const Copy* c) {
    Texture *t = c->to, *s = c->from;
    if (!s) {
        const uint8_t* const from = bytes_of(c->buffer);
        if (!from) { sums.missed++; return; }
        if (!t->here) { const Part* p = new_part(t, &c->fill); written(from + c->fill.bufferOffset, p->at, p->bytes); return; }
        const uint64_t bytes = part_bytes(t->info.format, &c->fill);
        Load* l = load_with(bytes + 16);
        if (!l) { sums.missed++; return; }
        VkBufferImageCopy part = c->fill;
        memcpy(l->at + l->used, from + c->fill.bufferOffset, bytes), part.bufferOffset = l->used, l->used += (bytes + 15) & ~15ull;
        turn(l->commands, t->image, t->layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        HOST(vkCmdCopyBufferToImage)(l->commands, l->buffer, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &part);
        if (t->layout != VK_IMAGE_LAYOUT_UNDEFINED) turn(l->commands, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, t->layout);
        return;
    }
    if (s->waiting) drop_copies(s, 0, 1); // (what was to come into it first)
    uint64_t skip = 0;
    const Part* p = s->here ? NULL : part_with(s, &c->copy, &skip);
    if (!s->here && !s->count) { sums.empty++; return; } // (nothing was ever in it)
    if (p && !t->here) {
        const uint64_t from = p->at + skip;
        VkBufferImageCopy part = p->copy;
        part.imageSubresource = c->copy.dstSubresource, part.imageOffset = c->copy.dstOffset, part.bufferOffset = 0;
        const Part* q = new_part(t, &part);
        uint8_t some[65536];
        for (uint64_t n = 0; n < q->bytes;) {
            const size_t want = q->bytes - n < sizeof some ? q->bytes - n : sizeof some;
            const ssize_t got = pread(file, some, want, (off_t)(from + n));
            if (got <= 0 || !written(some, q->at + n, (uint64_t)got)) { sums.missed++; break; }
            n += (uint64_t)got;
        }
        return;
    }
    use(s, 3), use(t, 3);
    Load* l = load_with(0);
    if (!l) { sums.missed++; return; }
    turn(l->commands, s->image, s->layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL), turn(l->commands, t->image, t->layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    HOST(vkCmdCopyImage)(l->commands, s->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c->copy);
    if (s->layout != VK_IMAGE_LAYOUT_UNDEFINED) turn(l->commands, s->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s->layout);
    if (t->layout != VK_IMAGE_LAYOUT_UNDEFINED) turn(l->commands, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, t->layout);
}
static void use_image(uint64_t image, int why) {
    Texture* t = on ? find(&images, image) : NULL;
    if (!t || t->here) return;
    pthread_mutex_lock(&lock);
    if (find(&images, image) == t) use(t, why);
    pthread_mutex_unlock(&lock);
}
void textures_use(uint64_t image) { use_image(image, 3); }
static void looked_at(uint64_t image) { use_image(image, 2); }
int textures_here(uint64_t image) { const Texture* t = on ? find(&images, image) : NULL; return t ? t->here : 4; }
void textures_before(VkQueue queue) {
    if (!loading) return;
    pthread_mutex_lock(&lock);
    for (Load* l = loads; l; l = l->next) if (l->state == 1) {
        HOST(vkEndCommandBuffer)(l->commands);
        const VkResult r = HOST(vkQueueSubmit)(queue, 1, &(VkSubmitInfo){VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &l->commands}, l->fence);
        if (r) fprintf(stderr, "textures: not submitted: %d\n", r);
        l->state = 2;
    }
    loading = 0;
    pthread_mutex_unlock(&lock);
}

// ---- What the game does with them
static VkQueue the_queue;
static void before(void) { if (loading && the_queue) textures_before(the_queue); }
void textures_start(VkDevice d, VkPhysicalDevice of, const NmsRender* r) {
    static const NmsGame game = {looked_at, before, player_go};
    device = d, card = of, render = r;
    if (render) render->game(&game); // (also where its textures stay its own: for the jump to a tag)
    if (!render || !getenv("NMS_VR") || getenv("NMS_GAME_DRAWS") || getenv("NMS_ALL_TEXTURES") || getenv("NMS_SCENE") || getenv("NMS_PASSES")) return;
    views = mmap(NULL, VIEWS * sizeof(View), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (views == MAP_FAILED || opened() < 0) return;
    HOST(vkGetDeviceQueue)(device, 0, 0, &the_queue); // (family 0, as the game's: vulkan.c)
    on = 1;
}
void textures_made(uint64_t image, const VkImageCreateInfo* i) {
    uint32_t side;
    if (!on || i->imageType != VK_IMAGE_TYPE_2D || i->samples != VK_SAMPLE_COUNT_1_BIT || i->tiling != VK_IMAGE_TILING_OPTIMAL || i->usage & ~(VkImageUsageFlags)(VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)
        || !(i->usage & VK_IMAGE_USAGE_SAMPLED_BIT) || i->pNext || !block_bytes(i->format, &side)) {
        if (on && getenv("NMS_COPIES")) { static _Atomic int n; if (n++ < 4000) fprintf(stderr, "textures: not one: format %d, tiling %d, usage %#x, flags %#x, next %d, type %d, layout %d, mips %u, layers %u\n", i->format, i->tiling, i->usage, i->flags, i->pNext ? ((const VkBaseInStructure*)i->pNext)->sType : 0, i->imageType, i->initialLayout, i->mipLevels, i->arrayLayers); }
        return;
    }
    Texture* t = calloc(1, sizeof *t);
    if (!t) abort();
    t->image = (VkImage)image, t->info = *i;
    pthread_mutex_lock(&lock);
    put(&images, image, t), sums.made++;
    pthread_mutex_unlock(&lock);
}
int textures_ours(uint64_t image) { return on && find(&images, image) != NULL; }
int textures_small(uint64_t image, VkMemoryRequirements* need) { if (!textures_ours(image)) return 0; need->size = need->alignment = 256; return 1; }
static Copy* new_copy(void) {
    if (copies_count == copies_room) copies_room = 2 * copies_room + 64, copies = realloc(copies, copies_room * sizeof *copies);
    if (!copies) abort();
    return &copies[copies_count++];
}
int textures_filled(uint64_t commands, uint64_t buffer, uint64_t image, uint32_t count, const VkBufferImageCopy* parts) {
    Texture* t = on ? find(&images, image) : NULL;
    if (!t || t->here) return 0;
    pthread_mutex_lock(&lock);
    if (t->here) { pthread_mutex_unlock(&lock); return 0; }
    for (uint32_t k = 0; k < count; k++) {
        *new_copy() = (Copy){commands, buffer, t, NULL, {.fill = parts[k]}}, t->waiting++;
        sums.made_bytes += part_bytes(t->info.format, &parts[k]);
    }
    pthread_mutex_unlock(&lock);
    return 1;
}
int textures_copied(uint64_t commands, uint64_t from, uint64_t to, uint32_t count, const VkImageCopy* all) { // (the game copies the small levels of a texture into the larger one that takes its place) 1: done here, when it is submitted
    Texture *s = on ? find(&images, from) : NULL, *t = on ? find(&images, to) : NULL;
    if (!s || !t || s->here || t->here || s->info.format != t->info.format) return 0;
    pthread_mutex_lock(&lock);
    const int ours = !s->here && !t->here;
    for (uint32_t k = 0; ours && k < count; k++) for (uint32_t l = 0; l < all[k].srcSubresource.layerCount; l++) {
        VkImageCopy one = all[k];
        one.srcSubresource.baseArrayLayer += l, one.dstSubresource.baseArrayLayer += l, one.srcSubresource.layerCount = one.dstSubresource.layerCount = 1;
        *new_copy() = (Copy){commands, 0, t, s, {.copy = one}}, t->waiting++;
    }
    pthread_mutex_unlock(&lock);
    return ours;
}
void textures_begin(uint64_t commands) { if (!copies_count) return; pthread_mutex_lock(&lock); drop_copies(NULL, commands, 0); pthread_mutex_unlock(&lock); }
void textures_submit(uint32_t count, const VkSubmitInfo* all) {
    if (!copies_count) return;
    pthread_mutex_lock(&lock);
    for (uint32_t i = 0; i < count; i++) for (uint32_t k = 0; k < all[i].commandBufferCount && copies_count; k++) drop_copies(NULL, (uint64_t)all[i].pCommandBuffers[k], 1);
    pthread_mutex_unlock(&lock);
}
int textures_view(const VkImageViewCreateInfo* i, uint64_t* view) { // (always one of ours, whether the texture is here or not: a use is seen by it)
    Texture* t = on ? find(&images, (uint64_t)i->image) : NULL;
    if (!t) return 0;
    if (i->pNext) { textures_use((uint64_t)i->image); return 0; }
    pthread_mutex_lock(&lock);
    View* v = free_views ? &views[free_views - 1] : next_view < VIEWS ? &views[next_view++] : NULL;
    if (!v) { fprintf(stderr, "textures: too many views\n"); abort(); }
    if (free_views) free_views = v->info.flags;
    *v = (View){t, *i, VK_NULL_HANDLE};
    pthread_mutex_unlock(&lock);
    *view = PTR(v);
    return 1;
}
static VkImageView real_view(View* v) {
    VkImageView is = __atomic_load_n(&v->real, __ATOMIC_ACQUIRE);
    if (is) return is;
    pthread_mutex_lock(&lock);
    if (!v->real) {
        use(v->of, 1);
        if (HOST(vkCreateImageView)(device, &v->info, NULL, &is)) fprintf(stderr, "textures: no view\n");
        __atomic_store_n(&v->real, is, __ATOMIC_RELEASE);
    }
    is = v->real;
    pthread_mutex_unlock(&lock);
    return is;
}
void textures_gone(uint64_t h) {
    if (!on || !h) return;
    if (!find(&images, h) && !find(&buffers, h)) return;
    pthread_mutex_lock(&lock);
    Texture* t = find(&images, h);
    Bound* b = find(&buffers, h);
    if (t) {
        for (uint32_t k = 0; k < copies_count; k++) if (copies[k].from == t) { drop_copies(copies[k].to, 0, 1), k = ~0u; } // (before what they read is gone)
        drop_copies(t, 0, 0), forget(t);
        if (t->block) give_back(t), sums.used--, sums.used_bytes -= t->bytes;
        put(&images, h, NULL), sums.made--, free(t);
    }
    if (b) put(&buffers, h, NULL), free(b);
    pthread_mutex_unlock(&lock);
}
void textures_buffer(uint64_t buffer, const VkBufferCreateInfo* i) {
    if (!on || !(i->usage & VK_BUFFER_USAGE_TRANSFER_SRC_BIT)) return;
    pthread_mutex_lock(&lock);
    put(&buffers, buffer, calloc(1, sizeof(Bound)));
    pthread_mutex_unlock(&lock);
}
void block_used(uint64_t of, uint64_t at); // vulkan.c
static void bound(uint64_t buffer, uint64_t memory, uint64_t offset) { block_used(memory, offset); Bound* b = on ? find(&buffers, buffer) : NULL; if (b) b->offset = offset, b->memory = memory; }
static void t_bind(CPU* c) { bound(A(1), A(2), A(3)); GIVE((uint32_t)HOST(vkBindBufferMemory)(P(void, 0), P(void, 1), P(void, 2), A(3))); }
static void t_bind2(CPU* c) {
    const VkBindBufferMemoryInfo* i = P(VkBindBufferMemoryInfo, 2);
    for (uint32_t k = 0; k < U(1); k++) bound((uint64_t)i[k].buffer, (uint64_t)i[k].memory, i[k].memoryOffset);
    GIVE((uint32_t)HOST(vkBindBufferMemory2)(P(void, 0), U(1), i));
}
static void t_map(CPU* c) { // (device, memory, offset, size, flags, where)
    if (on) {
        pthread_mutex_lock(&lock);
        Mapped* m = find(&memories, A(1));
        if (m) HOST(vkUnmapMemory)(P(void, 0), P(void, 1)), put(&memories, A(1), NULL); // (mapped by us)
        pthread_mutex_unlock(&lock);
    }
    const VkResult r = HOST(vkMapMemory)(P(void, 0), P(void, 1), A(2), A(3), U(4), P(void*, 5));
    if (!r && on) {
        Mapped* m = calloc(1, sizeof *m);
        m->base = *P(uint8_t*, 5), m->offset = A(2);
        pthread_mutex_lock(&lock);
        put(&memories, A(1), m);
        pthread_mutex_unlock(&lock);
    }
    GIVE((uint32_t)r);
}
static void t_unmap(CPU* c) {
    if (on) { pthread_mutex_lock(&lock); Mapped* m = find(&memories, A(1)); put(&memories, A(1), NULL), free(m); pthread_mutex_unlock(&lock); }
    HOST(vkUnmapMemory)(P(void, 0), P(void, 1));
}
void note_counts(uint64_t commands); // vulkan.c
static void t_barrier(CPU* c) { // (commands, from, to, flags, n, memory, n, buffers, n, images)
    const uint32_t n = U(8);
    const VkImageMemoryBarrier* all = P(VkImageMemoryBarrier, 9);
    VkImageMemoryBarrier kept[n + 1];
    uint32_t k = 0;
    for (uint32_t i = 0; i < n; i++) {
        Texture* t = on ? find(&images, (uint64_t)all[i].image) : NULL;
        if (t && !t->here) {
            pthread_mutex_lock(&lock);
            const int here = t->here;
            if (!here) t->layout = all[i].newLayout;
            pthread_mutex_unlock(&lock);
            if (!here) continue;
        }
        kept[k++] = all[i];
    }
    if (n && !k && !U(4) && !U(6)) return;
    note_counts(A(0));
    HOST(vkCmdPipelineBarrier)(P(void, 0), U(1), U(2), U(3), U(4), P(void, 5), U(6), P(void, 7), k, kept);
}
static void t_descriptors(CPU* c) { // (device, n, writes, n, copies)
    const uint32_t n = U(1);
    const VkWriteDescriptorSet* all = P(VkWriteDescriptorSet, 2);
    uint32_t ours = 0;
    for (uint32_t i = 0; on && i < n; i++) if (all[i].descriptorType >= VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER && all[i].descriptorType <= VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE)
        for (uint32_t k = 0; k < all[i].descriptorCount; k++) if (view_of((uint64_t)all[i].pImageInfo[k].imageView)) { ours += all[i].descriptorCount; break; }
    if (!ours) { HOST(vkUpdateDescriptorSets)(P(void, 0), n, all, U(3), P(void, 4)); return; }
    VkWriteDescriptorSet few[64], *writes = n <= 64 ? few : malloc(n * sizeof *writes);
    VkDescriptorImageInfo some[256], *infos = ours <= 256 ? some : malloc(ours * sizeof *infos);
    memcpy(writes, all, n * sizeof *writes);
    for (uint32_t i = 0, used = 0; i < n; i++) if (all[i].descriptorType >= VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER && all[i].descriptorType <= VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE) {
        uint32_t any = 0;
        for (uint32_t k = 0; k < all[i].descriptorCount && !any; k++) any = view_of((uint64_t)all[i].pImageInfo[k].imageView) != NULL;
        if (!any) continue;
        for (uint32_t k = 0; k < all[i].descriptorCount; k++) {
            infos[used + k] = all[i].pImageInfo[k];
            View* v = view_of((uint64_t)infos[used + k].imageView);
            if (v) infos[used + k].imageView = real_view(v);
        }
        writes[i].pImageInfo = infos + used, used += all[i].descriptorCount;
    }
    HOST(vkUpdateDescriptorSets)(P(void, 0), n, writes, U(3), P(void, 4));
    if (writes != few) free(writes);
    if (infos != some) free(infos);
}
static void t_view_gone(CPU* c) {
    View* v = on ? view_of(A(1)) : NULL;
    if (!v) { HOST(vkDestroyImageView)(P(void, 0), P(void, 1), NULL); return; }
    pthread_mutex_lock(&lock);
    if (v->real) HOST(vkDestroyImageView)(device, v->real, NULL);
    v->of = NULL, v->real = VK_NULL_HANDLE, v->info.flags = free_views, free_views = (uint32_t)(v - views) + 1;
    pthread_mutex_unlock(&lock);
}
uint64_t textures_read(void) { return sums.written; }
void textures_kept(uint32_t frame) {
    if (!on || frame % 500) return;
    pthread_mutex_lock(&lock);
    fprintf(stderr, "textures: %lu, of which %lu on the card: %.0f MB in blocks of %.0f; %.0f MB written, %u missed, %u copies of nothing, %.2f s for loading them\n", sums.made, sums.used, (double)sums.used_bytes / 1048576, (double)blocks_bytes / 1048576, (double)sums.written / 1048576, sums.missed, sums.empty, sums.seconds);
    pthread_mutex_unlock(&lock);
}
Import* textures_import(const char* name) {
    static const Entry own[] = {{"vkBindBufferMemory", t_bind}, {"vkBindBufferMemory2", t_bind2}, {"vkBindBufferMemory2KHR", t_bind2}, {"vkMapMemory", t_map}, {"vkUnmapMemory", t_unmap}, {"vkCmdPipelineBarrier", t_barrier}, {"vkUpdateDescriptorSets", t_descriptors}, {"vkDestroyImageView", t_view_gone}, {0}};
    for (const Entry* e = own; e->name; e++) if (!strcmp(e->name, name)) return e->does;
    return NULL;
}
