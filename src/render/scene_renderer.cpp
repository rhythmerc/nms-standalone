#include "render/scene_renderer.h"

#include "render/gpu_context.h"
#include "render/shaders/compiled/ground_frag.h"
#include "render/shaders/compiled/ground_vert.h"
#include "render/shaders/compiled/mesh_frag.h"
#include "render/shaders/compiled/mesh_vert.h"
#include "render/temporal.h"

#include <cstring>
#include <stdexcept>

namespace nms {
namespace {

using gt3r::render::EyeViews;
using gt3r::render::Mat4;
using gt3r::render::Vec3;
constexpr SDL_GPUTextureFormat kDepth = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;

struct FrameBlock { Mat4 view_proj; float eye[4]; };
struct LightBlock { float sun[4], sun_color[4], sky_color[4], bounce_color[4], up[4], eye[4], haze[4]; };
struct SurfaceBlock { float tint[4], has[4]; };
struct PlanetBlock { float planet[4], average[23][4], palette[23][4]; };

template <size_t N> SDL_GPUShader* shader(gt3r::render::GpuContext& gpu, const unsigned char (&spv)[N], bool vertex) {
    SDL_GPUShader* const s = gpu.create_shader({spv, N, nullptr, nullptr, nullptr, nullptr}, vertex, vertex ? 0 : 2, 2);
    if (!s) throw std::runtime_error(std::string("shader: ") + SDL_GetError());
    return s;
}

void set(float (&to)[4], const Vec3& v, float w) { to[0] = v.x, to[1] = v.y, to[2] = v.z, to[3] = w; }

} // namespace

SceneRenderer::SceneRenderer(gt3r::render::GpuContext& gpu, SDL_GPUTextureFormat color, int width, int height) : gpu_(gpu), device_(gpu.device()), format_(color) {
    mesh_vert_ = shader(gpu, mesh_vert_spv, true), mesh_frag_ = shader(gpu, mesh_frag_spv, false);
    ground_vert_ = shader(gpu, ground_vert_spv, true), ground_frag_ = shader(gpu, ground_frag_spv, false);
    const SDL_GPUVertexBufferDescription buffer{0, 24, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
    const SDL_GPUVertexAttribute attributes[] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 0}, {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 8}, {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 16}};
    ground_ = make(ground_vert_, ground_frag_, {&buffer, 1, attributes, 3});

    SDL_GPUTextureCreateInfo t{SDL_GPU_TEXTURETYPE_2D, kDepth, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, Uint32(width), Uint32(height), 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    depth_ = SDL_CreateGPUTexture(device_, &t);
    t = {SDL_GPU_TEXTURETYPE_2D_ARRAY, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1, 1, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    none_ = SDL_CreateGPUTexture(device_, &t);
    if (!depth_ || !none_) throw std::runtime_error(std::string("scene textures: ") + SDL_GetError());
}

SceneRenderer::~SceneRenderer() {
    for (const auto& [key, p] : meshes_) SDL_ReleaseGPUGraphicsPipeline(device_, p);
    SDL_ReleaseGPUGraphicsPipeline(device_, ground_);
    for (SDL_GPUShader* s : {mesh_vert_, mesh_frag_, ground_vert_, ground_frag_}) SDL_ReleaseGPUShader(device_, s);
    for (SDL_GPUTexture* t : {depth_, none_}) SDL_ReleaseGPUTexture(device_, t);
    if (sampler_) SDL_ReleaseGPUSampler(device_, sampler_);
}

SDL_GPUGraphicsPipeline* SceneRenderer::make(SDL_GPUShader* vertex, SDL_GPUShader* fragment, const SDL_GPUVertexInputState& input) {
    SDL_GPUColorTargetDescription color{};
    color.format = format_;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex, info.fragment_shader = fragment;
    info.vertex_input_state = input;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL, info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
    info.depth_stencil_state.enable_depth_test = info.depth_stencil_state.enable_depth_write = true;
    info.target_info.color_target_descriptions = &color, info.target_info.num_color_targets = 1;
    info.target_info.depth_stencil_format = kDepth, info.target_info.has_depth_stencil_target = true;
    SDL_GPUGraphicsPipeline* const p = SDL_CreateGPUGraphicsPipeline(device_, &info);
    if (!p) throw std::runtime_error(std::string("pipeline: ") + SDL_GetError());
    return p;
}

SDL_GPUGraphicsPipeline* SceneRenderer::mesh_pipeline(std::uint32_t stride, std::uint32_t frame_at) {
    SDL_GPUGraphicsPipeline*& p = meshes_[{stride, frame_at}];
    if (p) return p;
    const SDL_GPUVertexBufferDescription buffers[] = {{0, 16, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0}, {1, stride, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0}};
    const SDL_GPUVertexAttribute attributes[] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 0}, {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 8}, {2, 1, SDL_GPU_VERTEXELEMENTFORMAT_UINT, frame_at}};
    return p = make(mesh_vert_, mesh_frag_, {buffers, 2, attributes, 3});
}

EyeViews SceneRenderer::views(const Scene& scene) {
    const Mat4 view = Mat4::from(scene.view.view), projection = Mat4::from(scene.view.projection);
    EyeViews v;
    v.view_proj[0] = v.view_proj[1] = projection * view;
    const Vec3 t{view.at(0, 3), view.at(1, 3), view.at(2, 3)};
    const auto back = [&](int c) { return -(view.at(0, c) * t.x + view.at(1, c) * t.y + view.at(2, c) * t.z); };
    v.eye[0] = v.eye[1] = {back(0), back(1), back(2)};
    return v;
}

void SceneRenderer::draw(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, const EyeViews& views, SDL_GPUTexture* color, const SDL_Rect& part, float bias) {
    if (!sampler_ || bias != bias_) {
        if (sampler_) SDL_ReleaseGPUSampler(device_, sampler_);
        SDL_GPUSamplerCreateInfo s{};
        s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR, s.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
        s.mip_lod_bias = bias_ = bias, s.max_lod = 16, s.enable_anisotropy = gpu_.anisotropy_supported(), s.max_anisotropy = 4;
        sampler_ = SDL_CreateGPUSampler(device_, &s);
    }
    drawn = left_out = 0;
    const Vec3 eye = views.eye[0];
    const Vec3 up = scene.ground.known ? gt3r::render::normalize(eye - Vec3{scene.ground.planet[0], scene.ground.planet[1], scene.ground.planet[2]}) : Vec3{0, 1, 0};
    FrameBlock frame{views.view_proj[0], {}};
    set(frame.eye, eye, 1);
    // (The sky's and the sun's colors are ours for now.)
    LightBlock light{};
    set(light.sun, gt3r::render::normalize({scene.sun[0], scene.sun[1], scene.sun[2]}), 0);
    set(light.sun_color, {2.6f, 2.4f, 2.1f}, 0), set(light.sky_color, {0.55f, 0.68f, 0.85f}, 0), set(light.bounce_color, {0.30f, 0.27f, 0.22f}, 0);
    set(light.up, up, 0), set(light.eye, eye, 1), set(light.haze, {0.62f, 0.78f, 0.92f}, 0.0006f);

    SDL_GPUColorTargetInfo ct{};
    ct.texture = color, ct.load_op = SDL_GPU_LOADOP_CLEAR, ct.store_op = SDL_GPU_STOREOP_STORE, ct.clear_color = {0.55f, 0.72f, 0.88f, 0};
    SDL_GPUDepthStencilTargetInfo dt{};
    dt.texture = depth_, dt.clear_depth = 0, dt.load_op = SDL_GPU_LOADOP_CLEAR, dt.store_op = SDL_GPU_STOREOP_DONT_CARE;
    dt.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE, dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* const pass = SDL_BeginGPURenderPass(cmd, &ct, 1, &dt);
    if (!pass) throw std::runtime_error(std::string("scene pass: ") + SDL_GetError());
    const SDL_GPUViewport viewport{float(part.x), float(part.y), float(part.w), float(part.h), 0, 1};
    SDL_SetGPUViewport(pass, &viewport), SDL_SetGPUScissor(pass, &part);
    SDL_PushGPUVertexUniformData(cmd, 0, &frame, sizeof frame);
    SDL_PushGPUFragmentUniformData(cmd, 0, &light, sizeof light);

    const auto bind = [&](const Resources::Texture& a, const Resources::Texture& b) {
        const SDL_GPUTextureSamplerBinding t[] = {{a.texture ? a.texture : none_, sampler_}, {b.texture ? b.texture : none_, sampler_}};
        SDL_BindGPUFragmentSamplers(pass, 0, t, 2);
    };
    SDL_GPUGraphicsPipeline* bound = nullptr;
    for (const Item& i : scene.meshes) {
        SDL_GPUBuffer *const vertices = resources.buffer(i.mesh.vertices), *const places = resources.buffer(i.mesh.places), *const indices = resources.buffer(i.mesh.indices);
        if (!vertices || !places || !indices || !i.count) { left_out++; continue; }
        if (SDL_GPUGraphicsPipeline* const p = mesh_pipeline(i.mesh.stride, i.mesh.frame_at); p != bound) SDL_BindGPUGraphicsPipeline(pass, bound = p);
        const Material& m = scene.materials.at(i.material);
        const auto base = resources.texture(m.color), normal = resources.texture(m.normal);
        bind(base, normal);
        SurfaceBlock surface{};
        std::memcpy(surface.tint, m.tint.data(), sizeof surface.tint);
        surface.has[0] = base.texture ? base.linear ? 1.f : 2.f : 0.f, surface.has[1] = normal.texture ? 1.f : 0.f, surface.has[2] = 1;
        SDL_PushGPUFragmentUniformData(cmd, 1, &surface, sizeof surface);
        SDL_PushGPUVertexUniformData(cmd, 1, i.world.data(), sizeof i.world);
        const SDL_GPUBufferBinding v[] = {{places, 0}, {vertices, 0}}, x{indices, 0};
        SDL_BindGPUVertexBuffers(pass, 0, v, 2);
        SDL_BindGPUIndexBuffer(pass, &x, i.wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT);
        SDL_DrawGPUIndexedPrimitives(pass, i.count, 1, 0, 0, 0);
        drawn++;
    }
    if (scene.ground.known) {
        PlanetBlock planet{};
        std::memcpy(planet.planet, scene.ground.planet.data(), 12);
        std::memcpy(planet.average, scene.ground.average.data(), sizeof planet.average), std::memcpy(planet.palette, scene.ground.palette.data(), sizeof planet.palette);
        SDL_PushGPUFragmentUniformData(cmd, 1, &planet, sizeof planet);
        SDL_BindGPUGraphicsPipeline(pass, ground_);
        Address last = 0;
        for (const Item& i : scene.grounds) {
            SDL_GPUBuffer* const vertices = resources.buffer(i.mesh.vertices);
            if (!vertices || !i.count) { left_out++; continue; }
            if (i.material != last) {
                const Material& m = scene.materials.at(i.material);
                bind(resources.texture(m.color), resources.texture(m.substance)), last = i.material;
            }
            SDL_PushGPUVertexUniformData(cmd, 1, i.world.data(), sizeof i.world);
            const SDL_GPUBufferBinding v{vertices, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &v, 1);
            SDL_DrawGPUPrimitives(pass, i.count, 1, 0, 0);
            drawn++;
        }
    } else left_out += int(scene.grounds.size());
    SDL_EndGPURenderPass(pass);
}

} // namespace nms
