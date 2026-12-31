#pragma once

// The engine's frame as it draws it: its lists read on its own threads, then drawn by our renderer from the game's own buffers and images.

#include "render/dynamic_resolution.h"
#include "render/galaxy.h"
#include "render/gpu_timer.h"
#include "render/learned.h"
#include "render/panels.h"
#include "render/render.h"
#include "render/scene_renderer.h"

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <unordered_set>

namespace gt3r::render { class Temporal; }

namespace nms {

class Headset;
bool vr(); // NMS_VR: the game draws for a headset

class Live : Resources {
public:
    Live();
    ~Live() override;
    void made(std::uint64_t handle, const VkBufferCreateInfo* buffer, const VkImageCreateInfo* image);
    void filled(std::uint64_t image, std::uint32_t level); // the game copies into it
    Address asks(unsigned which) const { return asks_[which]; } // a texture, or a material whose textures, are wanted beside those of the lists, or 0
    void gone(std::uint64_t handle); // waits while a frame of ours is drawn
    bool wants(int kind, const char* context, Address call) const;
    void list(int kind, const char* context, Address call, std::span<const NmsEntry> entries);

    void space(const float* values);

    // What the lists since the last time hold, drawn into `target`; false: nothing, and `cmd` is as it was. Then `cmd` is to be
    // submitted, and waited for, by finish() or otherwise, and done() called: until then nothing the game has is destroyed.
    struct Goal {
        SDL_GPUTexture* target; // with vr() of two layers, an eye each
        SDL_GPUTextureFormat format;
        int width, height, shown_w, shown_h; // as drawn, and `target`'s
        Headset* headset;                    // or null: the eyes are the game's
    };
    // The first half, on the game's thread as it shows a frame: takes the lists, and all that is read from its memory; waits for the card to be done with the frame before.
    struct Frame {
        Scene scene;
        Sunlight sun;
        std::array<View, 2> there{};
        std::optional<Sky> sky; // when it is time for it
        Effects laid;
        bool world = false;
    };
    Frame take();
    bool draw(SDL_GPUCommandBuffer*& cmd, const Goal& goal, Frame&& frame);
    SDL_GPUTexture* picture(std::uint64_t image) { return texture(image).texture; }
    void finish(SDL_GPUCommandBuffer* cmd); // submits; the card may still be at it when this returns: the next take() waits for it, and gone() for what it uses
    void done();

private:
    SDL_GPUFence* under_way_ = nullptr; // of the frame before, with drawing_ held
    void wait();
    // How large the eyes are drawn, of the headset's own size a side, so that frames keep up: from NMS_MOST (1) down to NMS_LEAST (0.5); both the same: always so.
    gt3r::render::DynamicResolution size_;
    gt3r::render::GpuTimer timer_;
    Uint64 last_scene_ = 0, waited_last_ = 0; // when the last frame of the world began, and for how long its thread waited for the card
    double card_last_ = 0;                    // what our last picture that is known took it, ms
    double beside_ = 0;                       // what the card does in a frame beside it, ms
    float sized(Headset* headset, bool first);
    static constexpr std::uint32_t kUnfilled = ~0u;
    struct Thing {
        std::uint32_t size = 0, least = kUnfilled, from = 0; // `least`: the largest level copied into; `from`: the first that `texture` has
        VkImageCreateInfo image{};
        std::uint32_t used = 0; // the last frame of ours that asked for it
        bool is_image = false, tried = false; SDL_GPUBuffer* buffer = nullptr; SDL_GPUTexture* texture = nullptr;
    };
    SDL_GPUBuffer* buffer(std::uint64_t which) override;
    Texture texture(std::uint64_t which) override;
    Simpler simpler(const Item& mesh, int across) override { return learned_->simpler(mesh, across); }
    Shared shared(const Item& piece) override { return learned_->shared(piece); }
    void learn(Scene& scene); // how large its things are, and which pictures have holes: what is known, and to ask for the rest
    std::uint32_t began_ = 0; // the first frame drawn after one that was not
    void draw_panels(SDL_GPUCommandBuffer* cmd, const Scene& scene, const Goal& goal, bool alone, const Effects* effects = nullptr, SDL_GPUTexture* before = nullptr); // the display and the menus, over what is in its target, or alone
    void find_passes();
    void check_counts(Scene& scene);

    std::mutex drawing_, things_lock_, next_lock_;
    std::unordered_map<std::uint64_t, Thing> things_;
    std::unordered_set<std::uint64_t> lost_; // gone since the last take(): not to be found by the frame that has them
    Scene next_;
    Sunlight sun_;
    Space space_;
    Address of_frame_ = 0;
    View eyes_views_[2]{}; // with NMS_VR
    int eyes_known_ = 0;   // bits: which of them this frame's lists had
    std::array<View, 2> eyes_there_{}; // the engine's own record of them, with the display's list
    std::unique_ptr<Panels> panels_;
    Effects effects(const Sunlight& sun, float time);
    std::array<std::atomic<Address>, NMS_ASKS> asks_{}; // the effects'; the noises of the clouds and the ground
    SDL_GPUTexture* before_ = nullptr; // the picture without its effects, while they need it
    void color_galaxy(Galaxy& galaxy);
    std::unique_ptr<GalaxyPicture> galaxy_; // while it is shown
    int galaxy_w_ = 0, galaxy_h_ = 0;
    Address graded_ = 0;
    int panels_w_ = 0, panels_h_ = 0, panels_said_ = -1;
    SDL_GPUTextureFormat panels_format_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    std::map<std::string, Address> passes_; // materials that hold the sky's numbers, by name
    int looked_ = 0;                        // frames until they may be looked for again
    std::unique_ptr<Learned> learned_;
    std::unordered_set<std::uint64_t> colors_; // the pictures that may have holes, of this frame's materials
    std::unique_ptr<SceneRenderer> renderer_;
    int eyes_ = 1; // NMS_EYES=2: as for a headset, the left eye shown
    SDL_GPUTexture* both_ = nullptr;
    std::unique_ptr<gt3r::render::Temporal> temporal_;
    int w_ = 0, h_ = 0;
    SDL_GPUTextureFormat format_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    std::uint32_t frame_ = 0, last_ = 0;
    bool failed_ = false;
    std::atomic<std::uint64_t> reading_{0}, waited_{0}, drawing_time_{0};
    std::uint64_t card_ = 0; // with NMS_TIMES: what ours took on the card, ns, and for how many frames
    unsigned card_count_ = 0;
    // ns, since the last report
};
Live& live();

} // namespace nms
