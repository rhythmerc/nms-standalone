#include "render/glow.h"

#include "render/gpu_context.h"
#include "render/shaders/compiled/glow_frag.h"
#include "render/shaders/compiled/glow_frag_eyes.h"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace nms {
namespace {
struct StepBlock { float part[4], within[4], how[4]; Glow::Turned turned; };
}

Glow::Glow(gt3r::render::GpuContext& gpu, SDL_GPUShader* vertex, int width, int height, int eyes) : device_(gpu.device()), size_{width, height}, eyes_(eyes) {
    fragment_ = gpu.create_shader({eyes > 1 ? glow_frag_eyes_spv : glow_frag_spv, eyes > 1 ? sizeof glow_frag_eyes_spv : sizeof glow_frag_spv, nullptr, nullptr, nullptr, nullptr}, false, 3, 1, 0);
    SDL_GPUTextureCreateInfo t{eyes > 1 ? SDL_GPU_TEXTURETYPE_2D_ARRAY : SDL_GPU_TEXTURETYPE_2D, kFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, Uint32(width), Uint32(height), Uint32(eyes), 1, SDL_GPU_SAMPLECOUNT_1, 0};
    bright_ = SDL_CreateGPUTexture(device_, &t);
    for (int k = 0; k < kLevels; k++) {
        const Size s = sizes_[std::size_t(k)] = {std::max(width >> (k + 2), 1), std::max(height >> (k + 2), 1)};
        t.width = Uint32(s.w), t.height = Uint32(s.h);
        pictures_[std::size_t(k + 1)] = SDL_CreateGPUTexture(device_, &t);
        if (k < 2) for (SDL_GPUTexture*& f : finished_[std::size_t(k)]) f = SDL_CreateGPUTexture(device_, &t);
    }
    t.width = t.height = 1, t.format = SDL_GPU_TEXTUREFORMAT_R16_FLOAT;
    strength_ = SDL_CreateGPUTexture(device_, &t);
    SDL_GPUSamplerCreateInfo s{};
    s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR;
    s.address_mode_u = s.address_mode_v = s.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_ = SDL_CreateGPUSampler(device_, &s);
    for (const bool strong : {false, true}) {
        SDL_GPUColorTargetDescription c{};
        c.format = strong ? t.format : kFormat;
        c.blend_state.enable_blend = true;
        c.blend_state.src_color_blendfactor = c.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE; // (`times` is in the shader)
        c.blend_state.dst_color_blendfactor = c.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_CONSTANT_COLOR;
        c.blend_state.color_blend_op = c.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vertex, info.fragment_shader = fragment_, info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.target_info.color_target_descriptions = &c, info.target_info.num_color_targets = 1;
        info.rasterizer_state.enable_depth_clip = true;
        if (eyes > 1) info.props = SDL_CreateProperties(), SDL_SetNumberProperty(info.props, SDL_PROP_GPU_GRAPHICSPIPELINE_CREATE_VIEW_COUNT_NUMBER, eyes);
        (strong ? strong_ : mixed_) = SDL_CreateGPUGraphicsPipeline(device_, &info);
        if (info.props) SDL_DestroyProperties(info.props);
    }
    if (!fragment_ || !bright_ || !strength_ || !sampler_ || !mixed_ || !strong_ || std::count(pictures_.begin() + 1, pictures_.end(), nullptr) || std::ranges::any_of(finished_, [](const auto& f) { return !f[0] || !f[1]; })) throw std::runtime_error(std::string("glow: ") + SDL_GetError());
}

Glow::~Glow() {
    for (SDL_GPUTexture* t : pictures_) SDL_ReleaseGPUTexture(device_, t);
    for (const auto& f : finished_) for (SDL_GPUTexture* t : f) SDL_ReleaseGPUTexture(device_, t);
    SDL_ReleaseGPUTexture(device_, bright_), SDL_ReleaseGPUTexture(device_, strength_);
    SDL_ReleaseGPUGraphicsPipeline(device_, mixed_), SDL_ReleaseGPUGraphicsPipeline(device_, strong_);
    SDL_ReleaseGPUShader(device_, fragment_), SDL_ReleaseGPUSampler(device_, sampler_);
}

// `keep`: of what is there already; 0: nothing.
void Glow::step(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* from, Size whole, const SDL_Rect& part, SDL_GPUTexture* to, int kind, float times, float keep, const Turned* turned) {
    SDL_GPUColorTargetInfo ct{};
    ct.texture = to, ct.load_op = keep > 0 ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR, ct.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* const pass = SDL_BeginGPURenderPassWithViews(cmd, &ct, 1, nullptr, Uint32(eyes_));
    if (!pass) throw std::runtime_error(std::string("glow pass: ") + SDL_GetError());
    const float x = 1 / float(whole.w), y = 1 / float(whole.h);
    const float apart = from == bright_ && first_ ? std::max(float(part.w) / float(sizes_[1].w) / 4, 1.f) : 1; // (the first step's four looks: as far as one pixel of the smaller picture goes)
    const StepBlock b{{float(part.x) * x, float(part.y) * y, float(part.w) * x, float(part.h) * y},
                      {(float(part.x) + 0.5f) * x, (float(part.y) + 0.5f) * y, (float(part.x + part.w) - 0.5f) * x, (float(part.y + part.h) - 0.5f) * y}, {float(kind), times, x * apart, y * apart}, turned ? *turned : Turned{}};
    const SDL_GPUTextureSamplerBinding t[] = {{from, sampler_}, {strength_ == to ? from : strength_, sampler_}, {turned ? finished_[first_][1 - now_] : from, sampler_}};
    SDL_BindGPUGraphicsPipeline(pass, to == strength_ ? strong_ : mixed_);
    SDL_SetGPUBlendConstants(pass, {keep, keep, keep, keep});
    SDL_BindGPUFragmentSamplers(pass, 0, t, 3);
    SDL_PushGPUFragmentUniformData(cmd, 0, &b, sizeof b);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
}

void Glow::make(SDL_GPUCommandBuffer* cmd, const SDL_Rect& part, const Turned& turned, bool smaller) {
    const auto level = [&](int k) { return pictures_[std::size_t(k + 1)]; };
    const auto from = [&](int k, SDL_GPUTexture* to, int kind, float times, float keep) {
        const Size s = sizes_[std::size_t(k)];
        step(cmd, level(k), s, {0, 0, s.w, s.h}, to, kind, times, keep);
    };
    const int first = smaller ? 1 : 0;
    if (std::size_t(first) != first_) first_ = std::size_t(first), made_ = false;
    step(cmd, bright_, size_, part, level(first), 0, 1, 0);
    for (int k = first + 1; k < kLevels; k++) from(k - 1, level(k), 0, 1, 0);
    // The game's shares: a fourth 1/11, an eighth 1/9, a sixteenth and those below 1/7. Without the fourth the eighth has its share.
    from(4, strength_, 2, made_ ? 0.1f : 1, made_ ? 0.9f : 0);
    from(4, level(3), 1, 1, 1);
    from(3, level(2), 1, 1, 1);
    from(2, level(1), 1, 1 / 7.f, smaller ? 1 / 9.f + 1 / 11.f : 1 / 9.f);
    if (!smaller) from(1, level(0), 1, 1, 1 / 11.f);
    now_ = 1 - now_;
    const Size s = sizes_[first_];
    step(cmd, level(first), s, {0, 0, s.w, s.h}, finished_[first_][now_], made_ ? 4 : 3, 1, 0, &turned);
    made_ = true;
}

} // namespace nms
