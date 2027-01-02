#include "render/panels.h"

#include "render/gpu_context.h"
#include "render/lenses.h"
#include "render/scene_renderer.h"
#include "render/swapped.h"
#include "render/shaders/compiled/clouds_vert.h"
#include "render/shaders/compiled/effects_frag_eyes.h"
#include "render/shaders/compiled/effects_vert_eyes.h"
#include "render/shaders/compiled/effects_frag_reads_eyes.h"
#include "render/shaders/compiled/panel_frag.h"
#include "render/shaders/compiled/panel_vert.h"
#include "render/shaders/compiled/panel_vert_eyes.h"
#include "render/shaders/compiled/panel_vert_skinned.h"
#include "render/shaders/compiled/panel_vert_skinned_eyes.h"
#include "render/shaders/compiled/shadow_solid_frag.h"
#include "render/temporal.h"

#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace nms {
namespace {
struct ObjectBlock { std::array<float, 16> world; std::uint32_t first[4]; };
constexpr SDL_GPUTextureFormat kDepth = SDL_GPU_TEXTUREFORMAT_D16_UNORM; // (what it tells apart is an arm's length away)
[[noreturn]] void fail() { throw std::runtime_error(std::string("panels: ") + SDL_GetError()); }
}

Panels::Panels(gt3r::render::GpuContext& gpu, SDL_GPUTextureFormat format, bool srgb, int width, int height, int eyes)
    : gpu_(gpu), device_(gpu.device()), format_(format), srgb_(srgb), width_(width), height_(height), eyes_(eyes) {
    const auto shader = [&](const unsigned char* code, std::size_t size, bool vertex, Uint32 samplers, Uint32 uniforms, Uint32 buffers) { return gpu.create_shader(swapped(code, size), vertex, samplers, uniforms, buffers); };
    const bool two = eyes > 1;
    vertex_ = shader(two ? panel_vert_eyes_spv : panel_vert_spv, two ? sizeof panel_vert_eyes_spv : sizeof panel_vert_spv, true, 0, 2, 0);
    skinned_ = shader(two ? panel_vert_skinned_eyes_spv : panel_vert_skinned_spv, two ? sizeof panel_vert_skinned_eyes_spv : sizeof panel_vert_skinned_spv, true, 0, 2, 1);
    fragment_ = shader(panel_frag_spv, sizeof panel_frag_spv, false, 1, 1, 0);
    none_ = shader(shadow_solid_frag_spv, sizeof shadow_solid_frag_spv, false, 0, 0, 0);
    SDL_GPUSamplerCreateInfo s{};
    s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR;
    s.address_mode_u = s.address_mode_v = s.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_ = SDL_CreateGPUSampler(device_, &s);
    if (!vertex_ || !skinned_ || !fragment_ || !none_ || !sampler_) fail();
}

Panels::~Panels() {
    for (SDL_GPUGraphicsPipeline* p : effects_) if (p) SDL_ReleaseGPUGraphicsPipeline(device_, p);
    for (const auto& [k, p] : pipelines_) SDL_ReleaseGPUGraphicsPipeline(device_, p);
    for (SDL_GPUShader* s : {vertex_, skinned_, fragment_, none_}) SDL_ReleaseGPUShader(device_, s);
    SDL_ReleaseGPUSampler(device_, sampler_);
    if (depth_) SDL_ReleaseGPUTexture(device_, depth_);
    if (nothing_) SDL_ReleaseGPUBuffer(device_, nothing_);
    if (rows_) SDL_ReleaseGPUBuffer(device_, rows_), SDL_ReleaseGPUTransferBuffer(device_, rows_up_);
}

SDL_GPUGraphicsPipeline* Panels::pipeline(bool picture, const Mesh* skinned) {
    SDL_GPUGraphicsPipeline*& p = pipelines_[{picture, skinned ? skinned->stride : 0, skinned ? skinned->joints_at : 0, skinned ? skinned->weights_at : 0}];
    if (p) return p;
    const SDL_GPUVertexBufferDescription buffers[] = {{0, 16, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0}, {1, skinned ? skinned->stride : 0, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0}};
    const SDL_GPUVertexAttribute a[] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 0}, {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 8},
        {4, 1, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4, skinned ? skinned->joints_at : 0}, {5, 1, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, skinned ? skinned->weights_at : 0}};
    SDL_GPUColorTargetDescription c{};
    c.format = format_;
    if (picture) c.blend_state = {SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_GPU_BLENDOP_ADD, SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDOP_ADD, 0, true, false, 0, 0};
    else c.blend_state.enable_color_write_mask = true; // (nothing)
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = skinned ? skinned_ : vertex_, info.fragment_shader = picture ? fragment_ : none_;
    info.vertex_input_state = {buffers, skinned ? 2u : 1u, a, skinned ? 4u : 2u};
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.enable_depth_clip = true;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER_OR_EQUAL; // (reversed)
    info.depth_stencil_state.enable_depth_test = true, info.depth_stencil_state.enable_depth_write = !picture;
    info.target_info.color_target_descriptions = &c, info.target_info.num_color_targets = 1;
    info.target_info.depth_stencil_format = kDepth, info.target_info.has_depth_stencil_target = true;
    if (eyes_ > 1) info.props = SDL_CreateProperties(), SDL_SetNumberProperty(info.props, SDL_PROP_GPU_GRAPHICSPIPELINE_CREATE_VIEW_COUNT_NUMBER, eyes_);
    p = SDL_CreateGPUGraphicsPipeline(device_, &info);
    if (info.props) SDL_DestroyProperties(info.props);
    if (!p) fail();
    return p;
}

// Which tiles of each eye's view effects.frag (the one that does not read) changes, where the lens shows it: its weights, which grow outwards, at the tiles' corners.
static std::array<std::uint32_t, 16> shown_tiles(const std::array<float, 4>& edges, float faded, const gt3r::render::Lenses::Numbers& lenses) {
    constexpr int n = int(Panels::kTiles);
    std::array<std::uint32_t, 16> bits{};
    const float over = std::clamp(edges[2] - 1, 0.f, 1.f), least = over > 0 ? 0.f : std::clamp(1 - edges[2], 0.f, 1.f);
    using Lenses = gt3r::render::Lenses;
    // The outline's sides that all of it is behind: one between two corners that are nearly the same leads anywhere, and would hide what is seen.
    bool divides[2][Lenses::kSides]{};
    if (lenses.how[0] > 0) for (int eye = 0; eye < 2; eye++) for (int k = 0; k < Lenses::kSides; k++) {
        const float *a = &lenses.at[k][eye * 2], *b = &lenses.at[(k + 1) % Lenses::kSides][eye * 2], *in = &lenses.at[Lenses::kSides][eye * 2];
        const auto side = [&](const float* p) { return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0]); };
        const float inside = side(in), slack = 1e-3f * std::hypot(b[0] - a[0], b[1] - a[1]);
        divides[eye][k] = std::abs(inside) > slack && std::hypot(b[0] - a[0], b[1] - a[1]) > 1e-3f;
        for (int j = 0; j < Lenses::kSides && divides[eye][k]; j++) divides[eye][k] = side(&lenses.at[j][eye * 2]) * (inside > 0 ? 1.f : -1.f) > -slack;
    }
    for (int eye = 0; eye < 2; eye++) for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        const auto changes = [&](float u, float v) {
            const float across = eye ? std::clamp(u + 0.1f, 0.5f, 1.f) : std::clamp(u - 0.1f, 0.f, 0.5f), down = 1.1f - v, away = std::hypot(across - 0.5f, down - 0.5f);
            return faded > 0 || (least < 1 && away > 0.25f) || away > edges[0]; // (dark: by `away`, or by its part across, which is less)
        };
        bool any = false;
        float at[4][2];
        for (int c = 0; c < 4; c++) {
            const float u = float(x + c % 2) / float(n), v = float(y + c / 2) / float(n);
            any = any || changes(u, v), at[c][0] = u * 2 - 1, at[c][1] = 1 - v * 2;
        }
        if (any && lenses.how[0] > 0) for (int k = 0; any && k < Lenses::kSides; k++) if (divides[eye][k]) { // (all on the far side of one of its sides: outside)
            const float *a = &lenses.at[k][eye * 2], *b = &lenses.at[(k + 1) % Lenses::kSides][eye * 2], *in = &lenses.at[Lenses::kSides][eye * 2];
            const auto side = [&](const float* p) { return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0]); };
            const float inside = side(in);
            any = std::any_of(at, at + 4, [&](const auto& p) { return side(p) * inside > 0; });
        }
        const int bit = (eye * n + y) * n + x;
        if (any) bits[std::size_t(bit / 32)] |= 1u << bit % 32;
    }
    return bits;
}

void Panels::lay(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, const Effects& e, Resources& resources, SDL_GPUTexture* before) { // (for two eyes: the game's flat ones are others)
    SDL_GPUGraphicsPipeline*& p = effects_[before ? 1 : 0];
    if (!p) {
        SDL_GPUShader* const v = gpu_.create_shader(before ? gt3r::render::ShaderCode{clouds_vert_spv, sizeof clouds_vert_spv, nullptr, nullptr, nullptr, nullptr} : gt3r::render::ShaderCode{effects_vert_eyes_spv, sizeof effects_vert_eyes_spv, nullptr, nullptr, nullptr, nullptr}, true, 0, before ? 0 : 1, 0);
        SDL_GPUShader* const f = gpu_.create_shader({before ? effects_frag_reads_eyes_spv : effects_frag_eyes_spv, before ? sizeof effects_frag_reads_eyes_spv : sizeof effects_frag_eyes_spv, nullptr, nullptr, nullptr, nullptr}, false, before ? 6 : 3, 1, 0);
        if (!v || !f) fail();
        SDL_GPUColorTargetDescription c{};
        c.format = format_;
        if (!before) c.blend_state = {SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_GPU_BLENDOP_ADD, SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDOP_ADD, 0, true, false, 0, 0};
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = v, info.fragment_shader = f, info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.target_info.color_target_descriptions = &c, info.target_info.num_color_targets = 1;
        info.target_info.depth_stencil_format = kDepth, info.target_info.has_depth_stencil_target = true;
        info.props = SDL_CreateProperties(), SDL_SetNumberProperty(info.props, SDL_PROP_GPU_GRAPHICSPIPELINE_CREATE_VIEW_COUNT_NUMBER, eyes_);
        p = SDL_CreateGPUGraphicsPipeline(device_, &info);
        SDL_DestroyProperties(info.props), SDL_ReleaseGPUShader(device_, v), SDL_ReleaseGPUShader(device_, f);
        if (!p) fail();
    }
    // One that is not there yet: another in its place, and nothing of the effect.
    SDL_GPUTextureSamplerBinding t[6]{};
    bool all = true, hides = true;
    const std::uint64_t pictures[] = {e.effect, e.bumps, e.clear, e.camouflage, e.camouflage_bumps};
    for (int k = 0; k < 5; k++) if (t[k] = {pictures[k] ? resources.texture(pictures[k]).texture : nullptr, sampler_}; !t[k].texture) (k < 3 ? all : hides) = false;
    SDL_GPUTexture* any = before;
    for (const auto& b : t) if (b.texture) any = b.texture;
    if (!any) return;
    for (auto& b : t) if (!b.texture) b = {any, sampler_};
    t[5] = {before, sampler_};
    struct { std::array<float, 4> edges, low, hit, fade, light; float how[4]; } block{e.edges, e.low, e.hit, e.fade, e.light, {srgb_ ? 1.f : 0.f, shown_w_ ? float(shown_w_) / float(width_) : 1, shown_h_ ? float(shown_h_) / float(height_) : 1, 0}};
    if (!all) block.edges[2] = 0;
    if (!hides) block.hit[3] = 0;
    SDL_BindGPUGraphicsPipeline(pass, p);
    SDL_BindGPUFragmentSamplers(pass, 0, t, before ? 6 : 3);
    SDL_PushGPUFragmentUniformData(cmd, 0, &block, sizeof block);
    if (!before) {
        const auto tiles = shown_tiles(block.edges, block.fade[3], lenses);
        SDL_PushGPUVertexUniformData(cmd, 0, &tiles, sizeof tiles);
    }
    SDL_DrawGPUPrimitives(pass, before ? 3 : kTiles * kTiles * 6, 1, 0, 0);
}

SDL_GPUBuffer* Panels::rows(SDL_GPUCommandBuffer* cmd, std::span<const std::array<float, 4>> bones) {
    const auto size = std::uint32_t(bones.size_bytes());
    if (size > rows_room_) {
        if (rows_) SDL_ReleaseGPUBuffer(device_, rows_), SDL_ReleaseGPUTransferBuffer(device_, rows_up_);
        rows_room_ = size + size / 2;
        const SDL_GPUBufferCreateInfo b{SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, rows_room_, 0};
        const SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, rows_room_, 0};
        rows_ = SDL_CreateGPUBuffer(device_, &b), rows_up_ = SDL_CreateGPUTransferBuffer(device_, &t);
        if (!rows_ || !rows_up_) fail();
    }
    void* const at = SDL_MapGPUTransferBuffer(device_, rows_up_, true);
    if (!at) fail();
    std::memcpy(at, bones.data(), size);
    SDL_UnmapGPUTransferBuffer(device_, rows_up_);
    SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUTransferBufferLocation from{rows_up_, 0};
    const SDL_GPUBufferRegion to{rows_, 0, size};
    SDL_UploadToGPUBuffer(copy, &from, &to, true);
    SDL_EndGPUCopyPass(copy);
    return rows_;
}

void Panels::draw(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, const gt3r::render::EyeViews& views, SDL_GPUTexture* target, bool clear, const Effects* effects, SDL_GPUTexture* before) {
    drawn = left_out = 0;
    if (!depth_) {
        const SDL_GPUTextureCreateInfo t{eyes_ > 1 ? SDL_GPU_TEXTURETYPE_2D_ARRAY : SDL_GPU_TEXTURETYPE_2D, kDepth, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, Uint32(width_), Uint32(height_), Uint32(eyes_), 1, SDL_GPU_SAMPLECOUNT_1, 0};
        if (!(depth_ = SDL_CreateGPUTexture(device_, &t))) fail();
    }
    // Their bones alone: the rest of the scene's are for its renderer.
    std::vector<std::array<float, 4>> bones;
    std::vector<std::uint32_t> first;
    for (const auto* list : {&scene.body, &scene.panels}) for (const Item& i : *list) {
        first.push_back(std::uint32_t(bones.size()));
        if (i.bone_rows) bones.insert(bones.end(), scene.bones.begin() + i.bones, scene.bones.begin() + i.bones + i.bone_rows);
    }
    SDL_GPUBuffer* const moved = bones.empty() ? nullptr : rows(cmd, bones);
    if (constexpr Uint32 kMost = 1000; empty > 0 && !nothing_) {
        const SDL_GPUBufferCreateInfo b{SDL_GPU_BUFFERUSAGE_INDIRECT, kMost * sizeof(SDL_GPUIndirectDrawCommand), 0};
        const SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, b.size, 0};
        SDL_GPUTransferBuffer* const up = SDL_CreateGPUTransferBuffer(device_, &t);
        void* const at = up ? SDL_MapGPUTransferBuffer(device_, up, false) : nullptr;
        if (!at || !(nothing_ = SDL_CreateGPUBuffer(device_, &b))) fail();
        std::memset(at, 0, b.size), SDL_UnmapGPUTransferBuffer(device_, up);
        SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
        const SDL_GPUTransferBufferLocation from{up, 0};
        const SDL_GPUBufferRegion to{nothing_, 0, b.size};
        SDL_UploadToGPUBuffer(copy, &from, &to, false);
        SDL_EndGPUCopyPass(copy), SDL_ReleaseGPUTransferBuffer(device_, up);
    }

    SDL_GPUColorTargetInfo c{};
    c.texture = target, c.load_op = clear ? SDL_GPU_LOADOP_CLEAR : before ? SDL_GPU_LOADOP_DONT_CARE : SDL_GPU_LOADOP_LOAD, c.store_op = SDL_GPU_STOREOP_STORE, c.clear_color = {0, 0, 0, 1};
    SDL_GPUDepthStencilTargetInfo d{};
    d.texture = depth_, d.clear_depth = 0, d.load_op = SDL_GPU_LOADOP_CLEAR, d.store_op = SDL_GPU_STOREOP_DONT_CARE;
    d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE, d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    const bool part = shown_w_ && (shown_w_ < width_ || shown_h_ < height_);
#ifdef SDL_GPU_RENDER_PASS_AREA
    if (part) SDL_UseGPURenderPassArea(cmd, Uint32(shown_w_), Uint32(shown_h_));
#endif
    SDL_GPURenderPass* const pass = SDL_BeginGPURenderPassWithViews(cmd, &c, 1, &d, Uint32(eyes_));
    if (!pass) fail();
    if (part) {
        const SDL_GPUViewport all{0, 0, float(shown_w_), float(shown_h_), 0, 1};
        const SDL_Rect within{0, 0, shown_w_, shown_h_};
        SDL_SetGPUViewport(pass, &all), SDL_SetGPUScissor(pass, &within);
    }
    if (effects && eyes_ > 1) lay(cmd, pass, *effects, resources, before);
    SDL_PushGPUVertexUniformData(cmd, 0, views.view_proj, sizeof views.view_proj);
    SDL_GPUGraphicsPipeline* bound = nullptr;
    const auto one = [&](const Item& i, std::uint32_t row, SDL_GPUGraphicsPipeline* with) {
        SDL_GPUBuffer *const places = resources.buffer(i.mesh.places), *const indices = resources.buffer(i.mesh.indices), *const rest = i.bone_rows ? resources.buffer(i.mesh.vertices) : nullptr;
        if (!places || !indices || (i.bone_rows && !rest)) return false;
        if (with != bound) SDL_BindGPUGraphicsPipeline(pass, bound = with);
        const ObjectBlock block{i.world, {row, 0, 0, 0}};
        SDL_PushGPUVertexUniformData(cmd, 1, &block, sizeof block);
        if (rest) SDL_BindGPUVertexStorageBuffers(pass, 0, &moved, 1);
        const SDL_GPUBufferBinding v[] = {{places, 0}, {rest, 0}}, x{indices, 0};
        SDL_BindGPUVertexBuffers(pass, 0, v, rest ? 2 : 1);
        SDL_BindGPUIndexBuffer(pass, &x, i.wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT);
        SDL_DrawGPUIndexedPrimitives(pass, i.count, 1, 0, 0, 0);
        return true;
    };
    for (std::size_t k = 0; k < scene.body.size(); k++) one(scene.body[k], first[k], pipeline(false, scene.body[k].bone_rows ? &scene.body[k].mesh : nullptr));
    for (std::size_t k = 0; k < scene.panels.size(); k++) {
        const Item& i = scene.panels[k];
        const Material& m = scene.materials.at(i.material);
        const auto picture = resources.texture(m.color).texture;
        if (!picture) { left_out++; continue; }
        const unsigned w = m.panel;
        const bool seen = w & Material::kSeen;
        const float how[4] = {seen && w & Material::kFades ? m.tint[3] : 1, !seen ? 0.f : (w & Material::kSeenByPicture ? 1.f : 0.f) + (w & Material::kInverse ? 2.f : 0.f), srgb_ ? 1.f : 0.f, m.flags >> 14 & 1 ? m.more[0] : 0};
        const SDL_GPUTextureSamplerBinding t{picture, sampler_};
        SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
        SDL_PushGPUFragmentUniformData(cmd, 0, how, sizeof how);
        one(i, first[scene.body.size() + k], pipeline(true, i.bone_rows ? &i.mesh : nullptr)) ? drawn++ : left_out++;
    }
    if (empty > 0 && bound) SDL_DrawGPUPrimitivesIndirect(pass, nothing_, 0, Uint32(std::min(empty, 1000)));
    SDL_EndGPURenderPass(pass);
}

} // namespace nms
