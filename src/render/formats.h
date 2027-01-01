#pragma once

// The formats of the game's pictures, by Vulkan's numbers.

#include <SDL3/SDL_gpu.h>

#include <cstdint>

namespace nms {

struct Format { SDL_GPUTextureFormat format; std::uint32_t block, bytes; }; // bytes 0: none that we use
inline Format format_of(std::uint32_t vk) {
    switch (vk) {
    case 9: return {SDL_GPU_TEXTUREFORMAT_R8_UNORM, 1, 1};
    case 37: return {SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, 1, 4};
    case 44: return {SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, 1, 4};
    case 43: return {SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB, 1, 4};
    case 64: return {SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM, 1, 4};
    case 91: return {SDL_GPU_TEXTUREFORMAT_R16G16B16A16_UNORM, 1, 8};
    case 97: return {SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, 1, 8};
    case 122: return {SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT, 1, 4};
    case 131: case 133: return {SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM, 4, 8};
    case 132: case 134: return {SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM_SRGB, 4, 8};
    case 137: return {SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM, 4, 16};
    case 138: return {SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM_SRGB, 4, 16};
    case 139: return {SDL_GPU_TEXTUREFORMAT_BC4_R_UNORM, 4, 8};
    case 141: return {SDL_GPU_TEXTUREFORMAT_BC5_RG_UNORM, 4, 16};
    case 145: return {SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM, 4, 16};
    case 146: return {SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB, 4, 16};
    default: return {SDL_GPU_TEXTUREFORMAT_INVALID, 1, 0};
    }
}

} // namespace nms
