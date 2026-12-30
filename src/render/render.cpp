// Our renderer's side of what the game shows: our own picture of its frame (live.h), or where there is none, as in the menus, the game's, enlarged to 120%.

#include "render/device.h"
#include "render/live.h"
#include "render/gpu_context.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <mutex>

namespace nms {
namespace {

VkCommandPool pool;

#define VK(name) static const auto name = reinterpret_cast<PFN_##name>(device_function(#name))

// (Submitted anew each frame, and again before the last time is through.)
VkCommandBuffer hand_over(VkImage image, VkImageLayout from, VkImageLayout to) {
    VK(vkCreateCommandPool);
    VK(vkAllocateCommandBuffers);
    VK(vkBeginCommandBuffer);
    VK(vkCmdPipelineBarrier);
    VK(vkEndCommandBuffer);
    const VkCommandPoolCreateInfo p{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, 0, queue_family()};
    if (!pool && vkCreateCommandPool(device(), &p, nullptr, &pool)) return nullptr;
    const VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    VkCommandBuffer b{};
    if (vkAllocateCommandBuffers(device(), &a, &b)) return nullptr;
    const VkCommandBufferBeginInfo i{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT, nullptr};
    vkBeginCommandBuffer(b, &i);
    const VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, from, to,
                                 VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, image, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    const VkMemoryBarrier rest{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT}; // (what its compute jobs wrote, too)
    vkCmdPipelineBarrier(b, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &rest, 0, nullptr, 1, &m);
    return vkEndCommandBuffer(b) ? nullptr : b;
}

VkResult target(uint32_t width, uint32_t height, VkFormat format, VkImageUsageFlags usage, NmsTarget* made) {
    const SDL_GPUTextureFormat f = format == VK_FORMAT_R8G8B8A8_UNORM ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM : format == VK_FORMAT_B8G8R8A8_UNORM ? SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM
        : format == VK_FORMAT_R8G8B8A8_SRGB ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB : format == VK_FORMAT_B8G8R8A8_SRGB ? SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_INVALID;
    if (f == SDL_GPU_TEXTUREFORMAT_INVALID) return VK_ERROR_FORMAT_NOT_SUPPORTED;
    const SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D, f, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, width, height, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    *made = {};
    made->width = width, made->height = height;
    made->texture = make_texture(info, usage, &made->image, &made->memory);
    if (!made->texture || !made->image) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    // (SDL keeps a texture that can be sampled ready for that between its passes.)
    made->to_game = hand_over(made->image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    made->to_us = hand_over(made->image, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return made->to_game && made->to_us ? VK_SUCCESS : VK_ERROR_OUT_OF_HOST_MEMORY;
}

void drop(NmsTarget* t) {
    VK(vkFreeCommandBuffers);
    VK(vkFreeMemory);
    SDL_WaitForGPUIdle(gpu()->device());
    for (const VkCommandBuffer b : {t->to_game, t->to_us}) if (b) vkFreeCommandBuffers(device(), pool, 1, &b);
    if (t->texture) SDL_ReleaseGPUTexture(gpu()->device(), static_cast<SDL_GPUTexture*>(t->texture));
    if (t->memory) vkFreeMemory(device(), t->memory, nullptr);
    *t = {};
}

void write(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* from, Uint32 w, Uint32 h, const char* file) { // submits `cmd`; slow, and simple
    SDL_GPUDevice* const d = gpu()->device();
    const SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, w * h * 4, 0};
    SDL_GPUTransferBuffer* const b = SDL_CreateGPUTransferBuffer(d, &info);
    SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUTextureRegion region{from, 0, 0, 0, 0, 0, w, h, 1};
    const SDL_GPUTextureTransferInfo to{b, 0, w, h};
    SDL_DownloadFromGPUTexture(copy, &region, &to);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* const fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (fence && SDL_WaitForGPUFences(d, true, &fence, 1)) {
        const auto* const p = static_cast<const Uint8*>(SDL_MapGPUTransferBuffer(d, b, false));
        if (FILE* const f = p ? std::fopen(file, "wb") : nullptr) {
            std::fprintf(f, "P6 %u %u 255\n", w, h);
            for (Uint32 k = 0; k < w * h; k++) std::fwrite(p + k * 4, 1, 3, f);
            std::fclose(f);
            std::fprintf(stderr, "render: %s\n", file);
        }
        if (p) SDL_UnmapGPUTransferBuffer(d, b);
    }
    if (fence) SDL_ReleaseGPUFence(d, fence);
    SDL_ReleaseGPUTransferBuffer(d, b);
}

void shown(const NmsTarget* t, uint32_t, const char* file) {
    static SDL_GPUTexture* ours;
    static Uint32 w, h;
    SDL_GPUDevice* const d = gpu()->device();
    constexpr Uint32 kEyeW = 1680, kEyeH = 1760; // (as vr.c's made-up headset has them)
    if (const Uint32 nw = vr() ? kEyeW * 6 / 5 * 2 : t->width * 6 / 5, nh = vr() ? kEyeH * 6 / 5 : t->height * 6 / 5; !ours || nw != w || nh != h) {
        if (ours) SDL_ReleaseGPUTexture(d, ours);
        w = nw, h = nh;
        const SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, w, h, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
        if (!(ours = SDL_CreateGPUTexture(d, &info))) return;
    }
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(d);
    if (!cmd) return;
    if (vr() ? live().draw(cmd, ours, int(kEyeW), int(kEyeH), int(w / 2), int(h)) : live().draw(cmd, ours, int(t->width), int(t->height), int(w), int(h))) {
        if (file) write(cmd, ours, w, h, file);
        else live().finish(cmd);
        live().done();
        return;
    }
    SDL_GPUBlitInfo blit{};
    blit.source = {static_cast<SDL_GPUTexture*>(t->texture), 0, 0, 0, 0, t->width, t->height};
    blit.destination = {ours, 0, 0, 0, 0, w, h};
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE, blit.filter = SDL_GPU_FILTER_LINEAR;
    SDL_BlitGPUTexture(cmd, &blit);
    if (file) write(cmd, ours, w, h, file);
    else SDL_SubmitGPUCommandBuffer(cmd);
}

} // namespace
} // namespace nms

const NmsRender* nms_render(void) {
    static const NmsRender all{nms::make_instance, nms::make_device, nms::target, nms::drop,
        [](uint64_t h, const VkBufferCreateInfo* b, const VkImageCreateInfo* i) { nms::live().made(h, b, i); }, [](uint64_t h) { nms::live().gone(h); },
        [](int kind, const char* context) { return int(nms::live().wants(kind, context)); },
        [](int kind, const char* context, uint64_t call, const NmsEntry* e, uint32_t n) { nms::live().list(kind, context, call, {e, n}); }, [](const float* v) { nms::live().space(v); }, nms::shown, nullptr, nullptr};
    return &all;
}
