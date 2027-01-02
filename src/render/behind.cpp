#include "render/behind.h"

#include "render/shaders/compiled/behind_comp.h"
#include "render/swapped.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>

namespace nms {

using gt3r::render::Mat4;
using gt3r::render::Vec3;

namespace {
constexpr float kMostWider = 8; // cells; who has moved farther than that sees all
constexpr Uint32 kBytes = 2 * Behind::kSide * Behind::kSide * sizeof(float);
}

Behind::Behind(SDL_GPUDevice* device, int eyes) : device_(device), eyes_(eyes) {
    SDL_GPUComputePipelineCreateInfo c{};
    const auto code = swapped(behind_comp_spv, sizeof behind_comp_spv);
    c.code = code.spv, c.code_size = code.spv_size, c.entrypoint = "main", c.format = SDL_GPU_SHADERFORMAT_SPIRV;
    c.num_samplers = 1, c.num_readwrite_storage_buffers = 1, c.num_uniform_buffers = 1, c.threadcount_x = c.threadcount_y = 8, c.threadcount_z = 1;
    pipeline_ = SDL_CreateGPUComputePipeline(device_, &c);
    const SDL_GPUBufferCreateInfo b{SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ | SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE, kBytes, 0};
    cells_ = SDL_CreateGPUBuffer(device_, &b);
    SDL_GPUSamplerCreateInfo s{};
    s.address_mode_u = s.address_mode_v = s.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    nearest_ = SDL_CreateGPUSampler(device_, &s);
    const SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, kBytes, 0};
    for (auto& x : back_) x = SDL_CreateGPUTransferBuffer(device_, &t);
    if (!pipeline_ || !cells_ || !nearest_ || std::ranges::count(back_, nullptr)) throw std::runtime_error(std::string("what is hidden: ") + SDL_GetError());
}

Behind::~Behind() {
    for (auto* x : back_) SDL_ReleaseGPUTransferBuffer(device_, x);
    SDL_ReleaseGPUSampler(device_, nearest_), SDL_ReleaseGPUBuffer(device_, cells_), SDL_ReleaseGPUComputePipeline(device_, pipeline_);
}

void Behind::make(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* depth, int width, int height, const SDL_Rect& part, const Eye* eyes) {
    Made& m = made_[frames_ % kKept];
    for (std::size_t k = 0; k < 2; k++) m.eyes[k] = eyes[int(k) < eyes_ ? k : 0];
    struct { std::int32_t part[4]; float size[4]; float far[2][4]; } block{{part.x, part.y, part.w, part.h}, {1 / float(width), 1 / float(height), float(eyes_), 0}, {}};
    for (std::size_t k = 0; k < 2; k++) block.far[k][0] = m.eyes[k].projection.m[14], block.far[k][1] = m.eyes[k].projection.m[10];
    const SDL_GPUStorageBufferReadWriteBinding to{cells_, false};
    SDL_GPUComputePass* const pass = SDL_BeginGPUComputePass(cmd, nullptr, 0, &to, 1);
    if (!pass) throw std::runtime_error(std::string("what is hidden: ") + SDL_GetError());
    const SDL_GPUTextureSamplerBinding from{depth, nearest_};
    SDL_BindGPUComputePipeline(pass, pipeline_), SDL_BindGPUComputeSamplers(pass, 0, &from, 1);
    SDL_PushGPUComputeUniformData(cmd, 0, &block, sizeof block);
    SDL_DispatchGPUCompute(pass, kSide, kSide, Uint32(eyes_));
    SDL_EndGPUComputePass(pass);
    SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUBufferRegion all{cells_, 0, kBytes};
    const SDL_GPUTransferBufferLocation at{back_[frames_ % kKept], 0};
    SDL_DownloadFromGPUBuffer(copy, &all, &at);
    SDL_EndGPUCopyPass(copy);
    frames_++;
}

float Behind::wider(const Made& then, const Vec3* now, int eyes) { // (round something 3 m off: what is nearer is seldom an edge that much is behind)
    float cells = 1;
    for (int k = 0; k < eyes; k++) {
        const Eye& e = then.eyes[std::size_t(k)];
        const float moved = gt3r::render::length(now[k] - e.at);
        cells = std::max(cells, 1 + std::ceil(moved / 3 * std::max(std::abs(e.projection.m[0]), std::abs(e.projection.m[5])) * kSide / 2 - 0.05f));
    }
    return cells;
}

void Behind::begin(const Vec3* eyes, std::size_t under_way) {
    known_ = false;
    if (under_way >= kKept || frames_ <= under_way) return; // (what is not done yet would say that all is hidden)
    const std::size_t k = (frames_ - under_way - 1) % kKept;
    const void* const from = SDL_MapGPUTransferBuffer(device_, back_[k], false);
    if (!from) return;
    std::memcpy(far_.data(), from, kBytes);
    SDL_UnmapGPUTransferBuffer(device_, back_[k]);
    of_ = made_[k], wider_ = wider(of_, eyes, eyes_), known_ = wider_ <= kMostWider;
}

bool Behind::hides(const Vec3& at, float radius, unsigned mine) const {
    if (!known_ || radius <= 0) return false;
    for (int k = 0; k < eyes_; k++) {
        if (!(mine >> k & 1)) continue;
        const Eye& e = of_.eyes[std::size_t(k)];
        const auto& v = e.view.m;
        const auto& p = e.projection.m;
        const float x = v[0] * at.x + v[4] * at.y + v[8] * at.z + v[12], y = v[1] * at.x + v[5] * at.y + v[9] * at.z + v[13], z = -(v[2] * at.x + v[6] * at.y + v[10] * at.z + v[14]);
        const float from = z - radius;
        if (from < 2) return false;
        // The ball's edges, as the tangent of how far aside they are.
        const float n = 1 / (z * z - radius * radius), sx = radius * std::sqrt(x * x + z * z - radius * radius), sy = radius * std::sqrt(y * y + z * z - radius * radius);
        const auto cell = [](float ndc) { return (ndc + 1) * 0.5f * kSide; };
        const float l = cell((x * z - sx) * n * p[0] - p[8]) - wider_, r = cell((x * z + sx) * n * p[0] - p[8]) + wider_;
        const float t = cell(-((y * z + sy) * n * p[5] - p[9])) - wider_, b = cell(-((y * z - sy) * n * p[5] - p[9])) + wider_;
        if (!(l >= -wider_ && t >= -wider_ && r <= kSide + wider_ && b <= kSide + wider_)) return false; // (not all of it was in view)
        const int x0 = std::max(int(std::floor(l)), 0), x1 = std::min(int(std::floor(r)), kSide - 1), y0 = std::max(int(std::floor(t)), 0), y1 = std::min(int(std::floor(b)), kSide - 1);
        const float* const far = far_.data() + k * kSide * kSide;
        for (int j = y0; j <= y1; j++) for (int i = x0; i <= x1; i++) if (from <= far[j * kSide + i] * 1.02f + 0.3f) return false;
    }
    return true;
}

Behind::Block Behind::block(const Vec3* eyes) const {
    Block b{};
    if (!frames_) return b;
    const Made& m = made_[(frames_ - 1) % kKept];
    for (std::size_t k = 0; k < 2; k++) {
        const auto& p = m.eyes[k].projection.m;
        b.view[k] = m.eyes[k].view, b.projection[k] = {p[0], p[5], p[8], p[9]};
    }
    const float cells = wider(m, eyes, eyes_);
    b.how = {cells, cells <= kMostWider ? 1.f : 0.f, float(eyes_), 0};
    return b;
}

void Behind::shifted(const Mat4& back) {
    const Vec3 by{-back.m[12], -back.m[13], -back.m[14]};
    const auto one = [&](Made& m) { for (Eye& e : m.eyes) e.view = e.view * back, e.at = e.at + by; };
    for (Made& m : made_) one(m);
    one(of_);
}

} // namespace nms
