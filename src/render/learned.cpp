#include "render/learned.h"

#include "render/weld.h"
#include "scene/holes.h"

#include <sys/resource.h>
#include <unistd.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace nms {
namespace {

std::vector<std::byte> packed(const std::vector<std::uint32_t>& indices, bool wide) { // whole fours of bytes
    std::vector<std::byte> b((indices.size() * (wide ? 4 : 2) + 3) & ~std::size_t(3));
    if (wide) std::memcpy(b.data(), indices.data(), indices.size() * 4);
    else for (std::size_t k = 0; k < indices.size(); k++) { const auto v = std::uint16_t(indices[k]); std::memcpy(&b[k * 2], &v, 2); }
    return b;
}
std::uint32_t block_bytes(std::uint32_t format) { return format == 133 || format == 134 ? 8 : 16; } // of those has_holes() can read

} // namespace

Learned::Learned(SDL_GPUDevice* device) : device_(device) {
    const SDL_GPUTransferBufferCreateInfo b{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, kMost, 0}, u{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, kMost, 0};
    back_ = SDL_CreateGPUTransferBuffer(device_, &b), up_ = SDL_CreateGPUTransferBuffer(device_, &u);
    if (!back_ || !up_) throw std::runtime_error(std::string("what is learned: ") + SDL_GetError());
    thread_ = std::thread([this] { work(); });
}
Learned::~Learned() {
    { const std::lock_guard hold(lock_); over_ = true; }
    more_.notify_all();
    thread_.join();
    for (const auto* pages : {&vertices_, &indices_}) for (const Page& p : *pages) SDL_ReleaseGPUBuffer(device_, p.buffer);
    SDL_ReleaseGPUTransferBuffer(device_, back_), SDL_ReleaseGPUTransferBuffer(device_, up_);
}

void Learned::work() {
    setpriority(PRIO_PROCESS, id_t(gettid()), 10); // behind everything a frame waits for
    for (;;) {
        Job job;
        {
            std::unique_lock hold(lock_);
            more_.wait(hold, [&] { return over_ || !todo_.empty(); });
            if (over_) return;
            job = std::move(todo_.front()), todo_.pop_front();
        }
        Result r = look_at(job);
        job.bytes = {}, r.job = std::move(job);
        const std::lock_guard hold(lock_);
        done_.push_back(std::move(r));
    }
}

Learned::Result Learned::look_at(const Job& job) {
    Result r;
    r.found.id = job.id, r.found.known = true;
    const std::span<const std::byte> all(job.bytes);
    switch (job.what) {
    case What::Picture: r.found.solid = !has_holes(job.format, job.width, job.height, all); break;
    case What::Mesh: {
        const Shape s = shape_of(all.first(job.from[0].size), all.subspan(job.at[1] - job.at[0], job.from[1].size), job.key.count, job.wide);
        r.found.radius = s.radius, r.found.wide = job.wide;
        std::vector<std::uint32_t> levels;
        for (int k = 0; k < kLevels; k++) {
            const Coarser c = coarser(s, 4 << k);
            r.found.levels[std::size_t(k)] = {std::uint32_t(levels.size()), std::uint32_t(c.triangles.size()), c.known};
            levels.insert(levels.end(), c.triangles.begin(), c.triangles.end());
        }
        r.indices = packed(levels, job.wide);
        break;
    }
    case What::Piece: {
        r.found.radius = reach_of(all, 24), r.found.below = job.up == std::array<float, 3>{} ? r.found.radius : reach_of(all, 24, {-job.up[0], -job.up[1], -job.up[2]});
        auto w = gt3r::render::welded(all, 24, 16, 20);
        r.found.wide = w.vertices.size() / 24 > 65535;
        r.vertices = std::move(w.vertices), r.indices = packed(w.indices, r.found.wide);
        break;
    }
    }
    return r;
}

Learned::Entry* Learned::ask(Job job) {
    const auto [e, is_new] = known_.try_emplace(job.key);
    if (!is_new) return &e->second;
    std::uint32_t at = 0;
    for (int k = 0; k < 2; k++) job.at[k] = at, at += (job.from[k].size + 15) & ~15u;
    if (job.texture) at = (job.width + 3) / 4 * ((job.height + 3) / 4) * block_bytes(job.format);
    job.size = at;
    if (!at || at > kMost || (!job.texture && !job.from[0].buffer) || (job.what == What::Mesh && !job.from[1].buffer)) { known_.erase(e); return nullptr; } // (perhaps not there yet)
    e->second.id = job.id = ++next_;
    by_name_.emplace(job.key.a, job.key);
    if (job.key.b) by_name_.emplace(job.key.b, job.key);
    asked_.push_back(std::move(job));
    return &e->second;
}

float Learned::radius(const Item& i, const Find& find) {
    if (!i.mesh.places || !i.mesh.indices || !i.count) return 0;
    const Key key{i.mesh.places, i.mesh.indices, i.count};
    const auto known = known_.find(key);
    const Entry* e = known == known_.end() ? nullptr : &known->second;
    if (!e) {
        Job j;
        j.what = What::Mesh, j.key = key, j.wide = i.wide, j.from[0] = find(i.mesh.places), j.from[1] = find(i.mesh.indices);
        j.from[1].size = std::min(j.from[1].size, (i.count * (i.wide ? 4 : 2) + 3) & ~3u);
        e = ask(std::move(j));
    }
    return e && e->known ? e->radius * largest_axis(i.world) * (i.bone_rows ? kBent : 1) : 0;
}

void Learned::ground(Item& i, const Find& find, const std::array<float, 3>* planet) {
    i.radius = i.below = 0;
    if (!i.mesh.vertices || !i.count) return;
    const Key key{i.mesh.vertices, 0, i.count};
    const auto known = known_.find(key);
    const Entry* e = known == known_.end() ? nullptr : &known->second;
    if (!e) {
        Job j;
        j.what = What::Piece, j.key = key, j.from[0] = find(i.mesh.vertices);
        if (j.from[0].size < i.count * 24) return;
        if (planet) {
            const double to[3] = {double(i.world[12]) - (*planet)[0], double(i.world[13]) - (*planet)[1], double(i.world[14]) - (*planet)[2]}, far = std::hypot(to[0], to[1], to[2]);
            if (far > 0) for (std::size_t k = 0; k < 3; k++) j.up[k] = float(to[k] / far);
        }
        j.from[0].size = i.count * 24;
        e = ask(std::move(j));
    }
    if (e && e->known) i.radius = e->radius, i.below = e->below;
}

bool Learned::solid(std::uint64_t picture, SDL_GPUTexture* texture, std::uint32_t format, std::uint32_t width, std::uint32_t height) {
    if (!has_holes(format, 4, 4, std::span<const std::byte>{})) return true; // (it has no alpha)
    if (!texture || !(format == 133 || format == 134 || format == 137 || format == 138 || format == 145 || format == 146)) return false;
    const Key key{picture, 0, 0};
    if (const auto e = known_.find(key); e != known_.end()) return e->second.twice && e->second.solid;
    Job j;
    j.what = What::Picture, j.key = key, j.texture = texture, j.format = format, j.width = width, j.height = height;
    ask(std::move(j));
    return false;
}

Resources::Simpler Learned::simpler(const Item& i, int across) const {
    const auto e = known_.find({i.mesh.places, i.mesh.indices, i.count});
    if (e == known_.end() || !e->second.known) return {};
    int k = 0;
    while (k < kLevels - 1 && 4 << k < across) k++;
    const Level& l = e->second.levels[std::size_t(k)];
    if (!l.known) return {};
    if (!l.count) return {nullptr, 0, true, 0};
    const Room& r = e->second.indices;
    if (r.page < 0) return {};
    return {indices_[std::size_t(r.page)].buffer, l.count, true, r.at / (e->second.wide ? 4 : 2) + l.first};
}

Resources::Shared Learned::shared(const Item& i) const {
    const auto e = known_.find({i.mesh.vertices, 0, i.count});
    if (e == known_.end() || !e->second.known || e->second.vertices.page < 0 || e->second.indices.page < 0) return {};
    const Entry& f = e->second;
    return {vertices_[std::size_t(f.vertices.page)].buffer, indices_[std::size_t(f.indices.page)].buffer, f.indices.at / (f.wide ? 4 : 2), std::int32_t(f.vertices.at / 24), f.wide};
}

// The first place large enough; `each`: it begins at so many times this.
Learned::Room Learned::room(std::vector<Page>& pages, std::uint32_t size, std::uint32_t each, SDL_GPUBufferUsageFlags usage) {
    const std::uint32_t page = kPage / 48 * 48; // (of 24 bytes a corner, and of four)
    if (!size || size > page) return {};
    size = (size + each - 1) / each * each;
    for (std::size_t p = 0;; p++) {
        if (p == pages.size()) {
            const SDL_GPUBufferCreateInfo info{usage, page, 0};
            SDL_GPUBuffer* const b = SDL_CreateGPUBuffer(device_, &info);
            if (!b) return {};
            pages.push_back({b, {{0, page}}});
        }
        for (auto f = pages[p].free.begin(); f != pages[p].free.end(); ++f) if ((*f)[1] - (*f)[0] >= size) {
            const Room r{int(p), (*f)[0], size};
            if (((*f)[0] += size) == (*f)[1]) pages[p].free.erase(f);
            return r;
        }
    }
}
void Learned::leave(std::vector<Page>& pages, Room& r) {
    if (r.page < 0) return;
    auto& free = pages[std::size_t(r.page)].free;
    auto at = std::ranges::lower_bound(free, r.at, {}, [](const auto& f) { return f[0]; });
    at = free.insert(at, {r.at, r.at + r.size});
    if (at + 1 != free.end() && (*at)[1] == (*(at + 1))[0]) (*at)[1] = (*(at + 1))[1], free.erase(at + 1);
    if (at != free.begin() && (*(at - 1))[1] == (*at)[0]) (*(at - 1))[1] = (*at)[1], free.erase(at);
    r = {};
}

bool Learned::reads(std::uint64_t which) const {
    for (auto [n, end] = by_name_.equal_range(which); n != end; ++n) if (const auto e = known_.find(n->second); e != known_.end())
        for (const Job& j : reading_) if (j.id == e->second.id) return true;
    return false;
}
void Learned::gone(std::uint64_t which) {
    for (auto [n, end] = by_name_.equal_range(which); n != end; ++n) if (const auto e = known_.find(n->second); e != known_.end()) {
        leave(vertices_, e->second.vertices), leave(indices_, e->second.indices);
        if (e->second.known) (n->second.b ? count.meshes : n->second.count ? count.pieces : count.pictures)--;
        const std::uint64_t id = e->second.id;
        std::erase_if(asked_, [&](const Job& j) { return j.id == id; }), std::erase_if(reading_, [&](const Job& j) { return j.id == id; });
        known_.erase(e);
    }
    by_name_.erase(which);
}

void Learned::begin(SDL_GPUCommandBuffer* cmd, std::uint32_t number, std::uint32_t done) {
    number_ = number;
    for (frame_++; !again_.empty() && again_.front().first <= frame_; again_.pop_front()) if (const auto e = known_.find(again_.front().second.key); e != known_.end() && e->second.id == again_.front().second.id) asked_.push_back(std::move(again_.front().second));
    if (!reading_.empty() && read_in_ < done) {
        const auto* const from = static_cast<const std::byte*>(SDL_MapGPUTransferBuffer(device_, back_, false));
        if (from) {
            for (Job& j : reading_) j.bytes.assign(from + j.at[0], from + j.at[0] + j.size), count.bytes += j.size;
            SDL_UnmapGPUTransferBuffer(device_, back_);
            {
                const std::lock_guard hold(lock_);
                for (Job& j : reading_) todo_.push_back(std::move(j));
            }
            more_.notify_all();
        }
        reading_.clear();
    }
    std::vector<Result> found;
    {
        const std::lock_guard hold(lock_);
        std::size_t size = 0;
        while (!done_.empty()) {
            const std::size_t more = done_.front().vertices.size() + done_.front().indices.size();
            if (size + more > (size ? kEach : kMost)) break;
            size += more, found.push_back(std::move(done_.front())), done_.pop_front();
        }
        count.waiting = int(asked_.size() + todo_.size() + done_.size());
    }
    if (found.empty()) return;
    auto* const to = static_cast<std::byte*>(SDL_MapGPUTransferBuffer(device_, up_, true));
    if (!to) return;
    SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
    std::uint32_t at = 0;
    const auto put = [&](std::vector<Page>& pages, const std::vector<std::byte>& bytes, std::uint32_t each, SDL_GPUBufferUsageFlags usage) {
        const Room r = room(pages, std::uint32_t(bytes.size()), each, usage);
        if (r.page < 0) return r;
        std::memcpy(to + at, bytes.data(), bytes.size());
        const SDL_GPUTransferBufferLocation from{up_, at};
        const SDL_GPUBufferRegion in{pages[std::size_t(r.page)].buffer, r.at, std::uint32_t(bytes.size())};
        SDL_UploadToGPUBuffer(copy, &from, &in, false);
        at += (std::uint32_t(bytes.size()) + 15) & ~15u;
        return r;
    };
    for (Result& r : found) {
        const auto e = known_.find(r.job.key);
        if (e == known_.end() || e->second.id != r.job.id) continue; // (gone since)
        const bool first = !e->second.known;
        r.found.twice = !first;
        if (r.job.what == What::Picture && first) r.job.at[0] = r.job.at[1] = 0, again_.emplace_back(frame_ + kAgain, r.job);
        if (at + r.vertices.size() + r.indices.size() + 32 > kMost) { r.vertices.clear(), r.indices.clear(); }
        r.found.vertices = put(vertices_, r.vertices, 24, SDL_GPU_BUFFERUSAGE_VERTEX), r.found.indices = put(indices_, r.indices, 4, SDL_GPU_BUFFERUSAGE_INDEX);
        e->second = r.found;
        if (first) (r.job.what == What::Mesh ? count.meshes : r.job.what == What::Picture ? count.pictures : count.pieces)++;
    }
    SDL_EndGPUCopyPass(copy);
    SDL_UnmapGPUTransferBuffer(device_, up_);
}

void Learned::read_back(SDL_GPUCommandBuffer* cmd) {
    if (asked_.empty() || !reading_.empty()) return; // (the last are still on their way)
    read_in_ = number_;
    SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
    std::uint32_t at = 0;
    while (!asked_.empty() && at + asked_.front().size <= (at ? kEach : kMost)) {
        Job j = std::move(asked_.front());
        asked_.pop_front();
        const std::uint32_t base = at;
        for (std::uint32_t& a : j.at) a += base;
        if (j.texture) {
            const SDL_GPUTextureRegion from{j.texture, 0, 0, 0, 0, 0, j.width, j.height, 1};
            const SDL_GPUTextureTransferInfo to{back_, base, (j.width + 3) & ~3u, (j.height + 3) & ~3u};
            SDL_DownloadFromGPUTexture(copy, &from, &to);
        } else for (int k = 0; k < 2; k++) if (j.from[k].buffer) {
            const SDL_GPUBufferRegion from{j.from[k].buffer, 0, j.from[k].size};
            const SDL_GPUTransferBufferLocation to{back_, j.at[k]};
            SDL_DownloadFromGPUBuffer(copy, &from, &to);
        }
        at += (j.size + 15) & ~15u;
        reading_.push_back(std::move(j));
    }
    SDL_EndGPUCopyPass(copy);
}

} // namespace nms
