#pragma once

// What the runtime (tools/recomp/runtime/vulkan.c) asks of our renderer. The game and the renderer use one Vulkan device: SDL_GPU
// makes it (on a headset through OpenXR), and what the game asked for is put into that. docs/PLAN.md, "One device".

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>

#include <pthread.h>

#include "../../tools/recomp/runtime/headset.h"

#ifdef __cplusplus
extern "C" {
#endif

// A picture the game draws into and the renderer reads: an SDL texture of ours. Between frames it is SDL's; `to_game` hands it over,
// from then on it is in VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, and `to_us` takes it back from there. Both are to be submitted to the shared queue.
enum { NMS_ASKS = 4 };
typedef struct NmsTarget {
    VkImage image;
    VkDeviceMemory memory;
    VkCommandBuffer to_game, to_us;
    void* texture;
    uint32_t width, height;
} NmsTarget;

// What the engine hands to a draw function, an entry of its list (tools/recomp/runtime/scene.c); src/scene/items.h reads the rest from its memory.
enum { NMS_MESHES, NMS_GROUND, NMS_MANY_OF_ONE, NMS_STARS, NMS_PARTICLES, NMS_EMITTERS, NMS_LINES, NMS_PATHS, NMS_GRIDS };
typedef struct NmsMany { uint64_t which, numbers, arguments; uint32_t numbers_at, arguments_at; float moved[3]; uint32_t flags; } NmsMany; // flags: 1 a flat picture, 2 its matrix is not used
typedef struct NmsEntry {
    uint64_t entry, group;                // addresses; of the ground its piece
    uint64_t vertices, places, indices;   // Vulkan's buffers
    NmsMany many;                         // which 0: none; of an emitter, a beam or a line only `moved`
} NmsEntry;

// What the runtime has for the renderer (tools/recomp/runtime/textures.c).
typedef struct NmsGame {
    void (*use)(uint64_t image); // one of the game's is to be looked at: without this there may be nothing in it, and no memory
    void (*before)(void);        // before each submission to the shared queue, with its lock held
    void (*go)(const float at[3], const float facing[3]); // puts the player there, in the game's world, as it moves them next
} NmsGame;

typedef struct NmsRender {
    uint64_t size; // of this, in the renderer that was built: the runtime takes no other
    void (*game)(const NmsGame* game); // once the device is there
    // The game's own calls of these names. `queue`: held for whatever is done with the shared queue, by both sides.
    VkResult (*instance)(const VkInstanceCreateInfo* asked, pthread_mutex_t* queue, VkInstance* made);
    VkResult (*device)(VkPhysicalDevice card, const VkDeviceCreateInfo* asked, VkDevice* made);
    VkResult (*target)(uint32_t width, uint32_t height, VkFormat format, VkImageUsageFlags usage, NmsTarget* made);
    void (*drop)(NmsTarget* target);
    // The game's buffers and images, from vkCreate* on and until before vkDestroy*; one of the first two is null.
    void (*made)(uint64_t handle, const VkBufferCreateInfo* buffer, const VkImageCreateInfo* image);
    void (*filled)(uint64_t image, uint32_t level); // a copy into that level is recorded
    uint64_t (*asks)(uint32_t which);               // which: 0 to NMS_ASKS - 1; a texture, or a material whose textures, the game is to load beside those of its lists, or 0
    void (*gone)(uint64_t handle);
    // From any thread, while the engine draws a list: whether it is one of those we draw; and then what is in it.
    int (*wants)(int kind, const char* context, uint64_t call);
    void (*list)(int kind, const char* context, uint64_t call, const NmsEntry* entries, uint32_t count);
    void (*space)(const float* values); // what the sky behind the air was drawn with: 19 vectors, Space in src/scene/sky.h
    void (*sea)(uint64_t material);     // often, for each planet: what the game has its water's numbers in; or 0
    void (*waves)(const float* waves, uint32_t count); // each frame, where the game works them out: 8 numbers for each (Wave in src/scene/sky.h)
    // The game has shown `target` and `to_us` is submitted; not called with the queue held. `file`: also write our picture there (.ppm), or null.
    void (*shown)(const NmsTarget* target, uint32_t frame, const char* file);
    void (*settle)(void); // before the game submits anything: waits until our picture of the frame shown last is submitted (it may be drawn beside the game)
    // With a headset (NMS_VR=xr). `headset` waits for its next frame and gives the poses to draw it with; false: there is none, or not now. `shake`: 0..1, Hz (0: any), seconds.
    int (*headset)(NmsHeadset* now);
    void (*shake)(int hand, float how_much, float hz, float seconds);
    void (*submitted)(int eye, uint64_t image, uint32_t w, uint32_t h, const float* part); // what the game drew for an eye itself; part: left, top, right, bottom of it, or null
    // Sound: 32-bit floats. `open` gives 0 if there is no device; `waiting`: frames written and not yet played.
    int (*sound_open)(int hz, int channels);
    void (*sound_put)(const float* samples, uint32_t frames);
    uint32_t (*sound_waiting)(void);
    int (*theirs)(void);      // each frame: whether the game is to draw the world itself, and that is what is shown
    void (*dev)(const char* what, float how); // a setting of the developer's panel (live.cpp), from a script
    void (*beside)(float ms); // each frame: how long the card worked for the game itself, in one a few frames ago
} NmsRender;

__attribute__((visibility("default"))) const NmsRender* nms_render(void);

#ifdef __cplusplus
}
#endif
