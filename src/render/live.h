#pragma once

// The engine's frame as it draws it: its lists read on its own threads, then drawn by our renderer from the game's own buffers and images.

#include "render/learned.h"
#include "render/render.h"
#include "render/scene_renderer.h"

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <unordered_set>

namespace gt3r::render { class Temporal; }

namespace nms {

bool vr(); // NMS_VR: the game draws for a headset

class Live : Resources {
public:
    Live();
    ~Live() override;
    void made(std::uint64_t handle, const VkBufferCreateInfo* buffer, const VkImageCreateInfo* image);
    void gone(std::uint64_t handle); // waits while a frame of ours is drawn
    bool wants(int kind, const char* context) const;
    void list(int kind, const char* context, Address call, std::span<const NmsEntry> entries);

    void space(const float* values);

    // What the lists since the last time hold, drawn into `target`; false: nothing, and `cmd` is as it was. Then `cmd` is to be
    // submitted, and waited for, by finish() or otherwise, and done() called: until then nothing the game has is destroyed.
    bool draw(SDL_GPUCommandBuffer*& cmd, SDL_GPUTexture* target, int width, int height, int shown_w, int shown_h);
    void finish(SDL_GPUCommandBuffer* cmd);
    void done();

private:
    struct Thing { std::uint32_t size = 0; VkImageCreateInfo image{}; bool is_image = false, tried = false; SDL_GPUBuffer* buffer = nullptr; SDL_GPUTexture* texture = nullptr; };
    SDL_GPUBuffer* buffer(std::uint64_t which) override;
    Texture texture(std::uint64_t which) override;
    Simpler simpler(const Item& mesh, int across) override { return learned_->simpler(mesh, across); }
    Shared shared(const Item& piece) override { return learned_->shared(piece); }
    void learn(Scene& scene); // how large its things are, and which pictures have holes: what is known, and to ask for the rest
    std::uint32_t began_ = 0; // the first frame drawn after one that was not
    void find_passes();
    void check_counts(Scene& scene);

    std::mutex drawing_, things_lock_, next_lock_;
    std::unordered_map<std::uint64_t, Thing> things_;
    Scene next_;
    Sunlight sun_;
    Space space_;
    Address of_frame_ = 0;
    View eyes_views_[2]{}; // with NMS_VR
    int eyes_known_ = 0;   // bits: which of them this frame's lists had
    std::map<std::string, Address> passes_; // materials that hold the sky's numbers, by name
    int looked_ = 0;                        // frames until they may be looked for again
    std::unique_ptr<Learned> learned_;
    std::unordered_set<std::uint64_t> colors_; // the pictures that may have holes, of this frame's materials
    std::unique_ptr<SceneRenderer> renderer_;
    int eyes_ = 1; // NMS_EYES=2: as for a headset, the left eye shown
    SDL_GPUTexture* both_ = nullptr;
    std::unique_ptr<gt3r::render::Temporal> temporal_;
    int w_ = 0, h_ = 0;
    std::uint32_t frame_ = 0, last_ = 0;
    bool failed_ = false;
    std::atomic<std::uint64_t> reading_{0}, waited_{0}, drawing_time_{0};
    std::uint64_t card_ = 0; // with NMS_TIMES: what ours took on the card, ns, and for how many frames
    unsigned card_count_ = 0;
    // ns, since the last report
};
Live& live();

} // namespace nms
