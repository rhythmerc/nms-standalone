// Vulkan for the lifted game on the PC: its calls go on to the system's own library. The structures are the same on Windows and here (every type has a fixed
// size), so what changes is where arguments are passed, the window's surface, and what only Windows has. The surface and the swapchain are ours: images that
// nobody is shown (drivers differ in whether they present without a window).
//   NMS_RENDER=1: with our renderer (src/render, out/render/libnms_render.so or the file named): it makes the device, the game's pictures are its own, and it draws the engine's lists each frame
//   NMS_SHOT=<n,n,...> NMS_SHOTS=<folder>: those frames are written there as pictures (.ppm)
#define _GNU_SOURCE
#include "machine.h"
#include "windows.h"
#include <dlfcn.h>
#include <time.h>
#define VK_NO_PROTOTYPES
#include <stdatomic.h>
#include <vulkan/vulkan_core.h>
#include "../../../src/render/render.h"
#include "scene.h"
#include "card.h"
#include "pipelines.h"
#include "textures.h"
int passes_wanted(void); // passes.c
void passes_note(CPU* c, const char* name);
int menu_wanted(void); // menu.c
void menu_note(CPU* c, const char* name);
void passes_shown(uint32_t frame, VkDevice device, uint32_t kind, void* (*host)(const char*));

enum { IMAGES = 8 };
typedef uint64_t Any(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
static void* library;
static PFN_vkGetInstanceProcAddr get;
static VkInstance instance;
static VkDevice device;
static VkPhysicalDevice card;
static uint32_t frames;
static const NmsRender* render;
static pthread_mutex_t queues = PTHREAD_MUTEX_INITIALIZER; // (we submit too, so the game's own care for its queues is not enough)
static void open_render(void) {
    const char* file = getenv("NMS_RENDER");
    if (!file || render) return;
#ifdef __ANDROID__
    const char* const usual = "libmain.so"; // (the app this runs in)
#else
    const char* const usual = "out/render/libnms_render.so";
#endif
    void* l = dlopen(strchr(file, '/') ? file : usual, RTLD_NOW | RTLD_LOCAL);
    const NmsRender* (*of)(void) = l ? (const NmsRender* (*)(void))dlsym(l, "nms_render") : NULL;
    if (of && of()->size != sizeof(NmsRender)) { fprintf(stderr, "vulkan: this renderer (%llu) is not of the runtime's build (%zu): build and install both\n", (unsigned long long)of()->size, sizeof(NmsRender)); abort(); }
    if (of) render = of(), scene_render(render); else fprintf(stderr, "vulkan: no renderer: %s\n", dlerror());
}

const NmsRender* vulkan_render(void) { return render; }
const NmsRender* vulkan_open(void) { static pthread_once_t once = PTHREAD_ONCE_INIT; pthread_once(&once, open_render); return render; } // (the game's sound is there before its Vulkan)
uint32_t vulkan_frame(void) { return frames; }

static void* host(const char* name) {
    if (!library) {
#ifdef __ANDROID__
        library = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
#else
        library = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
#endif
        if (!library) return NULL;
        get = (PFN_vkGetInstanceProcAddr)dlsym(library, "vkGetInstanceProcAddr");
    }
    void* at = dlsym(library, name);
    if (!at && instance) at = (void*)get(instance, name);
    return at;
}
void* vulkan_host(const char* name) { return host(name); }
#define HOST(name) ({ static PFN_##name f_; if (!f_) f_ = (PFN_##name)host(#name); f_; }) // (looked up once)

static void v_any(CPU* c) { // whole numbers, addresses and handles: up to twelve
    static void* found[4096];
    const int which = import_now();
    void* f = __atomic_load_n(&found[which], __ATOMIC_ACQUIRE);
    if (!f) { f = host(import_name(which)); if (!f) stop(c, "a Vulkan function that is not here", (uint64_t)which); __atomic_store_n(&found[which], f, __ATOMIC_RELEASE); }
    GIVE(((Any*)f)(A(0), A(1), A(2), A(3), A(4), A(5), A(6), A(7), A(8), A(9), A(10), A(11)));
}
static float f32(const CPU* c, int n) { return c->xmm[n].f32[0]; } // (an argument's place counts for both kinds of register)
static void v_bias(CPU* c) { HOST(vkCmdSetDepthBias)(P(void, 0), f32(c, 1), f32(c, 2), f32(c, 3)); }
static void v_line(CPU* c) { HOST(vkCmdSetLineWidth)(P(void, 0), f32(c, 1)); }
static void v_bounds(CPU* c) { HOST(vkCmdSetDepthBounds)(P(void, 0), f32(c, 1), f32(c, 2)); }

static uint64_t proc(const char* name) { return find_vulkan(name) ? import_named("vulkan-1.dll", name, 0) : 0; }
static void v_get(CPU* c) { const uint64_t f = proc(P(char, 1)); if (!f) fprintf(stderr, "(asked for %s: not there)\n", P(char, 1)); GIVE(f); }

// Extensions: Windows' surface stands for the one without a window
static void add_surface(uint32_t* count, VkExtensionProperties* all, uint32_t room, VkResult* r, uint32_t have) {
    if (!all) { *count = have + 1; return; }
    if (have < room) { memset(&all[have], 0, sizeof *all); strcpy(all[have].extensionName, "VK_KHR_win32_surface"); all[have].specVersion = 6; *count = have + 1; }
    else *r = VK_INCOMPLETE;
}
static void v_instance_extensions(CPU* c) {
    uint32_t *n = P(uint32_t, 1), room = *n, have = room;
    VkResult r = HOST(vkEnumerateInstanceExtensionProperties)(P(char, 0), &have, P(VkExtensionProperties, 2));
    *n = have;
    if (!A(0) && r >= 0) add_surface(n, P(VkExtensionProperties, 2), room, &r, have);
    GIVE((uint32_t)r);
}
static void v_instance(CPU* c) {
    VkInstanceCreateInfo i = *P(VkInstanceCreateInfo, 0);
    const char* names[64];
    uint32_t n = 0;
    for (uint32_t k = 0; k < i.enabledExtensionCount && n < 64; k++) {
        const char* x = i.ppEnabledExtensionNames[k];
        if (strcmp(x, "VK_KHR_win32_surface")) names[n++] = x;
        fprintf(stderr, "vulkan: instance extension %s\n", x);
    }
    i.ppEnabledExtensionNames = names, i.enabledExtensionCount = n;
    for (const VkBaseInStructure* s = i.pNext; s; s = s->pNext) if (s->sType == VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT) { i.pNext = NULL; break; } // (it would call back into the game)
    vulkan_open();
    const VkResult r = render ? render->instance(&i, &queues, P(VkInstance, 2)) : HOST(vkCreateInstance)(&i, NULL, P(VkInstance, 2));
    if (!r) instance = *P(VkInstance, 2);
    fprintf(stderr, "vulkan: instance %#x, %d\n", i.pApplicationInfo ? i.pApplicationInfo->apiVersion : 0, r);
    GIVE((uint32_t)r);
}
static void v_device(CPU* c) {
    const VkDeviceCreateInfo* i = P(VkDeviceCreateInfo, 1);
    for (uint32_t k = 0; k < i->enabledExtensionCount; k++) fprintf(stderr, "vulkan: device extension %s\n", i->ppEnabledExtensionNames[k]);
    for (const VkBaseInStructure* k = i->pNext; k; k = k->pNext) fprintf(stderr, "vulkan: device structure %d\n", k->sType);
    for (uint32_t k = 0; k < i->queueCreateInfoCount; k++) fprintf(stderr, "vulkan: %u queues of family %u\n", i->pQueueCreateInfos[k].queueCount, i->pQueueCreateInfos[k].queueFamilyIndex);
    card_asked(i);
    const VkResult r = render ? render->device(P(void, 0), i, P(VkDevice, 3)) : HOST(vkCreateDevice)(P(void, 0), i, NULL, P(VkDevice, 3));
    if (!r) device = *P(VkDevice, 3), card = P(void, 0), textures_start(device, card, render);
    VkPhysicalDeviceProperties about;
    HOST(vkGetPhysicalDeviceProperties)(P(void, 0), &about);
    fprintf(stderr, "vulkan: device %s, %d\n", about.deviceName, r);
    GIVE((uint32_t)r);
}
// ---- NMS_MEMORY=<file>: what the game has on the card, by what it is for, every 500 frames; and into the file all of it: kind, bytes, what
enum { TARGETS, TEXTURES, VOLUMES, STORAGE, MESHES_, STAGING, OTHER, KINDS, THINGS = 1 << 19 };
static const char* const kind_names[KINDS] = {"drawn into", "textures", "3D textures", "storage buffers", "meshes", "staging and uniforms", "other buffers"};
static struct { uint64_t of, size; int kind; char what[56]; } things[THINGS];
static uint64_t kind_bytes[KINDS], blocks_bytes;
static int kind_count[KINDS];
static pthread_mutex_t counting = PTHREAD_MUTEX_INITIALIZER;
static int memory_wanted(void) { static int on = -1; if (on < 0) on = getenv("NMS_MEMORY") != NULL; return on; }
static uint32_t thing_at(uint64_t of) { uint32_t i = (uint32_t)((of >> 4) * 2654435761u) % THINGS; while (things[i].of && things[i].of != of) i = (i + 1) % THINGS; return i; }
static void thing_gone(uint64_t of) {
    pthread_mutex_lock(&counting);
    const uint32_t i = thing_at(of);
    if (things[i].of && things[i].size) kind_bytes[things[i].kind] -= things[i].size, kind_count[things[i].kind]--, things[i].size = 0;
    pthread_mutex_unlock(&counting);
}
static void thing_made(uint64_t of, uint64_t size, int kind, const char* what) {
    pthread_mutex_lock(&counting);
    const uint32_t i = thing_at(of);
    things[i].of = of, things[i].size = size, things[i].kind = kind, snprintf(things[i].what, sizeof things[i].what, "%s", what);
    kind_bytes[kind] += size, kind_count[kind]++;
    pthread_mutex_unlock(&counting);
}
static void count_buffer(VkBuffer b, const VkBufferCreateInfo* i) {
    VkMemoryRequirements need;
    char what[56];
    HOST(vkGetBufferMemoryRequirements)(device, b, &need);
    snprintf(what, sizeof what, "buffer, use %#x", i->usage);
    const VkBufferUsageFlags u = i->usage;
    thing_made((uint64_t)b, need.size, u & VK_BUFFER_USAGE_STORAGE_BUFFER_BIT ? STORAGE : u & (VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT) ? MESHES_ : u & VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT || u == VK_BUFFER_USAGE_TRANSFER_SRC_BIT ? STAGING : OTHER, what);
}
static void count_image(VkImage m, const VkImageCreateInfo* i) {
    VkMemoryRequirements need;
    char what[56];
    HOST(vkGetImageMemoryRequirements)(device, m, &need);
    snprintf(what, sizeof what, "%u x %u x %u, %u layers, %u mips, format %d, use %#x", i->extent.width, i->extent.height, i->extent.depth, i->arrayLayers, i->mipLevels, i->format, i->usage);
    const int drawn = (i->usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT)) != 0;
    thing_made((uint64_t)m, need.size, drawn ? TARGETS : i->imageType == VK_IMAGE_TYPE_3D ? VOLUMES : TEXTURES, what);
}
static struct { uint64_t of, size, used; uint32_t kind, things; } blocks[8192]; // (used: by what was bound into it, never taken off again: the last address)
static int larger(const void* a, const void* b) { const uint64_t x = things[*(const uint32_t*)a].size, y = things[*(const uint32_t*)b].size; return x < y ? 1 : x > y ? -1 : 0; }
static void memory_shown(uint32_t frame) {
    static uint32_t order[THINGS];
    uint32_t n = 0;
    uint64_t all = 0;
    pthread_mutex_lock(&counting);
    for (int k = 0; k < KINDS; k++) all += kind_bytes[k];
    fprintf(stderr, "memory: frame %u: %.0f MB of the card's in blocks, %.0f MB used:", frame, (double)blocks_bytes / 1048576, (double)all / 1048576);
    for (int k = 0; k < KINDS; k++) fprintf(stderr, " %s %.0f MB (%d);", kind_names[k], (double)kind_bytes[k] / 1048576, kind_count[k]);
    fprintf(stderr, "\n");
    for (uint32_t i = 0; i < THINGS; i++) if (things[i].size > 4 << 20) order[n++] = i;
    FILE* f = fopen(getenv("NMS_MEMORY"), "w");
    for (uint32_t i = 0; f && i < THINGS; i++) if (things[i].size) fprintf(f, "%s\t%lu\t%s\n", kind_names[things[i].kind], things[i].size, things[i].what);
    memory_said(f);
    textures_said(f);
    if (f) fclose(f);
    qsort(order, n, sizeof *order, larger);
    for (uint32_t i = 0; i < n && i < 10; i++) fprintf(stderr, "memory:   %6.1f MB %s, %s\n", (double)things[order[i]].size / 1048576, kind_names[things[order[i]].kind], things[order[i]].what);
    for (int k = 0; k < 8192; k++) if (blocks[k].of && blocks[k].size > 8 << 20) fprintf(stderr, "memory:   a block of %.0f MB, kind %u: %u things so far, to %.0f MB\n", (double)blocks[k].size / 1048576, blocks[k].kind, blocks[k].things, (double)blocks[k].used / 1048576);
    pthread_mutex_unlock(&counting);
}
void block_used(uint64_t of, uint64_t at) { if (!memory_wanted()) return; pthread_mutex_lock(&counting); for (int k = 0; k < 8192; k++) if (blocks[k].of == of) { blocks[k].things++; if (at > blocks[k].used) blocks[k].used = at; break; } pthread_mutex_unlock(&counting); }
uint64_t image_bytes(uint64_t image) {
    VkMemoryRequirements need = {0};
    if (image) HOST(vkGetImageMemoryRequirements)(device, (VkImage)image, &need);
    return need.size;
}
static void v_allocate(CPU* c) {
    const VkResult r = HOST(vkAllocateMemory)(P(void, 0), P(void, 1), NULL, P(VkDeviceMemory, 3));
    if (!r && memory_wanted()) {
        VkPhysicalDeviceMemoryProperties m;
        const VkMemoryAllocateInfo* i = P(VkMemoryAllocateInfo, 1);
        HOST(vkGetPhysicalDeviceMemoryProperties)(card, &m);
        if (m.memoryTypes[i->memoryTypeIndex].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) {
            pthread_mutex_lock(&counting);
            for (int k = 0; k < 8192; k++) if (!blocks[k].of) { blocks[k].of = rd64(A(3)), blocks[k].size = i->allocationSize, blocks[k].kind = i->memoryTypeIndex, blocks[k].used = blocks[k].things = 0, blocks_bytes += i->allocationSize; break; }
            pthread_mutex_unlock(&counting);
        }
    }
    GIVE((uint32_t)r);
}
static void v_free(CPU* c) {
    if (memory_wanted() && A(1)) {
        pthread_mutex_lock(&counting);
        for (int k = 0; k < 8192; k++) if (blocks[k].of == A(1)) { blocks_bytes -= blocks[k].size, blocks[k].of = 0; break; }
        pthread_mutex_unlock(&counting);
    }
    HOST(vkFreeMemory)(P(void, 0), (VkDeviceMemory)A(1), NULL);
}
static void v_buffer(CPU* c) {
    if (!scene_wanted() && !render && !memory_wanted()) { v_any(c); return; }
    VkBufferCreateInfo i = *P(VkBufferCreateInfo, 1);
    const VkBufferCreateInfo asked = i;
    i.usage |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (render) i.usage |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT; // (as SDL takes any of its own to be)
    const VkResult r = HOST(vkCreateBuffer)(P(void, 0), &i, NULL, P(VkBuffer, 3));
    if (!r && memory_wanted()) count_buffer(*P(VkBuffer, 3), &asked);
    if (!r && scene_wanted()) scene_buffer(*P(VkBuffer, 3), &i);
    if (!r) textures_buffer(rd64(A(3)), &i);
    if (!r && render) render->made(rd64(A(3)), &i, NULL);
    GIVE((uint32_t)r);
}
// ---- What nobody sees: with our renderer in VR, what only the game's own view of the world is made of. Its pictures (both eyes beside each other, also at half and a quarter of the size;
// shadows; the fog's volume) share one piece of memory, all from its start, and the passes that draw into them alone are empty. NMS_GAME_DRAWS=1: as the game has it.
// But it draws the figures behind its menus into its view, too, and from there into the display. So that has memory of its own (SOMETIMES).
// In each frame they come before the world, which begins with the pass that draws into most pictures at once (WORLD), and all before that is carried out: some are drawn only once (what the visor found),
// so it cannot wait until one is seen. If one comes later after all (scene.c), the world's passes are carried out, too, in the next frames.
// The sky as things mirror it (512x256 and its levels, and two more made of it for what is rough and for light from all round) is only for what the game lights itself: the figures in
// its menus. So that is made in four frames of NMS_MIRRORS (256; 1: in each), and keeps what it has in the others (SELDOM).
enum { UNSEEN = 1 << 16, NEVER = 1, SOMETIMES = 2, WORLD = 3, SELDOM = 4 };
int previews_on(void), previews_late(void); // scene.c
static struct { _Atomic uint64_t of; _Atomic uint8_t is; } unseen[UNSEEN]; // images, their views, framebuffers; command buffers while such a pass is in them
static pthread_mutex_t unseeing = PTHREAD_MUTEX_INITIALIZER;
static int is_unseen(uint64_t h) {
    for (uint32_t i = (uint32_t)((h ^ h >> 21) * 2654435761u) >> 16;; i = (i + 1) % UNSEEN) { const uint64_t of = unseen[i].of; if (of == h) return unseen[i].is; if (!of) return 0; }
}
static void set_unseen(uint64_t h, int is) {
    if (!is && !is_unseen(h)) return;
    pthread_mutex_lock(&unseeing);
    uint32_t i = (uint32_t)((h ^ h >> 21) * 2654435761u) >> 16;
    while (unseen[i].of && unseen[i].of != h) i = (i + 1) % UNSEEN;
    unseen[i].is = (uint8_t)is, unseen[i].of = h;
    pthread_mutex_unlock(&unseeing);
}
extern void vr_game_eye(uint32_t* w, uint32_t* h); // vr.c: how large it draws one, 0 before it asked
static int nobody_sees(const VkImageCreateInfo* i) {
    static int on = -1;
    if (on < 0) on = render && getenv("NMS_VR") && !getenv("NMS_GAME_DRAWS");
    if (!on || !(i->usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT))) return 0;
    if (i->usage & VK_IMAGE_USAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR) return getenv("NMS_RATES") ? 0 : getenv("NMS_SWITCH") ? SOMETIMES : NEVER; // (how coarse it shades what it sees: part of the same passes)
    const VkExtent3D e = i->extent;
    if (e.depth == 1 && e.width == 2 * e.height && (i->format == VK_FORMAT_B10G11R11_UFLOAT_PACK32 ? e.width == 512 || e.width == 256 || e.width == 128 : e.width == 512 && i->usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) {
        fprintf(stderr, "vulkan: seldom made: %ux%u, format %d, %u levels\n", e.width, e.height, i->format, i->mipLevels);
        return SELDOM;
    }
    uint32_t w, h;
    vr_game_eye(&w, &h);
    for (int k = 0; w && k < 3; k++) if (e.depth == 1 && e.width == 2 * w >> k && e.height == h >> k) return SOMETIMES;
    if (e.width == 1920 && e.height == 1080) { // things alone behind a menu and in the display (scene.c: preview()), and the display itself: seen
        if (getenv("NMS_MEMORY")) fprintf(stderr, "vulkan: a picture of 1920x1080: format %d, usage %#x, %u layers\n", i->format, i->usage, i->arrayLayers);
        return 0;
    }
    return ((e.width == 6144 && e.height == 2048) || (e.width == 320 && e.height == 90 && e.depth == 128)) ? getenv("NMS_SWITCH") ? SOMETIMES : NEVER : 0; // (NMS_SWITCH: the game may be asked to draw after all, render->theirs)
}
static struct { VkDeviceMemory memory; uint32_t kinds; } shared[8]; // one for each set of the kinds of memory they may be in
enum { SHARED = 64 << 20 };
static void small(VkImage m, VkMemoryRequirements* r) { if (!textures_small((uint64_t)m, r) && is_unseen((uint64_t)m) == NEVER && r->size <= SHARED) r->size = r->alignment; }
static void v_needs(CPU* c) { HOST(vkGetImageMemoryRequirements)(P(void, 0), P(void, 1), P(VkMemoryRequirements, 2)); small(P(void, 1), P(VkMemoryRequirements, 2)); }
static void v_needs2(CPU* c) { HOST(vkGetImageMemoryRequirements2)(P(void, 0), P(void, 1), P(void, 2)); small(P(VkImageMemoryRequirementsInfo2, 1)->image, &P(VkMemoryRequirements2, 2)->memoryRequirements); }
static int bind_shared(VkDevice d, VkImage m, VkResult* r) {
    VkMemoryRequirements need;
    if (textures_ours((uint64_t)m)) { *r = VK_SUCCESS; return 1; }
    if (is_unseen((uint64_t)m) != NEVER) return 0;
    HOST(vkGetImageMemoryRequirements)(d, m, &need);
    if (need.size > SHARED) return 0;
    pthread_mutex_lock(&unseeing);
    int k = 0;
    while (k < 7 && shared[k].memory && shared[k].kinds != need.memoryTypeBits) k++;
    *r = VK_SUCCESS;
    if (!shared[k].memory) {
        VkPhysicalDeviceMemoryProperties p;
        HOST(vkGetPhysicalDeviceMemoryProperties)(card, &p);
        uint32_t type = 0;
        while (type < p.memoryTypeCount && !(need.memoryTypeBits >> type & 1 && p.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) type++;
        *r = HOST(vkAllocateMemory)(d, &(VkMemoryAllocateInfo){VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, SHARED, type}, NULL, &shared[k].memory), shared[k].kinds = need.memoryTypeBits;
    }
    if (!*r) *r = HOST(vkBindImageMemory)(d, m, shared[k].memory, 0);
    pthread_mutex_unlock(&unseeing);
    return 1;
}
static void v_bind(CPU* c) { VkResult r; if (bind_shared(P(void, 0), P(void, 1), &r)) GIVE((uint32_t)r); block_used(A(2), A(3)); v_any(c); }
static void v_bind2(CPU* c) {
    const VkBindImageMemoryInfo* all = P(VkBindImageMemoryInfo, 2);
    VkResult r = VK_SUCCESS;
    for (uint32_t k = 0; !r && k < (uint32_t)A(1); k++) if (!bind_shared(P(void, 0), all[k].image, &r)) r = HOST(vkBindImageMemory2)(P(void, 0), 1, &all[k]);
    GIVE((uint32_t)r);
}
static void v_fill(CPU* c) { // vkCmdCopyBufferToImage(commands, buffer, image, layout, count, regions)
    uint32_t least = ~0u;
    const VkBufferImageCopy* const all = P(VkBufferImageCopy, 5);
    for (uint32_t k = 0; k < U(4); k++) if (all[k].imageSubresource.mipLevel < least) least = all[k].imageSubresource.mipLevel;
    if (render && least != ~0u) render->filled(A(2), least);
    if (!textures_filled(A(0), A(1), A(2), U(4), all)) v_any(c);
}
static void v_copy_image(CPU* c) { // vkCmdCopyImage(commands, from, layout, to, layout, count, regions)
    uint32_t least = ~0u;
    const VkImageCopy* const all = P(VkImageCopy, 6);
    for (uint32_t k = 0; k < U(5); k++) if (all[k].dstSubresource.mipLevel < least) least = all[k].dstSubresource.mipLevel;
    if (render && least != ~0u) render->filled(A(3), least);
    if (textures_copied(A(0), A(1), A(3), U(5), all)) return;
    textures_use(A(1)), textures_use(A(3));
    v_any(c);
}
static void v_from(CPU* c) { textures_use(A(1)); if (!strcmp(import_name(import_now()), "vkCmdBlitImage")) textures_use(A(3)); v_any(c); }
static void note_view(const VkImageViewCreateInfo* i, uint64_t view);
static void v_view(CPU* c) { if (textures_view(P(VkImageViewCreateInfo, 1), P(uint64_t, 3))) GIVE(0); const uint64_t image = (uint64_t)P(VkImageViewCreateInfo, 1)->image, to = A(3); v_any(c); if (!(uint32_t)c->rax) set_unseen(rd64(to), is_unseen(image)), note_view(P(VkImageViewCreateInfo, 1), rd64(to)); }
// Such a pass is not even begun, unless something in it counts (note_counts): two thirds of a frame's passes, each of which costs the processor and the card some hundredths of a millisecond. What it
// would have done to its pictures' layouts a barrier does. For that, what the views, frame buffers and passes are made of: by the last ones made, and one that is not found is begun after all.
// NMS_EMPTY_PASSES=1: all are begun.
enum { MOST_IN = 12, VIEWS = 1 << 13, PICTURES = 1 << 11, WAYS = 1 << 12 };
typedef struct { uint64_t image; VkImageSubresourceRange part; } Seen;
static struct { uint64_t of; Seen is; } view_is[VIEWS];
static struct { uint64_t of; uint32_t n; Seen in[MOST_IN]; } pictures_of[PICTURES];
static struct { uint64_t of; uint32_t n; VkImageLayout from[MOST_IN], to[MOST_IN]; VkImageAspectFlags both[MOST_IN]; } way_of[WAYS];
static uint64_t deep[64]; // images in 3D, whose views' layers are not theirs
static _Atomic uint32_t deeps;
static uint32_t place_of(uint64_t h, uint32_t room) { return ((uint32_t)((h ^ h >> 21) * 2654435761u) >> 8) & (room - 1); }
static uint32_t way_at(uint64_t pass) { uint32_t k = place_of(pass, WAYS), n = 0; while (way_of[k].of && way_of[k].of != pass && n++ < WAYS) k = (k + 1) % WAYS; return k; } // (they are never destroyed: all stay)
static int passes_empty(void) { static int on = -1; if (on < 0) on = render && !getenv("NMS_EMPTY_PASSES"); return on; }
static void note_view(const VkImageViewCreateInfo* i, uint64_t view) {
    if (!passes_empty() || !is_unseen((uint64_t)i->image)) return;
    for (uint32_t k = 0; k < deeps && k < 64; k++) if (deep[k] == (uint64_t)i->image) return;
    pthread_mutex_lock(&unseeing);
    const uint32_t k = place_of(view, VIEWS);
    view_is[k].of = view, view_is[k].is = (Seen){(uint64_t)i->image, i->subresourceRange};
    pthread_mutex_unlock(&unseeing);
}
static void note_framebuffer(const VkFramebufferCreateInfo* i, uint64_t f) {
    if (!passes_empty() || i->attachmentCount > MOST_IN) return;
    pthread_mutex_lock(&unseeing);
    const uint32_t k = place_of(f, PICTURES);
    pictures_of[k].of = f, pictures_of[k].n = i->attachmentCount;
    for (uint32_t a = 0; a < i->attachmentCount; a++) {
        const uint64_t v = (uint64_t)i->pAttachments[a];
        const uint32_t at = place_of(v, VIEWS);
        if (view_is[at].of == v) pictures_of[k].in[a] = view_is[at].is; else pictures_of[k].of = 0;
    }
    pthread_mutex_unlock(&unseeing);
}
static void note_way(const VkRenderPassCreateInfo* i, uint64_t pass) {
    if (!passes_empty() || i->attachmentCount > MOST_IN) return;
    pthread_mutex_lock(&unseeing);
    const uint32_t k = way_at(pass);
    way_of[k].of = pass, way_of[k].n = i->attachmentCount;
    for (uint32_t a = 0; a < i->attachmentCount; a++) {
        const VkFormat f = i->pAttachments[a].format;
        way_of[k].from[a] = i->pAttachments[a].initialLayout, way_of[k].to[a] = i->pAttachments[a].finalLayout;
        way_of[k].both[a] = f == VK_FORMAT_D32_SFLOAT_S8_UINT || f == VK_FORMAT_D24_UNORM_S8_UINT || f == VK_FORMAT_D16_UNORM_S8_UINT ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT : 0;
    }
    pthread_mutex_unlock(&unseeing);
}
static _Thread_local struct { VkCommandBuffer of; VkRenderPassBeginInfo how; VkClearValue clear[MOST_IN]; VkSubpassContents contents; VkImageMemoryBarrier to[MOST_IN]; uint32_t n; } later; // the pass this thread has yet to begin
static _Atomic uint32_t passes_out, passes_after;
static int begin_later(VkCommandBuffer b, const VkRenderPassBeginInfo* i, VkSubpassContents contents, uint64_t pass, int seldom) { // `pass`: the game's own
    if (!passes_empty() || i->pNext || i->clearValueCount > MOST_IN || later.of) {
        static _Atomic uint32_t said;
        if (getenv("NMS_TIMES") && said++ < 20) fprintf(stderr, "vulkan: an unseen pass is begun: more to it %d, %u clears, another waits %d\n", i->pNext != NULL, i->clearValueCount, later.of != NULL);
        return 0;
    }
    const uint32_t f = place_of((uint64_t)i->framebuffer, PICTURES), w = way_at(pass);
    pthread_mutex_lock(&unseeing);
    const int known = pictures_of[f].of == (uint64_t)i->framebuffer && way_of[w].of == pass && way_of[w].n == pictures_of[f].n;
    later.n = 0;
    for (uint32_t a = 0; known && a < way_of[w].n; a++) {
        const VkImageLayout from = way_of[w].from[a], to = way_of[w].to[a];
        if (from == to || (seldom && from == VK_IMAGE_LAYOUT_UNDEFINED)) continue; // (the second: it keeps what it has, and is there already)
        VkImageMemoryBarrier* const m = &later.to[later.n++];
        *m = (VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, from, to,
            VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, (VkImage)pictures_of[f].in[a].image, pictures_of[f].in[a].part};
        if (way_of[w].both[a]) m->subresourceRange.aspectMask = way_of[w].both[a];
    }
    pthread_mutex_unlock(&unseeing);
    if (!known) {
        static _Atomic uint32_t said;
        if (getenv("NMS_TIMES") && said++ < 40) fprintf(stderr, "vulkan: an unseen pass is begun: %ux%u, its pictures %s, its way %s\n", i->renderArea.extent.width, i->renderArea.extent.height, pictures_of[f].of == (uint64_t)i->framebuffer ? "known" : "not known", way_of[w].of == pass ? "known" : "not known");
        return 0;
    }
    later.of = b, later.how = *i, later.contents = contents;
    if (i->clearValueCount) memcpy(later.clear, i->pClearValues, i->clearValueCount * sizeof *later.clear), later.how.pClearValues = later.clear;
    return 1;
}
static void begin_now(VkCommandBuffer b) {
    if (!b || later.of != b) return;
    later.of = NULL, passes_after++;
    HOST(vkCmdBeginRenderPass)(b, &later.how, later.contents);
}
enum { COUNTS = 2 }; // of a command buffer that is part of such a pass: it is to be carried out all the same
void note_counts(uint64_t commands) { begin_now((VkCommandBuffer)commands); if (is_unseen(commands)) set_unseen(commands, COUNTS); }
static void v_counts(CPU* c) { note_counts(A(0)); v_any(c); }
static void v_carry_out(CPU* c) { // vkCmdExecuteCommands(commands, count, those)
    if (later.of && later.of == P(void, 0)) {
        int any = 0;
        for (uint32_t k = 0; k < U(1); k++) any |= is_unseen(rd64(A(2) + 8 * k)) != 1;
        if (!any) return;
        begin_now(later.of);
    }
    v_any(c);
}
static _Atomic uint32_t* seldom_made(uint64_t h);
static void v_framebuffer(CPU* c) {
    const VkFramebufferCreateInfo* i = P(VkFramebufferCreateInfo, 1);
    const uint64_t to = A(3);
    int all = i->attachmentCount > 0 && !(i->flags & VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT);
    for (uint32_t k = 0; all && k < i->attachmentCount; k++) { const int one = is_unseen((uint64_t)i->pAttachments[k]); all = one ? one > all ? one : all : 0; }
    v_any(c);
    if (!(uint32_t)c->rax && all == SELDOM) { _Atomic uint32_t* const made = seldom_made(rd64(to)); if (made) *made = 0; }
    if (!(uint32_t)c->rax) set_unseen(rd64(to), all == SOMETIMES && i->attachmentCount > 5 ? WORLD : all);
    if (!(uint32_t)c->rax && all) note_framebuffer(i, rd64(to));
}
uint32_t vulkan_frame(void);
static _Atomic uint32_t world_begun; // the last frame whose world's first pass has begun, plus 1
int vulkan_in_world(void) { return world_begun == vulkan_frame() + 1; }
// A thing alone among the world's passes (the preview of what the visor found, redrawn in each frame after): the passes for it are carried out, and only those. They follow each other,
// from a cleared picture of 32x32 to one of 256x256, in which the game keeps what it drew.
static _Thread_local uint32_t alone; // the frame they are in, plus 1
static int alone_now(void) { return alone == vulkan_frame() + 1; }
static void alone_from(const VkRenderPassBeginInfo* i, int is) {
    const VkExtent2D e = i->renderArea.extent;
    if (is == WORLD || (alone_now() && !is && e.width == 256 && e.height == 256)) alone = 0;
    else if (!is && e.width == 32 && e.height == 32 && i->clearValueCount) alone = vulkan_frame() + 1;
}
static _Atomic int theirs_now; // render->theirs(), as of this frame
int game_draws(void) { return theirs_now; }
// When each of them was last made, by frame buffer: new ones at once, and what belongs together in the same frame.
static struct { _Atomic uint64_t of; _Atomic uint32_t made; } seldom[1024];
static _Atomic uint32_t* seldom_made(uint64_t h) {
    for (uint32_t i = (uint32_t)((h ^ h >> 21) * 2654435761u) >> 22, k = 0; k < 1024; k++, i = (i + 1) % 1024) { uint64_t of = seldom[i].of; if (!of && atomic_compare_exchange_strong(&seldom[i].of, &of, h)) return &seldom[i].made; if (seldom[i].of == h) return &seldom[i].made; }
    return NULL;
}
static int seldom_now(uint64_t framebuffer) { // is it left as it is?
    static uint32_t each;
    if (!each) { const char* s = getenv("NMS_MIRRORS"); each = s && atoi(s) > 0 ? (uint32_t)atoi(s) : 256; }
    _Atomic uint32_t* const made = seldom_made(framebuffer);
    const uint32_t now = vulkan_frame() + 1;
    if (!made || (*made && now - *made < 4)) return 0; // (four frames: it has two of each, in turn, and draws the sky into one half at a time)
    if (*made && now - *made < each) return 1;
    *made = now;
    return 0;
}
static int hidden_now(uint64_t framebuffer) { if (theirs_now) return 0; const int is = is_unseen(framebuffer); if (is == SELDOM) return seldom_now(framebuffer); return is == NEVER || (is >= SOMETIMES && !(previews_on() && previews_late()) && (is == WORLD || (vulkan_in_world() && !alone_now()))); }
static void v_begin(CPU* c) { // (one that is to be part of a pass)
    const VkCommandBufferBeginInfo* i = P(VkCommandBufferBeginInfo, 1);
    pipelines_begin(A(0)), textures_begin(A(0));
    set_unseen(A(0), (i->flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT && i->pInheritanceInfo && hidden_now((uint64_t)i->pInheritanceInfo->framebuffer)) ? 1 : 0);
    v_any(c);
}
static int pass_times(void) { static int on = -1; if (on < 0) { const char* s = getenv("NMS_TIMES"); on = s && atoi(s) > 1; } return on; }
static void pass_from(VkCommandBuffer b, uint32_t w, uint32_t h, int kind), pass_to(VkCommandBuffer b);
static _Thread_local VkExtent2D pass_size; // of the pass this thread began last
void vulkan_pass_size(uint32_t* w, uint32_t* h) { *w = pass_size.width, *h = pass_size.height; }
// Of each pass one more that keeps what its pictures have, for those in which nothing is drawn (SELDOM): the game's own would clear them.
static struct { uint64_t of; VkRenderPass keeps; } keeping[256];
static _Atomic uint32_t keepings;
static void v_make_pass(CPU* c) {
    const VkRenderPassCreateInfo i = *P(VkRenderPassCreateInfo, 1);
    const VkDevice d = P(void, 0);
    const uint64_t to = A(3);
    VkAttachmentDescription a[2];
    int fits = render && i.attachmentCount && i.attachmentCount <= 2 && !i.pNext && i.pAttachments[0].format == VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    for (uint32_t k = 0; fits && k < i.attachmentCount; k++) {
        a[k] = i.pAttachments[k];
        if (a[k].initialLayout == VK_IMAGE_LAYOUT_UNDEFINED) a[k].initialLayout = a[k].finalLayout;
        a[k].loadOp = a[k].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD, a[k].storeOp = a[k].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    v_any(c);
    if (!(uint32_t)c->rax) note_way(&i, rd64(to));
    if (!fits || (uint32_t)c->rax) return;
    VkRenderPassCreateInfo mine = i;
    mine.pAttachments = a;
    VkRenderPass keeps;
    pthread_mutex_lock(&unseeing);
    if (keepings < 256 && !HOST(vkCreateRenderPass)(d, &mine, NULL, &keeps)) keeping[keepings].of = rd64(to), keeping[keepings].keeps = keeps, keepings++;
    pthread_mutex_unlock(&unseeing);
}
static VkRenderPass keeps_of(uint64_t pass) { for (uint32_t k = keepings; k--;) if (keeping[k].of == pass) return keeping[k].keeps; return NULL; }
static void v_pass(CPU* c) {
    VkRenderPassBeginInfo i = *P(VkRenderPassBeginInfo, 1);
    const uint64_t pass = (uint64_t)i.renderPass;
    pass_size = i.renderArea.extent;
    if (is_unseen((uint64_t)i.framebuffer) == WORLD) world_begun = vulkan_frame() + 1;
    alone_from(&i, is_unseen((uint64_t)i.framebuffer));
    int hidden = hidden_now((uint64_t)i.framebuffer);
    if (hidden && is_unseen((uint64_t)i.framebuffer) == SELDOM) { const VkRenderPass keeps = keeps_of((uint64_t)i.renderPass); if (keeps) i.renderPass = keeps; else hidden = 0; }
    set_unseen(A(0), hidden ? 1 : 0);
    if (pass_times()) pass_from(P(void, 0), i.renderArea.extent.width, i.renderArea.extent.height, hidden);
    // (Nothing is drawn in it, but a card that draws in tiles would still load and store all that it covers.)
    if (hidden) i.renderArea = (VkRect2D){{0, 0}, {i.renderArea.extent.width < 8 ? i.renderArea.extent.width : 8, i.renderArea.extent.height < 8 ? i.renderArea.extent.height : 8}};
    if (hidden && !pass_times() && begin_later(P(void, 0), &i, U(2), pass, is_unseen((uint64_t)i.framebuffer) == SELDOM)) return;
    HOST(vkCmdBeginRenderPass)(P(void, 0), &i, U(2));
}
static void v_pass_end(CPU* c) {
    const uint64_t to = A(0);
    if (later.of && later.of == P(void, 0)) {
        later.of = NULL, passes_out++;
        if (later.n) HOST(vkCmdPipelineBarrier)(P(void, 0), VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, later.n, later.to);
        set_unseen(to, 0);
        return;
    }
    v_any(c); 
    if (pass_times()) pass_to((VkCommandBuffer)to);
    set_unseen(to, 0);
}
static void v_clear_part(CPU* c) { if (!is_unseen(A(0))) v_any(c); }
// Jobs whose results only the game's own renderer has a use for: which lamps reach which part of the view (two), where the eyes look (its coarse shading), and the fog's cells. Not done while ours draws the world. NMS_ALL_COMPUTES=1: all of them.
static int only_the_games(uint32_t which) {
    static int all = -1;
    if (all < 0) all = getenv("NMS_ALL_COMPUTES") || !render;
    if (all || theirs_now || (previews_on() && previews_late())) return 0;
    switch (which) { case 0xc543ff23: case 0x5d42c4ef: case 0xb8d713b5: case 0xa2ceeddb: return 1; }
    return 0;
}
static void v_compute(CPU* c) { // (its "size" in the lists of NMS_TIMES: which shader, and how long that is)
    const VkCommandBuffer b = P(void, 0);
    uint32_t size; const uint32_t which = pipelines_compute(&size);
    if (only_the_games(which)) return;
    if (!pass_times()) { v_any(c); return; }
    pass_from(b, which, size, 2), v_any(c), pass_to(b);
}
// (Only draws: the buffers that are part of such a pass must still be executed. In them the game begins and ends the queries it counts pixels with, and reading one that never began hangs the card.)
static void v_draw(CPU* c) { if (!is_unseen(A(0)) && pipelines_draw(A(0))) v_any(c); }

static void v_image(CPU* c) {
    if (!scene_wanted() && !render && !passes_wanted() && !memory_wanted()) { v_any(c); return; }
    VkImageCreateInfo i = *P(VkImageCreateInfo, 1);
    i.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    const int hidden = nobody_sees(&i);
    if (hidden == NEVER) i.flags |= VK_IMAGE_CREATE_ALIAS_BIT;
    const VkResult r = HOST(vkCreateImage)(P(void, 0), &i, NULL, P(VkImage, 3));
    if (!r) set_unseen(rd64(A(3)), hidden);
    if (!r && hidden && i.imageType == VK_IMAGE_TYPE_3D) { const uint32_t k = deeps++; if (k < 64) deep[k] = rd64(A(3)); }
    if (!r && (!hidden || hidden == SELDOM)) textures_made(rd64(A(3)), &i);
    if (!r && hidden != NEVER && memory_wanted()) count_image(*P(VkImage, 3), &i);
    if (!r && scene_wanted()) scene_image(*P(VkImage, 3), &i);
    if (!r && render) render->made(rd64(A(3)), NULL, &i);
    GIVE((uint32_t)r);
}
static void v_gone(CPU* c) { set_unseen(A(1), 0); if (memory_wanted() && A(1)) thing_gone(A(1)); if (scene_wanted() && A(1)) scene_gone(A(1)); if (render && A(1)) render->gone(A(1)); textures_gone(A(1)); v_any(c); }
static void v_surface(CPU* c) { wr64(A(3), 0x5f0); GIVE(0); }
static void v_nothing(CPU* c) { (void)c; }
static void v_kept(CPU* c) { if (!render) v_any(c); } // (the renderer has it, too)
static void v_supported(CPU* c) { wr32(A(3), 1); GIVE(0); }
static void v_capabilities(CPU* c) {
    *P(VkSurfaceCapabilitiesKHR, 2) = (VkSurfaceCapabilitiesKHR){2, IMAGES, {WIDTH, HEIGHT}, {1, 1}, {16384, 16384}, 1, VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR, VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
        VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT};
    GIVE(0);
}
static VkResult list(uint32_t* n, void* to, const void* from, uint32_t have, size_t each) {
    if (!to) { *n = have; return VK_SUCCESS; }
    const uint32_t room = *n;
    *n = room < have ? room : have;
    memcpy(to, from, *n * each);
    return room < have ? VK_INCOMPLETE : VK_SUCCESS;
}
static void v_formats(CPU* c) {
    static const VkSurfaceFormatKHR f[] = {{VK_FORMAT_B8G8R8A8_UNORM, 0}, {VK_FORMAT_B8G8R8A8_SRGB, 0}, {VK_FORMAT_R8G8B8A8_UNORM, 0}, {VK_FORMAT_R8G8B8A8_SRGB, 0}};
    GIVE((uint32_t)list(P(uint32_t, 2), P(void, 3), f, 4, sizeof *f));
}
static void v_modes(CPU* c) {
    static const VkPresentModeKHR m[] = {VK_PRESENT_MODE_FIFO_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR};
    GIVE((uint32_t)list(P(uint32_t, 2), P(void, 3), m, 2, sizeof *m));
}
static void v_one(CPU* c) { GIVE(1); }
static void v_no(CPU* c) { GIVE((uint32_t)VK_ERROR_EXTENSION_NOT_PRESENT); }
static void v_messenger(CPU* c) { wr64(A(3), 1); GIVE(0); } // (its messages would call back into the game)

// ---- The swapchain, and pictures of what is shown
typedef struct { VkFormat format; VkExtent2D size; uint32_t count, next; VkImage images[IMAGES]; VkDeviceMemory memory[IMAGES]; NmsTarget ours[IMAGES]; } Chain; // (ours: with our renderer)
static VkQueue first; // for what is ours to submit before anything was presented
static uint32_t memory_kind(uint32_t bits, uint32_t flags) {
    VkPhysicalDeviceMemoryProperties kinds;
    HOST(vkGetPhysicalDeviceMemoryProperties)(card, &kinds);
    for (uint32_t k = 0; k < kinds.memoryTypeCount; k++) if (bits >> k & 1 && (kinds.memoryTypes[k].propertyFlags & flags) == flags) return k;
    return 0;
}
static void v_swapchain(CPU* c) {
    const VkSwapchainCreateInfoKHR* i = P(VkSwapchainCreateInfoKHR, 1);
    Chain* n = calloc(1, sizeof *n);
    n->format = i->imageFormat, n->size = i->imageExtent, n->count = i->minImageCount < IMAGES ? i->minImageCount : IMAGES;
    VkResult r = VK_SUCCESS;
    for (uint32_t k = 0; k < n->count && !r; k++) {
        if (render) { r = render->target(n->size.width, n->size.height, n->format, i->imageUsage, &n->ours[k]), n->images[k] = n->ours[k].image; continue; }
        const VkImageCreateInfo m = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, i->flags & VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR ? VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT : 0, VK_IMAGE_TYPE_2D, i->imageFormat,
            {i->imageExtent.width, i->imageExtent.height, 1}, 1, i->imageArrayLayers, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, i->imageUsage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, i->imageSharingMode,
            i->queueFamilyIndexCount, i->pQueueFamilyIndices, VK_IMAGE_LAYOUT_UNDEFINED};
        VkMemoryRequirements need;
        if ((r = HOST(vkCreateImage)(P(void, 0), &m, NULL, &n->images[k]))) break;
        HOST(vkGetImageMemoryRequirements)(P(void, 0), n->images[k], &need);
        const VkMemoryAllocateInfo a = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, need.size, memory_kind(need.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
        if (!(r = HOST(vkAllocateMemory)(P(void, 0), &a, NULL, &n->memory[k]))) r = HOST(vkBindImageMemory)(P(void, 0), n->images[k], n->memory[k], 0);
    }
    fprintf(stderr, "vulkan: swapchain %ux%u, format %d, %u images, use 0x%x, flags 0x%x, sharing %d, %d\n", n->size.width, n->size.height, n->format, n->count, i->imageUsage, i->flags, i->imageSharingMode, r);
    wr64(A(3), PTR(n));
    GIVE((uint32_t)r);
}
static void v_chain_images(CPU* c) { const Chain* n = P(Chain, 1); GIVE((uint32_t)list(P(uint32_t, 2), P(void, 3), n->images, n->count, sizeof(VkImage))); }
static void v_chain_gone(CPU* c) {
    Chain* n = P(Chain, 1);
    if (!n) return;
    for (uint32_t k = 0; k < n->count; k++) if (render) render->drop(&n->ours[k]); else HOST(vkDestroyImage)(P(void, 0), n->images[k], NULL), HOST(vkFreeMemory)(P(void, 0), n->memory[k], NULL);
    free(n);
}
static void v_acquire(CPU* c) { // (device, chain, how long, semaphore, fence, which): the next in turn, after all that was submitted before
    Chain* n = P(Chain, 1);
    const VkSemaphore s = (VkSemaphore)A(3);
    const VkSubmitInfo i = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .signalSemaphoreCount = s != VK_NULL_HANDLE, .pSignalSemaphores = &s, .commandBufferCount = render != NULL, .pCommandBuffers = &n->ours[n->next].to_game};
    pthread_mutex_lock(&queues);
    *P(uint32_t, 5) = n->next, n->next = (n->next + 1) % n->count;
    const VkResult r = HOST(vkQueueSubmit)(first, 1, &i, (VkFence)A(4));
    pthread_mutex_unlock(&queues);
    GIVE((uint32_t)r);
}
static void v_queue(CPU* c) { fprintf(stderr, "vulkan: queue %u of family %u\n", U(2), U(1)); HOST(vkGetDeviceQueue)(P(void, 0), U(1), U(2), P(VkQueue, 3)); if (!first) first = *P(VkQueue, 3); }
// ---- NMS_TIMES=1: what a frame of the game's costs. The card's time: of its submissions to the queue it presents on, from the first that begins to the last that
// ends, without the gaps between them. The processor's: of all threads, and of the one that presents.
enum { SLOTS = 256, LATER = 10 }; // (each takes 150 KB on the Quest)
static struct { VkQueryPool pool; VkCommandBuffer begin[SLOTS], end[SLOTS]; uint32_t frame[SLOTS], next, read, passed; double card, unit; uint64_t last; uint32_t others, counted; } times;
static int timing(void) { static int on = -1; if (on < 0) on = getenv("NMS_TIMES") != NULL; return on || (render && getenv("NMS_VR")); } // (our renderer chooses its size by the card's)
static int times_ready(void) {
    if (times.pool) return 1;
    VkCommandPool pool;
    VkPhysicalDeviceProperties about;
    HOST(vkGetPhysicalDeviceProperties)(card, &about), times.unit = (double)about.limits.timestampPeriod / 1e6;
    if (HOST(vkCreateCommandPool)(device, &(VkCommandPoolCreateInfo){VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}, NULL, &pool)) return 0; // (family 0, as in picture())
    const VkCommandBufferAllocateInfo a = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, SLOTS};
    if (HOST(vkAllocateCommandBuffers)(device, &a, times.begin) || HOST(vkAllocateCommandBuffers)(device, &a, times.end)) return 0;
    if (HOST(vkCreateQueryPool)(device, &(VkQueryPoolCreateInfo){VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2 * SLOTS}, NULL, &times.pool)) return 0;
    for (uint32_t k = 0; k < SLOTS; k++) for (int end = 0; end < 2; end++) {
        const VkCommandBuffer b = end ? times.end[k] : times.begin[k];
        HOST(vkBeginCommandBuffer)(b, &(VkCommandBufferBeginInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO});
        if (!end) HOST(vkCmdResetQueryPool)(b, times.pool, 2 * k, 2);
        // (Both at the end of the pipe: at its top the first would count the wait for what is before it, as our own last frame.)
        HOST(vkCmdWriteTimestamp)(b, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, times.pool, 2 * k + (uint32_t)end);
        HOST(vkEndCommandBuffer)(b);
    }
    return 1;
}
static void v_submit(CPU* c) {
    if (render) render->settle();
    textures_submit(U(1), P(VkSubmitInfo, 2));
    pthread_mutex_lock(&queues);
    textures_before(P(void, 0));
    const VkSubmitInfo* i = P(VkSubmitInfo, 2);
    const uint32_t n = U(1);
    if (!timing() || !device || !n || P(void, 0) != first || !frames || !times_ready()) { if (timing() && n && P(void, 0) != first) times.others++; v_any(c); pthread_mutex_unlock(&queues); return; }
    VkSubmitInfo all[n];
    memcpy(all, i, sizeof all);
    const uint32_t a = i[0].commandBufferCount, z = i[n - 1].commandBufferCount, slot = times.next++ % SLOTS;
    VkCommandBuffer head[a + 2], tail[z + 2];
    head[0] = times.begin[slot], memcpy(head + 1, i[0].pCommandBuffers, a * sizeof *head);
    all[0].pCommandBuffers = head, all[0].commandBufferCount = a + 1;
    if (n > 1) memcpy(tail, i[n - 1].pCommandBuffers, z * sizeof *tail), tail[z] = times.end[slot], all[n - 1].pCommandBuffers = tail, all[n - 1].commandBufferCount = z + 1;
    else head[a + 1] = times.end[slot], all[0].commandBufferCount = a + 2;
    times.frame[slot] = frames;
    const VkResult r = HOST(vkQueueSubmit)(P(void, 0), n, all, (VkFence)A(3));
    pthread_mutex_unlock(&queues);
    GIVE((uint32_t)r);
}
static double spent(clockid_t which) { struct timespec t; clock_gettime(which, &t); return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6; }
static void times_shown(uint32_t frame) { // (with `queues` held)
    const double before = times.card;
    for (; times.read < times.next && times.frame[times.read % SLOTS] + LATER < frame; times.read++) {
        uint64_t t[2];
        if (HOST(vkGetQueryPoolResults)(device, times.pool, 2 * (times.read % SLOTS), 2, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT)) { times.passed++; continue; }
        if (t[0] < times.last) t[0] = times.last;
        if (t[1] > t[0]) times.card += (double)(t[1] - t[0]) * times.unit, times.last = t[1];
        times.counted++;
    }
    if (render && render->beside) render->beside((float)(times.card - before));
    if (frame % 100) return;
    if (!getenv("NMS_TIMES")) { times.card = 0, times.counted = times.others = times.passed = 0; return; }
    static double all, one;
    const double now = spent(CLOCK_PROCESS_CPUTIME_ID), here_ = spent(CLOCK_THREAD_CPUTIME_ID);
    fprintf(stderr, "vulkan: times to frame %u, a frame: card %.2f ms (%.1f submissions; %.1f to other queues, %u without times), processor %.2f ms on all threads, %.2f on the one that presents\n", frame, times.card / 100, times.counted / 100.0, times.others / 100.0, times.passed, (now - all) / 100, (here_ - one) / 100);
    fprintf(stderr, "vulkan: of the passes nobody sees, a frame: %.1f left out, %.1f begun for what counts in them\n", passes_out / 100.0, passes_after / 100.0), passes_out = passes_after = 0;
    times.card = 0, times.counted = times.others = times.passed = 0, all = now, one = here_;
}
// NMS_TIMES=2: also what each kind of pass costs, by how large it is; the most expensive every 100 frames. (The times are written between passes: slower than without.)
enum { PASSES = 1 << 14, OPEN = 1 << 12, SORTS = 512 };
static struct { VkQueryPool pool; _Atomic uint32_t next; uint32_t read; struct { uint32_t w, h, frame; int kind; } of[PASSES]; struct { uint64_t of; uint32_t slot; } open[OPEN]; } parts;
static pthread_mutex_t parting = PTHREAD_MUTEX_INITIALIZER;
static uint32_t* part_open(VkCommandBuffer b) { // (with `parting` held)
    uint32_t i = (uint32_t)(((uint64_t)b >> 4) * 2654435761u) % OPEN;
    while (parts.open[i].of && parts.open[i].of != (uint64_t)b) i = (i + 1) % OPEN;
    parts.open[i].of = (uint64_t)b;
    return &parts.open[i].slot;
}
static void pass_from(VkCommandBuffer b, uint32_t w, uint32_t h, int kind) {
    pthread_mutex_lock(&parting);
    if (!parts.pool && HOST(vkCreateQueryPool)(device, &(VkQueryPoolCreateInfo){VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2 * PASSES}, NULL, &parts.pool)) abort();
    const uint32_t n = parts.next++, k = n % PASSES;
    parts.of[k].w = w, parts.of[k].h = h, parts.of[k].kind = kind, parts.of[k].frame = frames;
    *part_open(b) = k;
    pthread_mutex_unlock(&parting);
    HOST(vkCmdResetQueryPool)(b, parts.pool, 2 * k, 2);
    HOST(vkCmdWriteTimestamp)(b, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, parts.pool, 2 * k);
}
static void pass_to(VkCommandBuffer b) {
    pthread_mutex_lock(&parting);
    const uint32_t k = *part_open(b);
    pthread_mutex_unlock(&parting);
    HOST(vkCmdWriteTimestamp)(b, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, parts.pool, 2 * k + 1);
}
// NMS_TIMES=3: also every pass of each 500th frame by itself, in the order the card did them (that of NMS_PASSES).
static struct { uint64_t from, to; uint32_t w, h; int kind; } single[1024];
static int sooner(const void* a, const void* b) { const uint64_t x = *(const uint64_t*)a, y = *(const uint64_t*)b; return x < y ? -1 : x > y; }
static void parts_shown(uint32_t frame) {
    static int each = -1;
    static uint32_t singles;
    if (each < 0) each = getenv("NMS_TIMES") && atoi(getenv("NMS_TIMES")) > 2;
    static struct { uint32_t w, h, count; int kind; double ms; } all[SORTS];
    static uint32_t n, lost;
    if (!parts.pool) return;
    pthread_mutex_lock(&parting);
    if (parts.next - parts.read > PASSES) lost += parts.next - parts.read - PASSES, parts.read = parts.next - PASSES;
    for (; parts.read != parts.next && parts.of[parts.read % PASSES].frame + 4 < frame; parts.read++) {
        const uint32_t k = parts.read % PASSES;
        uint64_t t[2];
        if (HOST(vkGetQueryPoolResults)(device, parts.pool, 2 * k, 2, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT)) { lost++; continue; }
        if (each && parts.of[k].frame % 500 == 0 && singles < 1024) single[singles].from = t[0], single[singles].to = t[1], single[singles].w = parts.of[k].w, single[singles].h = parts.of[k].h, single[singles++].kind = parts.of[k].kind;
        uint32_t j = 0;
        while (j < n && (all[j].w != parts.of[k].w || all[j].h != parts.of[k].h || all[j].kind != parts.of[k].kind)) j++;
        if (j == SORTS) continue;
        if (j == n) n++, all[j].w = parts.of[k].w, all[j].h = parts.of[k].h, all[j].kind = parts.of[k].kind, all[j].count = 0, all[j].ms = 0;
        all[j].count++, all[j].ms += t[1] > t[0] ? (double)(t[1] - t[0]) * times.unit : 0;
    }
    pthread_mutex_unlock(&parting);
    if (singles && frame % 500 == 20) {
        qsort(single, singles, sizeof *single, sooner);
        for (uint32_t k = 0; k < singles; k++) fprintf(stderr, "vulkan: pass %u of frame %u: %s%ux%u %.3f ms, begun at %.3f\n", k, frame - 20, single[k].kind == 2 ? "compute " : single[k].kind ? "unseen " : "", single[k].w, single[k].h,
            (double)(single[k].to - single[k].from) * times.unit, (double)(single[k].from - single[0].from) * times.unit);
        singles = 0;
    }
    if (frame % 100) return;
    fprintf(stderr, "vulkan: passes to frame %u, a frame (%u without times):", frame, lost);
    for (int m = 0; m < 14; m++) {
        uint32_t best = 0;
        for (uint32_t j = 1; j < n; j++) if (all[j].ms > all[best].ms) best = j;
        if (!n || all[best].ms <= 0) break;
        fprintf(stderr, " %s%ux%u %.2f ms (%.1f);", all[best].kind == 2 ? "compute " : all[best].kind ? "unseen " : "", all[best].w, all[best].h, all[best].ms / 100, all[best].count / 100.0);
        all[best].ms = 0;
    }
    fputc('\n', stderr), n = lost = 0;
}
static void v_locked(CPU* c) { pthread_mutex_lock(&queues); v_any(c); pthread_mutex_unlock(&queues); }
static int wanted(uint32_t frame) {
    const char* s = getenv("NMS_SHOT");
    while (s && *s) { char* e; if (strtoul(s, &e, 10) == frame) return 1; if (e == s) break; s = *e ? e + 1 : e; }
    return 0;
}
static void barrier(VkCommandBuffer b, VkImage image, VkImageLayout from, VkImageLayout to) {
    const VkImageMemoryBarrier m = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, from, to, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
        image, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    HOST(vkCmdPipelineBarrier)(b, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &m);
}
static void picture(VkQueue queue, const Chain* n, VkImage image, uint32_t frame) { // slow, and simple: everything is waited for
    const uint64_t size = 4ull * n->size.width * n->size.height;
    VkResult e = HOST(vkDeviceWaitIdle)(device);
    if (e) { fprintf(stderr, "vulkan: no picture of frame %u: the device answers %d\n", frame, e); return; }
    VkBuffer buffer; VkDeviceMemory memory; VkCommandPool pool = 0; VkCommandBuffer b = NULL; VkMemoryRequirements need; void* at;
    HOST(vkCreateBuffer)(device, &(VkBufferCreateInfo){VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT}, NULL, &buffer);
    HOST(vkGetBufferMemoryRequirements)(device, buffer, &need);
    if (HOST(vkAllocateMemory)(device, &(VkMemoryAllocateInfo){VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, need.size, memory_kind(need.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)}, NULL, &memory)) return;
    HOST(vkBindBufferMemory)(device, buffer, memory, 0);
    e = HOST(vkCreateCommandPool)(device, &(VkCommandPoolCreateInfo){VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}, NULL, &pool); // (family 0: where the game presents, on the cards seen)
    if (!e) e = HOST(vkAllocateCommandBuffers)(device, &(VkCommandBufferAllocateInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1}, &b);
    if (e || !b) { fprintf(stderr, "vulkan: no picture of frame %u: %d\n", frame, e); HOST(vkDestroyBuffer)(device, buffer, NULL), HOST(vkFreeMemory)(device, memory, NULL); return; }
    HOST(vkBeginCommandBuffer)(b, &(VkCommandBufferBeginInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO});
    barrier(b, image, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    HOST(vkCmdCopyImageToBuffer)(b, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &(VkBufferImageCopy){.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {n->size.width, n->size.height, 1}});
    barrier(b, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    HOST(vkEndCommandBuffer)(b);
    HOST(vkQueueSubmit)(queue, 1, &(VkSubmitInfo){VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &b}, VK_NULL_HANDLE);
    HOST(vkQueueWaitIdle)(queue);
    HOST(vkMapMemory)(device, memory, 0, size, 0, &at);
    char path[512];
    const char* folder = getenv("NMS_SHOTS");
    snprintf(path, sizeof path, "%s/frame%06u.ppm", folder ? folder : ".", frame);
    FILE* f = fopen(path, "wb");
    if (f) {
        fprintf(f, "P6 %u %u 255\n", n->size.width, n->size.height);
        const int ten = n->format == VK_FORMAT_A2B10G10R10_UNORM_PACK32 || n->format == VK_FORMAT_A2R10G10B10_UNORM_PACK32, flip = n->format == VK_FORMAT_B8G8R8A8_UNORM || n->format == VK_FORMAT_B8G8R8A8_SRGB || n->format == VK_FORMAT_A2R10G10B10_UNORM_PACK32;
        for (uint64_t i = 0; i < size / 4; i++) {
            const uint32_t v = ((uint32_t*)at)[i];
            uint8_t p[3] = {(uint8_t)(ten ? v >> 2 : v), (uint8_t)(ten ? v >> 12 : v >> 8), (uint8_t)(ten ? v >> 22 : v >> 16)};
            if (flip) { const uint8_t t = p[0]; p[0] = p[2], p[2] = t; }
            fwrite(p, 1, 3, f);
        }
        fclose(f);
        fprintf(stderr, "vulkan: %s\n", path);
    }
    HOST(vkDestroyCommandPool)(device, pool, NULL), HOST(vkDestroyBuffer)(device, buffer, NULL), HOST(vkFreeMemory)(device, memory, NULL);
}
// NMS_TIMES: when in a frame the game shows its last one (0, 1: that is done), asks for the head's place (2) and has it (3): ms after it began to show one, on the average.
static int64_t moments[4];
static double after[4];
static uint32_t times_of[4], by[4];
void moment(int which) {
    if (!timing()) return;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    const int64_t is = t.tv_sec * 1000000000ll + t.tv_nsec;
    pthread_mutex_lock(&parting);
    after[which] += (double)(is - moments[0]) / 1e6, times_of[which]++, by[which] = thread_number;
    if (!which) moments[0] = is;
    if (!which && times_of[0] >= 100) {
        fprintf(stderr, "vulkan: a frame's moments, ms after it begins to show one: that done %.2f (thread %u), asks for the head's place %.2f (thread %u), has it %.2f, shows the next %.2f\n", after[1] / (times_of[1] + !times_of[1]), by[1], after[2] / (times_of[2] + !times_of[2]), by[2], after[3] / (times_of[3] + !times_of[3]), after[0] / times_of[0]);
        memset(after, 0, sizeof after), memset(times_of, 0, sizeof times_of);
    }
    pthread_mutex_unlock(&parting);
}
// NMS_JUMPS=<ms>: each frame that took longer than that, and what it did: the processor's time of all threads and of the one that shows it, pages it had to wait for (from storage or the
// packed part of memory) and new ones, what was read for textures; every 100 frames the same of the ones between, on the average.
#include <sys/resource.h>
typedef struct { double at, all, mine; uint64_t major, minor, read, asked, made; } Spent;
uint64_t textures_read(void), pipelines_made(void);
static void jumps(uint32_t frame) {
    static float most = -1;
    if (most < 0) { const char* s = getenv("NMS_JUMPS"); most = s ? (float)atof(s) : 0; }
    if (most <= 0) return;
    static Spent was, sum; static uint32_t calm;
    struct rusage u; getrusage(RUSAGE_SELF, &u);
    struct timespec t, m; clock_gettime(CLOCK_MONOTONIC, &t), clock_gettime(CLOCK_THREAD_CPUTIME_ID, &m);
    const Spent now = {(double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6, (double)(u.ru_utime.tv_sec + u.ru_stime.tv_sec) * 1e3 + (double)(u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1e3, (double)m.tv_sec * 1e3 + (double)m.tv_nsec / 1e6,
        (uint64_t)u.ru_majflt, (uint64_t)u.ru_minflt, textures_read(), (uint64_t)u.ru_inblock, pipelines_made()};
    const Spent d = {now.at - was.at, now.all - was.all, now.mine - was.mine, now.major - was.major, now.minor - was.minor, now.read - was.read, now.asked - was.asked, now.made - was.made};
    if (was.at > 0 && d.at > most) fprintf(stderr, "jump: frame %u, %.1f ms: processor %.1f, this thread %.1f; pages waited for %lu, new %lu; textures %lu KB, blocks read %lu, pipelines %lu\n", frame, d.at, d.all, d.mine, (unsigned long)d.major, (unsigned long)d.minor, (unsigned long)(d.read >> 10), (unsigned long)d.asked, (unsigned long)d.made);
    else if (was.at > 0) calm++, sum.at += d.at, sum.all += d.all, sum.mine += d.mine, sum.major += d.major, sum.minor += d.minor, sum.read += d.read, sum.asked += d.asked;
    if (!(frame % 100) && calm) fprintf(stderr, "jump: to frame %u, %u others: %.1f ms: processor %.1f, this thread %.1f; pages waited for %.1f, new %.1f; textures %.1f KB\n", frame, calm, sum.at / calm, sum.all / calm, sum.mine / calm, (double)sum.major / calm, (double)sum.minor / calm, (double)sum.read / 1024 / calm), calm = 0, sum = (Spent){0};
    was = now;
}
// NMS_RANKS=2: the frame's threads before the others (kernel.c: rank_frames) and not, 60 frames in turn; every 480 what frames took with and without
void rank_frames(int first);
static void ranks(uint32_t frame) {
    static int how = -1;
    if (how < 0) { const char* s = getenv("NMS_RANKS"); how = s ? atoi(s) : 1; }
    if (how < 2) { rank_frames(how); if (render && render->dev) { static int told; if (!told++) render->dev("rank", (float)how); } return; }
    static double was, sum[2], slow[2]; static uint32_t n[2];
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    const double now = (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
    const int on = frame / 60 & 1;
    if (was > 0 && frame % 60 >= 6) sum[on] += now - was, slow[on] += now - was > 31, n[on]++;
    was = now;
    if (!(frame % 60)) { rank_frames(on); if (render && render->dev) render->dev("rank", (float)on); }
    if (!(frame % 480) && n[0] && n[1]) {
        fprintf(stderr, "ranks: to frame %u: %.2f ms each with them, %.2f without; over 31 ms %.0f%% and %.0f%%\n", frame, sum[1] / n[1], sum[0] / n[0], 100 * slow[1] / n[1], 100 * slow[0] / n[0]);
        for (int k = 0; k < 2; k++) sum[k] = slow[k] = 0, n[k] = 0;
    }
}
static void v_present(CPU* c) {
    moment(0);
    if (render) render->settle();
    const VkPresentInfoKHR* p = P(VkPresentInfoKHR, 1);
    const uint32_t frame = ++frames;
    if (render) theirs_now = render->theirs();
    jumps(frame);
    ranks(frame);
    window_frame(frame);
    scene_textures(c);
    if (frame_recording()) frame_shown(frame);
    if (memory_wanted() && !(frame % 500)) memory_shown(frame);
    textures_kept(frame);
    if (!(frame % 500)) pipelines_said(), pauses_said(500);
    if (frame == 1 || !(frame % 100)) {
        static struct timespec was;
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        fprintf(stderr, "vulkan: frame %u, %.1f ms each\n", frame, frame == 1 ? 0 : ((double)(t.tv_sec - was.tv_sec) * 1e3 + (double)(t.tv_nsec - was.tv_nsec) / 1e6) / 100);
        was = t;
    }
    VkPipelineStageFlags at[16];
    for (int k = 0; k < 16; k++) at[k] = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    const Chain* n = (const Chain*)p->pSwapchains[0];
    const uint32_t which = p->pImageIndices[0];
    const int shot = wanted(frame);
    const VkSubmitInfo i = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = render != NULL && !shot, .pCommandBuffers = &n->ours[which].to_us, .waitSemaphoreCount = p->waitSemaphoreCount < 16 ? p->waitSemaphoreCount : 16, .pWaitSemaphores = p->pWaitSemaphores, .pWaitDstStageMask = at};
    pthread_mutex_lock(&queues);
    first = P(void, 0);
    const VkResult r = HOST(vkQueueSubmit)(P(void, 0), 1, &i, VK_NULL_HANDLE);
    if (!r && shot) {
        picture(P(void, 0), n, n->images[which], frame);
        if (render) HOST(vkQueueSubmit)(P(void, 0), 1, &(VkSubmitInfo){VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &n->ours[which].to_us}, VK_NULL_HANDLE);
    }
    if (timing()) times_shown(frame), parts_shown(frame);
    if (!r) passes_shown(frame, device, memory_kind(~0u, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT), host);
    if (!r && scene_wanted()) scene_shown(frame, device, P(void, 0), memory_kind(~0u, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT), host);
    if (r < 0) { static int said; if (!said++) fprintf(stderr, "vulkan: frame %u: the card answers %d\n", frame, r); }
    pthread_mutex_unlock(&queues);
    if (!r && render) {
        char path[512];
        const char* folder = getenv("NMS_SHOTS");
        snprintf(path, sizeof path, "%s/ours%06u.ppm", folder ? folder : ".", frame);
        render->shown(&n->ours[which], frame, shot ? path : NULL);
    }
    if (p->pResults) for (uint32_t k = 0; k < p->swapchainCount; k++) p->pResults[k] = r;
    moment(1);
    GIVE((uint32_t)r);
}

// The game copies its textures by way of the first kind of memory the processor can write, without asking whether a buffer may be in it. On the Quest 3 a buffer may not (4, where 0 and 6 are allowed): each
// such texture then stayed small, was tried again every few frames, and left the buffer made for it behind (some 5 a frame, until the memory was full). So kinds no buffer can be in are not said to be writable.
static uint32_t buffers_kinds(VkPhysicalDevice of) {
    static VkPhysicalDevice known;
    static uint32_t kinds;
    static pthread_mutex_t asking = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&asking);
    if (known != of) { // (only a device can say it, and the game asks before there is one)
        const float one = 1;
        const VkDeviceQueueCreateInfo q = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &one};
        VkDevice d;
        VkBuffer b;
        known = of, kinds = ~0u;
        if (!HOST(vkCreateDevice)(of, &(VkDeviceCreateInfo){VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &q}, NULL, &d)) {
            if (!HOST(vkCreateBuffer)(d, &(VkBufferCreateInfo){VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = 65536, .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT}, NULL, &b)) {
                VkMemoryRequirements need;
                HOST(vkGetBufferMemoryRequirements)(d, b, &need), kinds = need.memoryTypeBits;
                HOST(vkDestroyBuffer)(d, b, NULL);
            }
            HOST(vkDestroyDevice)(d, NULL);
        }
        fprintf(stderr, "vulkan: buffers may be in kinds %#x of memory\n", kinds);
    }
    const uint32_t k = kinds;
    pthread_mutex_unlock(&asking);
    return k;
}
static void only_buffers(VkPhysicalDevice of, VkPhysicalDeviceMemoryProperties* m) {
    const uint32_t kinds = buffers_kinds(of);
    for (uint32_t k = 0; k < m->memoryTypeCount; k++) if (!(kinds >> k & 1) && m->memoryTypes[k].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) m->memoryTypes[k].propertyFlags = 0;
}
static void v_memory(CPU* c) { // NMS_CARD=<MB>: how much memory the card is said to have
    VkPhysicalDeviceMemoryProperties* m = P(VkPhysicalDeviceMemoryProperties, 1);
    HOST(vkGetPhysicalDeviceMemoryProperties)(P(void, 0), m);
    only_buffers(P(void, 0), m);
    const char* s = getenv("NMS_CARD");
    for (uint32_t k = 0; s && k < m->memoryHeapCount; k++) if (m->memoryHeaps[k].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT && m->memoryHeaps[k].size > strtoull(s, NULL, 10) << 20) m->memoryHeaps[k].size = strtoull(s, NULL, 10) << 20;
}
static void v_memory2(CPU* c) { // (with what is left of it, as VK_EXT_memory_budget says it)
    VkPhysicalDeviceMemoryProperties2* m = P(VkPhysicalDeviceMemoryProperties2, 1);
    void* const more = m->pNext;
    if (!card_has("VK_EXT_memory_budget")) m->pNext = NULL; // (left as the game had it, as by a card that does not know it)
    HOST(vkGetPhysicalDeviceMemoryProperties2)(P(void, 0), m);
    m->pNext = more;
    only_buffers(P(void, 0), &m->memoryProperties);
    const char* s = getenv("NMS_CARD");
    const uint64_t most = s ? strtoull(s, NULL, 10) << 20 : ~0ull;
    for (uint32_t k = 0; s && k < m->memoryProperties.memoryHeapCount; k++) if (m->memoryProperties.memoryHeaps[k].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT && m->memoryProperties.memoryHeaps[k].size > most) {
        m->memoryProperties.memoryHeaps[k].size = most;
        for (VkBaseOutStructure* n = m->pNext; n; n = n->pNext) if (n->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT) ((VkPhysicalDeviceMemoryBudgetPropertiesEXT*)n)->heapBudget[k] = most / 10 * 9;
    }
}
static void v_cards(CPU* c) { // without those that are the processor drawing, if there is another: the game took that one with a real card beside it
    VkPhysicalDevice all[16], good[16];
    uint32_t n = 16, kept = 0;
    VkResult r = HOST(vkEnumeratePhysicalDevices)(P(void, 0), &n, all);
    if (r < 0) GIVE((uint32_t)r);
    for (int any = 0; any < 2 && !kept; any++) for (uint32_t k = 0; k < n; k++) {
        VkPhysicalDeviceProperties about;
        HOST(vkGetPhysicalDeviceProperties)(all[k], &about);
        if (any || about.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU) good[kept++] = all[k];
    }
    GIVE((uint32_t)list(P(uint32_t, 1), P(void, 2), good, kept, sizeof *good));
}

static const Entry own[] = {{"vkAllocateMemory", v_allocate}, {"vkFreeMemory", v_free}, {"vkGetPhysicalDeviceMemoryProperties", v_memory}, {"vkGetPhysicalDeviceMemoryProperties2", v_memory2}, {"vkGetPhysicalDeviceMemoryProperties2KHR", v_memory2}, {"vkEnumeratePhysicalDevices", v_cards}, {"vkGetInstanceProcAddr", v_get}, {"vkGetDeviceProcAddr", v_get}, {"vkEnumerateInstanceExtensionProperties", v_instance_extensions}, {"vkCreateInstance", v_instance}, {"vkCreateDevice", v_device},
    {"vkCreateWin32SurfaceKHR", v_surface}, {"vkGetPhysicalDeviceSurfaceCapabilitiesKHR", v_capabilities}, {"vkGetPhysicalDeviceWin32PresentationSupportKHR", v_one}, {"vkGetMemoryWin32HandleKHR", v_no},
    {"vkCreateDebugUtilsMessengerEXT", v_messenger}, {"vkCreateSwapchainKHR", v_swapchain}, {"vkGetSwapchainImagesKHR", v_chain_images}, {"vkDestroySwapchainKHR", v_chain_gone}, {"vkAcquireNextImageKHR", v_acquire}, {"vkDestroySurfaceKHR", v_nothing},
    {"vkGetPhysicalDeviceSurfaceSupportKHR", v_supported}, {"vkGetPhysicalDeviceSurfaceFormatsKHR", v_formats}, {"vkGetPhysicalDeviceSurfacePresentModesKHR", v_modes}, {"vkSetHdrMetadataEXT", v_nothing},
    {"vkDestroyBuffer", v_gone}, {"vkDestroyImage", v_gone}, {"vkCreateBuffer", v_buffer}, {"vkCreateImage", v_image}, {"vkGetDeviceQueue", v_queue}, {"vkQueueSubmit", v_submit}, {"vkQueueSubmit2", v_locked}, {"vkQueueSubmit2KHR", v_locked}, {"vkQueueWaitIdle", v_locked}, {"vkDeviceWaitIdle", v_locked}, {"vkQueueBindSparse", v_locked},
    {"vkQueuePresentKHR", v_present}, {"vkCmdSetDepthBias", v_bias}, {"vkGetImageMemoryRequirements", v_needs}, {"vkGetImageMemoryRequirements2", v_needs2}, {"vkGetImageMemoryRequirements2KHR", v_needs2}, {"vkBindImageMemory", v_bind}, {"vkBindImageMemory2", v_bind2}, {"vkBindImageMemory2KHR", v_bind2},
    {"vkCreateImageView", v_view}, {"vkCreateRenderPass", v_make_pass}, {"vkCmdCopyBufferToImage", v_fill}, {"vkCmdCopyImage", v_copy_image}, {"vkCmdBlitImage", v_from}, {"vkCmdCopyImageToBuffer", v_from}, {"vkCmdClearColorImage", v_from}, {"vkCmdResolveImage", v_from}, {"vkCreateFramebuffer", v_framebuffer}, {"vkBeginCommandBuffer", v_begin}, {"vkCmdBeginRenderPass", v_pass}, {"vkCmdEndRenderPass", v_pass_end},
    {"vkCmdBeginQuery", v_counts}, {"vkCmdEndQuery", v_counts}, {"vkCmdNextSubpass", v_counts}, {"vkCmdWriteTimestamp", v_counts}, {"vkCmdExecuteCommands", v_carry_out}, {"vkCmdDraw", v_draw}, {"vkCmdDrawIndexed", v_draw}, {"vkCmdDrawIndirect", v_draw}, {"vkCmdDrawIndexedIndirect", v_draw}, {"vkCmdSetLineWidth", v_line}, {"vkCmdClearAttachments", v_clear_part}, {"vkCmdDispatch", v_compute}, {"vkCmdDispatchIndirect", v_compute},
    {"vkCmdSetDepthBounds", v_bounds}, {"vkDestroyDevice", v_kept}, {"vkDestroyInstance", v_kept}, {0}};
static Import* own_of(const char* name) { Import* like = pipelines_import(name); if (!like) like = textures_import(name); if (!like) like = card_import(name); if (like) return like; for (const Entry* e = own; e->name; e++) if (!strcmp(e->name, name)) return e->does; return NULL; }
static void v_noted(CPU* c) {
    const char* name = import_name(import_now());
    Import* does = own_of(name);
    (does ? does : v_any)(c);
    frame_note(c, name), passes_note(c, name), menu_note(c, name);
}
Import* find_vulkan(const char* name) {
    if (strncmp(name, "vk", 2)) return NULL;
    Import* does = own_of(name);
    if (!does && host(name)) does = v_any;
    return does && (frame_recording() || passes_wanted() || menu_wanted()) ? v_noted : does;
}
