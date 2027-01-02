#include "scene/capture.h"

#include "scene/lamps.h"

#include <map>
#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <tuple>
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
            c.list.kind = u64(48) == 0x1419e2c60 ? List::Ground : u64(48) == 0x141988f70 || u64(48) == 0x141988f80 ? List::ManyOfOne : u64(48) == 0x14195daf0 ? List::Stars : u64(48) == 0x14196f4b0 ? List::Particles : u64(48) == 0x1419c05d0 ? List::Emitters : u64(48) == 0x1419df790 ? List::Lines : u64(48) == 0x1419eabf0 ? List::Grids : u64(48) == 0x141994fc0 ? List::Paths : List::Meshes, c.at = u64(56);
            calls_.push_back(std::move(c));
        } else if (t == "state") { // (a call's memory is used again by the next: only the views are wanted)
            memory_[what] = b;
            sunlight_from(*this, calls_.back().list.context, what, sunlight_);
            calls_.back().at = calls_.size() - 1, calls_.back().list.pass = of_pass(*this, what);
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

bool Capture::fetch(Address at, void* to, std::size_t size) const {
    auto i = memory_.upper_bound(at);
    for (int back = 0; back < 64 && i != memory_.begin(); back++) { // (pieces overlap)
        --i;
        if (at - i->first + size <= i->second.size()) { std::memcpy(to, i->second.data() + (at - i->first), size); return true; }
    }
    return false;
}

std::span<const std::byte> Capture::buffer(std::uint64_t which) const { const auto i = buffers_.find(which); return i == buffers_.end() ? std::span<const std::byte>{} : i->second; }
Picture Capture::picture(std::uint64_t which) const {
    static const std::uint32_t most = std::getenv("NMS_TEXELS") ? std::uint32_t(std::atoi(std::getenv("NMS_TEXELS"))) : 0;
    const auto i = pictures_.find(which);
    if (i == pictures_.end()) return {};
    Picture p = i->second;
    while (most && p.levels > 1 && p.depth == 1 && std::max(p.width, p.height) > most && p.format >= 131 && p.format <= 146) { // (as if the larger were not in the game's files)
        const std::size_t block = p.format <= 134 || p.format == 139 || p.format == 140 ? 8 : 16, size = std::size_t((p.width + 3) / 4) * ((p.height + 3) / 4) * block * p.layers;
        p.bytes = p.bytes.subspan(std::min(p.bytes.size(), (size + 15) & ~std::size_t(15)));
        p.width = std::max(p.width / 2, 1u), p.height = std::max(p.height / 2, 1u), p.levels--;
    }
    return p;
}

Shape Capture::shape(const Item& i) const { return shape_of(buffer(i.mesh.places), buffer(i.mesh.indices), i.count, i.wide); }

// How large things are, for the renderer to draw no more of them than can be seen.
void Capture::measure(Scene& s) const {
    std::map<std::tuple<std::uint64_t, std::uint64_t, std::uint32_t>, float> radii;
    const auto widest = [](const auto& m) { float w = 0; for (std::size_t c = 0; c < 3; c++) w = std::max(w, std::hypot(m[4 * c], m[4 * c + 1], m[4 * c + 2])); return w; };
    const auto radius = [&](const Item& i) {
        const auto [r, is_new] = radii.try_emplace({i.mesh.places, i.mesh.indices, i.count});
        if (is_new) r->second = shape(i).radius;
        return r->second * largest_axis(i.world) * (i.bone_rows ? kBent : 1);
    };
    const auto& w = s.view.view;
    float eye[3];
    for (std::size_t k = 0; k < 3; k++) eye[k] = -(w[k * 4] * w[12] + w[k * 4 + 1] * w[13] + w[k * 4 + 2] * w[14]);
    const auto many = [&](Many& m) {
        const auto arguments = buffer(m.arguments), numbers = buffer(m.numbers), which = buffer(m.which);
        std::uint32_t a[5]; // indices, how many, first index, first vertex, first of them
        if (m.arguments_at + sizeof a > arguments.size()) return;
        std::memcpy(a, &arguments[m.arguments_at], sizeof a);
        if (a[2] || a[3] || !a[1] || a[0] != m.item.count) return;
        const float r = m.item.radius = radius(m.item);
        float wide = 0, near = 0, low[3] = {INFINITY, INFINITY, INFINITY}, high[3] = {-INFINITY, -INFINITY, -INFINITY};
        for (std::uint32_t k = 0; k < a[1]; k++) {
            const std::size_t at = m.numbers_at + (a[4] + std::size_t(k)) * 4;
            std::uint32_t n;
            if (at + 4 > numbers.size()) return;
            std::memcpy(&n, &numbers[at], 4);
            std::array<float, 20> one; // its three axes, 16 bytes of its own, its place
            if (((n >> 12) + std::size_t(1)) * 176 > which.size()) return;
            std::memcpy(one.data(), &which[(n >> 12) * std::size_t(176)], sizeof one);
            const float mine = r * widest(one), away = std::hypot(one[16] + m.moved[0] - eye[0], one[17] + m.moved[1] - eye[1], one[18] + m.moved[2] - eye[2]);
            wide = std::max(wide, mine), near = std::max(near, mine / std::max(away - mine, 0.05f));
            for (std::size_t c = 0; c < 3; c++) low[c] = std::min(low[c], one[16 + c] + m.moved[c] - mine), high[c] = std::max(high[c], one[16 + c] + m.moved[c] + mine);
        }
        m.seen = a[1], m.first = a[4], m.widest = wide, m.nearest = near;
        for (std::size_t c = 0; c < 3; c++) m.middle[c] = (low[c] + high[c]) / 2;
        m.reach = std::hypot(high[0] - low[0], high[1] - low[1], high[2] - low[2]) / 2;
    };
    for (Item& i : s.meshes) i.radius = radius(i);
    for (Item& i : s.over) i.radius = radius(i);
    std::map<std::pair<std::uint64_t, std::uint32_t>, float> reaches;
    const auto piece = [&](Item& i) { // (24 bytes a corner, its place first)
        const auto corners = buffer(i.mesh.vertices);
        const auto [r, is_new] = reaches.try_emplace({i.mesh.vertices, i.count});
        if (is_new) r->second = reach_of(corners.first(std::min(corners.size(), std::size_t(i.count) * 24)), 24);
        i.radius = r->second;
    };
    for (Item& i : s.grounds) piece(i);
    for (Many& m : s.many) many(m);
    for (Cascade& c : s.cascades) {
        for (Item& i : c.meshes) i.radius = radius(i);
        for (Many& m : c.many) many(m);
        for (Item& i : c.grounds) piece(i);
    }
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
    s.lamps = lamps_of(*this, of_frame_), s.cave = cave_light(*this);
    s.time = clock_;
    measure(s);
    return s;
}

} // namespace nms
