// scene.c's side for vulkan.c
#pragma once
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include "../../../src/render/render.h"
void scene_render(const NmsRender* r); // from here on the lists go to it, each frame
uint64_t image_bytes(uint64_t image); // (vulkan.c)
void textures_said(FILE* f);
void scene_textures(const CPU* c); // asks the game for the textures of what those lists held since; as a frame is shown
int scene_wanted(void);
void scene_buffer(VkBuffer b, const VkBufferCreateInfo* i);
void scene_image(VkImage m, const VkImageCreateInfo* i);
void scene_gone(uint64_t handle);
void scene_shown(uint32_t frame, VkDevice device, VkQueue queue, uint32_t kind, void* (*host)(const char*)); // kind: of memory, that the processor reads
