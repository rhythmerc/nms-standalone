// textures.c's side for vulkan.c
#pragma once
#include "../../../src/render/render.h"
Import* textures_import(const char* name);
void textures_start(VkDevice device, VkPhysicalDevice card, const NmsRender* render);
void textures_made(uint64_t image, const VkImageCreateInfo* info); // one the game made; `info` as it was made
int textures_small(uint64_t image, VkMemoryRequirements* need);     // one of ours: the game gets next to no memory for it
int textures_ours(uint64_t image);                                  // ... and its memory is not the game's
int textures_filled(uint64_t commands, uint64_t buffer, uint64_t image, uint32_t count, const VkBufferImageCopy* parts); // a copy into it: taken here instead
void textures_use(uint64_t image);                                  // from now on it is on the card
int textures_view(const VkImageViewCreateInfo* info, uint64_t* view);
void textures_gone(uint64_t handle);                                // an image (after it is destroyed), a buffer or a view
void textures_buffer(uint64_t buffer, const VkBufferCreateInfo* info);
void textures_begin(uint64_t commands);
void textures_submit(uint32_t count, const VkSubmitInfo* all); // before the game's
void textures_before(VkQueue queue);                           // before any, with the queue's lock held

void textures_kept(uint32_t frame);
int textures_copied(uint64_t commands, uint64_t from, uint64_t to, uint32_t count, const VkImageCopy* all);
