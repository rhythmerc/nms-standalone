#pragma once

// What is hidden behind what was drawn: a coarse picture, for each eye, of how far off the farthest thing in each of its cells is (shaders/behind.comp), made of every frame's depth.
// Of plants the next frame's list leaves out those that are farther off in all of the cells they cover (shaders/plants.comp); of objects and ground the one after that, here, before
// anything is drawn of them. Who moves sees a little round an edge that the picture was not made from: it is taken as wider by as many cells as that can be.

#include "render/math3d.h"

#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstdint>

namespace nms {

class Behind {
public:
    static constexpr int kSide = 64; // cells, a side, of an eye's view
    struct Eye { gt3r::render::Mat4 projection, view; gt3r::render::Vec3 at; }; // how the depth is seen; at: the eye's place
    Behind(SDL_GPUDevice* device, int eyes); // throws std::runtime_error
    ~Behind();
    Behind(const Behind&) = delete;
    Behind& operator=(const Behind&) = delete;
    // At a frame's start, of the last one's depth: `part` of `depth`, width x height (reversed, without an end).
    void make(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* depth, int width, int height, const SDL_Rect& part, const Eye* eyes);
    // Before that: has the picture of the last frame that the card is done with. `eyes`: where they are now; under_way: how many frames it still works on.
    void begin(const gt3r::render::Vec3* eyes, std::size_t under_way);
    // Whether no eye can see anything of a ball. `mine`: bits, the eyes in whose view it may be at all.
    bool hides(const gt3r::render::Vec3& at, float radius, unsigned mine) const;
    void shifted(const gt3r::render::Mat4& back); // the world's origin moved
    void restart() { known_ = false, frames_ = 0; }

    struct Block { gt3r::render::Mat4 view[2]; std::array<std::array<float, 4>, 2> projection; std::array<float, 4> how; }; // plants.comp; how: cells more round each, is there one, eyes
    Block block(const gt3r::render::Vec3* eyes) const; // for the last frame's
    SDL_GPUBuffer* cells() const { return cells_; }

private:
    struct Made { std::array<Eye, 2> eyes; };
    static constexpr std::size_t kKept = 4;
    static float wider(const Made& then, const gt3r::render::Vec3* now, int eyes);
    SDL_GPUDevice* device_;
    int eyes_;
    std::uint64_t frames_ = 0; // made so far
    bool known_ = false;
    float wider_ = 0;
    std::array<Made, kKept> made_{};
    std::array<SDL_GPUTransferBuffer*, kKept> back_{};
    std::array<float, 2 * kSide * kSide> far_{}; // of the frame `of_`
    Made of_{};
    SDL_GPUBuffer* cells_ = nullptr;
    SDL_GPUComputePipeline* pipeline_ = nullptr;
    SDL_GPUSampler* nearest_ = nullptr;
};

} // namespace nms
