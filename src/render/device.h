#pragma once

#include "render/render.h"

#include <SDL3/SDL_gpu.h>

#include <functional>
#include <memory>

namespace gt3r::render { class GpuContext; }

namespace nms {

VkResult make_instance(const VkInstanceCreateInfo* asked, pthread_mutex_t* queue, VkInstance* made);
VkResult make_device(VkPhysicalDevice card, const VkDeviceCreateInfo* asked, VkDevice* made);
gt3r::render::GpuContext* gpu(); // there once make_device() has succeeded

VkDevice device();
uint32_t queue_family();
void with_queue(const std::function<void()>& what); // nobody else uses it meanwhile
PFN_vkVoidFunction device_function(const char* name); // the driver's own
// An SDL texture and the image it is, which may be used in the ways of `usage`, too.
SDL_GPUTexture* make_texture(const SDL_GPUTextureCreateInfo& info, VkImageUsageFlags usage, VkImage* image, VkDeviceMemory* memory); // `memory`: its own, to be freed after it

// The game's own buffer or image as one of SDL's, for drawing with. Never to be released: SDL would fill the gap by moving others.
// An image is to be in VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL whenever it is used.
extern const NmsGame* the_game; // null: all of its images are as it made them
SDL_GPUBuffer* borrow(VkBuffer buffer, Uint32 size);
SDL_GPUTexture* borrow(VkImage image, const SDL_GPUTextureCreateInfo& info, Uint32 from = 0); // `from`: its levels from there on, as if there were no larger ones

} // namespace nms
