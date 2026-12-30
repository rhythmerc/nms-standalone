#include "scene/capture.h"

#include "scene/lamps.h"

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace nms {

Capture::Capture(const char* file) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error(std::string("cannot open ") + file);
    file_.resize(std::size_t(in.tellg()));
    in.seekg(0).read(reinterpret_cast<char*>(file_.data()), std::streamsize(file_.size()));
    if (file_.size() > 18 && file_[0] == std::byte{0x1f} && file_[1] == std::byte{0x8b}) { // packed (gzip, by tools/quest/pack.py): its size is in its last four bytes
        std::uint32_t size;
        std::memcpy(&size, &file_[file_.size() - 4], 4);
        file_ = std::vector<std::byte>(size);
        const gzFile packed = gzopen(file, "rb");
        std::size_t at = 0;
        for (int n = 1; packed && n > 0 && at < size; at += std::size_t(std::max(n, 0))) n = gzread(packed, &file_[at], unsigned(std::min<std::size_t>(size - at, 1u << 26)));
        if (packed) gzclose(packed);
        if (at != size) throw std::runtime_error(std::string("cannot unpack ") + file);
    }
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
            c.list.kind = u64(48) == 0x1419e2c60 ? List::Ground : u64(48) == 0x141988f70 ? List::ManyOfOne : u64(48) == 0x14195daf0 ? List::Stars : u64(48) == 0x14196f4b0 ? List::Particles : u64(48) == 0x1419c05d0 ? List::Emitters : List::Meshes, c.at = u64(56);
            calls_.push_back(std::move(c));
        } else if (t == "state") { // (a call's memory is used again by the next: only the views are wanted)
            memory_[what] = b;
            sunlight_from(*this, calls_.back().list.context, what, sunlight_);
            calls_.back().at = calls_.size() - 1;
            views_[calls_.size() - 1] = view_of(*this, what);
            of_frame_ = get<Address>(what + kOfFrame);
            memory_.erase(what);
        } else if (t == "extra") {
            memory_.emplace(what + 0x1000000000000000ull, b); // (its piece, looked up below)
        } else if (t == "entry") calls_.back().list.entries.push_back(what), keep(what, b);
        else if (t == "buffers") calls_.back().buffers.push_back({u64(0), u64(16), u64(8), {}});
        else if (t == "many") calls_.back().buffers.back().many = b;
        else if (t == "clock") std::memcpy(&clock_, b.data(), 4);
        else if (t == "space" && size == sizeof space_) std::memcpy(&space_, b.data(), size);
        else if (t == "pass") passes_[reinterpret_cast<const char*>(b.data())] = what;
        else if (t == "memory" || t == "geometry") keep(what, b);
        else if (t == "buffer") buffers_[what] = b;
        else if (t == "image") pictures_[what] = {u32(0), u32(4), u32(8), u32(12), u32(16), size > 28 ? std::max(u32(28), 1u) : 1u, {}};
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

// How far a mesh goes from its own middle: its corners are half floats, 16 bytes apart.
float Capture::radius(const Item& i) const {
    const auto indices = buffer(i.mesh.indices), places = buffer(i.mesh.places);
    const std::size_t each = i.wide ? 4 : 2;
    float most = 0;
    for (std::size_t k = 0; k < i.count && (k + 1) * each <= indices.size(); k++) {
        std::uint32_t at = 0;
        std::memcpy(&at, &indices[k * each], each);
        if ((at + std::size_t(1)) * 16 > places.size()) return 0;
        std::uint16_t h[3];
        std::memcpy(h, &places[at * std::size_t(16)], sizeof h);
        float d = 0;
        for (const std::uint16_t x : h) { const int e = x >> 10 & 31, m = x & 1023; const float v = e ? std::ldexp(float(m | 1024), e - 25) : std::ldexp(float(m), -24); d += v * v; }
        most = std::max(most, d);
    }
    const auto& w = i.world;
    float scale = 0;
    for (std::size_t c = 0; c < 3; c++) scale = std::max(scale, std::hypot(w[4 * c], w[4 * c + 1], w[4 * c + 2]));
    return std::sqrt(most) * scale;
}

Scene Capture::scene() const {
    Scene s;
    for (const Call& c : calls_) {
        if (!wanted(c.list)) continue;
        Scene part;
        for (std::size_t k = 0; k < c.list.entries.size() && k < c.buffers.size(); k++) {
            const Address e = c.list.entries[k];
            const Buffers& b = c.buffers[k];
            add_entry(*this, c.list.kind, e, get<Address>(e + 0x1000000000000000ull), b, std::uint32_t(buffer(b.vertices).size() / 24), part);
        }
        join(s, std::move(part), c.list, views_.at(c.at));
    }
    s.lamps = lamps_of(*this, of_frame_);
    s.time = clock_;
    for (Item& i : s.meshes) if (!i.bone_rows) i.radius = radius(i);
    return s;
}

} // namespace nms
