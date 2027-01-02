// Our renderer's side of what the game shows: our own picture of its frame (live.h), or where there is none, as in the menus, the game's, enlarged to 120%.

#include "render/sound.h"
#include "render/device.h"
#include "render/headset.h"
#include "render/live.h"
#include "render/gpu_context.h"
#include "render/shaders/compiled/clouds_vert.h"
#include "render/shaders/compiled/theirs_frag.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>
#include <thread>
#include <functional>
#include <condition_variable>
#ifdef __linux__
#include <sys/resource.h>
#include <unistd.h>
#endif
#include <chrono>
#include <atomic>
#include <map>
#include <mutex>

namespace nms {
namespace {

VkCommandPool pool;

#define VK(name) static const auto name = reinterpret_cast<PFN_##name>(device_function(#name))

// (Submitted anew each frame, and again before the last time is through.)
VkCommandBuffer hand_over(VkImage image, VkImageLayout from, VkImageLayout to) {
    VK(vkCreateCommandPool);
    VK(vkAllocateCommandBuffers);
    VK(vkBeginCommandBuffer);
    VK(vkCmdPipelineBarrier);
    VK(vkEndCommandBuffer);
    const VkCommandPoolCreateInfo p{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, 0, queue_family()};
    if (!pool && vkCreateCommandPool(device(), &p, nullptr, &pool)) return nullptr;
    const VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    VkCommandBuffer b{};
    if (vkAllocateCommandBuffers(device(), &a, &b)) return nullptr;
    const VkCommandBufferBeginInfo i{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT, nullptr};
    vkBeginCommandBuffer(b, &i);
    const VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, from, to,
                                 VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, image, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    const VkMemoryBarrier rest{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT}; // (what its compute jobs wrote, too)
    vkCmdPipelineBarrier(b, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &rest, 0, nullptr, 1, &m);
    return vkEndCommandBuffer(b) ? nullptr : b;
}

VkResult target(uint32_t width, uint32_t height, VkFormat format, VkImageUsageFlags usage, NmsTarget* made) {
    const SDL_GPUTextureFormat f = format == VK_FORMAT_R8G8B8A8_UNORM ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM : format == VK_FORMAT_B8G8R8A8_UNORM ? SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM
        : format == VK_FORMAT_R8G8B8A8_SRGB ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB : format == VK_FORMAT_B8G8R8A8_SRGB ? SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_INVALID;
    if (f == SDL_GPU_TEXTUREFORMAT_INVALID) return VK_ERROR_FORMAT_NOT_SUPPORTED;
    const SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D, f, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, width, height, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    *made = {};
    made->width = width, made->height = height;
    made->texture = make_texture(info, usage, &made->image, &made->memory);
    if (!made->texture || !made->image) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    // (SDL keeps a texture that can be sampled ready for that between its passes.)
    made->to_game = hand_over(made->image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    made->to_us = hand_over(made->image, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return made->to_game && made->to_us ? VK_SUCCESS : VK_ERROR_OUT_OF_HOST_MEMORY;
}

void drop(NmsTarget* t) {
    VK(vkFreeCommandBuffers);
    VK(vkFreeMemory);
    SDL_WaitForGPUIdle(gpu()->device());
    for (const VkCommandBuffer b : {t->to_game, t->to_us}) if (b) vkFreeCommandBuffers(device(), pool, 1, &b);
    if (t->texture) SDL_ReleaseGPUTexture(gpu()->device(), static_cast<SDL_GPUTexture*>(t->texture));
    if (t->memory) vkFreeMemory(device(), t->memory, nullptr);
    *t = {};
}

void write(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* from, SDL_GPUTextureFormat format, Uint32 w, Uint32 h, Uint32 layers, const char* file) { // its layers side by side; submits `cmd`; slow, and simple
    SDL_GPUDevice* const d = gpu()->device();
    const SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, w * h * 4 * layers, 0};
    SDL_GPUTransferBuffer* const b = SDL_CreateGPUTransferBuffer(d, &info);
    SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
    for (Uint32 k = 0; k < layers; k++) {
        const SDL_GPUTextureRegion region{from, 0, k, 0, 0, 0, w, h, 1};
        const SDL_GPUTextureTransferInfo to{b, w * h * 4 * k, w, h};
        SDL_DownloadFromGPUTexture(copy, &region, &to);
    }
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* const fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (fence && SDL_WaitForGPUFences(d, true, &fence, 1)) {
        const auto* const p = static_cast<const Uint8*>(SDL_MapGPUTransferBuffer(d, b, false));
        const bool flip = format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM || format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB;
        if (FILE* const f = p ? std::fopen(file, "wb") : nullptr) {
            std::fprintf(f, "P6 %u %u 255\n", w * layers, h);
            std::vector<Uint8> row(std::size_t(w) * layers * 3);
            for (Uint32 y = 0; y < h; y++) {
                Uint8* to = row.data();
                for (Uint32 k = 0; k < layers; k++) for (Uint32 x = 0; x < w; x++) {
                    const Uint8* const c = p + ((k * h + y) * w + x) * 4;
                    *to++ = c[flip ? 2 : 0], *to++ = c[1], *to++ = c[flip ? 0 : 2];
                }
                std::fwrite(row.data(), 1, row.size(), f);
            }
            std::fclose(f);
            std::fprintf(stderr, "render: %s\n", file);
        }
        if (p) SDL_UnmapGPUTransferBuffer(d, b);
    }
    if (fence) SDL_ReleaseGPUFence(d, fence);
    SDL_ReleaseGPUTransferBuffer(d, b);
}

// What the game drew for an eye itself, as it hands it to OpenVR.
struct Theirs { std::uint64_t image = 0; Uint32 x = 0, y = 0, w = 0, h = 0; Uint32 whole_w, whole_h; };
Theirs theirs[2];
void submitted(int eye, uint64_t image, uint32_t w, uint32_t h, const float* part) {
    if (eye != 0 && eye != 1) return;
    const float whole[4] = {0, 0, 1, 1}, *const p = part ? part : whole; // (left, top, right, bottom)
    theirs[eye] = {image, Uint32(p[0] * float(w)), Uint32(p[1] * float(h)), Uint32((p[2] - p[0]) * float(w)), Uint32((p[3] - p[1]) * float(h)), w, h};
}
void submit(VkCommandBuffer b) {
    VK(vkQueueSubmit);
    static const VkQueue queue = [] { VK(vkGetDeviceQueue); VkQueue q; vkGetDeviceQueue(device(), queue_family(), 0, &q); return q; }();
    const VkSubmitInfo i{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 0, nullptr, nullptr, 1, &b, 0, nullptr};
    with_queue([&] { vkQueueSubmit(queue, 1, &i, VK_NULL_HANDLE); });
}
// Part of the game's picture into a layer of one whose format encodes what is written: a blit would encode it a second time.
bool draw_theirs(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* from, const Theirs& e, SDL_GPUTexture* target, SDL_GPUTextureFormat format, Uint32 layer) {
    static SDL_GPUGraphicsPipeline* pipeline;
    static SDL_GPUSampler* sampler;
    static SDL_GPUTextureFormat made;
    SDL_GPUDevice* const d = gpu()->device();
    if (!sampler) {
        SDL_GPUSamplerCreateInfo i{};
        i.min_filter = i.mag_filter = SDL_GPU_FILTER_LINEAR, i.address_mode_u = i.address_mode_v = i.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler = SDL_CreateGPUSampler(d, &i);
    }
    if (!pipeline || made != format) {
        if (pipeline) SDL_ReleaseGPUGraphicsPipeline(d, pipeline);
        SDL_GPUShader* const v = gpu()->create_shader({clouds_vert_spv, sizeof clouds_vert_spv, nullptr, nullptr, nullptr, nullptr}, true, 0, 0);
        SDL_GPUShader* const f = gpu()->create_shader({theirs_frag_spv, sizeof theirs_frag_spv, nullptr, nullptr, nullptr, nullptr}, false, 1, 1);
        SDL_GPUColorTargetDescription c{};
        c.format = made = format;
        SDL_GPUGraphicsPipelineCreateInfo i{};
        i.vertex_shader = v, i.fragment_shader = f, i.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST, i.rasterizer_state.enable_depth_clip = true;
        i.target_info.color_target_descriptions = &c, i.target_info.num_color_targets = 1;
        pipeline = SDL_CreateGPUGraphicsPipeline(d, &i);
        SDL_ReleaseGPUShader(d, v), SDL_ReleaseGPUShader(d, f);
    }
    if (!pipeline || !sampler) return false;
    SDL_GPUColorTargetInfo c{};
    c.texture = target, c.layer_or_depth_plane = layer, c.load_op = SDL_GPU_LOADOP_DONT_CARE, c.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* const pass = SDL_BeginGPURenderPass(cmd, &c, 1, nullptr);
    const float x = 1 / float(e.whole_w), y = 1 / float(e.whole_h);
    const float part[8] = {float(e.x) * x, float(e.y) * y, float(e.w) * x, float(e.h) * y, (float(e.x) + 0.5f) * x, (float(e.y) + 0.5f) * y, (float(e.x + e.w) - 0.5f) * x, (float(e.y + e.h) - 0.5f) * y};
    const SDL_GPUTextureSamplerBinding t{from, sampler};
    SDL_BindGPUGraphicsPipeline(pass, pipeline), SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
    SDL_PushGPUFragmentUniformData(cmd, 0, part, sizeof part);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0), SDL_EndGPURenderPass(pass);
    return true;
}
void show_theirs(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* target, SDL_GPUTextureFormat format, Uint32 w, Uint32 h) { // both eyes, into two layers; submits `cmd`
    const bool there = live().theirs(); // (else it did not draw them: tools/recomp/runtime/vulkan.c)
    if (!there) {
        for (Uint32 k = 0; k < 2; k++) {
            SDL_GPUColorTargetInfo c{};
            c.texture = target, c.layer_or_depth_plane = k, c.clear_color = {0, 0, 0, 1}, c.load_op = SDL_GPU_LOADOP_CLEAR, c.store_op = SDL_GPU_STOREOP_STORE;
            SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &c, 1, nullptr));
        }
        SDL_SubmitGPUCommandBuffer(cmd);
        return;
    }
    static std::map<std::uint64_t, std::pair<VkCommandBuffer, VkCommandBuffer>> turns; // to where SDL has what it reads, and back
    const std::uint64_t image = theirs[0].image;
    SDL_GPUTexture* const from = image && image == theirs[1].image ? live().picture(image) : nullptr;
    if (!from) { SDL_SubmitGPUCommandBuffer(cmd); return; }
    auto& t = turns[image];
    const auto vk = reinterpret_cast<VkImage>(image);
    if (!t.first) t = {hand_over(vk, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL), hand_over(vk, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)};
    const bool encodes = format == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB || format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB;
    for (Uint32 k = 0; k < 2; k++) {
        if (encodes && draw_theirs(cmd, from, theirs[k], target, format, k)) continue;
        SDL_GPUBlitInfo blit{};
        blit.source = {from, 0, 0, theirs[k].x, theirs[k].y, theirs[k].w, theirs[k].h}, blit.destination = {target, 0, k, 0, 0, w, h};
        blit.load_op = SDL_GPU_LOADOP_DONT_CARE, blit.filter = SDL_GPU_FILTER_LINEAR;
        SDL_BlitGPUTexture(cmd, &blit);
    }
    submit(t.first), SDL_SubmitGPUCommandBuffer(cmd), submit(t.second);
}

// A picture of a frame of the game's; with a headset's frame `begun` for it.
void picture(const NmsTarget* t, const char* file, Live::Frame&& frame, Headset* const headset, const bool begun, const std::function<void()>& submitted) {
    static SDL_GPUTexture* ours;
    static Uint32 w, h;
    static SDL_GPUTextureFormat format;
    SDL_GPUDevice* const d = gpu()->device();
    const bool two = vr();
    // An eye's size as drawn: the headset's, or as vr.c's made-up one has it.
    const Uint32 dw = begun ? Uint32(headset->width()) : two ? 1680 : t->width, dh = begun ? Uint32(headset->height()) : two ? 1760 : t->height;
    const SDL_GPUTextureFormat nf = begun ? headset->format() : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    const Uint32 mw = begun ? Uint32(headset->most_width()) : ~0u, mh = begun ? Uint32(headset->most_height()) : ~0u;
    if (const Uint32 nw = std::min(dw * 6 / 5 / 8 * 8, mw), nh = std::min(dh * 6 / 5 / 8 * 8, mh); !ours || nw != w || nh != h || nf != format) {
        if (ours) SDL_WaitForGPUIdle(d), SDL_ReleaseGPUTexture(d, ours);
        w = nw, h = nh, format = nf;
        const SDL_GPUTextureCreateInfo info{two ? SDL_GPU_TEXTURETYPE_2D_ARRAY : SDL_GPU_TEXTURETYPE_2D, format, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, w, h, two ? 2u : 1u, 1, SDL_GPU_SAMPLECOUNT_1, 0};
        if (!(ours = SDL_CreateGPUTexture(d, &info))) return;
    }
    SDL_GPUTexture* const worn = begun ? headset->target(int(w), int(h)) : nullptr;
    SDL_GPUTexture* const target = worn && !file ? worn : ours;
    const auto copy = [&](SDL_GPUCommandBuffer* cmd) { // (what is written down is drawn into ours first)
        for (Uint32 k = 0; worn && target != worn && k < 2; k++) {
            SDL_GPUBlitInfo blit{};
            blit.source = {ours, 0, k, 0, 0, w, h}, blit.destination = {worn, 0, k, 0, 0, w, h};
            blit.load_op = SDL_GPU_LOADOP_DONT_CARE, blit.filter = SDL_GPU_FILTER_NEAREST;
            SDL_BlitGPUTexture(cmd, &blit);
        }
    };
    if (SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(d)) {
        const Live::Goal goal{target, format, int(dw), int(dh), int(w), int(h), begun ? headset : nullptr};
        if (live().draw(cmd, goal, std::move(frame))) {
            copy(cmd);
            if (file) write(cmd, ours, format, w, h, two ? 2 : 1, file);
            else live().finish(cmd);
            live().done();
        } else {
            if (two) show_theirs(cmd, target, format, w, h);
            else {
                SDL_GPUBlitInfo blit{};
                blit.source = {static_cast<SDL_GPUTexture*>(t->texture), 0, 0, 0, 0, t->width, t->height}, blit.destination = {ours, 0, 0, 0, 0, w, h};
                blit.load_op = SDL_GPU_LOADOP_DONT_CARE, blit.filter = SDL_GPU_FILTER_LINEAR;
                SDL_BlitGPUTexture(cmd, &blit);
                SDL_SubmitGPUCommandBuffer(cmd);
            }
            if (SDL_GPUCommandBuffer* const more = file ? SDL_AcquireGPUCommandBuffer(d) : nullptr) copy(more), write(more, ours, format, w, h, two ? 2 : 1, file);
        }
    }
    submitted();
    if (begun) headset->end();
}

// With NMS_VR the pictures are drawn on a thread of their own, while the game makes its next frame. That is as if it were done at once, for what the game does with the card
// and its things: settle() is called before it submits anything, and Live::gone() sees to what it lets go of.
class Drawing {
public:
    static Drawing& get() { static Drawing* const one = new Drawing; return *one; } // (it runs on while the program ends)
    void settle() { // what was shown last is submitted
        if (submitted_.load(std::memory_order_acquire)) return;
        const Uint64 from = SDL_GetTicksNS();
        std::unique_lock hold(lock_);
        changed_.wait(hold, [this] { return submitted_.load(); });
        held_up_ += SDL_GetTicksNS() - from, times_++;
    }
    void show(const NmsTarget* t, const char* file) {
        static const bool one = std::getenv("NMS_ONE_FRAME");
        const bool at_once = one || live().theirs();
        const Uint64 from = SDL_GetTicksNS();
        finished();
        if (!file) file = live().tag_picture();
        const Uint64 waited = SDL_GetTicksNS();
        Live::Frame frame = live().take();
        Headset* const headset = Headset::get();
        {
            const std::lock_guard hold(lock_);
            given_ = headset ? headset->handed() : Headset::Given{};
            frame_ = std::move(frame), target_ = t, file_ = file, there_ = true, submitted_ = false;
            if (!started_) started_ = true, std::thread([this] { run(); }).detach();
        }
        changed_.notify_all();
        if (file || at_once) finished();
        in_line_ += waited - from;
        if (++count_ % 100 == 0)
            std::fprintf(stderr, "render: of the game's time, a frame: %.2f ms until the picture before was done, %.2f before it submits (%.1f times)\n", double(std::exchange(in_line_, 0)) / 1e8,
                         double(held_up_.exchange(0)) / 1e8, double(times_.exchange(0)) / 100);
    }

private:
    void finished() { std::unique_lock hold(lock_); changed_.wait(hold, [this] { return !there_; }); }
    void run() {
#ifdef __linux__
        const int as_it_was = getpriority(PRIO_PROCESS, id_t(gettid()));
        bool first = false;
#endif
        for (bool begun = false;;) {
#ifdef __linux__
            if (first != live().first()) first = !first, setpriority(PRIO_PROCESS, id_t(gettid()), first ? -14 : as_it_was);
#endif
            Headset* const headset = Headset::get();
            if (!begun) begun = headset && headset->begin();
            Live::Frame frame;
            Headset::Given given;
            {
                std::unique_lock hold(lock_);
                const auto any = [this] { return there_; };
                if (begun || !headset) changed_.wait(hold, any);
                else if (!changed_.wait_for(hold, std::chrono::milliseconds(5), any)) continue; // (the headset may be back)
                frame = std::move(frame_), given = given_;
            }
            if (begun) headset->wear(given);
            const auto submitted = [this] {
                { const std::lock_guard hold(lock_); submitted_ = true; }
                changed_.notify_all();
            };
            picture(target_, file_, std::move(frame), headset, begun, submitted);
            if (headset) headset->drawn();
            begun = false;
            { const std::lock_guard hold(lock_); there_ = false; }
            changed_.notify_all();
        }
    }
    std::mutex lock_;
    std::condition_variable changed_;
    std::atomic<bool> submitted_{true};
    std::atomic<std::uint64_t> held_up_{0}, times_{0};
    std::uint64_t in_line_ = 0, count_ = 0;
    bool there_ = false, started_ = false; // there_: until it is drawn and shown
    Live::Frame frame_;
    Headset::Given given_;
    const NmsTarget* target_ = nullptr;
    const char* file_ = nullptr;
};

void shown(const NmsTarget* t, uint32_t, const char* file) {
    if (vr()) return Drawing::get().show(t, file);
    picture(t, file, live().take(), nullptr, false, [] {});
}

} // namespace
} // namespace nms

const NmsRender* nms_render(void) {
    static const NmsRender all{sizeof(NmsRender), [](const NmsGame* game) { nms::the_game = game; }, nms::make_instance, nms::make_device, nms::target, nms::drop,
        [](uint64_t h, const VkBufferCreateInfo* b, const VkImageCreateInfo* i) { nms::live().made(h, b, i); }, [](uint64_t image, uint32_t level) { nms::live().filled(image, level); }, [](uint32_t which) -> uint64_t { return which < NMS_ASKS ? nms::live().asks(which) : 0; }, [](uint64_t h) { nms::live().gone(h); },
        [](int kind, const char* context, uint64_t call) { return int(nms::live().wants(kind, context, call)); },
        [](int kind, const char* context, uint64_t call, const NmsEntry* e, uint32_t n) { nms::live().list(kind, context, call, {e, n}); }, [](const float* v) { nms::live().space(v); }, [](uint64_t m) { nms::live().sea(m); }, [](const float* w, uint32_t n) { nms::live().waves({reinterpret_cast<const nms::Wave*>(w), n}); }, nms::shown, [] { nms::Drawing::get().settle(); },
        [](NmsHeadset* to) { nms::Headset* const h = nms::Headset::get(); return int(h && h->next(to)); },
        [](int hand, float how_much, float hz, float seconds) { if (nms::Headset* const h = nms::Headset::get()) h->shake(hand, how_much, hz, seconds); }, nms::submitted, nms::sound_open, nms::sound_put, nms::sound_waiting, [] { return int(nms::live().theirs()); }, [](const char* what, float how) { nms::live().dev(what, how); }, [](float ms) { nms::live().beside(ms); }};
    return &all;
}
