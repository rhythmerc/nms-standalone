#include "render/tags.h"

#include "render/device.h"
#include "render/render.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace nms {
namespace {

// The game's own things, in the build tools/recomp/image.py takes: what all of it hangs on, the simulation in that, and in it the player and what is around them.
constexpr Address kGame = 0x146f76958, kSimulation = 0x4cd620, kPlayer = kSimulation + 0x25f870, kAround = kSimulation + 0xac930;
constexpr Address kPlace = 0x360, kTorch = 0x5828, kNearest = 0x2bc, kUp = 0x600, kSystem = kSimulation + 0x265b20;

using V = std::array<float, 3>;
V operator-(const V& a, const V& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V operator*(const V& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
V operator+(const V& a, const V& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
float dot(const V& a, const V& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V cross(const V& a, const V& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
V unit(const V& a) { const float l = std::sqrt(dot(a, a)); return l > 0 ? a * (1 / l) : V{0, 1, 0}; }
V flat(const V& a, const V& up) { return unit(a - up * dot(a, up)); }
V looks(const View& v) { return {-v.view[2], -v.view[6], -v.view[10]}; }
V eye_of(const View& v) { const auto& m = v.view; V e; for (std::size_t k = 0; k < 3; k++) e[k] = -(m[4 * k] * m[12] + m[4 * k + 1] * m[13] + m[4 * k + 2] * m[14]); return e; }

struct Here { Address game = 0; V player{}, up{}; // (the player in the system, wherever the world's origin is just now)
    int which = -1; std::uint64_t system = 0; };
Here here(const Memory& m) {
    Here h;
    h.game = m.get<Address>(kGame);
    if (!h.game) return h;
    h.player = m.get<V>(h.game + kPlayer + kPlace), h.up = unit(m.get<V>(h.game + kAround + kUp)), h.which = m.get<int>(h.game + kAround + kNearest), h.system = m.get<std::uint64_t>(h.game + kSystem);
    return h;
}

} // namespace

std::string tags_folder() {
    if (const char* const s = std::getenv("NMS_TAGS")) return s;
    const char* const home = std::getenv("NMS_HOME");
    return (std::filesystem::absolute(home ? home : ".").parent_path() / "tags").string();
}

void set_torch(const Memory& memory, bool on) {
    if (const auto game = memory.get<Address>(kGame)) *reinterpret_cast<std::uint8_t*>(game + kPlayer + kTorch) = on;
}
bool torch_on(const Memory& memory) {
    const auto game = memory.get<Address>(kGame);
    return game && memory.get<std::uint8_t>(game + kPlayer + kTorch);
}

std::string drop_tag(const Memory& memory, const View& view, const std::string& settings) {
    namespace fs = std::filesystem;
    const Here h = here(memory);
    if (!h.game) return {};
    const std::time_t now = std::time(nullptr);
    char name[32];
    std::strftime(name, sizeof name, "%m%d-%H%M%S", std::localtime(&now));
    const fs::path to = fs::path(tags_folder()) / name;
    std::error_code e;
    fs::create_directories(to, e);
    const V at = h.player, up = h.up, look = looks(view), eye = eye_of(view);
    std::ofstream out(to / "tag.txt");
    char line[400];
    const auto put = [&](const char* form, auto... v) { std::snprintf(line, sizeof line, form, v...); out << line << '\n'; };
    put("at %.4f %.4f %.4f", double(at[0]), double(at[1]), double(at[2]));
    put("looks %.5f %.5f %.5f", double(look[0]), double(look[1]), double(look[2]));
    put("pitch %.2f", double(std::asin(std::clamp(dot(look, up), -1.f, 1.f)) * 57.29578f));
    put("system %llx", (unsigned long long)h.system);
    put("planet %d", h.which);
    put("clock %lld", (long long)now);
    put("torch %d", int(memory.get<std::uint8_t>(h.game + kPlayer + kTorch)));
    put("up %.5f %.5f %.5f", double(up[0]), double(up[1]), double(up[2]));
    put("eye %.3f %.3f %.3f", double(eye[0]), double(eye[1]), double(eye[2]));
    out << settings;
    if (!out.flush()) return std::fprintf(stderr, "tag: %s cannot be written\n", to.c_str()), std::string{};
    if (const char* const home = std::getenv("NMS_HOME")) fs::copy(fs::path(home) / "HelloGames", to / "HelloGames", fs::copy_options::recursive | fs::copy_options::overwrite_existing, e);
    std::fprintf(stderr, "tag: %s\n", to.c_str());
    return to.string();
}

void Going::begin(const Memory& memory, int which) {
    std::ifstream in(std::filesystem::path(tags_folder()) / ("go" + (which > 1 ? std::to_string(which) : std::string{})));
    std::uint64_t system = 0;
    int planet = -1, got = 0;
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string what;
        words >> what;
        if (what == "at") got += bool(words >> at_[0] >> at_[1] >> at_[2]);
        else if (what == "looks") got += bool(words >> look_[0] >> look_[1] >> look_[2]);
        else if (what == "system") words >> std::hex >> system;
        else if (what == "planet") words >> planet;
    }
    const Here h = here(memory);
    if (got != 2 || !h.game) return void(std::fprintf(stderr, "tag: nowhere to go\n"));
    if ((system && system != h.system) || planet != h.which) return void(std::fprintf(stderr, "tag: that is at planet %d of %llx, this is %d of %llx\n", planet, (unsigned long long)system, h.which, (unsigned long long)h.system));
    dir_ = flat(look_, h.up), left_ = 4, wait_ = 0, again_ = 4;
}

void Going::put(const Memory& memory) {
    const V at = at_;
    if (the_game && the_game->go) the_game->go(at.data(), dir_.data());
}

void Going::step(const Memory& memory, const View& view) {
    if (!left_ || wait_-- > 0) return;
    if (left_ < 4) { // turned by what is still missing
        const Here h = here(memory);
        const V up = h.up, is = flat(looks(view), up), want = flat(look_, up), me = h.player;
        const float by = std::atan2(dot(cross(is, want), up), dot(is, want)), off = std::sqrt(dot(me - at_, me - at_));
        std::fprintf(stderr, "tag: %.2f m from it, %.1f degrees off\n", double(off), double(by * 57.29578f));
        if (std::abs(by) < 0.01f && off < 1) { left_ = 0; return; }
        dir_ = unit(dir_ * std::cos(by) + cross(up, dir_) * std::sin(by));
        if (off > 5 && again_-- > 0) left_++; // (not there yet)
    }
    if (--left_) put(memory), wait_ = 60;
}

} // namespace nms
