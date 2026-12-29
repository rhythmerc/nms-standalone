#pragma once

// What the runtime (tools/recomp/runtime/vulkan.c) asks of our renderer. The game and the renderer use one Vulkan device: SDL_GPU
// makes it (on a headset through OpenXR), and what the game asked for is put into that. docs/PLAN.md, "One device".

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>

#include <pthread.h>

#ifdef __cplusplus
extern "C" {
#endif

// A picture the game draws into and the renderer reads: an SDL texture of ours. Between frames it is SDL's; `to_game` hands it over,
// from then on it is in VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, and `to_us` takes it back from there. Both are to be submitted to the shared queue.
typedef struct NmsTarget {
    VkImage image;
    VkCommandBuffer to_game, to_us;
    void* texture;
    uint32_t width, height;
} NmsTarget;

typedef struct NmsRender {
    // The game's own calls of these names. `queue`: held for whatever is done with the shared queue, by both sides.
    VkResult (*instance)(const VkInstanceCreateInfo* asked, pthread_mutex_t* queue, VkInstance* made);
    VkResult (*device)(VkPhysicalDevice card, const VkDeviceCreateInfo* asked, VkDevice* made);
    VkResult (*target)(uint32_t width, uint32_t height, VkFormat format, VkImageUsageFlags usage, NmsTarget* made);
    void (*drop)(NmsTarget* target);
    // The game has shown `target` and `to_us` is submitted. `file`: also write what we make of it there (.ppm), or null.
    void (*shown)(const NmsTarget* target, uint32_t frame, const char* file);
} NmsRender;

__attribute__((visibility("default"))) const NmsRender* nms_render(void);

#ifdef __cplusplus
}
#endif
