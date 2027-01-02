#include "render/nook.h"

#include "render/gpu_context.h"
#include "render/shaders/compiled/nook_frag.h"
#include "render/shaders/compiled/nook_frag_eyes.h"
#include "render/swapped.h"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace nms {
namespace {
struct Block { float part[4], how[4], with[4]; struct { float view[4], up[4]; gt3r::render::Mat4 back; } eyes[2]; };
}

Nook::Nook(gt3r::render::GpuContext& gpu, SDL_GPUShader* vertex, int width, int height, int eyes) : device_(gpu.device()), w_(std::max(width / kSmaller, 1)), h_(std::max(height / kSmaller, 1)), eyes_(eyes) {
    fragment_ = gpu.create_shader(eyes > 1 ? swapped(nook_frag_eyes_spv, sizeof nook_frag_eyes_spv) : swapped(nook_frag_spv, sizeof nook_frag_spv), false, 2, 1, 0);
    const SDL_GPUTextureCreateInfo t{eyes > 1 ? SDL_GPU_TEXTURETYPE_2D_ARRAY : SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, Uint32(w_), Uint32(h_), Uint32(eyes), 1, SDL_GPU_SAMPLECOUNT_1, 0};
    for (auto& p : pictures_) p = SDL_CreateGPUTexture(device_, &t);
    SDL_GPUSamplerCreateInfo s{};
    s.address_mode_u = s.address_mode_v = s.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    nearest_ = SDL_CreateGPUSampler(device_, &s);
    s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR;
    smooth_ = SDL_CreateGPUSampler(device_, &s);
    SDL_GPUColorTargetDescription c{};
    c.format = t.format;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex, info.fragment_shader = fragment_, info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.target_info.color_target_descriptions = &c, info.target_info.num_color_targets = 1;
    info.rasterizer_state.enable_depth_clip = true;
    if (eyes > 1) info.props = SDL_CreateProperties(), SDL_SetNumberProperty(info.props, SDL_PROP_GPU_GRAPHICSPIPELINE_CREATE_VIEW_COUNT_NUMBER, eyes);
    if (fragment_) pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &info);
    if (info.props) SDL_DestroyProperties(info.props);
    if (!pipeline_ || !pictures_[0] || !pictures_[1] || !nearest_ || !smooth_) throw std::runtime_error(std::string("nook: ") + SDL_GetError());
}

Nook::~Nook() {
    SDL_ReleaseGPUGraphicsPipeline(device_, pipeline_), SDL_ReleaseGPUShader(device_, fragment_);
    for (SDL_GPUTexture* p : pictures_) SDL_ReleaseGPUTexture(device_, p);
    SDL_ReleaseGPUSampler(device_, nearest_), SDL_ReleaseGPUSampler(device_, smooth_);
}

void Nook::shifted(const gt3r::render::Mat4& back) { for (auto& s : seen_) s = s * back; }

void Nook::make(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* depth, int width, int height, const SDL_Rect& part, const Eye* eyes, float around, float strength) {
    const float x = 1 / float(width), y = 1 / float(height);
    Block b{{float(part.x) * x, float(part.y) * y, float(part.w) * x, float(part.h) * y}, {around, strength, float(frame_++ % 64), made_ ? 0.85f : 0.f}, {1 / float(w_), 1 / float(h_), eyes[0].projection.m[10], 0}, {}};
    for (int k = 0; k < eyes_; k++) {
        const auto &p = eyes[k].projection.m, &v = eyes[k].view.m;
        const auto& u = eyes[k].up;
        b.eyes[k] = {{p[0], p[5], p[8], p[9]}, {v[0] * u.x + v[4] * u.y + v[8] * u.z, v[1] * u.x + v[5] * u.y + v[9] * u.z, v[2] * u.x + v[6] * u.y + v[10] * u.z, p[14]}, seen_[std::size_t(k)] * gt3r::render::inverse(eyes[k].view)};
        seen_[std::size_t(k)] = eyes[k].projection * eyes[k].view;
    }
    const std::size_t to = 1 - now_;
    SDL_GPUColorTargetInfo ct{};
    ct.texture = pictures_[to], ct.load_op = SDL_GPU_LOADOP_DONT_CARE, ct.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* const pass = SDL_BeginGPURenderPassWithViews(cmd, &ct, 1, nullptr, Uint32(eyes_));
    if (!pass) throw std::runtime_error(std::string("nook pass: ") + SDL_GetError());
    const SDL_GPUTextureSamplerBinding t[] = {{depth, nearest_}, {pictures_[now_], smooth_}};
    SDL_BindGPUGraphicsPipeline(pass, pipeline_), SDL_BindGPUFragmentSamplers(pass, 0, t, 2);
    SDL_PushGPUFragmentUniformData(cmd, 0, &b, sizeof b);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
    now_ = to, made_ = true;
}

} // namespace nms
