#include "render/swapped.h"
#include "render/live.h"
#include "render/headset.h"

#include "scene/lamps.h"

#include "render/cuts.h"
#include "render/device.h"
#include "render/formats.h"
#include "render/gpu_context.h"
#include "render/temporal.h"

#include <utility>
#include "imgui.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <cstdlib>
#include <tuple>
#include <map>
#include <cstring>
#include <stdexcept>
#include <sys/uio.h>
#include <unistd.h>

namespace nms {
namespace {

using namespace gt3r::render;

struct Own : Memory { // the lifted game's addresses are our process's
    Own() : Memory(true) {}
private:
    bool fetch(Address, void*, std::size_t) const override { return false; }
} const own;
bool careful(Address at, void* to, std::size_t size) { // (says no where a plain read would fault)
    const iovec t{to, size}, from{reinterpret_cast<void*>(at), size};
    return process_vm_readv(getpid(), &t, 1, &from, 1, 0) == ssize_t(size);
}
std::string name_at(Address material) {
    char name[64]{};
    return material && !(material & 7) && careful(material + 0xc, name, sizeof name - 1) ? name : std::string{};
}

// NMS_EFFECTS=<number's name>=<x>,<y>,<z>,<w>;@<frame>;...: these (those behind an @ from that frame of ours on) in place of the game's, for tests: put into its material, so that both show the same.
const char* const forced = std::getenv("NMS_EFFECTS");
std::atomic<Address> forced_at{0};
std::atomic<std::uint32_t> forced_frame{0};
void put_effects(Address material) {
    for (const char* s = forced; s && *s; s = std::strchr(s, ';') ? std::strchr(s, ';') + 1 : nullptr) {
        char name[64]{};
        float v[4]{};
        if (*s == '@') { if (forced_frame < std::uint32_t(std::atoi(s + 1))) return; continue; }
        if (std::sscanf(s, "%63[^=]=%f,%f,%f,%f", name, v, v + 1, v + 2, v + 3) != 5) continue;
        const auto from = own.get<Address>(material + 0x1f8), end = own.get<Address>(material + 0x200);
        if (end - from < 0x40 * 64) for (Address c = from; c < end; c += 0x40) {
            char is[64]{};
            if (own.read(own.get<Address>(c + 0x30), is, sizeof is - 1); !std::strcmp(is, name)) std::memcpy(reinterpret_cast<void*>(c + 0x10), v, sizeof v);
        }
    }
}
const bool times = std::getenv("NMS_TIMES") != nullptr;
struct Timed {
    std::atomic<std::uint64_t>& to;
    std::uint64_t from = SDL_GetTicksNS();
    ~Timed() { to += SDL_GetTicksNS() - from; }
};

} // namespace

Live::Live() = default;
Live::~Live() = default;
Live& live() { static Live* const l = new Live; return *l; } // (the game's threads run on while the program ends)

void Live::made(std::uint64_t handle, const VkBufferCreateInfo* b, const VkImageCreateInfo* i) {
    Thing t;
    if (b) t.size = std::uint32_t(std::min<VkDeviceSize>(b->size, ~0u));
    if (i) t.image = *i, t.image.pNext = nullptr, t.is_image = true;
    const std::lock_guard hold(things_lock_);
    things_[handle] = t;
}
void Live::filled(std::uint64_t image, std::uint32_t level) {
    const std::lock_guard hold(things_lock_);
    if (const auto i = things_.find(image); i != things_.end() && level < i->second.least) i->second.least = level;
}
void Live::gone(std::uint64_t handle) {
    {
        const std::lock_guard hold(things_lock_);
        const auto i = things_.find(handle);
        if (i == things_.end()) return;
        lost_.insert(handle); // (a frame that is taken and not yet drawn may name it, and soon another may have its number)
        if (!i->second.tried) { things_.erase(i); return; } // never one of ours, as what the game loads by way of: it frees those by the hundred
    }
    const std::lock_guard still(drawing_);
    bool in_use = false;
    {
        const std::lock_guard hold(things_lock_);
        const auto i = things_.find(handle);
        in_use = i != things_.end() && i->second.used + 1 >= frame_ && i->second.used; // (by one of the two that may be under way)
    }
    if (in_use || (learned_ && learned_->reads(handle))) wait();
    const std::lock_guard hold(things_lock_);
    if (learned_) learned_->gone(handle);
    things_.erase(handle);
}

SDL_GPUBuffer* Live::buffer(std::uint64_t which) {
    const std::lock_guard hold(things_lock_);
    const auto i = things_.find(which);
    if (i == things_.end() || i->second.is_image || lost_.contains(which)) return nullptr;
    Thing& t = i->second;
    t.used = frame_;
    if (!t.tried) t.tried = true, t.buffer = borrow(reinterpret_cast<VkBuffer>(which), t.size);
    return t.buffer;
}
Resources::Texture Live::texture(std::uint64_t which) {
    if (the_game) the_game->use(which);
    const std::lock_guard hold(things_lock_);
    const auto i = things_.find(which);
    if (i == things_.end() || !i->second.is_image || lost_.contains(which)) return {};
    Thing& t = i->second;
    t.used = frame_;
    // The game fills a texture's small levels first, and the larger ones once it is asked for: until then they hold whatever was in that memory.
    const std::uint32_t from = t.least == kUnfilled ? 0 : t.least;
    if (!t.tried || from < t.from) { // (SDL's record of the one before is left: a frame may still use it)
        t.tried = true, t.from = from;
        const VkImageCreateInfo& m = t.image;
        const Format f = format_of(std::uint32_t(m.format));
        if (f.bytes && m.usage & VK_IMAGE_USAGE_SAMPLED_BIT && m.samples == VK_SAMPLE_COUNT_1_BIT && m.imageType != VK_IMAGE_TYPE_1D) {
            const bool deep = m.imageType == VK_IMAGE_TYPE_3D;
            t.texture = borrow(reinterpret_cast<VkImage>(which), {deep ? SDL_GPU_TEXTURETYPE_3D : SDL_GPU_TEXTURETYPE_2D_ARRAY, f.format, SDL_GPU_TEXTUREUSAGE_SAMPLER, m.extent.width, m.extent.height,
                                                                  deep ? m.extent.depth : m.arrayLayers, m.mipLevels, SDL_GPU_SAMPLECOUNT_1, 0}, from);
        }
    }
    const bool wanted = !t.from && colors_.contains(which); // (of the others nobody asks whether they have holes)
    const bool drawn = t.image.usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    return {t.texture, drawn || (wanted && learned_ && learned_->solid(which, t.texture, std::uint32_t(t.image.format), t.image.extent.width, t.image.extent.height)), drawn};
}

void Live::learn(Scene& scene, const std::array<float, 3>* planet) {
    colors_.clear();
    for (const auto& [at, m] : scene.materials) if (m.color) colors_.insert(m.color);
    for (const Item& i : scene.panels) colors_.erase(scene.materials.at(i.material).color); // (new each frame)
    const Learned::Find find = [&](std::uint64_t which) -> Learned::Bytes {
        SDL_GPUBuffer* const b = buffer(which);
        const std::lock_guard hold(things_lock_);
        const auto t = things_.find(which);
        return b && t != things_.end() ? Learned::Bytes{b, t->second.size} : Learned::Bytes{};
    };
    for (Item& i : scene.meshes) i.radius = learned_->radius(i, find);
    for (Many& m : scene.many) m.item.radius = learned_->radius(m.item, find);
    for (Item& i : scene.over) i.radius = learned_->radius(i, find);
    for (Item& i : scene.body) i.radius = learned_->radius(i, find);
    std::erase_if(scene.body, [&](const Item& i) { return nothing_of(i, scene); });
    for (Item& i : scene.grounds) learned_->ground(i, find, planet);
    for (Item& i : scene.rocks) learned_->ground(i, find, nullptr), i.radius *= std::hypot(i.world[0], i.world[1], i.world[2]);
    static const float larger = std::getenv("NMS_ROCKS") ? std::strtof(std::getenv("NMS_ROCKS"), nullptr) : 1; // to see them from far off, for tests: so many times their size
    if (larger != 1) for (Item& i : scene.rocks) { i.radius *= larger; for (std::size_t k = 0; k < 12; k++) i.world[k] *= larger; }
    for (Cascade& c : scene.cascades) {
        for (Item& i : c.meshes) i.radius = learned_->radius(i, find);
        for (Item& i : c.grounds) learned_->ground(i, find, planet);
    }
}

static const char* views_at() { static const char* const at = std::getenv("NMS_VIEWS"); return at; } // (not as the library loads: on the headset args.txt is read after that)
bool vr() { static const bool on = std::getenv("NMS_VR") != nullptr; return on; }

bool Live::wants(int kind, const char* context, Address call) const {
    const List l{context, List::Kind(kind), {}, of_pass(own, call)};
    const bool w = !failed_ && wanted(l);
    if (const char* const at = views_at(); at && !w && !failed_ && frame_ == std::uint32_t(std::atoi(at))) return true; // (list() says what is in it)
    return w;
}

void Live::list(int kind, const char* context, Address call, std::span<const NmsEntry> entries) {
    if (const Address m = forced ? forced_at.load() : 0) put_effects(m); // (after it set them, before it draws with them)
    const Timed timed{reading_};
    Scene part;
    // The lists of a frame have most of their materials in common (each thing is in up to five). They are read on the thread that takes the frame, too: to it those it has read so far are lent.
    struct Lent {
        Live& of;
        Scene& to;
        const bool is = of.taker_ == std::this_thread::get_id();
        Lent(Live& l, Scene& s) : of(l), to(s) {
            if (!is) return;
            const std::lock_guard hold(of.next_lock_);
            std::swap(of.next_.materials, to.materials);
        }
        ~Lent() {
            if (!is || to.materials.empty()) return;
            const std::lock_guard hold(of.next_lock_);
            if (of.next_.materials.empty()) std::swap(of.next_.materials, to.materials); else of.next_.materials.merge(to.materials);
        }
    };
    const Lent lent(*this, part);
    (kind == NMS_GROUND ? part.grounds : part.meshes).reserve(entries.size());
    for (const NmsEntry& e : entries) {
        std::uint32_t there = 0;
        if (kind == NMS_GROUND) {
            const std::lock_guard hold(things_lock_);
            if (const auto i = things_.find(e.vertices); i != things_.end()) there = i->second.size / 24;
        }
        add_entry(own, List::Kind(kind), e.entry, e.group, {e.vertices, e.places, e.indices, e.many.which ? std::as_bytes(std::span(&e.many, 1)) : std::span<const std::byte>{}}, there, part);
    }
    const View view = view_of(own, call);
    if (const char* const at = views_at(); at && frame_ == std::uint32_t(std::atoi(at))) {
        const auto &p = view.projection, &w = view.view;
        std::fprintf(stderr, "render: list %d %s, %zu entries, call %#lx: projection %.4f %.4f, %.4f %.4f, %.4f %.4f; view %.3f %.3f %.3f | %.3f %.3f %.3f\n", kind, context, entries.size(), call, double(p[0]), double(p[5]), double(p[8]), double(p[9]), double(p[10]), double(p[14]), double(w[0]), double(w[4]), double(w[8]), double(w[12]), double(w[13]), double(w[14]));
    }
    if (const auto& p = view.projection; vr() && p[11] == -1 && p[8] == 0 && p[0] > 0 && p[0] != p[5]) return; // (a thing alone, for the display: the game draws it, preview() in tools/recomp/runtime/scene.c)
    const List about{context, List::Kind(kind), {}, of_pass(own, call)};
    if (const char* const at = views_at(); at && about.rocks() && frame_ == std::uint32_t(std::atoi(at))) for (const Item& i : part.grounds)
        std::fprintf(stderr, "render:   asteroid: %u corners at %.0f %.0f %.0f, axis %.3f %.3f %.3f\n", i.count, double(i.world[12]), double(i.world[13]), double(i.world[14]), double(i.world[0]), double(i.world[1]), double(i.world[2]));
    if (const char* const at = views_at(); at && frame_ == std::uint32_t(std::atoi(at)) && kind == NMS_MESHES && !about.casts()) for (const NmsEntry& e : entries) { // (what each is, and its pictures)
        const Address m = own.get<Address>(e.entry + 0x60);
        const auto known = part.materials.find(m);
        const auto size = [&](std::uint64_t which) { const std::lock_guard hold(things_lock_); const auto t = things_.find(which); return t == things_.end() ? std::string("none") : std::to_string(t->second.image.extent.width) + "x" + std::to_string(t->second.image.extent.height) + (which ? " (format " + std::to_string(int(t->second.image.format)) + ", levels " + std::to_string(t->second.image.mipLevels) + ", from " + std::to_string(int(t->second.least)) + ")" : ""); };
        const Material none{}, &k = known == part.materials.end() ? none : known->second;
        std::fprintf(stderr, "render:   %s, pass %u%s: %s, color %s, flags %lx, variant %#lx, shines %d, how %.2f %.2f %.2f %.2f, more %.2f %.2f %.2f %.2f, tint %.2f %.2f %.2f %.2f\n", context, about.pass, wanted(about) ? "" : ", not drawn", name_at(m).c_str(), known == part.materials.end() ? "?" : size(known->second.color).c_str(), known == part.materials.end() ? 0ul : (unsigned long)known->second.flags, k.variant, k.shines, double(k.how[0]), double(k.how[1]), double(k.how[2]), double(k.how[3]), double(k.more[0]), double(k.more[1]), double(k.more[2]), double(k.more[3]), double(k.tint[0]), double(k.tint[1]), double(k.tint[2]), double(k.tint[3]));
        if (k.ghost_color[3] > 0) std::fprintf(stderr, "render:     not there yet: %.3f %.3f %.3f %.0f, color %.2f %.2f %.2f %.2f, %.1f\n", double(k.ghost[0]), double(k.ghost[1]), double(k.ghost[2]), double(k.ghost[3]), double(k.ghost_color[0]), double(k.ghost_color[1]), double(k.ghost_color[2]), double(k.ghost_color[3]), double(k.ghost_own[0]));
    }
    if (!wanted(about)) return; // (asked for by wants() to be told)
    if (vr() && (about.panel() || about.body()) && view.projection[11] == -1 && view.projection[8] > 0) return; // (on the headset's card these come for each eye, too; on the PC's once)
    const std::lock_guard hold(next_lock_);
    if (vr() && (about.panel() || about.galaxy())) eyes_there_ = eyes_of(own, own.get<Address>(call + kOfFrame));
    if (vr() && !about.casts() && !about.around() && !about.panel() && !about.body() && !about.galaxy()) { // (those have none, or not an eye's)
        // The engine draws most for both eyes at once, and then its call has no camera. The rest has that of one, for its half of a picture that is both side by side: here made whole.
        const auto& p = view.projection;
        if (p[0] != 1 || p[5] != 1 || p[10] != 1) {
            const int eye = p[8] < 0;
            View whole = view;
            whole.projection[0] *= 2, whole.projection[8] = 2 * p[8] + (eye ? 1.0f : -1.0f);
            eyes_views_[eye] = whole, eyes_known_ |= 1 << eye;
            if (!eye) return; // (what is drawn for each comes twice)
        }
    }
    sunlight_from(own, context, call, sun_);
    of_frame_ = own.get<Address>(call + kOfFrame);
    join(next_, std::move(part), about, view);
}

void Live::sea(Address material) {
    const std::lock_guard hold(next_lock_);
    auto* to = &seas_[0];
    for (auto& s : seas_) if (s.first == material) { to = &s; break; } else if (s.second < to->second) to = &s;
    *to = {material, 120};
}

void Live::waves(std::span<const Wave> waves) {
    if (waves_seen_++ % 64) return; // (they change slowly)
    if (std::getenv("NMS_WAVES")) { // what there is, by length
        std::array<std::array<double, 5>, 24> by{};
        for (const Wave& w : waves) if (w.length > 1e-4f && w.steep != 0) {
            auto& b = by[std::size_t(std::clamp(std::log2(w.length) + 10, 0.f, 23.f))];
            b[0]++, b[1] += std::pow(double(w.steep * w.length) / 6.28319, 2) / 2, b[2] += double(w.steep) * double(w.steep) / 2, b[3] += double(w.along[0]), b[4] += double(w.along[2]);
        }
        for (std::size_t k = 0; k < by.size(); k++) if (by[k][0] > 0) std::fprintf(stderr, "waves: %.3f m: %.0f, height %.4f, slope %.4f, along %.2f %.2f\n", std::pow(2.0, double(k) - 10), by[k][0], std::sqrt(by[k][1]), std::sqrt(by[k][2]), by[k][3] / by[k][0], by[k][4] / by[k][0]);
        for (std::size_t k = 0; k < waves.size(); k += 200) std::fprintf(stderr, "waves: %zu: along %.3f %.3f %.3f %.3f steep %.5f length %.3f phase %.3f %g\n", k, double(waves[k].along[0]), double(waves[k].along[1]), double(waves[k].along[2]), double(waves[k].along[3]), double(waves[k].steep), double(waves[k].length), double(waves[k].phase), double(waves[k].pad));
    }
    const std::lock_guard hold(next_lock_);
    waves_.clear();
    for (const Wave& w : waves) if (w.length > 0.1f && w.steep > 0) waves_.push_back(w);
    if (static const bool tell = std::getenv("NMS_TIMES"); tell && !waves_.empty()) std::fprintf(stderr, "render: waves taken at %.5f, real %.5f: the first %.3f m, phase %.5f, along %.3f %.3f %.3f; of %zu\n", double(own.get<float>(0x14724a004)), double(SDL_GetTicksNS() % 1000000000000ull) / 1e9, double(waves_[0].length), double(waves_[0].phase), double(waves_[0].along[0]), double(waves_[0].along[1]), double(waves_[0].along[2]), waves_.size());
}

void Live::space(const float* values) {
    const std::lock_guard hold(next_lock_);
    std::memcpy(static_cast<void*>(&space_), values, sizeof space_);
}

void Live::find_passes() { // among the engine's resources; they stay where they are until another system is loaded
    bool same = !passes_.empty() && all_of_sky(passes_);
    for (const auto& [name, at] : passes_) same = same && name_at(at) == name;
    if (same || looked_-- > 0) return;
    passes_.clear(), looked_ = 30;
    Address all = 0, table = 0;
    std::uint32_t count = 0;
    careful(0x1459fce10, &all, sizeof all), careful(all + 0x60, &table, sizeof table), careful(all + 0x5c, &count, sizeof count);
    std::vector<Address> resources(count < 1u << 20 ? count : 0);
    if (!resources.empty() && careful(table, resources.data(), resources.size() * sizeof(Address))) for (const Address r : resources) if (const std::string n = name_at(r); is_of_sky(n) || n == kEffects) passes_[n] = r;
    // The game asks for these only once it has drawn its own ground and clouds with them, which it does not here: they stayed at their smallest, and the ground's tiles unmixed.
    for (unsigned k = 0; k < std::size(kNoises); k++) if (const auto n = passes_.find(std::string(kNoises[k])); n != passes_.end()) asks_[k + 1] = n->second;
    if (const auto n = passes_.find(std::string(kSeaMaterial)); n != passes_.end()) asks_[std::size(kNoises) + 1] = n->second; // (its caustics, the same)
    std::fprintf(stderr, "render: %zu materials and pictures of skies\n", passes_.size());
}

Effects Live::effects(const Sunlight& sun, float time) {
    const auto m = passes_.find(std::string(kEffects));
    if (m == passes_.end() || name_at(m->second) != kEffects) return {};
    if (forced) forced_at = m->second, forced_frame = std::uint32_t(frame_), put_effects(m->second);
    Effects e = effects_of(own, m->second);
    asks_[0] = e.edges[2] > 0 || e.hit[3] > 0 ? m->second : 0;
    e.light = {sun.color[0], sun.color[1], sun.color[2], time};
    return e;
}

// The wave of a scan: numbers the game gives to the shaders of its sunlight, which are in a list (its numbers among the resources: +0x1ac how many, +0x1b0 where).
void Live::scan(Scan& to) {
    const Address of = own.get<Address>(0x146f76958) + 0x930e00, list = own.get<Address>(of + 0x1b0);
    const auto count = own.get<std::uint32_t>(of + 0x1ac);
    if (!list || !count || count > 64) return;
    const Address all = own.get<Address>(0x146f08f20);
    const auto resource = [&](std::uint32_t k) -> Address {
        const auto n = own.get<std::uint32_t>(list + 4 * k);
        return n && n <= own.get<std::uint32_t>(all + 0x5c) ? own.get<Address>(own.get<Address>(all + 0x60) + 8 * Address(n - 1)) : 0;
    };
    if (!scan_.in || scan_.again-- <= 0) {
        scan_ = {.again = 300};
        for (std::uint32_t k = 0; k < count && !scan_.in; k++) if (const Address r = resource(k); r && !(r & 7)) {
            scan_.from = number_at(own, r, "gScanParamsPosVec4"), scan_.front = number_at(own, r, "gScanParamsCfg1Vec4"), scan_.inside = number_at(own, r, "gScanParamsCfg2Vec4");
            if (scan_.from && scan_.front && scan_.inside) scan_.in = r;
        }
        static bool told = false;
        if (scan_.in && !told) told = true, std::fprintf(stderr, "render: the scan's numbers are in %s\n", name_at(scan_.in).c_str());
        if (!scan_.in) return;
    }
    if (own.get<float>(scan_.front + 12) <= 0) return;
    own.read(scan_.from, to.from.data(), 16), own.read(scan_.front, to.front.data(), 16), own.read(scan_.inside, to.inside.data(), 16);
    if (!(to.from[3] > 0)) to.front[3] = 0;
}

void Live::color_galaxy(Galaxy& galaxy) { // its colors are among the numbers of one of the engine's shaders
    if (!graded_ || !of_galaxy(own, graded_)) {
        graded_ = 0;
        Address all = 0, table = 0;
        std::uint32_t count = 0;
        careful(0x1459fce10, &all, sizeof all), careful(all + 0x60, &table, sizeof table), careful(all + 0x5c, &count, sizeof count);
        std::vector<Address> resources(count < 1u << 20 ? count : 0);
        if (!resources.empty() && careful(table, resources.data(), resources.size() * sizeof(Address))) for (const Address r : resources) if (std::uint32_t kind = 0; r && !(r & 7) && careful(r + 8, &kind, sizeof kind) && kind == 6 && of_galaxy(own, r)) { graded_ = r; break; }
        if (!graded_) return;
    }
    galaxy_colors(own, graded_, galaxy);
}

void Live::rims(std::vector<Globe>& globes) { // the same, for the air before each planet's edge; several shaders have the list, and not all of them are in use
    Rims r;
    const auto known = [&](Address at) {
        if (!at || !rims_of(own, at, r)) return false;
        bool any = false;
        for (Globe& g : globes) for (std::size_t k = 0; k < r.at.size(); k++) {
            const auto& p = r.at[k];
            if (p[3] > 0 && std::hypot(p[0] - g.at[0], p[1] - g.at[1], p[2] - g.at[2]) < 0.05f * p[3]) g.rim = r.color[k], any = true;
        }
        return any;
    };
    if (known(rims_) || rims_looked_-- > 0) return;
    rims_ = 0, rims_looked_ = 120;
    Address all = 0, table = 0;
    std::uint32_t count = 0;
    careful(0x1459fce10, &all, sizeof all), careful(all + 0x60, &table, sizeof table), careful(all + 0x5c, &count, sizeof count);
    std::vector<Address> resources(count < 1u << 20 ? count : 0);
    if (!resources.empty() && careful(table, resources.data(), resources.size() * sizeof(Address))) for (const Address at : resources) if (known(at)) { rims_ = at; break; }
    std::fprintf(stderr, "render: planets' rims %s\n", rims_ ? "found" : "not found");
}

void Live::check_counts(Scene& scene) { // NMS_ARGS: what the card has as the draws' numbers now, waited for; those that cannot be are said and left out
    SDL_GPUDevice* const d = gpu()->device();
    std::vector<Many*> all;
    for (Many& m : scene.many) all.push_back(&m);
    for (Many& m : scene.cards) all.push_back(&m);
    for (auto& c : scene.cascades) for (Many& m : c.many) all.push_back(&m);
    if (all.empty()) return;
    const SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, Uint32(all.size() * 20), 0};
    SDL_GPUTransferBuffer* const to = SDL_CreateGPUTransferBuffer(d, &info);
    SDL_GPUCommandBuffer* const cmd = SDL_AcquireGPUCommandBuffer(d);
    SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
    for (std::size_t k = 0; k < all.size(); k++) if (SDL_GPUBuffer* const b = buffer(all[k]->arguments)) {
        const SDL_GPUBufferRegion from{b, all[k]->arguments_at, 20};
        const SDL_GPUTransferBufferLocation at{to, Uint32(k * 20)};
        SDL_DownloadFromGPUBuffer(copy, &from, &at);
    }
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* const fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!fence || !SDL_WaitForGPUFences(d, true, &fence, 1)) std::fprintf(stderr, "render: frame %u: the card is lost: %s\n", frame_, SDL_GetError());
    const auto* const v = static_cast<const std::uint32_t*>(SDL_MapGPUTransferBuffer(d, to, false));
    static std::uint32_t most = 0;
    for (std::size_t k = 0; v && k < all.size(); k++) {
        const std::uint32_t* const a = v + k * 5; // triangles' corners, how many, the first corner, the places' start, the first of them
        const bool odd = a[1] > 1u << 16 || a[0] > 1u << 22;
        if (odd || a[1] > most) std::fprintf(stderr, "render: frame %u, plants %zu of %zu: %u corners, %u of them, from %u %u %u%s\n", frame_, k, all.size(), a[0], a[1], a[2], a[3], a[4], odd ? " CANNOT BE" : "");
        if (odd) all[k]->arguments = 0; else most = std::max(most, a[1]);
    }
    if (v) SDL_UnmapGPUTransferBuffer(d, to);
    if (fence) SDL_ReleaseGPUFence(d, fence);
    SDL_ReleaseGPUTransferBuffer(d, to);
}

static bool is_srgb(SDL_GPUTextureFormat f) { return f == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB || f == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB; }

void Live::make_panels(const Goal& goal, int eyes) {
    if (!panels_ || goal.shown_w != panels_w_ || goal.shown_h != panels_h_ || goal.format != panels_format_)
        panels_ = std::make_unique<Panels>(*gpu(), goal.format, is_srgb(goal.format), panels_w_ = goal.shown_w, panels_h_ = goal.shown_h, eyes), panels_format_ = goal.format;
}

void Live::draw_panels(SDL_GPUCommandBuffer* cmd, const Scene& scene, const Goal& goal, bool alone, const Effects* effects, SDL_GPUTexture* before) {
    if (scene.panels.empty() && !alone && !effects) return;
    make_panels(goal, scene.eyes);
    if (temporal_) panels_->lenses = temporal_->lenses;
    panels_->empty = cuts_.empty_over;
    panels_->draw(cmd, scene, *this, SceneRenderer::views(scene), goal.target, alone, effects, before);
    if (panels_->left_out > panels_said_) panels_said_ = panels_->left_out, std::fprintf(stderr, "render: frame %u: %d of the display's and menus' pieces drawn, %d left out\n", frame_, panels_->drawn, panels_->left_out);
}

const Live::Tune::Line* Live::tune() {
    static const char* const file = std::getenv("NMS_TUNE");
    if (!file) return nullptr;
    Tune& t = tune_;
    std::error_code e;
    if (frame_ % 32 == 0) if (const auto when = std::filesystem::last_write_time(file, e).time_since_epoch().count(); !e && when != t.changed) {
        t = {}, t.changed = when;
        std::ifstream in(file);
        for (std::string line; std::getline(in, line);) {
            if (line.starts_with("mixed=")) { t.rounds = std::atoi(line.c_str() + 6), t.whose.fill(-1); continue; }
            Tune::Line l{line};
            std::istringstream words(line);
            for (std::string w; words >> w;) {
                const std::string value = w.substr(std::min(w.size(), w.find('=') + 1));
                if (w.starts_with("size=")) l.size = std::strtof(value.c_str(), nullptr);
                else if (w.starts_with("cuts=")) l.cuts = value;
                else if (w.starts_with("wait=")) l.wait = std::atoi(value.c_str());
                else if (w == "lens=0") l.lens = false;
                else if (w.starts_with("shown=")) l.shown = std::stof(w.substr(6));
                else if (w == "panels=0") l.panels = false;
                else if (w == "effects=0") l.effects = false;
                else if (w == "body=0") l.body = false;
                else if (w.starts_with("dots=")) l.dots = std::atoi(value.c_str());
                else if (w == "parts") l.parts = true;
                else if (w.starts_with("up=")) l.up = value;
                else if (w.starts_with("without=")) for (const auto& p : kParts) if (("," + value + ",").find("," + std::string(p.name) + ",") != std::string::npos) l.without |= p.part;
            }
            if (!line.empty()) t.lines.push_back(std::move(l));
        }
    }
    if (t.at >= t.lines.size()) return nullptr;
    if (t.rounds) {
        constexpr int kTurn = 8, kSettles = 2; // frames
        const int which = t.frames / kTurn % int(t.lines.size()), last = t.rounds * kTurn * int(t.lines.size());
        t.each.resize(t.lines.size());
        t.whose[frame_ % 64] = t.frames >= last || t.frames % kTurn < kSettles ? -1 : which;
        if (t.frames++ < last + 16) return &t.lines[std::size_t(which)]; // (the times come some frames later)
        for (std::size_t k = 0; k < t.lines.size(); k++) {
            auto& v = t.each[k];
            std::ranges::sort(v);
            double sum = 0;
            for (const float x : v) sum += double(x);
            std::fprintf(stderr, "tune: mixed, card %6.2f ms, the middle one %6.2f, of %zu: %s\n", v.empty() ? 0.0 : sum / double(v.size()), v.empty() ? 0.0 : double(v[v.size() / 2]), v.size(), t.lines[k].text.c_str());
        }
        std::fprintf(stderr, "tune: done\n"), t.at = t.lines.size(), t.rounds = 0;
        return nullptr;
    }
    const Uint64 now = SDL_GetTicksNS();
    const int begin = 40 + t.lines[t.at].wait;
    if (t.frames++ == begin) t.counts = frame_, t.from = now;
    if (t.frames > begin + 110) {
        std::fprintf(stderr, "tune: card %6.2f ms, %6.2f ms a frame, %4d drawn: %s\n", t.n ? t.ms / t.n : 0.0, double(now - t.from) / 1e6 / 110, renderer_ ? renderer_->drawn : 0, t.lines[t.at].text.c_str());
        for (const auto& [name, p] : t.by_part) if (p.second) std::fprintf(stderr, "tune:    %6.2f ms %s\n", p.first / p.second, name.c_str());
        t.at++, t.frames = 0, t.ms = 0, t.n = 0, t.counts = 0, t.by_part.clear();
        if (t.at >= t.lines.size()) return std::fprintf(stderr, "tune: done\n"), nullptr;
    }
    return &t.lines[t.at];
}

// (By the way the engine has for an app's own code in that pass: it adds nothing to it here.)
void Live::use_upscaler(const std::string& name) {
    if (name == up_) return;
    up_ = name;
    if (name.empty()) return;
    std::string code[2];
    for (const int moves : {0, 1}) {
        const auto file = std::filesystem::path(std::getenv("NMS_TUNE")).parent_path() / "up" / (name + (moves ? ".moves.spv" : ".still.spv"));
        std::ifstream in(file, std::ios::binary);
        code[moves].assign(std::istreambuf_iterator<char>(in), {});
        if (code[moves].empty()) throw std::runtime_error("no " + file.string());
    }
    const auto of = [&](int moves) { return gt3r::render::ShaderCode{reinterpret_cast<const unsigned char*>(code[moves].data()), code[moves].size(), "", "", "", ""}; };
    const gt3r::render::ShaderCode ways[2][3] = {{of(0), of(0), of(0)}, {of(1), of(1), of(1)}};
    SDL_WaitForGPUIdle(gpu()->device());
    temporal_->set_added(ways, 0);
}

float Live::sized(Headset* headset, bool first) {
    static const float most = std::getenv("NMS_MOST") ? std::strtof(std::getenv("NMS_MOST"), nullptr) : 1, least = std::getenv("NMS_LEAST") ? std::strtof(std::getenv("NMS_LEAST"), nullptr) : 0.5f;
    if (!headset || least >= most) return most;
    size_.set_most(most, least / most);
    if (first) size_.set_fixed(0.6), size_.restart(), last_scene_ = 0; // (0.6: of what docs/QUEST.md has at 0.5 and 0.6)
    const Uint64 now = SDL_GetTicksNS();
    if (last_scene_) {
        const double ms = double(now - last_scene_) / 1e6, budget = headset->frame_ms();
        size_.frame(ms, budget, 0);
        dev_.frames[dev_.at++ % dev_.frames.size()] = float(ms);
    }
    last_scene_ = now;
    return size_.size();
}

// NMS_MOVERS=1: whether what the engine says of the last frame, of all that moves, is what it said was then: each hundredth frame how many are, how many are not, and the first of those.
static void check_movers(const Scene& scene, unsigned long long frame_, const gt3r::render::Vec3& shift) {
    static int shifts = 0;
    struct Was { std::array<float, 16> world; std::vector<std::array<float, 4>> rows; };
    using All = std::map<std::pair<std::uint64_t, std::uint32_t>, std::vector<Was>>; // (alike ones change their order from frame to frame)
    struct Off { int count = 0; float said = 0, truly = 0; };
    static All last;
    static int frames, same, still, unknown;
    static std::map<std::string, Off> names;
    static std::map<std::string, std::pair<int, int>> often; // looked at, moved
    All now;
    for (const Item& i : scene.meshes) {
        const std::pair key{i.mesh.places, i.bone_rows};
        const auto rows = scene.bones.begin() + i.bones;
        now[key].push_back({i.world, {rows, rows + i.bone_rows}});
        const auto l = last.find(key);
        if (l == last.end()) { unknown++; continue; }
        float said = 1e9f, truly = 1e9f; // (how far the nearest of the last frame's is from what is said of it, and from where this is now)
        for (const Was& w : l->second) {
            float a = 0, b = 0;
            for (std::size_t k = 0; k < 16; k++) a = std::max(a, std::abs(w.world[k] - i.was[k])), b = std::max(b, std::abs(w.world[k] - i.world[k]));
            for (std::size_t k = 0; k < i.bone_rows; k++) for (std::size_t c = 0; c < 4; c++) a = std::max(a, std::abs(w.rows[k][c] - rows[std::ptrdiff_t(i.bone_rows + k)][c])), b = std::max(b, std::abs(w.rows[k][c] - rows[std::ptrdiff_t(k)][c]));
            said = std::min(said, a), truly = std::min(truly, b);
        }
        if (said > 1e-3f) { Off& o = names[scene.materials.at(i.material).name + (i.bone_rows ? " (bones)" : "")]; o.count++, o.said = std::max(o.said, said), o.truly = std::max(o.truly, truly); }
        else truly > 0 ? same++ : still++;
        if (i.bone_rows || truly > 0) { auto& m = often[scene.materials.at(i.material).name]; m.first++, m.second += truly > 0; }
    }
    last = std::move(now);
    if (static const bool where = std::getenv("NMS_WHERE") != nullptr; where && frames % 10 == 0) { // (NMS_WHERE=1: what moves, =all: everything; where in the left eye, each tenth frame)
        const EyeViews v = SceneRenderer::views(scene);
        for (const Item& i : scene.meshes) {
            const auto& m = v.view_proj[0].m; const float x = i.world[12], y = i.world[13], z = i.world[14];
            const float cx = m[0]*x+m[4]*y+m[8]*z+m[12], cy = m[1]*x+m[5]*y+m[9]*z+m[13], cz = m[2]*x+m[6]*y+m[10]*z+m[14], cw = m[3]*x+m[7]*y+m[11]*z+m[15];
            const std::string& n = scene.materials.at(i.material).name;
            static const bool every = std::string(std::getenv("NMS_WHERE")) == "all"; if ((every || i.world != i.was) && cw > 1 && std::abs(cx) < cw && std::abs(cy) < cw) std::fprintf(stderr, "where: frame %llu %.0f,%.0f at %.1f depth %.6f radius %.2f %s%s\n", (unsigned long long)frame_, double(cx/cw*0.5f+0.5f)*2016, double(0.5f-cy/cw*0.5f)*2112, double(cw), double(cz/cw), double(i.radius), i.world != i.was ? "MOVES " : "", n.c_str());
        }
    }
    { // what is about the player, a cockpit or hands: how far it seems to have gone since the last frame by what the engine says, by the views we have; and how far the eye went
        static EyeViews before;
        const EyeViews v = SceneRenderer::views(scene);
        if (shift.x != 0 || shift.y != 0 || shift.z != 0) before.view_proj[0] = before.view_proj[0] * gt3r::render::translate({-shift.x, -shift.y, -shift.z}), before.eye[0] = before.eye[0] + shift, shifts++;
        const auto at = [](const gt3r::render::Mat4& m, const std::array<float, 16>& w) { float c[4]; for (int r = 0; r < 4; r++) c[r] = m.at(r, 0) * w[12] + m.at(r, 1) * w[13] + m.at(r, 2) * w[14] + m.at(r, 3); return std::array{c[0] / c[3], c[1] / c[3], c[3]}; };
        float most = 0, deeper = 0;
        int near = 0;
        if (before.count) for (const Item& i : scene.meshes) if (gt3r::render::length(gt3r::render::Vec3{i.world[12], i.world[13], i.world[14]} - v.eye[0]) < 3) {
            const auto a = at(v.view_proj[0], i.world), b = at(before.view_proj[0], i.was);
            if (a[2] < 0.3f || std::abs(a[0]) > 1 || std::abs(a[1]) > 1) continue;
            near++, most = std::max(most, std::hypot(a[0] - b[0], a[1] - b[1]) * 1000), deeper = std::max(deeper, std::abs(a[2] / b[2] - 1));
        }
        static float worst = 0;
        worst = std::max(worst, most);
        if (frames % 20 == 0) std::fprintf(stderr, "render: worst %.2f; about the player %d, gone %.2f thousandths of half the view, %.5f in depth; the eye %.3f m, now at %.1f %.1f %.1f; the origin moved %d times\n", double(std::exchange(worst, 0.f)), near, double(most), double(deeper), double(gt3r::render::length(v.eye[0] - before.eye[0])), double(v.eye[0].x), double(v.eye[0].y), double(v.eye[0].z), shifts);
        before = v;
    }
    if (++frames % 100) return;
    int off = 0, n = 0;
    for (const auto& [name, o] : names) off += o.count;
    std::fprintf(stderr, "render: of a hundred frames' meshes: %d moved as said, %d stood still, %d new, %d were not where it is said\n", same, still, unknown, off);
    for (const auto& [name, o] : names) if (n++ < 14) std::fprintf(stderr, "render:   %d of %s: by up to %.4f, moved %.4f\n", o.count, name.c_str(), double(o.said), double(o.truly));
    std::map<std::string, int> all;
    const auto add = [&](const char* list, const Item& i) { if (const std::string& n = scene.materials.at(i.material).name; i.world != i.was || i.bone_rows || *list != 'm') all[std::string(list) + (i.world != i.was ? ", moves" : "") + (i.bone_rows ? ", bones" : "") + ": " + n]++; };
    for (const Item& i : scene.meshes) add("meshes", i);
    for (const Item& i : scene.over) add("over", i);
    for (const Many& m : scene.many) add("instances", m.item);
    if (frames == 200) for (const auto& [name, count] : all) std::fprintf(stderr, "render:   has %d %s\n", count, name.c_str());
    for (const auto& [name, m] : often) std::fprintf(stderr, "render:   moved %d of %d: %s\n", m.second, m.first, name.c_str());
    same = still = unknown = 0, names.clear(), often.clear();
}

// The engine moves its world's origin when the player gets far from it: with a ship's pulse drive in nearly each frame. What it says of where things were in the last frame
// is then in the new place's numbers, and so is all else; only what is kept here is not. How far it moved: what most things say.
static gt3r::render::Vec3 origin_shift(const Scene& scene) {
    using All = std::map<std::pair<std::uint64_t, std::uint64_t>, std::pair<int, std::array<float, 3>>>;
    static All last;
    All now;
    for (const Item& i : scene.meshes) {
        auto& n = now[{i.mesh.places, i.mesh.indices}];
        n.first++, n.second = {i.world[12], i.world[13], i.world[14]};
    }
    std::array<std::vector<float>, 3> all;
    for (const Item& i : scene.meshes) { // (of several alike it is not known which is which)
        const auto l = last.find({i.mesh.places, i.mesh.indices});
        if (l != last.end() && l->second.first == 1 && now[l->first].first == 1) for (std::size_t k = 0; k < 3; k++) all[k].push_back(i.was[12 + k] - l->second.second[k]);
    }
    last = std::move(now);
    const std::size_t count = all[0].size();
    if (count < 3) return {};
    float by[3];
    for (std::size_t k = 0; k < 3; k++) {
        std::vector<float> one = all[k];
        std::nth_element(one.begin(), one.begin() + std::ptrdiff_t(count / 2), one.end());
        by[k] = one[count / 2];
    }
    std::size_t agree = 0;
    for (std::size_t n = 0; n < count; n++) agree += std::abs(all[0][n] - by[0]) + std::abs(all[1][n] - by[1]) + std::abs(all[2][n] - by[2]) < 0.1f;
    if (agree * 2 < count || std::abs(by[0]) + std::abs(by[1]) + std::abs(by[2]) < 8) return {};
    return {std::round(by[0]), std::round(by[1]), std::round(by[2])}; // (it goes by whole meters, hundreds at a time)
}

// What the game has cast shadows now and then, which its own picture hardly shows, would flicker in ours: in a cockpit in space the seat does in some 3% of the frames, one or two at a time.
// So a thing casts from the third frame in a row on. And a square of the far things there is drawn in one frame of some 40: not at all, then.
void Live::steady(Scene& scene) {
    if (scene.cascades.size() == 2 && scene.cascades[1].view.projection[0] * 20 < scene.cascades[0].view.projection[0]) scene.cascades.pop_back();
    casting_++;
    for (Cascade& c : scene.cascades) std::erase_if(c.meshes, [&](const Item& i) {
        Casts& o = casts_[i.mesh.vertices ^ i.mesh.indices << 20 ^ i.mesh.places << 40];
        if (o.last != casting_) o.times = o.last + 1 == casting_ ? o.times + 1 : 1, o.last = casting_;
        return o.times < 3;
    });
    if (casting_ % 256 == 0) std::erase_if(casts_, [&](const auto& o) { return o.second.last + 1 < casting_; });
}

Live::Frame Live::take() {
    taker_ = std::this_thread::get_id();
    Frame f;
    Scene& scene = f.scene;
    Space space;
    std::vector<Address> seas;
    std::vector<Wave> waves;
    const auto seas_of_now = [&] { std::vector<Address> all; for (auto& [at, left] : seas_) if (left > 0) left--, all.push_back(at); return all; };
    Address of_frame;
    {
        const std::lock_guard hold(next_lock_);
        std::swap(scene, next_), f.sun = sun_, space = space_, waves = waves_, seas = seas_of_now(), of_frame = of_frame_, f.there = eyes_there_;
        if (vr()) scene.view = eyes_views_[0], scene.right = eyes_views_[1], scene.eyes = 2;
        if (vr() && eyes_known_ != 3) scene.meshes.clear(), scene.grounds.clear(), scene.rocks.clear(); // (a menu)
        eyes_known_ = 0;
    }
    const std::lock_guard hold(drawing_);
    { const std::lock_guard things(things_lock_); lost_.clear(); }
    wait(1);
    if (failed_) return f;
    scene.time = own.get<float>(0x14724a004);
    scene.time = even_.at(scene.time);
    scan(scene.scan);
    if (static const bool tell = std::getenv("NMS_TIMES"); tell && frame_ % 500 < 48) std::fprintf(stderr, "render: clock in frame %u: %.5f, shown %.5f, real %.5f\n", frame_, double(own.get<float>(0x14724a004)), double(scene.time), double(SDL_GetTicksNS() % 1000000000000ull) / 1e9);
    f.world = !scene.meshes.empty() || !scene.grounds.empty();
    if (!f.world) {
        if (vr() && scene.galaxy.stars.buffer) color_galaxy(scene.galaxy);
        return f;
    }
    if (of_frame) scene.lamps = lamps_of(own, of_frame);
    steady(scene);
    scene.cave = cave_light(own);
    if (torch_on(own)) {
        const Vec3 eye = SceneRenderer::views(scene).eye[0];
        torch_.on++;
        if (std::ranges::any_of(scene.lamps, [&](const Lamp& l) { return l.soft && l.reach > 50 && gt3r::render::length(Vec3{l.at[0], l.at[1], l.at[2]} - eye) < 3; })) torch_.there++;
    }
    torch_.fewest = std::min(torch_.fewest, scene.lamps.size()), torch_.most = std::max(torch_.most, scene.lamps.size());
    if (!scene.rocks.empty()) scene.rock = ground_of(own, scene.rocks.front().material);
    if (last_ != frame_ || (frame_ + 1) % 8 == 0) { // (it changes slowly)
        const EyeViews views = SceneRenderer::views(scene);
        find_passes();
        f.sky = nearest_sky(own, passes_, {views.eye[0].x, views.eye[0].y, views.eye[0].z}, seas), f.sky->nebulae = space, f.sky->sea.waves = std::move(waves);
    }
    if ((frame_ + 1) % 8 == 0) globes_.clear(), rings_.clear();
    for (const Item& i : scene.globes) {
        auto g = globes_.find(i.material);
        if (g == globes_.end()) g = globes_.emplace(i.material, globe_of(own, i.material)).first;
        f.globes.push_back(g->second), f.globes.back().at = {i.world[12], i.world[13], i.world[14]}, f.globes.back().gas = i.gas;
    }
    if (!f.globes.empty()) rims(f.globes);
    for (const Item& i : scene.rings) {
        auto r = rings_.find(i.material);
        if (r == rings_.end()) r = rings_.emplace(i.material, ring_of(own, i.material)).first;
        const float size = std::hypot(i.world[4], i.world[5], i.world[6]);
        f.rings.push_back(r->second), f.rings.back().at = {i.world[12], i.world[13], i.world[14]}, f.rings.back().up = {i.world[4] / size, i.world[5] / size, i.world[6] / size};
    }
    f.shift = origin_shift(scene);
    if (vr()) f.laid = effects(f.sun, scene.time);
    if (static const bool check = std::getenv("NMS_MOVERS") != nullptr; check) check_movers(scene, frame_, f.shift);
    return f;
}

bool Live::switches() { static const bool is = std::getenv("NMS_SWITCH") != nullptr; return is; } // (not as the library loads: on the headset args.txt is read after that)
void Live::dev(const char* what, float how) {
    if (!std::strcmp(what, "rank")) { first_ = how > 0; return; }
    const std::lock_guard hold(next_lock_); asked_.emplace_back(what, how);
}
const char* Live::tag_picture() { return std::exchange(tagged_, false) ? tag_seen_.c_str() : nullptr; }
void Live::apply(const View& view) {
    std::vector<std::pair<std::string, float>> asked;
    { const std::lock_guard hold(next_lock_); asked.swap(asked_); }
    for (const auto& [what, how] : asked) {
        if (what == "game") theirs_ = switches() && how > 0;
        else if (what == "tag") tag_wanted_ = true;
        else if (what == "go") going_.begin(own, int(how));
        else if (what == "msaa") dev_.samples = int(how);
        else if (what == "size") dev_.fixed = how > 0, dev_.size = how;
        else if (what == "shown") dev_.shown = how == 100 ? Dev::All100 : Dev::All120;
        else if (what == "torch") torch_held_ = int(how); // 0 off, 1 on, -1 as the game has it
        else if (what == "display") dev_.panels = how > 0;
        else if (what == "dots") dev_.evenly = int(how) & 1, dev_.blue = int(how) & 2;
        else std::fprintf(stderr, "render: no setting %s\n", what.c_str());
        std::fprintf(stderr, "render: frame %u: %s %g\n", frame_, what.c_str(), double(how));
    }
    going_.step(own, view);
    if (torch_held_ >= 0) set_torch(own, torch_held_ > 0);
    if (!tag_wanted_.exchange(false)) return;
    const std::size_t have = std::min(dev_.at, dev_.frames.size());
    double sum = 0;
    for (std::size_t k = 0; k < have; k++) sum += double(dev_.frames[k]);
    char text[500];
    std::snprintf(text, sizeof text, "frame %u, %.1f ms each over the last %zu, GPU %.1f + %.1f ms\ndrawn %dx%d, shown %dx%d; %s; %s, dither %d%d, plants' motion %d, thin %d, without %x\n", frame_, have ? sum / double(have) : 0.0, have, double(dev_.card), double(beside_),
                  dev_.drawn_w, dev_.drawn_h, dev_.shown_w, dev_.shown_h, theirs_ ? "the game's picture" : "ours", dev_.samples > 1 ? dev_.samples > 2 ? "MSAA 4x" : "MSAA 2x" : "TAAU", dev_.evenly, dev_.blue, dev_.sway, dev_.thin, dev_.without);
    if (const std::string to = drop_tag(own, view, text); !to.empty()) tag_ = to, tag_seen_ = to + "/seen.ppm", tagged_ = true;
}

bool Live::draw(SDL_GPUCommandBuffer*& cmd, const Goal& goal, Frame&& frame) {
    const auto [target, format, own_w, own_h, most_w, most_h, headset] = goal;
    Scene& scene = frame.scene;
    {
        const std::lock_guard hold(drawing_);
        frame_++;
    }
    if (failed_) return false;
    if (!frame.world) { // a menu, or loading
        const bool galaxy = scene.galaxy.stars.buffer;
        if (!vr() || (scene.panels.empty() && !galaxy)) return false;
        scene.view = frame.there[0], scene.right = frame.there[1], scene.eyes = 2;
        if (headset) headset->place(scene.view, scene.right), headset->sizes(most_w, most_h, most_w, most_h);
        drawing_.lock();
        if (times) SDL_TimeGPUCommandBuffer(cmd, frame_);
        try {
            if (galaxy) {
                if (!galaxy_ || most_w != galaxy_w_ || most_h != galaxy_h_) galaxy_ = std::make_unique<GalaxyPicture>(*gpu(), format, is_srgb(format), galaxy_w_ = most_w, galaxy_h_ = most_h);
            }
            if (panels_) panels_->shown(0, 0);
            draw_panels(cmd, scene, goal, !galaxy || !galaxy_->draw(cmd, scene, *this, SceneRenderer::views(scene), target));
        }
        catch (const std::exception& e) { std::fprintf(stderr, "render: %s; no more of ours\n", e.what()), failed_ = true; }
        return true;
    }
    if (headset) headset->place(scene.view, scene.right);
    apply(scene.view);
    if (theirs_ && vr()) {
        if (headset) headset->sizes(most_w, most_h, most_w, most_h);
        return false;
    }
    drawing_.lock();
    const Timed timed{drawing_time_};
    galaxy_.reset(); // (its pictures are large)
    const Tune::Line* const tuned = tune();
    const float usual = sized(headset, last_ + 1 != frame_), share = tuned && tuned->size > 0 ? tuned->size : dev_.fixed ? dev_.size : usual;
    const auto part_of = [&](int own, int most) { return std::clamp(int(std::lround(float(own) * share / 8)) * 8, 8, most); };
    // (Of the target as much is drawn as is shown: nothing is made anew when it changes.)
    static const char* const usual_cuts = std::getenv("NMS_CUTS");
    Cuts cuts = cuts_of(tuned && !tuned->cuts.empty() ? tuned->cuts : usual_cuts ? usual_cuts : "");
    if (!tuned && dev_.samples > 1 && vr()) cuts.msaa = dev_.samples, cuts.lean = true;
    if (!tuned && !dev_.sway) cuts.sway = 0;
    if (!tuned && !dev_.behind) cuts.behind = false;
    if (dev_.nook < 0) dev_.nook = cuts.nook, dev_.nook_around = cuts.nook_around, dev_.nook_ground = cuts.nook_ground, dev_.grass = cuts.grass, dev_.grass_from = cuts.grass_from > 0 ? cuts.grass_from : std::max(cuts.sway, 7.5f);
    if (!tuned && vr()) cuts.nook = dev_.nook, cuts.nook_around = dev_.nook_around, cuts.nook_ground = dev_.nook_ground != 0, cuts.grass = dev_.grass, cuts.grass_from = dev_.grass_from;
    const bool samples = cuts.msaa > 1; // (then nothing is enlarged here: as much is shown as is drawn)
    const float shown = tuned ? tuned->shown : dev_.shown == Dev::All100 ? 5 / 6.f : 1;
    int shown_w = !vr() ? most_w : std::min(int(std::lround(float(most_w) * shown / 8)) * 8, most_w), shown_h = !vr() ? most_h : std::min(int(std::lround(float(most_h) * shown / 8)) * 8, most_h);
    const int width = part_of(own_w, shown_w), height = part_of(own_h, shown_h);
    if (samples) shown_w = width, shown_h = height;
    if (headset) headset->sizes(width, height, shown_w, shown_h);
    dev_.drawn_w = width, dev_.drawn_h = height, dev_.shown_w = shown_w, dev_.shown_h = shown_h;
    const bool in_parts = tuned && tuned->parts;
    timer_.time(cmd, Uint64(in_parts ? 0 : std::lround(share * 1000)) << 32 | (frame_ & 0xffffff)); // (from here to its end)
    try {
        if (static const auto now = swap_folder() / "now"; now.has_parent_path() && renderer_ && frame.sky && frame_ % 16 == 0) { // (shaders changed while it runs: swapped.h)
            std::error_code none;
            if (std::filesystem::remove(now, none)) SDL_WaitForGPUIdle(gpu()->device()), renderer_.reset(), panels_.reset(), std::fprintf(stderr, "render: frame %u: shaders made again\n", frame_);
        }
        if (renderer_ && cuts != cuts_ && SceneRenderer::alike(cuts, cuts_)) renderer_->use(cuts_ = cuts);
        if (renderer_ && cuts != cuts_ && frame.sky) SDL_WaitForGPUIdle(gpu()->device()), renderer_.reset();
        if (!renderer_ || most_w != w_ || most_h != h_ || format != format_) {
            w_ = most_w, h_ = most_h, format_ = format;
            const char *const eyes = std::getenv("NMS_EYES");
            eyes_ = vr() || (eyes && std::atoi(eyes) == 2) ? 2 : 1;
            up_.clear();
            temporal_ = std::make_unique<Temporal>(*gpu(), format, is_srgb(format), eyes_, w_, h_);
            renderer_ = std::make_unique<SceneRenderer>(*gpu(), Temporal::kColor, w_, h_, eyes_, cuts_ = cuts);
            if (both_) SDL_ReleaseGPUTexture(gpu()->device(), both_);
            if (before_) SDL_ReleaseGPUTexture(gpu()->device(), before_), before_ = nullptr;
            const SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D_ARRAY, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, Uint32(w_), Uint32(h_), 2, 1, SDL_GPU_SAMPLECOUNT_1, 0};
            both_ = eyes_ > 1 && !vr() ? SDL_CreateGPUTexture(gpu()->device(), &info) : nullptr;
        }
        if (static const bool check = std::getenv("NMS_ARGS") != nullptr; check && last_ + 1 != frame_ && !SDL_WaitForGPUIdle(gpu()->device())) std::fprintf(stderr, "render: frame %u: the card is lost before ours: %s\n", frame_, SDL_GetError());
        if (!learned_) learned_ = std::make_unique<Learned>(gpu()->device());
        learned_->begin(cmd, submitted_, submitted_ - std::uint32_t(under_way_.size())), learn(scene, frame.sky && frame.sky->known ? &frame.sky->planet : nullptr);
        if (eyes_ > 1 && !vr()) scene.eyes = 2, scene.right = scene.view, scene.right.view[12] -= 0.063f; // (6.3 cm to the right)
        temporal_->set_part(width, height, shown_w, shown_h);
        const bool first = last_ + 1 != frame_;
        if (first) began_ = frame_;
        last_ = frame_;
        if (first || samples) temporal_->restart();
        if (static const bool check = std::getenv("NMS_ARGS") != nullptr; check && frame_ - began_ < 40) {
            std::size_t particles = 0, bones = scene.bones.size(), cast = 0, corners = 0, most = 0;
            for (const Emitter& e : scene.emitters) particles += e.particles.size();
            for (const Cascade& c : scene.cascades) cast += c.meshes.size() + c.grounds.size() + c.many.size();
            for (const auto* l : {&scene.meshes, &scene.grounds, &scene.over, &scene.around}) for (const Item& i : *l) corners += i.count, most = std::max<std::size_t>(most, i.count);
            std::fprintf(stderr, "render: frame %u: %zu meshes, %zu ground, %zu around, %zu over, %zu plants, %zu casting, %zu lamps, %u stars, %zu emitters with %zu, %zu rows; %zu corners, the most %zu\n", frame_, scene.meshes.size(), scene.grounds.size(), scene.around.size(), scene.over.size(), scene.many.size(), cast, scene.lamps.size(), scene.stars.count, scene.emitters.size(), particles, bones, corners, most);
        }
        if (const auto& s = frame.shift; s.x != 0 || s.y != 0 || s.z != 0) temporal_->shifted(s), renderer_->shifted(s);
        const EyeViews views = SceneRenderer::views(scene);
        if (frame.sky) renderer_->light(*frame.sky, frame.sun, scene);
        if (frame.sky && frame.sky->ground.known) { // (the game gives a planet's grass another color at times; it is well to know that it was the game)
            const auto &one = frame.sky->ground.palette[1], &two = frame.sky->ground.palette[3];
            static std::array<float, 6> last{};
            const std::array<float, 6> now{one[0], one[1], one[2], two[0], two[1], two[2]};
            float off = 0;
            for (std::size_t k = 0; k < 6; k++) off = std::max(off, std::abs(now[k] - last[k]));
            if (off > 0.02f) std::fprintf(stderr, "render: frame %u, the grass's colors, hue, saturation, value: %.3f %.3f %.3f; %.3f %.3f %.3f\n", frame_, double(now[0]), double(now[1]), double(now[2]), double(now[3]), double(now[4]), double(now[5])), last = now;
        }
        renderer_->globes = std::move(frame.globes), renderer_->rings = std::move(frame.rings);
        renderer_->part_done = nullptr;
        if (static const bool check = std::getenv("NMS_ARGS") != nullptr; check && frame_ - began_ < 40) {
            const auto part = [this](SDL_GPUCommandBuffer*& c, const char* name) {
                SDL_GPUFence* const fence = SDL_SubmitGPUCommandBufferAndAcquireFence(c);
                if (!fence || !SDL_WaitForGPUFences(gpu()->device(), true, &fence, 1)) std::fprintf(stderr, "render: frame %u: the card is lost after %s: %s\n", frame_, name, SDL_GetError());
                if (fence) SDL_ReleaseGPUFence(gpu()->device(), fence);
                c = SDL_AcquireGPUCommandBuffer(gpu()->device());
                if (!c) throw std::runtime_error(SDL_GetError());
            };
            part(cmd, "what comes before the scene"), renderer_->part_done = part;
        }
        if (static const bool check = std::getenv("NMS_ARGS") != nullptr; check && frame_ - began_ < 40) check_counts(scene);
        std::uint32_t part = 0;
        if (in_parts) renderer_->part_done = [&](SDL_GPUCommandBuffer*& c, const char* name) {
            if (tune_.by_part.size() <= part) tune_.by_part.push_back({name, {}});
            SDL_SubmitGPUCommandBuffer(c);
            if (!(c = SDL_AcquireGPUCommandBuffer(gpu()->device()))) throw std::runtime_error(SDL_GetError());
            timer_.time(c, Uint64(++part) << 24 | (frame_ & 0xffffff));
        };
        renderer_->dots = tuned && tuned->dots >= 0 ? std::uint32_t(tuned->dots) : (dev_.evenly ? SceneRenderer::DotsEvenly : 0u) | (dev_.blue ? SceneRenderer::DotsBlue : 0u);
        renderer_->without = tuned ? tuned->without : dev_.without;
        const bool lens = headset && cuts.lens && (tuned ? tuned->lens : dev_.lens);
        renderer_->hidden = lens ? headset->lenses(scene.view, scene.right, 0.02f, 1) : Lenses::Numbers{};
        temporal_->lenses = lens ? headset->lenses(scene.view, scene.right, 0, 0) : Lenses::Numbers{};
        TemporalOptions how;
        if (samples) how.spread = 0;
        how.blocks = cuts.blocks && (cuts.coarse[0] || cuts.coarse[1] || cuts.coarse[2]);
        how.thin = !tuned && !dev_.thin ? 0 : cuts.thin;
        how.wafts = 9; // (sparks and beams: nothing of the last frames where they are)
        for (; !under_way_.empty() && SDL_QueryGPUFence(gpu()->device(), under_way_.front()); under_way_.pop_front()) SDL_ReleaseGPUFence(gpu()->device(), under_way_.front());
        renderer_->under_way = under_way_.size();
        renderer_->draw(cmd, scene, *this, temporal_->jittered(views, how), temporal_->color(), temporal_->part(), temporal_->bias(how));
        if (!samples) renderer_->movers(cmd, scene, *this, *temporal_, views);
        if (!(tuned ? tuned->panels : dev_.panels)) scene.panels.clear();
        if (!(tuned ? tuned->body : dev_.body)) scene.body.clear();
        const Effects none, &laid = !(tuned ? tuned->effects : dev_.effects) ? none : frame.laid;
        const bool reads = laid.reads();
        effects_said_ = laid;
        if (reads && !before_) {
            const SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D_ARRAY, format, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, Uint32(w_), Uint32(h_), 2, 1, SDL_GPU_SAMPLECOUNT_1, 0};
            if (!(before_ = SDL_CreateGPUTexture(gpu()->device(), &info))) throw std::runtime_error(SDL_GetError());
        } else if (!reads && before_) SDL_ReleaseGPUTexture(gpu()->device(), before_), before_ = nullptr;
        if (in_parts) renderer_->part_done(cmd, "what moves");
        use_upscaler(tuned ? tuned->up : std::string());
        static const std::array<std::byte, 16> nothing{};
        gt3r::render::TemporalAdded other;
        other.is = !up_.empty(), other.numbers = nothing;
        temporal_->resolve(cmd, views, both_ ? both_ : reads ? before_ : target, how, {}, other);
        if (in_parts) renderer_->part_done(cmd, "the upscaler");
        if (frame_ % 100 == 0) std::fprintf(stderr, "render: frame %u: %zu pieces of the display, %zu of the body before it%s%s\n", frame_, scene.panels.size(), scene.body.size(), laid.any() ? ", effects" : "", reads ? " that read the picture" : "");
        if (const char* const at = views_at(); at && frame_ == std::uint32_t(std::atoi(at))) for (const auto* all : {&scene.body, &scene.panels}) for (const Item& i : *all) {
            const std::uint64_t picture = scene.materials.at(i.material).color;
            const std::lock_guard hold(things_lock_);
            const auto t = things_.find(picture);
            const auto in_view = [&](std::size_t k) { const auto& v = scene.view.view; return v[k] * i.world[12] + v[4 + k] * i.world[13] + v[8 + k] * i.world[14] + v[12 + k]; };
            std::fprintf(stderr, "render: %s: %u corners, at %.2f %.2f %.2f, axes %.3f %.3f %.3f, radius %.3f; mesh %lx %lx, panel %x, flags %x, tint %.2f, color %lx; picture %ux%u\n", all == &scene.body ? "body" : "panel", i.count, double(in_view(0)), double(in_view(1)), double(in_view(2)),
                double(std::hypot(i.world[0], i.world[1], i.world[2])), double(std::hypot(i.world[4], i.world[5], i.world[6])), double(std::hypot(i.world[8], i.world[9], i.world[10])), double(learned_->radius(i, [&](std::uint64_t which) { SDL_GPUBuffer* const b = things_.contains(which) ? things_[which].buffer : nullptr; return b ? Learned::Bytes{b, things_[which].size} : Learned::Bytes{}; })),
                (unsigned long)i.mesh.places, (unsigned long)i.mesh.indices, unsigned(scene.materials.at(i.material).panel), unsigned(scene.materials.at(i.material).flags), double(scene.materials.at(i.material).tint[3]), (unsigned long)picture,
                t == things_.end() ? 0 : t->second.image.extent.width, t == things_.end() ? 0 : t->second.image.extent.height);
        }
        // (In a pass of its own: within the upscaler's, with a depth buffer there, it took 0.65 ms more.)
        if (!both_ && (!scene.panels.empty() || laid.any())) make_panels(goal, scene.eyes), panels_->shown(shown_w, shown_h);
        if (!both_) draw_panels(cmd, scene, goal, false, laid.any() ? &laid : nullptr, before_);
        if (both_) {
            SDL_GPUBlitInfo blit{};
            blit.source = {both_, 0, 0, 0, 0, Uint32(w_), Uint32(h_)}, blit.destination = {target, 0, 0, 0, 0, Uint32(w_), Uint32(h_)};
            blit.load_op = SDL_GPU_LOADOP_DONT_CARE, blit.filter = SDL_GPU_FILTER_NEAREST;
            SDL_BlitGPUTexture(cmd, &blit);
        }
        if (in_parts && tune_.by_part.size() <= part) tune_.by_part.push_back({"what is left", {}});
        learned_->read_back(cmd);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "render: %s; no more of ours\n", e.what());
        failed_ = true;
    }
    if (frame_ % 100 == 0) {
        std::fprintf(stderr, "render: frame %u, %d drawn, %d left out, %d moved; a frame: %.2f ms reading lists, %.2f to draw, %.2f waiting for the card\n", frame_, renderer_ ? renderer_->drawn : 0, renderer_ ? renderer_->left_out : 0, renderer_ ? renderer_->moving : 0,
                     double(reading_.exchange(0)) / 1e8, double(drawing_time_.exchange(0)) / 1e8, double(waited_.exchange(0)) / 1e8);
    }
    return true;
}

void Live::controls() {
    if (ImGui::Button("Drop a tag")) tag();
    ImGui::SameLine(), ImGui::Text("%s", tag_.empty() ? "(or hold both sticks down)" : ("last: " + tag_.substr(tag_.rfind('/') + 1)).c_str());
    ImGui::SameLine(820);
    ImGui::BeginDisabled(!switches());
    bool theirs = theirs_;
    if (ImGui::Checkbox("the game's own renderer", &theirs)) theirs_ = theirs;
    ImGui::EndDisabled();
    ImGui::SeparatorText("Antialiasing");
    ImGui::RadioButton("TAAU", &dev_.samples, 1), ImGui::SameLine();
    ImGui::RadioButton("MSAA 2x", &dev_.samples, 2), ImGui::SameLine();
    ImGui::RadioButton("MSAA 4x", &dev_.samples, 4), ImGui::SameLine();
    ImGui::BeginDisabled(dev_.samples > 1);
    ImGui::Checkbox("leave out what is hidden", &dev_.behind), ImGui::SameLine();
    ImGui::Checkbox("plants' own motion", &dev_.sway), ImGui::SameLine();
    ImGui::Checkbox("thin things steadied", &dev_.thin);
    ImGui::EndDisabled();
    ImGui::Checkbox(dev_.samples > 1 ? "dither: another each frame" : "dither: even over time", &dev_.evenly), ImGui::SameLine();
    ImGui::Checkbox("dither: blue noise", &dev_.blue);
    ImGui::SeparatorText("Shown size (of the headset's own)");
    ImGui::RadioButton("120%", &dev_.shown, Dev::All120), ImGui::SameLine();
    ImGui::RadioButton("100%, to compare", &dev_.shown, Dev::All100);
    ImGui::SeparatorText("Drawn size (before the upscaler)");
    int fixed = dev_.fixed;
    ImGui::RadioButton("Dynamic", &fixed, 0), ImGui::SameLine();
    ImGui::RadioButton("Fixed", &fixed, 1), ImGui::SameLine();
    dev_.fixed = fixed;
    ImGui::BeginDisabled(!dev_.fixed);
    ImGui::SetNextItemWidth(400), ImGui::SliderFloat("##size", &dev_.size, 0.4f, 1, "%.2f");
    ImGui::EndDisabled();
    ImGui::SeparatorText("Grass");
    const auto slide = [](const char* name, float& v, float from, float to, const char* as, float at) { ImGui::SameLine(at), ImGui::SetNextItemWidth(330), ImGui::SliderFloat(name, &v, from, to, as); };
    ImGui::NewLine();
    slide("occlusion", dev_.nook, 0, 3, "%.2f", 15), slide("reach", dev_.nook_around, 0.1f, 2, "%.2f m", 560);
    bool under = dev_.nook_ground != 0;
    ImGui::SameLine(1010);
    if (ImGui::Checkbox("on the ground", &under)) dev_.nook_ground = under;
    float kept = 1 - dev_.grass;
    ImGui::NewLine();
    slide("kept far off", kept, 0, 1, "%.2f", 15), slide("thinner from", dev_.grass_from, 2, 60, "%.0f m", 560);
    dev_.grass = 1 - kept;
    ImGui::SeparatorText("Now");
    double sum = 0;
    float worst = 0;
    const std::size_t have = std::min(dev_.at, dev_.frames.size());
    for (std::size_t k = 0; k < have; k++) sum += double(dev_.frames[k]), worst = std::max(worst, dev_.frames[k]);
    const double each = have ? sum / double(have) : 0;
    ImGui::Text("%.1f ms a frame (%.1f fps), slowest %.1f; GPU %.1f ms ours + %.1f the game's", each, each > 0 ? 1000 / each : 0.0, double(worst), double(dev_.card), double(beside_));
    ImGui::Text("drawn %d x %d, shown %d x %d an eye", dev_.drawn_w, dev_.drawn_h, dev_.shown_w, dev_.shown_h);
    ImGui::PlotLines("##frames", dev_.frames.data(), int(dev_.frames.size()), int(dev_.at % dev_.frames.size()), nullptr, 0, 60, {ImGui::GetContentRegionAvail().x, 90});
    ImGui::SeparatorText("Drawn");
    ImGui::Checkbox("display", &dev_.panels), ImGui::SameLine();
    ImGui::Checkbox("body", &dev_.body), ImGui::SameLine();
    ImGui::Checkbox("effects", &dev_.effects), ImGui::SameLine();
    ImGui::Checkbox("lens outline", &dev_.lens);
    int k = 0;
    for (const auto& p : kParts) {
        bool on = !(dev_.without & p.part);
        if (k++ % 6) ImGui::SameLine(float((k - 1) % 6) * 205 + 15);
        if (ImGui::Checkbox(p.name, &on)) dev_.without = on ? dev_.without & ~std::uint32_t(p.part) : dev_.without | std::uint32_t(p.part);
    }
}

void Live::wait(std::size_t keep) {
    if (under_way_.size() <= keep) return;
    const Timed timed{waited_};
    for (; under_way_.size() > keep; under_way_.pop_front()) SDL_WaitForGPUFences(gpu()->device(), true, &under_way_.front(), 1), SDL_ReleaseGPUFence(gpu()->device(), under_way_.front());
}
void Live::finish(SDL_GPUCommandBuffer* cmd) {
    if (SDL_GPUFence* const fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd)) {
        under_way_.push_back(fence), submitted_++;
        if (static const bool alone = std::getenv("NMS_ONE_FRAME") != nullptr; alone) wait(); // (as it was, for comparing)
        for (const auto& t : timer_.take(gpu()->device())) {
            card_ += std::uint64_t(t.ms * 1e6), card_count_++;
            if (!(std::uint32_t(t.tag >> 24) & 255)) dev_.card += (float(t.ms) - dev_.card) / 16;
            const std::uint32_t part = std::uint32_t(t.tag >> 24) & 255;
            if (tune_.rounds && !part) if (const int w = tune_.whose[(t.tag & 0xffffff) % 64]; w >= 0) tune_.each[std::size_t(w)].push_back(float(t.ms));
            if (tune_.counts && std::uint32_t(t.tag & 0xffffff) >= (tune_.counts & 0xffffff)) {
                tune_.ms += t.ms, tune_.n += !part;
                if (part < tune_.by_part.size()) tune_.by_part[part].second.first += t.ms, tune_.by_part[part].second.second++;
            }
            if (t.tag >> 32) size_.drawn(t.ms + double(beside_), float(t.tag >> 32) / 1000);
        }
        if (frame_ % 100 == 0 && last_ == frame_ && size_.size() > 0)
            std::fprintf(stderr, "render: frame %u drawn at %.3f of the headset's size, shown %d x %d; the last second's slow ones %.1f ms, %.1f of it beside the card; last moved: %s\n", frame_, double(size_.size()), dev_.shown_w, dev_.shown_h, size_.slow_ms(), double(beside_), size_.why());
        if (frame_ % 100 == 0 && card_count_) {
            const SceneRenderer::Work none{}, &w = renderer_ ? renderer_->work : none;
            std::fprintf(stderr, "render: times to frame %u, a frame: card %.2f ms (of %u); %d passes, %d draws, %d indirect, %.2f million triangles without those; and the upscaler's\n", frame_, double(card_) / 1e6 / card_count_, card_count_, w.passes, w.draws, w.indirect, double(w.triangles) / 1e6);
            card_ = 0, card_count_ = 0;
            std::fprintf(stderr, "render: lamps: %zu to %zu; the torch on in %u frames, its lamp there in %u\n", std::min(torch_.fewest, torch_.most), torch_.most, torch_.on, torch_.there);
            torch_ = {};
            if (renderer_) std::fprintf(stderr, "%s\n", renderer_->surroundings().c_str());
            const Effects& e = effects_said_;
            std::fprintf(stderr, "render: effects: edges %.3f %.3f %.3f, low %.3f, hit %.3f %.3f %.3f, fade %.3f\n", double(e.edges[0]), double(e.edges[1]), double(e.edges[2]), double(e.low[0]), double(e.hit[0]), double(e.hit[1]), double(e.hit[3]), double(e.fade[3]));
            if (learned_) std::fprintf(stderr, "render: known to frame %u: %d meshes, %d pictures, %d pieces of ground, %.0f MB read back, %d waiting; %d too small, %d outside, %d hidden, %d drawn with fewer triangles\n", frame_, learned_->count.meshes, learned_->count.pictures, learned_->count.pieces,
                                       double(learned_->count.bytes) / 1e6, learned_->count.waiting, w.small, w.outside, w.hidden, w.simpler);
        }
    }
}
void Live::done() { drawing_.unlock(); }

} // namespace nms
