#include "render/galaxy.h"

#include "render/gpu_context.h"
#include "render/lenses.h"
#include "render/scene_renderer.h"
#include "render/shaders/compiled/clouds_vert.h"
#include "render/shaders/compiled/dark_frag.h"
#include "render/shaders/compiled/dark_vert_eyes.h"
#include "render/shaders/compiled/galaxy_frag_eyes.h"
#include "render/shaders/compiled/haze_frag.h"
#include "render/shaders/compiled/haze_soft_frag_eyes.h"
#include "render/shaders/compiled/haze_vert_eyes.h"
#include "render/shaders/compiled/path_frag.h"
#include "render/shaders/compiled/path_vert_eyes.h"
#include "render/shaders/compiled/shown_frag_eyes.h"
#include "render/shaders/compiled/sun_frag.h"
#include "render/shaders/compiled/sun_vert_eyes.h"
#include "render/temporal.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace nms {
namespace {
constexpr int kEyes = 2;
constexpr Uint32 kHaze = 256; // its side
constexpr SDL_GPUTextureFormat kLight = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, kPicture = SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM;
struct FrameBlock { gt3r::render::Mat4 view_proj[2]; float eyes[2][4], rights[2][4], tops[2][4], backs[2][4]; std::array<float, 4> fade, drift; };
struct GroundBlock { std::array<float, 4> ground, grade, edge; float size[4]; };
struct PathBlock { float from[4], to[4]; std::array<std::array<float, 4>, 2> colors; };
[[noreturn]] void fail() { throw std::runtime_error(std::string("the galaxy: ") + SDL_GetError()); }

// The game's number for a place in space, 0..1: noise between the corners of cells, the same again every 69.
float cell(std::array<float, 3> p) {
    float a[3], b[3], f[3];
    for (int k = 0; k < 3; k++) {
        const float whole = std::floor(p[std::size_t(k)]), t = p[std::size_t(k)] - whole;
        a[k] = whole - std::floor(whole / 69) * 69, b[k] = a[k] <= 67.5f ? a[k] + 1 : 0;
        f[k] = t * t * t * (t * (t * 6 - 15) + 10);
    }
    const auto at = [&](bool x, bool y, bool z) {
        const float u = (x ? b[0] : a[0]) + 50, v = (y ? b[1] : a[1]) + 161, n = u * u * v * v / (635.2987f + 48.500388f * (z ? b[2] : a[2]));
        return n - std::floor(n);
    };
    const auto mix = [](float x, float y, float t) { return x + (y - x) * t; };
    const auto level = [&](bool z) { return mix(mix(at(0, 0, z), at(1, 0, z), f[0]), mix(at(0, 1, z), at(1, 1, z), f[0]), f[1]); };
    return std::clamp(mix(level(0), level(1), f[2]), 0.f, 1.f);
}
}

GalaxyPicture::GalaxyPicture(gt3r::render::GpuContext& gpu, SDL_GPUTextureFormat format, bool srgb, int width, int height) : gpu_(gpu), device_(gpu.device()), srgb_(srgb), width_(width), height_(height) {
    std::vector<SDL_GPUShader*> all;
    const auto shader = [&]<std::size_t N>(const unsigned char (&code)[N], bool vertex, Uint32 samplers, Uint32 uniforms) {
        SDL_GPUShader* const s = gpu.create_shader({code, N, nullptr, nullptr, nullptr, nullptr}, vertex, samplers, uniforms, 0);
        if (!s) fail();
        all.push_back(s);
        return s;
    };
    SDL_GPUShader* const whole = shader(clouds_vert_spv, true, 0, 0);
    pipelines_[Haze] = make(shader(haze_vert_eyes_spv, true, 0, 1), shader(haze_frag_spv, false, 1, 0), kLight, true, SDL_GPU_BLENDOP_ADD, true);
    pipelines_[Soft] = make(whole, shader(haze_soft_frag_eyes_spv, false, 1, 0), kLight, false, SDL_GPU_BLENDOP_ADD, false);
    pipelines_[Ground] = make(whole, shader(galaxy_frag_eyes_spv, false, 1, 1), kPicture, false, SDL_GPU_BLENDOP_ADD, false);
    pipelines_[Dark] = make(shader(dark_vert_eyes_spv, true, 0, 1), shader(dark_frag_spv, false, 1, 0), kPicture, true, SDL_GPU_BLENDOP_REVERSE_SUBTRACT, true);
    pipelines_[Stars] = make(shader(sun_vert_eyes_spv, true, 0, 1), shader(sun_frag_spv, false, 4, 0), kPicture, true, SDL_GPU_BLENDOP_ADD, true);
    pipelines_[Lines] = make(shader(path_vert_eyes_spv, true, 0, 2), shader(path_frag_spv, false, 1, 0), kPicture, false, SDL_GPU_BLENDOP_ADD, true);
    pipelines_[Shown] = make(whole, shader(shown_frag_eyes_spv, false, 1, 1), format, false, SDL_GPU_BLENDOP_ADD, false);
    for (SDL_GPUShader* s : all) SDL_ReleaseGPUShader(device_, s);

    SDL_GPUTextureCreateInfo t{SDL_GPU_TEXTURETYPE_2D_ARRAY, kLight, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, kHaze, kHaze, kEyes, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    haze_ = SDL_CreateGPUTexture(device_, &t), soft_ = SDL_CreateGPUTexture(device_, &t);
    t.format = kPicture, t.width = Uint32(width), t.height = Uint32(height);
    picture_ = SDL_CreateGPUTexture(device_, &t);
    SDL_GPUSamplerCreateInfo s{};
    s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR, s.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR, s.max_lod = 16;
    wrapped_ = SDL_CreateGPUSampler(device_, &s);
    s.address_mode_u = s.address_mode_v = s.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    clamped_ = SDL_CreateGPUSampler(device_, &s);
    if (!haze_ || !soft_ || !picture_ || !wrapped_ || !clamped_) fail();
}

GalaxyPicture::~GalaxyPicture() {
    for (SDL_GPUGraphicsPipeline* p : pipelines_) if (p) SDL_ReleaseGPUGraphicsPipeline(device_, p);
    for (SDL_GPUTexture* t : {haze_, soft_, picture_}) if (t) SDL_ReleaseGPUTexture(device_, t);
    for (SDL_GPUSampler* s : {wrapped_, clamped_}) if (s) SDL_ReleaseGPUSampler(device_, s);
}

SDL_GPUGraphicsPipeline* GalaxyPicture::make(SDL_GPUShader* vertex, SDL_GPUShader* fragment, SDL_GPUTextureFormat to, bool points, SDL_GPUBlendOp op, bool blended) {
    const SDL_GPUVertexBufferDescription b{0, 48, SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0};
    const SDL_GPUVertexAttribute a[] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0}, {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 16}, {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 32}};
    SDL_GPUColorTargetDescription c{};
    c.format = to;
    if (blended) c.blend_state = {SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE, op, SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDOP_ADD, 0, true, false, 0, 0};
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex, info.fragment_shader = fragment;
    if (points) info.vertex_input_state = {&b, 1, a, 3};
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.enable_depth_clip = true;
    info.target_info.color_target_descriptions = &c, info.target_info.num_color_targets = 1;
    info.props = SDL_CreateProperties(), SDL_SetNumberProperty(info.props, SDL_PROP_GPU_GRAPHICSPIPELINE_CREATE_VIEW_COUNT_NUMBER, kEyes);
    SDL_GPUGraphicsPipeline* const p = SDL_CreateGPUGraphicsPipeline(device_, &info);
    SDL_DestroyProperties(info.props);
    if (!p) fail();
    return p;
}

bool GalaxyPicture::draw(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, const gt3r::render::EyeViews& views, SDL_GPUTexture* target) {
    const Galaxy& g = scene.galaxy;
    SDL_GPUBuffer *const stars = resources.buffer(g.stars.buffer), *const haze = resources.buffer(g.haze.buffer), *const dark = resources.buffer(g.dark.buffer);
    if (!stars) return false;
    FrameBlock f{};
    std::array<float, 3> ahead{};
    for (int k = 0; k < kEyes; k++) {
        f.view_proj[k] = views.view_proj[k];
        const auto& v = scene.eye(k).view;
        const auto& e = views.eye[k];
        f.eyes[k][0] = e.x, f.eyes[k][1] = e.y, f.eyes[k][2] = e.z;
        for (std::size_t a = 0; a < 3; a++) f.rights[k][a] = v[4 * a], f.tops[k][a] = v[4 * a + 1], f.backs[k][a] = v[4 * a + 2], ahead[a] -= v[4 * a + 2] / kEyes;
    }
    f.fade = {g.fade[0], g.fade[1], 0, 0}, f.drift = {g.drift[0], g.drift[1], g.drift[2], g.time};
    SDL_PushGPUVertexUniformData(cmd, 0, &f, sizeof f);
    const auto begin = [&](SDL_GPUTexture* to, SDL_GPULoadOp load) {
        SDL_GPUColorTargetInfo c{};
        c.texture = to, c.load_op = load, c.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* const pass = SDL_BeginGPURenderPassWithViews(cmd, &c, 1, nullptr, kEyes);
        if (!pass) fail();
        return pass;
    };
    const auto points = [&](SDL_GPURenderPass* pass, Kind kind, SDL_GPUBuffer* from, std::uint32_t count, std::initializer_list<std::uint64_t> pictures, SDL_GPUSampler* sampler) {
        SDL_GPUTextureSamplerBinding t[4]{};
        Uint32 n = 0;
        for (const std::uint64_t p : pictures) { t[n++] = {resources.texture(p).texture, sampler}; if (!t[n - 1].texture) return; }
        if (!from || !count) return;
        SDL_BindGPUGraphicsPipeline(pass, pipelines_[kind]);
        SDL_BindGPUFragmentSamplers(pass, 0, t, n);
        const SDL_GPUBufferBinding b{from, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &b, 1);
        SDL_DrawGPUPrimitives(pass, 6, count, 0, 0);
    };
    const auto whole = [&](SDL_GPURenderPass* pass, Kind kind, SDL_GPUTexture* from) {
        const SDL_GPUTextureSamplerBinding t{from, clamped_};
        SDL_BindGPUGraphicsPipeline(pass, pipelines_[kind]);
        SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    };
    SDL_GPURenderPass* pass = begin(haze_, SDL_GPU_LOADOP_CLEAR);
    points(pass, Haze, haze, g.haze.count, {g.spot}, clamped_);
    SDL_EndGPURenderPass(pass);
    whole(pass = begin(soft_, SDL_GPU_LOADOP_DONT_CARE), Soft, haze_);
    SDL_EndGPURenderPass(pass);

    GroundBlock b{{0, 0, 0, 0}, {1, 0, 1, 0}, {0, 1, 0, 0}, {1.f / float(width_), 1.f / float(height_), 0, 0}};
    if (g.graded) {
        // (The color goes by the middle of the view, as in the game.)
        const float to = std::sqrt(ahead[0] * ahead[0] + ahead[1] * ahead[1] + ahead[2] * ahead[2]);
        std::array<float, 3> at{};
        for (std::size_t k = 0; k < 3; k++) at[k] = (g.scale[k] * 100 + ahead[k] / std::max(to, 1e-3f)) * g.cells[3];
        const float n = cell(at) * 9, along = n - std::floor(n);
        const auto &one = g.palette[std::size_t(n)], &next = g.palette[std::min<std::size_t>(std::size_t(std::ceil(n)), 9)];
        for (std::size_t k = 0; k < 3; k++) b.ground[k] = std::clamp(0.5f + 1.3f * ((one[k] + (next[k] - one[k]) * along) * g.colors[0] * g.colors[3] - 0.5f), 0.f, 1.f);
        b.ground[3] = g.air[2], b.grade = g.grade, b.edge = g.edge;
    }
    SDL_PushGPUFragmentUniformData(cmd, 0, &b, sizeof b);
    whole(pass = begin(picture_, SDL_GPU_LOADOP_DONT_CARE), Ground, soft_);
    points(pass, Dark, dark, g.dark.count, {g.plasma}, wrapped_);
    points(pass, Stars, stars, g.stars.count, {g.wave, g.sparkle, g.flare, g.birth}, wrapped_);
    if (!scene.paths.empty()) SDL_BindGPUGraphicsPipeline(pass, pipelines_[Lines]);
    for (const Path& p : scene.paths) {
        const SDL_GPUTextureSamplerBinding t{resources.texture(p.picture).texture, clamped_};
        if (!t.texture) continue;
        SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
        for (std::size_t k = 0; k + 1 < p.points.size(); k++) {
            const auto &from = p.points[k], &next = p.points[k + 1];
            // (Its width is in the pixels of a game's eye, 1760 high at a headset's own size.)
            const PathBlock line{{from[0], from[1], from[2], p.width * 1.7778f / 1760}, {next[0], next[1], next[2], float(height_) / float(width_)}, {p.colors[k], p.colors[k + 1]}};
            SDL_PushGPUVertexUniformData(cmd, 1, &line, sizeof line);
            SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
        }
    }
    SDL_EndGPURenderPass(pass);
    const float how[4] = {srgb_ ? 1.f : 0.f};
    SDL_PushGPUFragmentUniformData(cmd, 0, how, sizeof how);
    whole(pass = begin(target, SDL_GPU_LOADOP_DONT_CARE), Shown, picture_);
    SDL_EndGPURenderPass(pass);
    return true;
}

} // namespace nms
