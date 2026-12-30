#pragma once

// A capture's buffers and pictures, made on the card as they are asked for; and a headset's two eyes in place of the game's one camera.

#include "render/formats.h"
#include "render/math3d.h"
#include "render/scene_renderer.h"
#include "render/simplify.h"
#include "scene/holes.h"
#include "render/weld.h"
#include "scene/capture.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <tuple>

namespace nms {

class Loaded : public Resources {
public:
    Loaded(SDL_GPUDevice* device, const Capture& capture) : device_(device), capture_(capture) {}
    // What was asked for so far, for tools/quest/pack.py: a capture has much that is not drawn.
    void list(const char* file) const {
        std::FILE* const out = std::fopen(file, "w");
        if (!out) return;
        for (const auto& [w, b] : buffers_) std::fprintf(out, "buffer %llu\n", static_cast<unsigned long long>(w));
        for (const auto& [w, t] : textures_) std::fprintf(out, "image %llu\n", static_cast<unsigned long long>(w));
        std::fclose(out);
    }
    ~Loaded() override {
        for (const auto& [w, b] : buffers_) if (b) SDL_ReleaseGPUBuffer(device_, b);
        for (const auto& [w, t] : textures_) if (t.texture) SDL_ReleaseGPUTexture(device_, t.texture);
    }
    SDL_GPUBuffer* buffer(std::uint64_t which) override {
        const auto [i, is_new] = buffers_.try_emplace(which);
        if (!is_new) return i->second;
        const auto bytes = capture_.buffer(which);
        if (bytes.empty()) return nullptr;
        return i->second = make(bytes);
    }
    Shared shared(const Item& i) override {
        const auto [s, is_new] = shared_.try_emplace({i.mesh.vertices, i.count});
        if (!is_new) return s->second;
        const auto bytes = capture_.buffer(i.mesh.vertices);
        if (bytes.size() < std::size_t(i.count) * 24) return s->second;
        const auto w = gt3r::render::welded(bytes.first(std::size_t(i.count) * 24), 24, 16, 20);
        const bool wide = s->second.wide = w.vertices.size() / 24 > 65535;
        const std::vector<std::uint16_t> narrow(w.indices.begin(), w.indices.end());
        const auto indices = wide ? std::as_bytes(std::span(w.indices)) : std::as_bytes(std::span(narrow));
        Pool& p = pools_[wide];
        if (p.vertices_used + w.vertices.size() > p.room || p.indices_used + indices.size() > p.room || !p.vertices) {
            p = {nullptr, nullptr, std::max({std::size_t(1) << 24, w.vertices.size(), indices.size()}), 0, 0};
            const std::uint64_t name = ~(std::uint64_t(1) << 40) - 2 * shared_.size(); // (no buffers of the game's)
            buffers_[name] = p.vertices = make({}, p.room), buffers_[name - 1] = p.indices = make({}, p.room);
        }
        s->second.vertices = p.vertices, s->second.indices = p.indices;
        s->second.first_vertex = std::int32_t(p.vertices_used / 24), s->second.first_index = std::uint32_t(p.indices_used / (wide ? 4 : 2));
        write(p.vertices, p.vertices_used, w.vertices), write(p.indices, p.indices_used, indices);
        p.vertices_used += w.vertices.size(), p.indices_used += (indices.size() + 3) & ~std::size_t(3);
        return s->second;
    }
    Simpler simpler(const Item& i, int across) override {
        const auto [s, is_new] = simpler_.try_emplace({i.mesh.places, i.mesh.indices, i.count, across});
        if (!is_new) return s->second;
        auto [shape, first] = shapes_.try_emplace({i.mesh.places, i.mesh.indices, i.count});
        if (first) shape->second = capture_.shape(i);
        if (shape->second.triangles.empty()) return s->second;
        const auto t = gt3r::render::simplified(shape->second.points, shape->second.triangles, 2 * shape->second.radius / float(across));
        if (t.size() * 5 > shape->second.triangles.size() * 4) return s->second; // (not worth it)
        s->second = {nullptr, std::uint32_t(t.size()), true};
        if (t.empty()) return s->second;
        const std::vector<std::uint16_t> narrow(t.begin(), t.end());
        const auto bytes = i.wide ? std::as_bytes(std::span(t)) : std::as_bytes(std::span(narrow));
        const std::uint64_t name = ~std::uint64_t(simpler_.size()); // (no buffer of the game's)
        buffers_[name] = s->second.indices = make(bytes);
        return s->second;
    }
    Texture texture(std::uint64_t which) override {
        const auto [i, is_new] = textures_.try_emplace(which);
        if (!is_new || !which) return i->second;
        const Picture p = capture_.picture(which);
        const Format f = format_of(p.format);
        if (p.bytes.empty() || !f.bytes) {
            std::printf("  picture %llx is missing (format %u, %ux%u, %u layers)\n", static_cast<unsigned long long>(which), p.format, p.width, p.height, p.layers);
            return i->second;
        }
        const SDL_GPUTextureCreateInfo info{p.depth > 1 ? SDL_GPU_TEXTURETYPE_3D : SDL_GPU_TEXTURETYPE_2D_ARRAY, f.format, SDL_GPU_TEXTUREUSAGE_SAMPLER, p.width, p.height, p.depth > 1 ? p.depth : p.layers, p.levels, SDL_GPU_SAMPLECOUNT_1, 0};
        i->second = {SDL_CreateGPUTexture(device_, &info), !has_holes(p.format, p.width, p.height, p.bytes)};
        if (!i->second.texture) throw std::runtime_error(std::string("cannot make a picture: ") + SDL_GetError()); // (the card's memory, most likely)
        upload(p.bytes, [&](SDL_GPUCopyPass* copy, SDL_GPUTransferBuffer* up) {
            std::size_t at = 0;
            for (Uint32 level = 0; level < p.levels; level++) {
                const Uint32 w = std::max(p.width >> level, 1u), h = std::max(p.height >> level, 1u), deep = std::max(p.depth >> level, 1u);
                const std::size_t size = std::size_t((w + f.block - 1) / f.block) * ((h + f.block - 1) / f.block) * f.bytes * deep;
                at = (at + 15) & ~std::size_t(15);
                for (Uint32 layer = 0; layer < p.layers; layer++, at += size) {
                    if (at + size > p.bytes.size()) return;
                    const SDL_GPUTextureTransferInfo from{up, Uint32(at), 0, 0};
                    const SDL_GPUTextureRegion to{i->second.texture, level, layer, 0, 0, 0, w, h, deep};
                    SDL_UploadToGPUTexture(copy, &from, &to, false);
                }
            }
        });
        return i->second;
    }

private:
    SDL_GPUBuffer* make(std::span<const std::byte> bytes, std::size_t room = 0) {
        const SDL_GPUBufferCreateInfo info{SDL_GPU_BUFFERUSAGE_VERTEX | SDL_GPU_BUFFERUSAGE_INDEX | SDL_GPU_BUFFERUSAGE_INDIRECT | SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, Uint32(std::max(bytes.size(), room)), 0};
        SDL_GPUBuffer* const b = SDL_CreateGPUBuffer(device_, &info);
        if (!b) throw std::runtime_error(std::string("cannot make a buffer: ") + SDL_GetError());
        if (!bytes.empty()) write(b, 0, bytes);
        return b;
    }
    void write(SDL_GPUBuffer* b, std::size_t at, std::span<const std::byte> bytes) {
        upload(bytes, [&](SDL_GPUCopyPass* copy, SDL_GPUTransferBuffer* up) {
            const SDL_GPUTransferBufferLocation from{up, 0};
            const SDL_GPUBufferRegion to{b, Uint32(at), Uint32(bytes.size())};
            SDL_UploadToGPUBuffer(copy, &from, &to, false);
        });
    }
    template <class F> void upload(std::span<const std::byte> bytes, const F& work) {
        const SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, Uint32(bytes.size()), 0};
        SDL_GPUTransferBuffer* const up = SDL_CreateGPUTransferBuffer(device_, &info);
        std::memcpy(SDL_MapGPUTransferBuffer(device_, up, false), bytes.data(), bytes.size());
        SDL_UnmapGPUTransferBuffer(device_, up);
        SDL_GPUCommandBuffer* const cmd = SDL_AcquireGPUCommandBuffer(device_);
        SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
        work(copy, up);
        SDL_EndGPUCopyPass(copy);
        SDL_SubmitGPUCommandBuffer(cmd);
        SDL_ReleaseGPUTransferBuffer(device_, up);
    }
    struct Pool { SDL_GPUBuffer *vertices = nullptr, *indices = nullptr; std::size_t room = 0, vertices_used = 0, indices_used = 0; } pools_[2]; // the ground's, with short indices and with wide ones
    SDL_GPUDevice* device_;
    const Capture& capture_;
    std::unordered_map<std::uint64_t, SDL_GPUBuffer*> buffers_;
    std::unordered_map<std::uint64_t, Texture> textures_;
    std::map<std::tuple<std::uint64_t, std::uint64_t, std::uint32_t, int>, Simpler> simpler_;
    std::map<std::tuple<std::uint64_t, std::uint64_t, std::uint32_t>, Capture::Shape> shapes_;
    std::map<std::pair<std::uint64_t, std::uint32_t>, Shared> shared_;
};

// An eye: where it is and how it is turned, from the camera's place and turn (y up, looking along -z); how far it sees, as tangents (left and down below 0).
struct EyeLook { gt3r::render::Mat4 pose; float left = -1.376f, right = 0.839f, down = -1.428f, up = 0.966f; }; // (about a Quest 3's left one)

inline View seen_by(const View& camera, const EyeLook& e) {
    View v;
    v.view = (gt3r::render::inverse(e.pose) * gt3r::render::Mat4::from(camera.view)).m;
    // As the game's: the depth reversed, without an end, and as near.
    v.projection = {2 / (e.right - e.left), 0, 0, 0, 0, 2 / (e.up - e.down), 0, 0, (e.right + e.left) / (e.right - e.left), (e.up + e.down) / (e.up - e.down), camera.projection[10], -1, 0, 0, camera.projection[14], 0};
    return v;
}

// Cuts by their names: shadow-plants, shadow-turns, shadow-size=<n>, lean, depth-first, nearest-first, dark, small=<pixels>, detail=<pixels>, lens; quest: all but shadow-plants, and after it <name>=0 takes one back (not lean).
inline Cuts cuts_of(std::string names) {
    Cuts c;
    names += ",";
    for (std::size_t at; (at = names.find(',')) != std::string::npos; names.erase(0, at + 1)) {
        const std::string n = names.substr(0, at);
        const bool all = n == "quest";
        if (n == "shadow-plants") c.shadow_plants = true;
        if (all || n == "shadow-turns") c.shadow_turns = true;
        if (n == "lens=0") { c.lens = false; continue; }
        if (n == "depth-first=0") { c.depth_first = false; continue; }
        if (all || n == "nearest-first") c.lean = c.depth_first = c.nearest_first = true;
        if (all || n == "dark") c.lean = c.dark = true;
        if (n == "dark=0") { c.dark = false; continue; }
        if (n == "combine=0") { c.combine = false; continue; }
        if (n == "moving-parts=0") { c.moving_parts = false; continue; }
        if (n == "nearest-first=0") { c.nearest_first = false; continue; }
        if (n == "shadow-turns=0") { c.shadow_turns = false; continue; }
        if (all) c.lens = true;
        if (all || n == "lean" || n == "depth-first") c.lean = true;
        if (all || n == "depth-first") c.depth_first = true;
        if (all) c.shadow_size = 1024;
        if (all) c.small = 8, c.detail = 1;
        if (n.starts_with("fovea-shown=")) { c.fovea_shown = std::clamp(std::stoi(n.substr(12)), 0, 3); continue; }
        if (n.starts_with("fovea=")) { c.fovea = std::clamp(std::stoi(n.substr(6)), 0, 3); continue; }
        if (n.starts_with("detail=")) { c.detail = std::stof(n.substr(7)); continue; }
        if (n.starts_with("small=")) c.small = std::stof(n.substr(6));
        else if (n.starts_with("shadow-size=")) c.shadow_size = std::clamp(std::stoi(n.substr(12)), 256, 4096);
        else if (!n.empty() && !all && n != "shadow-plants" && n != "shadow-turns" && n != "lean" && n != "depth-first" && n != "nearest-first" && n != "dark") throw std::runtime_error("no such cut: " + n);
    }
    return c;
}

// Some of a still scene's things made to sway, to try what moves by itself: the largest on the screen of those neither tiny nor wide.
class Swaying {
public:
    Swaying(nms::Scene& scene, int how_many) {
        const auto eye = nms::SceneRenderer::views(scene).eye[0];
        std::vector<std::pair<float, std::size_t>> all;
        for (std::size_t k = 0; k < scene.meshes.size(); k++) {
            const nms::Item& i = scene.meshes[k];
            const float x = i.world[12] - eye.x, y = i.world[13] - eye.y, z = i.world[14] - eye.z, away = std::sqrt(x * x + y * y + z * z);
            const auto& v = scene.view.view;
            if (i.way == nms::Item::Solid && !i.bone_rows && i.radius > 0.3f && i.radius < 6 && away > 4 && -(v[2] * x + v[6] * y + v[10] * z) > 0.75f * away) all.push_back({-i.radius / away, k});
        }
        std::ranges::sort(all);
        for (std::size_t k = 0; k < all.size() && k < std::size_t(how_many); k++) which_.push_back({all[k].second, scene.meshes[all[k].second].world});
    }
    void step(nms::Scene& scene, int frame) {
        for (const auto& [k, at] : which_) for (const int before : {1, 0}) {
            auto& to = before ? scene.meshes[k].was : scene.meshes[k].world;
            to = at;
            for (std::size_t c = 0; c < 3; c++) to[12 + c] += scene.meshes[k].radius * 0.5f * std::sin(float(frame - before) * 0.2f + float(c));
        }
    }
    std::size_t count() const { return which_.size(); }
private:
    std::vector<std::pair<std::size_t, std::array<float, 16>>> which_;
};

} // namespace nms
