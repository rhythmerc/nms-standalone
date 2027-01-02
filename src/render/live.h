#pragma once

// The engine's frame as it draws it: its lists read on its own threads, then drawn by our renderer from the game's own buffers and images.

#include "render/dynamic_resolution.h"
#include "render/galaxy.h"
#include "render/gpu_timer.h"
#include "render/learned.h"
#include "render/panels.h"
#include "render/render.h"
#include "render/scene_renderer.h"
#include "render/tags.h"

#include <cmath>
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <thread>
#include <unordered_map>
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

    bool first() const { return first_; }
    void beside(float ms) { beside_ = beside_ + (std::min(ms, 14.f) - beside_) / 8; } // each frame, what the card did for the game itself (no more than half a frame: with a slower game than that a smaller picture is no help)
    void space(const float* values);
    void sea(Address material);
    void waves(std::span<const Wave> waves);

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
        std::vector<Globe> globes;
        std::vector<Ring> rings;
        Effects laid;
        gt3r::render::Vec3 shift{}; // how far the world's origin moved since the last one
        bool world = false;
    };
    Frame take();
    bool draw(SDL_GPUCommandBuffer*& cmd, const Goal& goal, Frame&& frame);
    SDL_GPUTexture* picture(std::uint64_t image) { return texture(image).texture; }
    void finish(SDL_GPUCommandBuffer* cmd); // submits; the card may still be at it when this returns: the next take() waits for it, and gone() for what it uses
    void done();
    bool theirs() const { return theirs_; } // the game draws the world, and its picture is shown
    void dev(const char* what, float how); // a setting of the panel's by name, from any thread: apply() has them
    void tag() { tag_wanted_ = true; }     // drops one (tags.h) at the next frame
    const char* tag_picture();             // where that frame's picture goes, or null
    void controls(); // the developer's panel's widgets (dev_panel.h)

private:
    // The pictures the card may still be at, the oldest first, with drawing_ held. As the next is taken only the one before the last must be done: the card has the last to do while the
    // next is recorded, and is not idle meanwhile. (What the game keeps for each frame it writes again after three.)
    std::deque<SDL_GPUFence*> under_way_;
    std::uint32_t submitted_ = 0; // how many there were
    void wait(std::size_t keep = 0);
    // How large the eyes are drawn, of the headset's own size a side, so that frames keep up: from NMS_MOST (1) down to NMS_LEAST (0.5); both the same: always so.
    gt3r::render::DynamicResolution size_;
    gt3r::render::GpuTimer timer_;
    Uint64 last_scene_ = 0; // when the last frame of the world began
    std::atomic<bool> first_{false};          // the thread that draws comes before the game's jobs (runtime: rank_frames)
    std::atomic<float> beside_{0};            // what the card does in a frame beside it, for the game, ms
    float sized(Headset* headset, bool first);
    // What the developer's panel sets (controls()), and what it shows; both on the thread that draws.
    struct Dev {
        enum Shown { All120, All100 };
        int shown = [] { const char* const v = std::getenv("NMS_DEV"); return v && std::atoi(v) == 100 ? All100 : All120; }(); // (100: to compare with)
        int samples = 1; // instead of the upscaler; 1: that
        bool behind = true; // what is hidden is not drawn (Cuts::behind)
        bool sway = true, thin = true, evenly = true, blue = true; // (SceneRenderer::Dots)
        bool fixed = false, panels = true, body = true, effects = true, lens = true;
        float size = 0.5f; // drawn, while `fixed`
        float nook = -1, nook_around = -1, grass = -1, grass_from = -1; // as Cuts has them; less than 0: what the cuts say
        int nook_ground = -1;
        std::uint32_t without = 0;
        int drawn_w = 0, drawn_h = 0, shown_w = 0, shown_h = 0;
        float card = 0; // ms, smoothed
        std::array<float, 180> frames{};
        std::size_t at = 0;
    } dev_;
    static bool switches(); // NMS_SWITCH: the game's own pictures have their memory, so that it can draw at any time
    std::atomic<bool> theirs_{std::getenv("NMS_GAME_DRAWS") != nullptr}, tag_wanted_{false};
    std::string tag_, tag_seen_; // the last one's folder, and its picture's
    bool tagged_ = false;        // the picture is still to be made
    std::vector<std::pair<std::string, float>> asked_; // dev()'s, with next_lock_
    int torch_held_ = -1;
    Going going_;
    void apply(const View& view); // at a frame of the world's
    // NMS_TUNE=<file>, read again whenever it changes: settings to measure in the running game, a line each, 150 frames long, 40 of them before it counts: size=0.5 cuts=quest,dark=0
    // up=<name>: the upscaler's pass by <name>.still.spv and <name>.moves.spv in the folder `up` beside that file (tools/render/upscaler_steps.py)
    // dots=<SceneRenderer::Dots> without=shadows,glow lens=0 parts (each part of the frame by itself), wait=600 (so many frames before). After the last all is as it was.
    struct Tune {
        struct Line { std::string text, cuts, up; float size = 0, shown = 1; std::uint32_t without = 0; int dots = -1; bool lens = true, parts = false, panels = true, effects = true, body = true; int wait = 0; };
        std::vector<Line> lines;
        std::size_t at = 0;
        int frames = 0;            // of this line
        std::uint32_t counts = 0;  // the first frame that does
        std::int64_t changed = 0;  // the file
        Uint64 from = 0;           // when that frame began
        double ms = 0;
        int n = 0;
        std::vector<std::pair<std::string, std::pair<double, int>>> by_part;
        // "mixed=<rounds>" alone on the first line: the lines in turns of eight frames each, so that what goes on in the scene is the same for all.
        int rounds = 0;
        std::array<int, 64> whose{}; // by a frame's number: which line counts it, or -1
        std::vector<std::vector<float>> each;
    } tune_;
    const Tune::Line* tune(); // at a frame's begin
    std::string up_; // whose shaders the upscaler has: Tune::Line::up
    void use_upscaler(const std::string& name);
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
    void learn(Scene& scene, const std::array<float, 3>* planet); // how large its things are, and which pictures have holes: what is known, and to ask for the rest
    std::uint32_t began_ = 0; // the first frame drawn after one that was not
    void draw_panels(SDL_GPUCommandBuffer* cmd, const Scene& scene, const Goal& goal, bool alone, const Effects* effects = nullptr, SDL_GPUTexture* before = nullptr); // the display and the menus, over what is in its target, or alone
    void make_panels(const Goal& goal, int eyes);
    void find_passes();
    void rims(std::vector<Globe>& globes);
    void check_counts(Scene& scene);

    std::mutex drawing_, things_lock_, next_lock_;
    std::unordered_map<std::uint64_t, Thing> things_;
    std::unordered_set<std::uint64_t> lost_; // gone since the last take(): not to be found by the frame that has them
    Scene next_;
    Sunlight sun_;
    Space space_;
    std::vector<Wave> waves_;
    // The game's clock goes on by how long its last frame took to make, 20 to 36 ms on the headset, but what is drawn is shown every 27.8: waves and wind moved in jerks. This goes on evenly, and keeps to the game's.
    struct Even {
        double now = -1, step = 0;
        float last = -1;
        float at(float game) {
            const double more = double(game) - double(last);
            last = game;
            if (now < 0 || more < 0 || more > 0.5 || std::abs(now - double(game)) > 0.25) return now = double(game), step = 0, game;
            if (more == 0) return float(now); // (it stands still)
            if (step == 0 || more > step * 1.7) step = step == 0 ? more : step, now += more; // (one was left out)
            else step += (more - step) * 0.05, now += step;
            now += (double(game) - now) * 0.04;
            return float(now);
        }
    } even_;
    std::uint32_t waves_seen_ = 0;
    std::array<std::pair<Address, int>, 8> seas_{}; // of the planets, and for how many frames more that counts
    Address of_frame_ = 0;
    View eyes_views_[2]{}; // with NMS_VR
    int eyes_known_ = 0;   // bits: which of them this frame's lists had
    std::array<View, 2> eyes_there_{}; // the engine's own record of them, with the display's list
    std::unique_ptr<Panels> panels_;
    Effects effects(const Sunlight& sun, float time);
    struct { std::uint32_t on = 0, there = 0; std::size_t fewest = ~std::size_t{}, most = 0; } torch_; // since it was last told
    void steady(Scene& scene);
    struct Casts { std::uint32_t last = 0, times = 0; };
    std::unordered_map<std::uint64_t, Casts> casts_; // by mesh: the last frame it was to cast a shadow in, and how many in a row
    std::uint32_t casting_ = 0;
    Effects effects_said_; // the last frame's, for NMS_TIMES
    std::array<std::atomic<Address>, NMS_ASKS> asks_{}; // the effects'; the noises of the clouds and the ground
    SDL_GPUTexture* before_ = nullptr; // the picture without its effects, while they need it
    void color_galaxy(Galaxy& galaxy);
    std::unique_ptr<GalaxyPicture> galaxy_; // while it is shown
    int galaxy_w_ = 0, galaxy_h_ = 0;
    void scan(Scan& to);
    struct { Address in = 0, from = 0, front = 0, inside = 0; int again = 0; } scan_; // where the game keeps these
    Address graded_ = 0;
    Address rims_ = 0;
    int rims_looked_ = 0;                   // frames until it may be looked for again
    int panels_w_ = 0, panels_h_ = 0, panels_said_ = -1;
    SDL_GPUTextureFormat panels_format_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    std::map<std::string, Address> passes_; // materials that hold the sky's numbers, by name
    std::unordered_map<Address, Globe> globes_; // by material, for some frames
    std::unordered_map<Address, Ring> rings_;
    int looked_ = 0;                        // frames until they may be looked for again
    std::unique_ptr<Learned> learned_;
    std::unordered_set<std::uint64_t> colors_; // the pictures that may have holes, of this frame's materials
    std::unique_ptr<SceneRenderer> renderer_;
    Cuts cuts_; // its
    int eyes_ = 1; // NMS_EYES=2: as for a headset, the left eye shown
    SDL_GPUTexture* both_ = nullptr;
    std::unique_ptr<gt3r::render::Temporal> temporal_;
    int w_ = 0, h_ = 0;
    SDL_GPUTextureFormat format_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    std::uint32_t frame_ = 0, last_ = 0;
    bool failed_ = false;
    std::atomic<std::thread::id> taker_; // who calls take()
    std::atomic<std::uint64_t> reading_{0}, waited_{0}, drawing_time_{0};
    std::uint64_t card_ = 0; // with NMS_TIMES: what ours took on the card, ns, and for how many frames
    unsigned card_count_ = 0;
    // ns, since the last report
};
Live& live();

} // namespace nms
