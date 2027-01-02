#include "render/headset.h"

#include "render/device.h"
#include "render/gpu_context.h"
#include "render/live.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace nms {
namespace {

using gt3r::render::Lenses;
using gt3r::render::Mat4;

constexpr float kFloor = 1.7f; // the seated space begins at the head: how high that is above the game's floor, meters
// The game was made for the pose OpenVR gives a Touch controller, and points along a line this far below its -z. With OpenXR the way a hand points is given.
constexpr float kTilt = 47 * 3.14159265f / 180;
// And that pose is not the palm's: the palm (OpenXR's grip) is this far to the right (of the left one), up and back from it, by SteamVR's own files for Touch controllers.
// The game hangs its hand behind that point: given the palm for it, the hand turned about the thumb, not the wrist.
constexpr float kPalm[3] = {0.007f, -0.00183f, 0.10195f};

void rows(const Mat4& m, float to[12]) { for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) to[r * 4 + c] = m.at(r, c); }
Mat4 from_floor(const Mat4& m) { return gt3r::render::translate({0, kFloor, 0}) * m; }
Mat4 pitched(float a) { Mat4 m; m.at(1, 1) = m.at(2, 2) = std::cos(a), m.at(1, 2) = -std::sin(a), m.at(2, 1) = std::sin(a); return m; }

} // namespace

Headset* Headset::get() {
    static const bool wanted = std::getenv("NMS_VR") && !std::strcmp(std::getenv("NMS_VR"), "xr");
    static Headset one;
    return wanted && gpu() && gpu()->xr() && !one.failed_ ? &one : nullptr;
}

bool Headset::next(NmsHeadset* to) {
    std::unique_lock hold(lock_);
    if (failed_) return false;
    if (!session_) {
        gt3r::xr::Settings s;
        s.refresh_hz = 72, s.foveation = 0, s.space_warp = std::getenv("NMS_WARP") != nullptr, s.half_rate = !s.space_warp && !std::getenv("NMS_WHOLE_RATE");
        gt3r::xr::Session::guard_queue(with_queue); // (the game submits beside us)
        session_ = gt3r::xr::Session::create(gpu()->device(), gpu()->renderer2d(), gpu()->xr_request(), s);
        failed_ = !session_ || !session_->multiview();
        if (failed_) return std::fprintf(stderr, "render: no headset: %s\n", session_ ? "the card does not draw two eyes at once" : SDL_GetError()), session_.reset(), false;
        std::fprintf(stderr, "render: headset: %s, eyes of %d x %d\n", session_->runtime_name().c_str(), session_->eye(0).width, session_->eye(0).height);
    }
    auto& s = *session_;
    ready_ = true;
    if (!due_) began_.wait_for(hold, std::chrono::milliseconds(100), [this] { return due_ != 0; });
    if (!due_ || !shows_) return false; // (the game shows nothing just now)
    const double each = s.frame_interval() * s.refreshes_per_frame() * 1e9;
    const std::int64_t at = due_ + std::int64_t(each * double(std::max<std::int64_t>(0, std::int64_t(handed_ + 1 - due_is_))));
    given_.any = s.look_ahead(at, given_.at);
    if (!given_.any) return false;
    s.update_input(s.frame_interval(), dev_, at);
    static const bool from_start = [this] { return dev_ = std::getenv("NMS_DEV") != nullptr; }();
    (void)from_start;
    const bool both = s.controls(0).stick && s.controls(1).stick;
    // Both sticks: let go again, the panel; held, a tag.
    const Uint64 now = SDL_GetTicksNS();
    if (both && !dev_held_) dev_since_ = now;
    if (both && dev_since_ && now - dev_since_ > 700'000'000) {
        dev_since_ = 0, live().tag();
        for (Shake& v : shakes_) v = {0.7f, 0, 0.15f};
    }
    if (!both && dev_held_ && dev_since_) dev_ = !dev_;
    dev_held_ = both;
    dev_pointer_ = {};
    if (dev_) dev_pointer_.on = s.pointer(dev_pointer_.u, dev_pointer_.v, dev_pointer_.down);
    for (int k = 0; k < 2; k++) if (Shake& v = shakes_[k]; v.seconds > 0) s.vibrate(k, v.how_much, v.hz, v.seconds), v = {};

    // With scripted hands (NMS_HANDS) the game is told of a head that stays where the PC's made-up one is: they are aimed from there, and the headset may lie on a table. (on: 2 when the script has handed over to whoever wears it, vr.c)
    static const bool scripted = std::getenv("NMS_HANDS") != nullptr;
    const Mat4 real = from_floor(given_.at.head.matrix()), head = scripted && to->on != 2 ? from_floor(Mat4{}) : real;
    given_.head = real;
    rows(head, to->head);
    to->hz = float(1 / s.frame_interval()), to->on = 1, to->shown_at = at;
    for (int k = 0; k < 2; k++) {
        const auto& a = given_.at.tangents[k];
        const float t[4] = {a[0], a[1], a[3], a[2]};
        std::copy(t, t + 4, to->tangents[k]);
        rows(inverse(real) * from_floor(given_.at.eye[k].matrix()), to->eye[k]);
        NmsHand& h = to->hand[k];
        h = {};
        gt3r::xr::Pose hold_, aim;
        h.here = s.hand(k, hold_) && s.aim(k, aim);
        if (h.here) {
            rows(from_floor(aim.matrix()), h.aim);
            aim.pos = hold_.pos;
            rows(from_floor(aim.matrix()) * pitched(kTilt) * gt3r::render::translate({k ? kPalm[0] : -kPalm[0], -kPalm[1], -kPalm[2]}), h.hold);
        }
        const auto c = s.controls(k);
        h.trigger = s.trigger(k), h.grip = s.grip(k), h.stick[0] = c.stick_x, h.stick[1] = c.stick_y;
        h.pressed = (c.lower ? NMS_LOWER : 0) | (c.upper ? NMS_UPPER : 0) | (c.stick ? NMS_STICK : 0) | (c.menu ? NMS_SYSTEM : 0);
        if (dev_held_) h.pressed &= ~NMS_STICK;
        if (k == 1 && dev_pointer_.on) h.trigger = 0, h.pressed &= ~(NMS_LOWER | NMS_UPPER); // (the panel's, not the game's)
    }
    return true;
}

void Headset::shake(int hand, float how_much, float hz, float seconds) {
    const std::lock_guard hold(lock_);
    if (hand == 0 || hand == 1) shakes_[hand] = {how_much, hz, seconds};
}

Headset::Given Headset::handed() {
    const std::lock_guard hold(lock_);
    handed_++;
    return std::exchange(given_, {});
}

bool Headset::begin() {
    if (!ready_) return false;
    session_->poll();
    const bool begun = session_->begin_frame();
    {
        const std::lock_guard hold(lock_);
        due_ = begun ? session_->display_time() : 0, due_is_ = ended_count_ + 1, shows_ = begun && session_->eyes_valid();
    }
    began_.notify_all();
    return begun;
}

void Headset::wear(const Given& given) {
    if (given.any) session_->use(given.at), head_ = given.head;
    else head_ = from_floor(session_->head().matrix());
}

SDL_GPUTexture* Headset::target(int width, int height) {
    session_->set_eye_array_size(width, height);
    return session_->eyes_valid() ? session_->eye_array() : nullptr;
}

void Headset::place(View& left, View& right) {
    if (!session_->eyes_valid()) return;
    // The head in the game's world: between its eyes, which look the same way.
    Mat4 there = inverse(Mat4::from(left.view));
    const Mat4 other = inverse(Mat4::from(right.view));
    for (int r = 0; r < 3; r++) there.at(r, 3) = (there.at(r, 3) + other.at(r, 3)) / 2;
    const Mat4 world = there * inverse(head_); // (its cameras have the head it was given for this frame: measured with one that moves)
    for (int k = 0; k < 2; k++) {
        const gt3r::xr::Eye& e = session_->eye(k);
        View& v = k ? right : left;
        v.view = inverse(world * from_floor(e.pose.matrix())).m;
        const float l = e.tan_left, r = e.tan_right, d = e.tan_down, u = e.tan_up;
        v.projection[0] = 2 / (r - l), v.projection[5] = 2 / (u - d), v.projection[8] = (r + l) / (r - l), v.projection[9] = (u + d) / (u - d);
    }
}

Lenses::Numbers Headset::lenses(const View& left, const View& right, float wider, float depth) {
    const Mat4 both[2] = {Mat4::from(left.projection), Mat4::from(right.projection)};
    if (lens_changes_ != session_->lens_changes()) {
        lens_changes_ = session_->lens_changes();
        for (int k = 0; k < 2; k++) lenses_.eyes[k] = Lenses::around(session_->lens_area(k));
        const bool said = lenses_.known();
        if (!said) { const auto& e = session_->eye(0); lenses_ = Lenses::measured(e.tan_left, e.tan_right, e.tan_down, e.tan_up); }
        std::fprintf(stderr, "render: the lenses' outline: %s; %.0f%% of the view\n", said ? "the runtime's" : lenses_.known() ? "measured" : "not known", lenses_.known() ? double(100 * Lenses::share(lenses_.numbers(both, 0, 0))) : 100.0);
    }
    return lenses_.known() ? lenses_.numbers(both, 0.04f + wider, depth) : Lenses::Numbers{};
}

void Headset::end() {
    DevPointer pointer;
    bool dev;
    {
        const std::lock_guard hold(lock_);
        dev = dev_, pointer = dev_pointer_;
    }
    SDL_Renderer* const panel = gpu()->renderer2d(); // (the session's own panel in front: empty, or the developer's)
    SDL_SetRenderTarget(panel, session_->canvas());
    SDL_SetRenderDrawColor(panel, 0, 0, 0, 0);
    SDL_RenderClear(panel);
    if (dev) dev_panel(panel, session_->canvas(), session_->canvas_width(), session_->canvas_height(), pointer, [] { live().controls(); });
    SDL_SetRenderTarget(panel, nullptr);
    SDL_RenderPresent(panel);
    gpu()->frame_presented();
    session_->submit_stereo();
    session_->end_frame();
}

} // namespace nms
