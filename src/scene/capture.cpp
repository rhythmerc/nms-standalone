#include "scene/capture.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace nms {

Capture::Capture(const char* file) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error(std::string("cannot open ") + file);
    file_.resize(std::size_t(in.tellg()));
    in.seekg(0).read(reinterpret_cast<char*>(file_.data()), std::streamsize(file_.size()));
    const std::span<const std::byte> all(file_);
    // (Longer pieces of the same memory win: a mesh's is written whole, and in part where something points to it.)
    const auto keep = [&](Address at, std::span<const std::byte> b) { auto& m = memory_[at]; if (b.size() > m.size()) m = b; };
    for (std::size_t p = 0; p + 24 <= all.size();) {
        char tag[9]{};
        std::uint64_t what, size;
        std::memcpy(tag, &all[p], 8), std::memcpy(&what, &all[p + 8], 8), std::memcpy(&size, &all[p + 16], 8);
        p += 24;
        if (size > all.size() - p) break;
        const auto b = all.subspan(p, size);
        p += size;
        const std::string_view t(tag);
        const auto u32 = [&](std::size_t at) { std::uint32_t v; std::memcpy(&v, &b[at], 4); return v; };
        const auto u64 = [&](std::size_t at) { std::uint64_t v; std::memcpy(&v, &b[at], 8); return v; };
        if (t == "call") {
            Call c;
            c.list.context.assign(reinterpret_cast<const char*>(b.data()), strnlen(reinterpret_cast<const char*>(b.data()), 32));
            c.list.ground = u64(48) == 0x1419e2c60, c.at = u64(56);
            calls_.push_back(std::move(c));
        } else if (t == "state") { // (a call's memory is used again by the next: only the views are wanted)
            memory_[what] = b;
            calls_.back().at = calls_.size() - 1;
            views_[calls_.size() - 1] = view_of(*this, what);
            memory_.erase(what);
        } else if (t == "extra") {
            memory_.emplace(what + 0x1000000000000000ull, b); // (its piece, looked up below)
        } else if (t == "entry") calls_.back().list.entries.push_back(what), keep(what, b);
        else if (t == "buffers") calls_.back().buffers.push_back({u64(0), u64(8), u64(16)});
        else if (t == "bound") calls_.back().constants = b;
        else if (t == "memory" || t == "geometry") keep(what, b);
        else if (t == "buffer") buffers_[what] = b;
        else if (t == "image") pictures_[what] = {u32(0), u32(4), u32(8), u32(12), u32(16), {}};
        else if (t == "pixels") pictures_[what].bytes = b;
    }
}

bool Capture::read(Address at, void* to, std::size_t size) const {
    auto i = memory_.upper_bound(at);
    for (int back = 0; back < 64 && i != memory_.begin(); back++) { // (pieces overlap)
        --i;
        if (at - i->first + size <= i->second.size()) { std::memcpy(to, i->second.data() + (at - i->first), size); return true; }
    }
    return false;
}

std::span<const std::byte> Capture::buffer(std::uint64_t which) const { const auto i = buffers_.find(which); return i == buffers_.end() ? std::span<const std::byte>{} : i->second; }
Picture Capture::picture(std::uint64_t which) const { const auto i = pictures_.find(which); return i == pictures_.end() ? Picture{} : i->second; }

Scene Capture::scene() const {
    Scene s;
    std::unordered_map<std::uint64_t, bool> there; // (the ground's lists have pieces in common)
    for (const Call& c : calls_) {
        const View v = views_.at(c.at);
        if (c.list.context == "SHADOW_FADE") s.sun = {v.view[2], v.view[6], v.view[10]}; // (its camera looks along the light)
        if (!wanted(c.list)) continue;
        s.view = v;
        for (std::size_t k = 0; k < c.list.entries.size() && k < c.buffers.size(); k++) {
            const Address e = c.list.entries[k];
            const Buffers& b = c.buffers[k];
            Item i;
            if (c.list.ground) {
                if (!there.emplace(b.vertices, true).second) continue;
                i = ground_item(*this, e, b.vertices);
                i.count = std::uint32_t(buffer(b.vertices).size() / 24);
                if (const auto piece = get<Address>(e + 0x1000000000000000ull)) if (const auto n = get<std::uint32_t>(piece + 0x50)) i.count = std::min(i.count, n);
                if (!s.ground.known) s.ground = ground_of(c.constants, i);
            } else {
                Mesh m{b.vertices, b.places, b.indices, 0, 0};
                if (!b.vertices || !b.places || !b.indices || !mesh_layout(*this, e, m)) continue;
                i = mesh_item(*this, e, m);
            }
            if (!s.materials.contains(i.material)) s.materials[i.material] = material_of(*this, i.material);
            (c.list.ground ? s.grounds : s.meshes).push_back(i);
        }
    }
    return s;
}

} // namespace nms
