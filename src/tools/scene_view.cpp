// Draws a frame the runtime wrote down (NMS_SCENE) with our renderer, without the game:
//   scene_view <scene.bin> <picture.ppm> [width height] [frames]

#include "render/formats.h"
#include "render/gpu_context.h"
#include "render/scene_renderer.h"
#include "render/temporal.h"
#include "scene/capture.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>

using namespace nms;
using namespace gt3r::render;

namespace {

class Loaded : public Resources {
public:
    Loaded(SDL_GPUDevice* device, const Capture& capture) : device_(device), capture_(capture) {}
    ~Loaded() override {
        for (const auto& [w, b] : buffers_) if (b) SDL_ReleaseGPUBuffer(device_, b);
        for (const auto& [w, t] : textures_) if (t.texture) SDL_ReleaseGPUTexture(device_, t.texture);
    }
    SDL_GPUBuffer* buffer(std::uint64_t which) override {
        const auto [i, is_new] = buffers_.try_emplace(which);
        const auto bytes = capture_.buffer(which);
        if (!is_new || bytes.empty()) return i->second;
        const SDL_GPUBufferCreateInfo info{SDL_GPU_BUFFERUSAGE_VERTEX | SDL_GPU_BUFFERUSAGE_INDEX | SDL_GPU_BUFFERUSAGE_INDIRECT | SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, Uint32(bytes.size()), 0};
        i->second = SDL_CreateGPUBuffer(device_, &info);
        upload(bytes, [&](SDL_GPUCopyPass* copy, SDL_GPUTransferBuffer* up) {
            const SDL_GPUTransferBufferLocation from{up, 0};
            const SDL_GPUBufferRegion to{i->second, 0, Uint32(bytes.size())};
            SDL_UploadToGPUBuffer(copy, &from, &to, false);
        });
        return i->second;
    }
    Texture texture(std::uint64_t which) override {
        const auto [i, is_new] = textures_.try_emplace(which);
        if (!is_new || !which) return i->second;
        const Picture p = capture_.picture(which);
        const Format f = format_of(p.format);
        if (p.bytes.empty() || !f.bytes) {
            std::printf("  picture %llx is missing (format %u, %ux%u, %u layers)\n", static_cast<unsigned long long>(which), p.format, p.width, p.height, p.layers);
            return i->second;
        }
        const SDL_GPUTextureCreateInfo info{p.depth > 1 ? SDL_GPU_TEXTURETYPE_3D : SDL_GPU_TEXTURETYPE_2D_ARRAY, f.format, SDL_GPU_TEXTUREUSAGE_SAMPLER, p.width, p.height, p.depth > 1 ? p.depth : p.layers, p.levels, SDL_GPU_SAMPLECOUNT_1, 0};
        i->second = {SDL_CreateGPUTexture(device_, &info)};
        upload(p.bytes, [&](SDL_GPUCopyPass* copy, SDL_GPUTransferBuffer* up) {
            std::size_t at = 0;
            for (Uint32 level = 0; level < p.levels; level++) {
                const Uint32 w = std::max(p.width >> level, 1u), h = std::max(p.height >> level, 1u), deep = std::max(p.depth >> level, 1u);
                const std::size_t size = std::size_t((w + f.block - 1) / f.block) * ((h + f.block - 1) / f.block) * f.bytes * deep;
                at = (at + 15) & ~std::size_t(15);
                for (Uint32 layer = 0; layer < p.layers; layer++, at += size) {
                    if (at + size > p.bytes.size()) return;
                    const SDL_GPUTextureTransferInfo from{up, Uint32(at), 0, 0};
                    const SDL_GPUTextureRegion to{i->second.texture, level, layer, 0, 0, 0, w, h, deep};
                    SDL_UploadToGPUTexture(copy, &from, &to, false);
                }
            }
        });
        return i->second;
    }

private:
    template <class F> void upload(std::span<const std::byte> bytes, const F& work) {
        const SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, Uint32(bytes.size()), 0};
        SDL_GPUTransferBuffer* const up = SDL_CreateGPUTransferBuffer(device_, &info);
        std::memcpy(SDL_MapGPUTransferBuffer(device_, up, false), bytes.data(), bytes.size());
        SDL_UnmapGPUTransferBuffer(device_, up);
        SDL_GPUCommandBuffer* const cmd = SDL_AcquireGPUCommandBuffer(device_);
        SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
        work(copy, up);
        SDL_EndGPUCopyPass(copy);
        SDL_SubmitGPUCommandBuffer(cmd);
        SDL_ReleaseGPUTransferBuffer(device_, up);
    }
    SDL_GPUDevice* device_;
    const Capture& capture_;
    std::unordered_map<std::uint64_t, SDL_GPUBuffer*> buffers_;
    std::unordered_map<std::uint64_t, Texture> textures_;
};

int run(int argc, char** argv) {
    const Capture capture(argv[1]);
    const Scene scene = capture.scene();
    const Vec3 eye = SceneRenderer::views(scene).eye[0];
    const Sky sky = capture.sky({eye.x, eye.y, eye.z});
    const Sunlight& sun = capture.sunlight();
    const int width = argc > 4 ? std::atoi(argv[3]) : 1280, height = argc > 4 ? std::atoi(argv[4]) : 720, frames = argc > 5 ? std::atoi(argv[5]) : 32;
    std::printf("%zu meshes, %zu pieces of ground, %zu kinds of plants, %zu materials; ground colors %s; planet %.0f %.0f %.0f; sun %.2f %.2f %.2f, %.2f %.2f %.2f x%.1f; sky %s\n", scene.meshes.size(), scene.grounds.size(), scene.many.size(), scene.materials.size(),
                sky.ground.known ? "found" : "not found", double(sky.ground.planet[0]), double(sky.ground.planet[1]), double(sky.ground.planet[2]), double(sun.towards[0]), double(sun.towards[1]), double(sun.towards[2]), double(sun.color[0]), double(sun.color[1]), double(sun.color[2]), double(sun.strength), sky.known ? "found" : "not found");

    for (const Cascade& c : scene.cascades) std::printf("shadows of %.0f m: %zu meshes, %zu kinds of plants, %zu pieces of ground\n", double(1 / c.view.projection[0]), c.meshes.size(), c.many.size(), c.grounds.size());
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(SDL_GetError());
    GpuOptions options;
    options.msaa = 1, options.vsync = false, options.multiview = true, // (so Vulkan 1.1, as the shaders are built for)
    options.debug = std::getenv("NMS_VALIDATE") != nullptr;
    const auto gpu = GpuContext::create(nullptr, options);
    if (!gpu) throw std::runtime_error("no GPU");
    SDL_GPUDevice* const device = gpu->device();
    // (120% a side, made from frames of 100%.)
    const int shown_w = width * 6 / 5, shown_h = height * 6 / 5;
    Temporal temporal(*gpu, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, false, 1, shown_w, shown_h);
    temporal.set_part(width, height, shown_w, shown_h);
    SceneRenderer renderer(*gpu, Temporal::kColor, shown_w, shown_h);
    Loaded resources(device, capture);
    const Uint64 before = SDL_GetTicksNS();
    renderer.light(sky, sun, scene);
    std::printf("the sky's picture: %.2f ms\n", double(SDL_GetTicksNS() - before) / 1e6);
    const SDL_GPUTextureCreateInfo ti{SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, Uint32(shown_w), Uint32(shown_h), 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    SDL_GPUTexture* const target = SDL_CreateGPUTexture(device, &ti);
    const SDL_GPUTransferBufferCreateInfo bi{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, Uint32(shown_w * shown_h * 4), 0};
    SDL_GPUTransferBuffer* const back = SDL_CreateGPUTransferBuffer(device, &bi);
    const TemporalOptions how;
    const EyeViews views = SceneRenderer::views(scene);
    Uint64 start = 0;
    for (int f = 0; f < frames; f++) {
        if (f == 1) SDL_WaitForGPUIdle(device), start = SDL_GetTicksNS(); // (the first has the uploads)
        SDL_GPUCommandBuffer* const cmd = SDL_AcquireGPUCommandBuffer(device);
        renderer.draw(cmd, scene, resources, temporal.jittered(views, how), temporal.color(), temporal.part(), temporal.bias(how));
        temporal.resolve(cmd, views, target, how);
        if (f + 1 == frames) {
            SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
            const SDL_GPUTextureRegion from{target, 0, 0, 0, 0, 0, Uint32(shown_w), Uint32(shown_h), 1};
            const SDL_GPUTextureTransferInfo to{back, 0, 0, 0};
            SDL_DownloadFromGPUTexture(copy, &from, &to);
            SDL_EndGPUCopyPass(copy);
        }
        SDL_SubmitGPUCommandBuffer(cmd);
    }
    SDL_WaitForGPUIdle(device);
    std::printf("%d drawn, %d left out, %d particles; %.2f ms a frame (%dx%d shown as %dx%d)\n", renderer.drawn, renderer.left_out, renderer.work.particles, frames > 1 ? double(SDL_GetTicksNS() - start) / 1e6 / (frames - 1) : 0, width, height, shown_w, shown_h);
    const auto* const px = static_cast<const Uint8*>(SDL_MapGPUTransferBuffer(device, back, false));
    std::FILE* const out = std::fopen(argv[2], "wb");
    if (!out) throw std::runtime_error("cannot write the picture");
    std::fprintf(out, "P6\n%d %d\n255\n", shown_w, shown_h);
    for (int i = 0; i < shown_w * shown_h; i++) std::fwrite(px + i * 4, 1, 3, out);
    std::fclose(out);
    SDL_UnmapGPUTransferBuffer(device, back);
    SDL_ReleaseGPUTransferBuffer(device, back), SDL_ReleaseGPUTexture(device, target);
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) return std::fputs("scene_view <scene.bin> <picture.ppm> [width height] [frames]\n", stderr), 2;
    try { return run(argc, argv); } catch (const std::exception& e) { return std::fprintf(stderr, "scene_view: %s\n", e.what()), 1; }
}
