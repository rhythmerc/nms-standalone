#pragma once

// Draws what the engine found visible (scene/items.h) with our own shaders, into a color picture that render/temporal.h of the
// shared engine blends: linear color, the depth (reversed) in alpha.

#include "scene/sky.h"

#include "render/math3d.h"

#include <SDL3/SDL_gpu.h>

#include <map>

namespace gt3r::render { class GpuContext; struct EyeViews; }

namespace nms {

// Where the game's buffers and pictures are, by its numbers for them. A picture is an array, of one layer or more.
class Resources {
public:
    struct Texture { SDL_GPUTexture* texture = nullptr; };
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
    void light(const Sky& sky, const Sunlight& sun, const Scene& scene); // for the draws from now on; again when they have changed
    // `part`: of `color`. `views`: what is drawn from, with jitter.
    void draw(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, const gt3r::render::EyeViews& views, SDL_GPUTexture* color, const SDL_Rect& part, float bias);
    int drawn = 0, left_out = 0; // of the last draw(): items; and those whose buffers were not there

private:
    enum class Kind : std::uint32_t { One, Many, Skinned };
    void upload_bones(SDL_GPUCommandBuffer* cmd, const Scene& scene);
    SDL_GPUGraphicsPipeline* mesh_pipeline(const Mesh& mesh, Kind kind);
    SDL_GPUGraphicsPipeline* make(SDL_GPUShader* vertex, SDL_GPUShader* fragment, const SDL_GPUVertexInputState& input);

    gt3r::render::GpuContext& gpu_;
    SDL_GPUDevice* device_;
    SDL_GPUTextureFormat format_;
    SDL_GPUShader *mesh_vert_ = nullptr, *many_vert_ = nullptr, *skinned_vert_ = nullptr, *mesh_frag_ = nullptr, *ground_vert_ = nullptr, *ground_frag_ = nullptr;
    std::map<std::array<std::uint32_t, 5>, SDL_GPUGraphicsPipeline*> meshes_;
    SDL_GPUGraphicsPipeline *ground_ = nullptr, *sky_ = nullptr;
    SDL_GPUShader *sky_vert_ = nullptr, *sky_frag_ = nullptr;
    Sky sky_is_;
    Sunlight sun_is_;
    SkyPicture picture_;
    bool sky_new_ = false;
    SDL_GPUTexture *sky_map_ = nullptr, *no_table_ = nullptr;
    SDL_GPUTransferBuffer* sky_up_ = nullptr;
    SDL_GPUSampler* clamped_ = nullptr;
    SDL_GPUTexture *depth_ = nullptr, *none_ = nullptr;
    SDL_GPUBuffer* bones_ = nullptr;
    SDL_GPUTransferBuffer* bones_up_ = nullptr;
    std::uint32_t bones_room_ = 0; // bytes
    SDL_GPUSampler* sampler_ = nullptr;
    float bias_ = 0;
};

} // namespace nms
