// What the engine hands to its draw functions, above Vulkan: our renderer's way in (docs/PLAN.md, "The cut").
//   NMS_SCENE=<n>:<file>   everything frame n's mesh lists hold, what it points to, and the meshes and textures as the card has them: tools/assets/scene.py
// The functions stand in the lifted code's table; the linker puts ours there (pc.sh, --wrap), which call the game's own.
#define _GNU_SOURCE
#include "windows.h"
#include <sys/uio.h>
#include <unistd.h>
#include "scene.h"

enum { ENTRY = 256, STATE = 0x250, HASH = 1 << 20, BATCH = 256 << 20 };
static uint32_t wanted;
static FILE* out;
static int state = -1; // -1 not looked, 0 off, 1 before the frame, 2 in it, 3 done
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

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

static void take(CPU* c, uint64_t function, int ground) { // (list, context, order, order, order, stereo, frustum, call)
    pthread_mutex_lock(&lock);
    if (state != 2) { pthread_mutex_unlock(&lock); return; }
    const uint64_t list = c->rcx, call = A(7), order = rd64(list), chunks = rd64(list + 0x48);
    Call about = {.order = U(2), .more = U(3), .stereo = U(5) & 0xff, .count = rd32(list + 0x50), .function = function, .call = call};
    memcpy(about.context, P(void, 1), 32);
    put("call\0\0\0", list, &about, sizeof about);
    put("state\0\0", call, (void*)call, STATE + 0xc00);
    for (uint32_t i = 0; i < about.count; i++) {
        const uint32_t n = order ? rd32(order + 4 * i) : i;
        const uint64_t e = rd64(chunks + 8 * (uint64_t)(n >> 7)) + 0x400 + ENTRY * (uint64_t)(n & 127), more = rd64(rd64(chunks + 8 * (uint64_t)(n >> 7)) + 8 * (uint64_t)(n & 127));
        const uint64_t geometry = ground ? 0 : rd64(e + 0xc0);
        uint8_t bytes[0x700];
        put("extra\0\0", e, &more, 8); // (before the entry it is of; for the ground, its piece)
        if (ground) follow(more, 1280, 2);
        put("entry\0\0", e, (void*)e, ENTRY);
        follow(rd64(e + 0x60), 1280, 3);
        const uint64_t material = rd64(e + 0x60);
        if (material) for (uint64_t t = rd64(material + 0x268); t < rd64(material + 0x270); t += 0x68) follow(rd64(t + 0x48), 1280, 1); // its textures
        Geometry g = {0};
        if (geometry && here(geometry, bytes, sizeof bytes) == sizeof bytes) {
            put("geometry", geometry, bytes, sizeof bytes);
            // The game's own way to a mesh's buffers for this level of detail, which puts them into a call's state: into one of ours.
            uint8_t ours[0xc00] = {0};
            CPU t = *c;
            t.rsp = (t.rsp - 0x400) & ~15ull;
            g.found = call_guest(&t, 0x14190d090, rd32(e + 0x6c), e + 0x70, geometry, PTR(ours)) & 0xff;
            const uint64_t v = rd64(PTR(ours) + 0x840), w = rd64(PTR(ours) + 0x860);
            g.vertices = v ? rd64(v + 8) : 0, g.second = w ? rd64(w + 8) : 0, g.indices = rd64(PTR(ours) + 0x828);
            g.stride = rd32(PTR(ours) + 0x84c), g.second_stride = rd32(PTR(ours) + 0x86c);
        }
        if (ground) g.vertices = buffer_of(rd32(e + 0x74)), g.indices = buffer_of(rd32(more + 0x5c)), g.stride = rd32(0x14519c654), g.found = g.vertices != 0;
        for (int k = 0; k < 3; k++) { Made* m = find(k == 0 ? g.vertices : k == 1 ? g.second : g.indices, 0); if (m && !m->is_image && m->used >= 0) m->used = 1; }
        put("buffers", e, &g, sizeof g);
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
#define WRAP(at, ground) void __real_M_##at(CPU*); void __wrap_M_##at(CPU* c) { \
    const uint64_t call = state == 2 ? A(7) : 0; if (call) take(c, 0x##at, ground); __real_M_##at(c); if (call) after(call); }
WRAP(14190EF50, 0) // cEgMeshNode::RenderAsync
WRAP(1419E2C60, 1) // the terrain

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
            if (!each || i->imageType != VK_IMAGE_TYPE_2D || i->samples != VK_SAMPLE_COUNT_1_BIT || !(i->usage & VK_IMAGE_USAGE_SAMPLED_BIT) || i->usage & VK_IMAGE_USAGE_STORAGE_BIT || i->extent.width == 1280) { left++; continue; }
            for (size = 0; n < i->mipLevels && n < 16; n++) {
                const uint32_t w = i->extent.width >> n ? i->extent.width >> n : 1, h = i->extent.height >> n ? i->extent.height >> n : 1;
                parts[n] = (VkBufferImageCopy){.bufferOffset = size, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, n, 0, i->arrayLayers}, .imageExtent = {w, h, 1}};
                size += (uint64_t)((w + side - 1) / side) * ((h + side - 1) / side) * each * i->arrayLayers;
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
        if (m->is_image) { const uint32_t about[8] = {(uint32_t)i->format, i->extent.width, i->extent.height, i->mipLevels, i->arrayLayers, i->usage, i->flags}; put("image\0\0", m->of, about, sizeof about); }
        put(m->is_image ? "pixels\0" : "buffer\0", m->of, at, size);
        count[m->is_image]++, total += size;
    }
    fclose(out);
    fprintf(stderr, "scene: written: %u buffers, %u images, %.0f MB; %u images left out; %u pieces of memory\n", count[0], count[1], (double)total / 1e6, left, seen_count);
    pthread_mutex_unlock(&lock);
}
