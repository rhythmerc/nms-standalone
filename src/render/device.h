#pragma once

#include "render/render.h"

#include <SDL3/SDL_gpu.h>

#include <memory>

namespace gt3r::render { class GpuContext; }

namespace nms {

VkResult make_instance(const VkInstanceCreateInfo* asked, pthread_mutex_t* queue, VkInstance* made);
VkResult make_device(VkPhysicalDevice card, const VkDeviceCreateInfo* asked, VkDevice* made);
gt3r::render::GpuContext* gpu(); // there once make_device() has succeeded

VkDevice device();
uint32_t queue_family();
PFN_vkVoidFunction device_function(const char* name); // the driver's own
// An SDL texture and the image it is, which may be used in the ways of `usage`, too.
SDL_GPUTexture* make_texture(const SDL_GPUTextureCreateInfo& info, VkImageUsageFlags usage, VkImage* image);

} // namespace nms
