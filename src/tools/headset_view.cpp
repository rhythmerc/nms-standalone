// Draws a captured frame in a headset (OpenXR), both eyes in one pass, over and over, and says what it costs: docs/QUEST.md.
//   headset_view <scene> [options]          on a Quest the options are args.txt's lines, in the app's files, and what is said goes to viewer.log there
//   --shown 1.2       the eyes' size as they are shown, times the headset's own
//   --drawn 1.0       and as they are drawn, before the upscaler
//   --hz 72           the display's rate; --no-warp: a frame for each refresh instead of every other one with space warp between
//   --still           the head does not count: always the same picture, to compare times
//   --seconds 10      how long each setting is measured, after 2 seconds that are not
//   --without a,b     leaves parts of the frame out: shadows sky-maps near meshes plants ground heaven over particles glow lamps
//   --cut a,b         does with less: tools/on_card.h, cuts_of(). Again for another setting to measure after it: --cut lean --cut quest
//   --parts           each part of the frame in a command buffer of its own, timed by itself (more in all: they cannot overlap)
//   --sweep           measures the frame whole, by its parts, without each of them in turn, with only one of the scene's, and at smaller sizes; then ends
//   --once            measures what the other options say, then ends

#include "render/gpu_context.h"
#include "render/gpu_timer.h"
#include "render/scene_renderer.h"
#include "render/temporal.h"
#include "scene/capture.h"
#include "tools/on_card.h"
#include "xr/xr_session.h"

#include <SDL3/SDL.h>
#ifdef SDL_PLATFORM_ANDROID
#include <SDL3/SDL_main.h>
#include <unistd.h>
#endif

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace nms;
using namespace gt3r::render;

namespace {

struct Setting {
    std::string name = "whole";
    std::uint32_t without = 0;
    Cuts cuts;
    float drawn = 1;
    bool parts = false;
};
struct Options {
    std::string scene;
    float shown = 1.2f, hz = 72, seconds = 10;
    bool warp = true, still = false, sweep = false, once = false;
    Setting setting;
    std::vector<std::string> cuts; // for each a setting
};
constexpr struct { const char* name; std::uint32_t part; } kParts[] = {{"shadows", SceneRenderer::Shadows}, {"sky-maps", SceneRenderer::SkyMaps}, {"near", SceneRenderer::Near}, {"meshes", SceneRenderer::Meshes}, {"plants", SceneRenderer::Plants},
    {"ground", SceneRenderer::Pieces}, {"heaven", SceneRenderer::Heaven}, {"over", SceneRenderer::Over}, {"particles", SceneRenderer::Particles}, {"glow", SceneRenderer::Glows}, {"lamps", SceneRenderer::Lamps}, {"player", SceneRenderer::Player}};

Options read(const std::vector<std::string>& args) {
    Options o;
    for (std::size_t i = 0; i < args.size(); i++) {
        const std::string& a = args[i];
        const auto value = [&]() -> const std::string& { if (++i >= args.size()) throw std::runtime_error(a + " wants a value"); return args[i]; };
        if (a == "--shown") o.shown = std::stof(value());
        else if (a == "--drawn") o.setting.drawn = std::stof(value());
        else if (a == "--hz") o.hz = std::stof(value());
        else if (a == "--seconds") o.seconds = std::stof(value());
        else if (a == "--no-warp") o.warp = false;
        else if (a == "--still") o.still = true;
        else if (a == "--parts") o.setting.parts = true, o.setting.name = "by its parts";
        else if (a == "--sweep") o.sweep = o.still = true;
        else if (a == "--once") o.once = true;
        else if (a == "--cut") o.cuts.push_back(value());
        else if (a == "--without") {
            std::string all = value() + ",";
            o.setting.name = "without " + args[i];
            for (std::size_t at; (at = all.find(',')) != std::string::npos; all.erase(0, at + 1)) {
                const std::string one = all.substr(0, at);
                std::uint32_t part = 0;
                for (const auto& p : kParts) if (one == p.name) part = p.part;
                if (!one.empty() && !part) throw std::runtime_error("no such part: " + one);
                o.setting.without |= part;
            }
        } else if (a.starts_with("--")) throw std::runtime_error("what is " + a + "?");
        else o.scene = a;
    }
    if (o.scene.empty()) throw std::runtime_error("which scene?");
    if (!(o.shown > 0.2f && o.shown <= 2) || !(o.setting.drawn > 0.2f && o.setting.drawn <= o.shown) || !(o.seconds >= 1)) throw std::runtime_error("--drawn goes from 0.2 to --shown, that to 2, --seconds from 1");
    return o;
}

// The GPU's clock now, MHz (a Quest's; 0 where an app may not read it): times are only to be compared at the same one.
int clock_now() {
    std::ifstream in("/sys/class/kgsl/kgsl-3d0/gpuclk");
    long long hz = 0;
    return in >> hz ? int(hz / 1'000'000) : 0;
}

int run(const Options& o) {
    const Uint64 began = SDL_GetTicksNS();
    const Capture capture(o.scene.c_str());
    Scene scene = capture.scene();
    const View camera = scene.view;
    const Mat4 v = Mat4::from(camera.view);
    const auto back = [&](int c) { return -(v.at(0, c) * v.at(0, 3) + v.at(1, c) * v.at(1, 3) + v.at(2, c) * v.at(2, 3)); };
    Sky sky = capture.sky({back(0), back(1), back(2)});
    const Sunlight& sun = capture.sunlight();
    std::printf("scene: read in %.1f s\n", double(SDL_GetTicksNS() - began) / 1e9);

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) throw std::runtime_error(SDL_GetError());
    GpuOptions go;
    go.msaa = 1, go.vsync = false, go.xr = go.xr_multiview = true, go.debug = std::getenv("NMS_VALIDATE") != nullptr;
    const auto gpu = GpuContext::create(nullptr, go);
    if (!gpu || !gpu->xr()) throw std::runtime_error(std::string("no headset: ") + SDL_GetError());
    gt3r::xr::Settings settings;
    settings.refresh_hz = int(o.hz), settings.foveation = 0, settings.space_warp = o.warp;
    const auto session = gt3r::xr::Session::create(gpu->device(), gpu->renderer2d(), gpu->xr_request(), settings);
    if (!session) throw std::runtime_error("no VR session");
    if (!session->multiview()) throw std::runtime_error("the device cannot draw both eyes in a pass");
    SDL_GPUDevice* const device = gpu->device();
    const SDL_GPUTextureFormat format = session->eye_format();
    const bool srgb = format == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB || format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB;
    const auto size = [&](int whole, float times, int most) { return std::min(int(float(whole) * times / 8 + 0.01f) * 8, most); };
    const int own_w = session->eye(0).width, own_h = session->eye(0).height;
    const int shown_w = size(own_w, o.shown, session->most_eye_width()), shown_h = size(own_h, o.shown, session->most_eye_height());
    session->set_eye_array_size(shown_w, shown_h);
    std::printf("%s; the headset's eyes %d x %d, shown at %d x %d; %s\n", session->runtime_name().c_str(), own_w, own_h, shown_w, shown_h, SDL_GetGPUDeviceDriver(device));

    scene.eyes = 2;
    int drawn = 0;
    {
        Temporal temporal(*gpu, format, srgb, 2, shown_w, shown_h);
        Loaded resources(device, capture);
        GpuTimer timer;
        const TemporalOptions how;
        gt3r::render::Lenses lenses;
        int lens_changes = -1;
        std::vector<Setting> all{o.setting};
        if (!o.cuts.empty()) all.clear();
        for (const std::string& c : o.cuts) { Setting s = o.setting; s.cuts = cuts_of(c), s.name = o.cuts.size() > 1 || o.setting.name == "whole" ? c : o.setting.name + ", " + c, all.push_back(s); }
        Cuts cuts = all[0].cuts;
        auto held = std::make_unique<SceneRenderer>(*gpu, Temporal::kColor, shown_w, shown_h, 2, cuts);
        if (o.sweep) {
            const Setting whole = all[0];
            Setting s = whole;
            s.name = "by its parts", s.parts = true, all.push_back(s);
            for (const auto& p : kParts) s = whole, s.without |= p.part, s.name = std::string("without ") + p.name, all.push_back(s);
            // One left out uncovers what is behind it, which is then drawn: so also each of the scene's alone, and none of them.
            constexpr std::uint32_t kScene = SceneRenderer::Meshes | SceneRenderer::Plants | SceneRenderer::Pieces | SceneRenderer::Heaven | SceneRenderer::Over;
            s = whole, s.without |= kScene, s.name = "an empty scene", all.push_back(s);
            for (const auto& p : kParts) if (p.part & kScene) s = whole, s.without |= kScene & ~p.part, s.name = std::string("only ") + p.name, all.push_back(s);
            for (const float d : {0.85f, 0.7f, 0.5f}) { s = whole, s.drawn = d; char name[32]; std::snprintf(name, sizeof name, "drawn at %.2f", double(d)); s.name = name, all.push_back(s); }
            s = whole, s.name = "whole, again", all.push_back(s); // (has the headset grown warm, its clocks changed?)
        }
        // The command buffers' tags: which setting, which part, 255 a whole frame.
        std::vector<std::string> parts;
        struct Sum { double ms = 0; int n = 0; };
        std::vector<Sum> by_part;
        std::size_t now = 0;
        bool lit = false, open = true, counting = false;
        Uint64 since = 0, last_said = 0;
        double cpu_ms = 0, busy = 0, app_ms = 0, mhz = 0;
        int frames = 0, loads = 0, looks = 0, first_frames = 0;
        const auto start = [&] { since = SDL_GetTicksNS(), counting = false; };
        const auto clear = [&] { by_part.assign(256, {}), cpu_ms = busy = app_ms = mhz = 0, frames = loads = looks = 0, last_said = SDL_GetTicksNS(); };
        const auto say = [&](const Setting& s, double seconds) {
            double gpu_ms = 0;
            for (const Sum& p : by_part) gpu_ms += p.ms;
            gpu_ms /= std::max(frames, 1);
            const double clock = looks ? mhz / looks : 0;
            const SceneRenderer& renderer = *held;
            std::printf("%-20s %5.1f frames/s  GPU %6.2f ms a frame (%.0f MHz, %.1f million cycles); busy %.0f%%; the runtime's own %.2f; CPU %.2f ms; %d x %d; %d passes, %d draws, %d indirect; %d left out\n", s.name.c_str(), frames / seconds, gpu_ms, clock, gpu_ms * clock / 1000,
                        loads ? busy / loads * 100 : 0.0, loads ? app_ms / loads : 0.0, cpu_ms / std::max(frames, 1), temporal.part().w, temporal.part().h, renderer.work.passes, renderer.work.draws, renderer.work.indirect, renderer.left_out);
            if (s.parts) for (std::size_t k = 0; k < parts.size(); k++) std::printf("    %-20s %6.2f ms%s\n", parts[k].c_str(), by_part[k].ms / std::max(frames, 1), by_part[k].n + 3 < frames ? "  (NOT TIMED every frame)" : "");
            else if (by_part[255].n + 3 < frames) std::printf("    (NOT TIMED every frame: %d of %d)\n", by_part[255].n, frames);
            std::fflush(stdout);
        };
        SDL_GPUFence* under_way[2]{};
        clear();
        while (open && !session->exit_requested()) {
            session->poll();
            for (SDL_Event e; SDL_PollEvent(&e);) if (e.type == SDL_EVENT_QUIT) open = false;
            if (!session->begin_frame()) { SDL_Delay(5); if (first_frames >= 30) start(); continue; } // (taken off: what is measured begins anew)
            session->update_input(session->frame_interval(), false);
            const Setting& s = all[now];
            const int w = size(own_w, s.drawn, shown_w), h = size(own_h, s.drawn, shown_h);
            temporal.set_part(w, h, shown_w, shown_h);
            session->set_eye_array_area(shown_w, shown_h), session->set_drawn_size(w, h);
            SDL_GPUTexture* const target = session->eyes_valid() || o.still ? session->eye_array() : nullptr;
            for (const auto& t : timer.take(device)) if (counting && (t.tag >> 8) == now) by_part[t.tag & 255].ms += t.ms, by_part[t.tag & 255].n++;
            if (target && cuts != s.cuts) SDL_WaitForGPUIdle(device), held.reset(), held = std::make_unique<SceneRenderer>(*gpu, Temporal::kColor, shown_w, shown_h, 2, cuts = s.cuts), lit = false, parts.clear();
            SceneRenderer& renderer = *held;
            if (target) {
                for (int k = 0; k < 2; k++) {
                    const gt3r::xr::Eye& e = session->eye(k);
                    EyeLook look{o.still ? translate({k ? 0.0315f : -0.0315f, 0, 0}) : e.pose.matrix(), e.tan_left, e.tan_right, e.tan_down, e.tan_up};
                    (k ? scene.right : scene.view) = seen_by(camera, look);
                }
                if (SDL_GPUFence*& f = under_way[drawn % 2]) SDL_WaitForGPUFences(device, true, &f, 1), SDL_ReleaseGPUFence(device, f), f = nullptr; // (two frames at a time: nothing else holds us back)
                const Uint64 from = SDL_GetTicksNS();
                if (!lit) {
                    if (!drawn) std::printf("the left eye sees %.3f %.3f %.3f %.3f (left, right, down, up); the capture %.3f across, %.3f up\n", double(session->eye(0).tan_left), double(session->eye(0).tan_right), double(session->eye(0).tan_down), double(session->eye(0).tan_up),
                                double(1 / camera.projection[0]), double(1 / camera.projection[5]));
                    renderer.light(sky, sun, scene), lit = true;
                }
                renderer.without = s.without;
                if (lens_changes != session->lens_changes()) {
                    lens_changes = session->lens_changes();
                    for (int k = 0; k < 2; k++) lenses.eyes[k] = gt3r::render::Lenses::around(session->lens_area(k));
                    const bool said = lenses.known();
                    if (!said) { const auto& e = session->eye(0); lenses = gt3r::render::Lenses::measured(e.tan_left, e.tan_right, e.tan_down, e.tan_up); }
                    const Mat4 both[2] = {Mat4::from(scene.view.projection), Mat4::from(scene.right.projection)};
                    std::printf("the lenses' outline: %s; %.0f%% of the view\n", said ? "the runtime's" : lenses.known() ? "measured" : "not known", lenses.known() ? double(100 * gt3r::render::Lenses::share(lenses.numbers(both, 0, 0))) : 100.0);
                }
                const auto outline = [&](float wider, float depth) {
                    const Mat4 both[2] = {Mat4::from(scene.view.projection), Mat4::from(scene.right.projection)};
                    return s.cuts.lens && lenses.known() ? lenses.numbers(both, 0.04f + wider, depth) : gt3r::render::Lenses::Numbers{};
                };
                renderer.hidden = outline(0.02f, 1);
                std::size_t part = 0;
                SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
                if (!cmd) throw std::runtime_error(SDL_GetError());
                timer.time(cmd, now << 8 | (s.parts ? 0 : 255));
                const auto next = [&](SDL_GPUCommandBuffer*& c, const char* name) {
                    if (parts.size() <= part) parts.push_back(name);
                    SDL_SubmitGPUCommandBuffer(c);
                    c = SDL_AcquireGPUCommandBuffer(device);
                    if (!c) throw std::runtime_error(SDL_GetError());
                    timer.time(c, now << 8 | ++part);
                };
                renderer.part_done = s.parts ? std::function<void(SDL_GPUCommandBuffer*&, const char*)>(next) : nullptr;
                const EyeViews views = SceneRenderer::views(scene);
                renderer.draw(cmd, scene, resources, temporal.jittered(views, how), temporal.color(), temporal.part(), temporal.bias(how));
                if (session->space_warp()) {
                    if (const auto warp = session->space_warp_targets(std::numeric_limits<float>::infinity(), camera.projection[14]); warp.motion && warp.depth) temporal.motion(cmd, views, warp.motion, warp.depth, warp.motion_format, warp.depth_format, warp.width, warp.height);
                    if (s.parts) next(cmd, "motion for the warp");
                }
                temporal.lenses = outline(0, 0);
                temporal.resolve(cmd, views, target, how);
                if (s.parts && parts.size() <= part) parts.push_back("the upscaler");
                under_way[drawn % 2] = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
                session->submit_stereo();
                cpu_ms += double(SDL_GetTicksNS() - from) / 1e6, frames++, drawn++;
                if (++first_frames == 30) SDL_WaitForGPUIdle(device), std::printf("on the card after %.1f s; %d drawn, %d left out, %d particles\n", double(SDL_GetTicksNS() - began) / 1e9, renderer.drawn, renderer.left_out, renderer.work.particles), start();
            }
            if (const auto load = session->gpu_load(); load.app_ms > 0) busy += load.busy, app_ms += load.app_ms, loads++;
            if (const int c = clock_now()) mhz += c, looks++;
            SDL_SetRenderTarget(gpu->renderer2d(), session->canvas()); // (the panel in front: empty)
            SDL_SetRenderDrawColor(gpu->renderer2d(), 0, 0, 0, 0);
            SDL_RenderClear(gpu->renderer2d());
            SDL_SetRenderTarget(gpu->renderer2d(), nullptr);
            SDL_RenderPresent(gpu->renderer2d());
            gpu->frame_presented();
            session->end_frame();
            if (first_frames < 30) continue;
            const Uint64 t = SDL_GetTicksNS();
            if (!counting) {
                if (t - since > 2'000'000'000) counting = true, clear();
            } else if (const double seconds = double(t - last_said) / 1e9; seconds >= double(o.seconds)) {
                say(s, seconds), clear();
                if (o.sweep || o.once || all.size() > 1) { if (++now == all.size()) { std::printf("done\n"); break; } start(); }
            }
        }
        SDL_WaitForGPUIdle(device);
        for (SDL_GPUFence* const f : under_way) if (f) SDL_ReleaseGPUFence(device, f);
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args;
#ifdef SDL_PLATFORM_ANDROID
    (void)argc, (void)argv;
    const std::filesystem::path files = SDL_GetAndroidExternalStoragePath();
    if (!std::freopen((files / "viewer.log").c_str(), "w", stdout)) SDL_Log("viewer: no viewer.log");
    dup2(fileno(stdout), fileno(stderr));
    std::error_code none;
    std::filesystem::current_path(files, none);
    std::ifstream in(files / "args.txt");
    for (std::string line; std::getline(in, line);) if (!line.empty()) args.push_back(line);
#else
    args.assign(argv + 1, argv + argc);
#endif
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    int status = 1;
    try { status = run(read(args)); } catch (const std::exception& e) { std::printf("headset_view: %s\n", e.what()); }
    std::fflush(stdout);
    SDL_Quit();
    return status;
}
