#pragma once

// Draws what the engine found visible (scene/items.h) with our own shaders, into a color picture that render/temporal.h of the
// shared engine blends: linear color, the depth (reversed) in alpha.

#include "scene/items.h"

#include "render/math3d.h"

#include <SDL3/SDL_gpu.h>

#include <map>

namespace gt3r::render { class GpuContext; struct EyeViews; }

namespace nms {

// Where the game's buffers and pictures are, by its numbers for them. A picture is an array, of one layer or more.
class Resources {
public:
    struct Texture { SDL_GPUTexture* texture = nullptr; bool linear = false; }; // linear: its format decodes sRGB itself
    virtual ~Resources() = default;
    virtual SDL_GPUBuffer* buffer(std::uint64_t which) = 0;
    virtual Texture texture(std::uint64_t which) = 0;
};

class SceneRenderer {
public:
    SceneRenderer(gt3r::render::GpuContext& gpu, SDL_GPUTextureFormat color, int width, int height); // throws std::runtime_error
    ~SceneRenderer();
    SceneRenderer(const SceneRenderer&) = delete;
    SceneRenderer& operator=(const SceneRenderer&) = delete;

    static gt3r::render::EyeViews views(const Scene& scene); // without jitter
    // `part`: of `color`. `views`: what is drawn from, with jitter.
    void draw(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, const gt3r::render::EyeViews& views, SDL_GPUTexture* color, const SDL_Rect& part, float bias);
    int drawn = 0, left_out = 0; // of the last draw(): items; and those whose buffers were not there

private:
    SDL_GPUGraphicsPipeline* mesh_pipeline(std::uint32_t stride, std::uint32_t frame_at);
    SDL_GPUGraphicsPipeline* make(SDL_GPUShader* vertex, SDL_GPUShader* fragment, const SDL_GPUVertexInputState& input);

    gt3r::render::GpuContext& gpu_;
    SDL_GPUDevice* device_;
    SDL_GPUTextureFormat format_;
    SDL_GPUShader *mesh_vert_ = nullptr, *mesh_frag_ = nullptr, *ground_vert_ = nullptr, *ground_frag_ = nullptr;
    std::map<std::pair<std::uint32_t, std::uint32_t>, SDL_GPUGraphicsPipeline*> meshes_;
    SDL_GPUGraphicsPipeline* ground_ = nullptr;
    SDL_GPUTexture *depth_ = nullptr, *none_ = nullptr;
    SDL_GPUSampler* sampler_ = nullptr;
    float bias_ = 0;
};

} // namespace nms
