// Draws a frame the runtime wrote down (NMS_SCENE) with our renderer, without the game:
//   scene_view <scene.bin> <picture.ppm> [width height] [frames] [eyes]
// eyes 2: both of a headset's, side by side, from where the game's camera was (width and height: one's).
// NMS_PARTS=1: what each part of the frame draws. NMS_WITHOUT=<n>: without these parts (SceneRenderer::Part), 16: plants.
// NMS_CUTS=<names>: with what a headset leaves out (tools/on_card.h).
// NMS_TEXELS=<n>: without the levels of textures that are wider or higher.
// NMS_SHOWN=<n>: shown so many times as large as drawn, a side (else 1.2). NMS_SWAY=<n>: so many things sway; NMS_WIND=1: so do the plants; and NMS_HELD=1: they stand where they are in frame 59 (so: the other with 60 frames), and the picture is the plain mean of all frames, to compare with; =2: with the usual blending.
// NMS_BREEZE=<meters a frame>: the clouds drift; NMS_EACH=<n>: the last n frames' pictures, too, as <picture>.<frame>.ppm, one eye's.
// NMS_WHAT=<x>,<y>: names the meshes there, from 0 to 1 over the left eye's picture, by where their middles and sizes are.
// NMS_SKIP=<n>: without the meshes of so many indices.
// NMS_INDOORS=<r>,<g>,<b>,<share>: a light as under a roof (items.h, CaveLight).
// NMS_USED=<file>: writes down what of the capture was drawn (tools/quest/pack.py).

#include "render/gpu_context.h"
#include "render/scene_renderer.h"
#include "render/temporal.h"
#include "scene/capture.h"
#include "tools/on_card.h"

#include <SDL3/SDL.h>

#include <array>
#include <cmath>
#include <deque>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

using namespace nms;
using namespace gt3r::render;

namespace {

int run(int argc, char** argv) {
    const Capture capture(argv[1]);
    Scene scene = capture.scene();
    Sunlight sun = capture.sunlight();
    if (const char* const at = std::getenv("NMS_SUNAT")) { // the sun elsewhere: right, up and ahead, as the eyes look; what casts shadows is turned with it, round the eyes
        float d[3]{};
        std::sscanf(at, "%f,%f,%f", &d[0], &d[1], &d[2]);
        const auto& v = scene.view.view;
        const Vec3 to = normalize(Vec3{v[0], v[4], v[8]} * d[0] + Vec3{v[1], v[5], v[9]} * d[1] - Vec3{v[2], v[6], v[10]} * d[2]), from{sun.towards[0], sun.towards[1], sun.towards[2]}, e = SceneRenderer::views(scene).eye[0];
        const Vec3 half = normalize(to + from);
        const auto back = [&](const Vec3& p) { const Vec3 q = to * (2 * dot(to, p)) - p; const Vec3 h = half * (2 * dot(half, q)) - q; return h; }; // half a turn round `to`, then round the middle: from there to here
        for (Cascade& c : scene.cascades) {
            const auto was = c.view.view;
            const Vec3 axes[3] = {back({1, 0, 0}), back({0, 1, 0}), back({0, 0, 1})}, moved = e - back(e);
            const auto put = [&](const Vec3& p, int r) { return was[std::size_t(r)] * p.x + was[std::size_t(4 + r)] * p.y + was[std::size_t(8 + r)] * p.z; };
            for (int r = 0; r < 3; r++) { for (int k = 0; k < 3; k++) c.view.view[std::size_t(4 * k + r)] = put(axes[k], r); c.view.view[std::size_t(12 + r)] = put(moved, r) + was[std::size_t(12 + r)]; }
        }
        sun.towards = {to.x, to.y, to.z};
    }
    if (const char* const at = std::getenv("NMS_AT")) { // the eyes moved: meters to the right, up and back, and degrees down, as they look
        float d[4]{};
        std::sscanf(at, "%f,%f,%f,%f", &d[0], &d[1], &d[2], &d[3]);
        const float c = std::cos(d[3] * 0.0174533f), sn = std::sin(d[3] * 0.0174533f);
        for (nms::View* const v : {&scene.view, &scene.right}) {
            for (int k = 0; k < 3; k++) v->view[std::size_t(12 + k)] -= d[k];
            for (std::size_t k = 0; k < 16; k += 4) { const float y = v->view[k + 1], z = v->view[k + 2]; v->view[k + 1] = c * y - sn * z, v->view[k + 2] = sn * y + c * z; }
        }
    }
    const Vec3 eye = SceneRenderer::views(scene).eye[0];
    Sky sky = capture.sky({eye.x, eye.y, eye.z});
    if (sky.sea.known) std::printf("%.2f m above the sea\n", std::hypot(double(eye.x) - double(sky.planet[0]), double(eye.y) - double(sky.planet[1]), double(eye.z) - double(sky.planet[2])) - double(sky.radius) - double(sky.water[0]));
    if (sky.sea.known) for (const auto& [name, v] : {std::pair{"absorbs", sky.sea.absorbs}, {"scatters", sky.sea.scatters}, {"fades", sky.sea.fades}, {"glows", sky.sea.glows}, {"how", sky.sea.how}, {"foam", sky.sea.foam}, {"foam glows", sky.sea.foam_glow}})
        std::printf("its water %s: %.5f %.5f %.5f %.5f\n", name, double(v[0]), double(v[1]), double(v[2]), double(v[3]));
    const int width = argc > 4 ? std::atoi(argv[3]) : 1280, height = argc > 4 ? std::atoi(argv[4]) : 720, frames = argc > 5 ? std::atoi(argv[5]) : 32;
    std::printf("%zu meshes, %zu pieces of ground, %zu kinds of plants, %zu materials; ground colors %s; planet %.0f %.0f %.0f; sun %.2f %.2f %.2f, %.2f %.2f %.2f x%.1f; sky %s\n", scene.meshes.size(), scene.grounds.size(), scene.many.size(), scene.materials.size(),
                sky.ground.known ? "found" : "not found", double(sky.ground.planet[0]), double(sky.ground.planet[1]), double(sky.ground.planet[2]), double(sun.towards[0]), double(sun.towards[1]), double(sun.towards[2]), double(sun.color[0]), double(sun.color[1]), double(sun.color[2]), double(sun.strength), sky.known ? "found" : "not found");

    if (const char* const n = std::getenv("NMS_SKIP")) std::erase_if(scene.meshes, [&](const Item& i) { return i.count == std::uint32_t(std::atoi(n)); });
    if (const char* const at = std::getenv("NMS_WHAT")) {
        float x = 0, y = 0;
        std::sscanf(at, "%f,%f", &x, &y);
        const auto& v = scene.view.view;
        const auto& p = scene.view.projection;
        for (const nms::Many& m : scene.many) {
            const Material& o = scene.materials.at(m.item.material);
            std::printf("there, of many: %s, variant %llx, flags %x, rough %.2f metal %.2f glows %.2f, seen %u, paint %08x %08x %08x %08x, past %.1f %.1f %.1f %.1f, layers %d, ground %d, images %llx %llx %llx %llx, fade %d\n", o.name.c_str(), (unsigned long long)o.variant, o.flags, double(o.how[0]), double(o.how[2]), double(o.how[3]), m.seen, m.item.paint[0], m.item.paint[1], m.item.paint[2], m.item.paint[3], double(o.past[0]), double(o.past[1]), double(o.past[2]), double(o.past[3]), o.many_pictures(), o.ground_tinted(), (unsigned long long)o.color, (unsigned long long)o.normal, (unsigned long long)o.masks, (unsigned long long)o.paints, m.item.fade);
        }
        for (const auto* const all : {&scene.meshes, &scene.over}) for (const Item& i : *all) {
            const float w[3] = {i.world[12], i.world[13], i.world[14]};
            float e[3];
            for (std::size_t r = 0; r < 3; r++) e[r] = v[r] * w[0] + v[4 + r] * w[1] + v[8 + r] * w[2] + v[12 + r];
            const float deep = -e[2], r = std::max(i.radius, 1.5f);
            if (deep < 0.1f || std::abs(e[0] - (2 * x - 1) / p[0] * deep) > r || std::abs(e[1] - (1 - 2 * y) / p[5] * deep) > r || deep > 30) continue;
            const Material& m = scene.materials.at(i.material);
            std::printf("there: %.2f m, %.2f large, way %d, %s, variant %llx, flags %x, rough %.2f mirrors %.2f metal %.2f glows %.2f; tint %.2f %.2f %.2f; paint %08x %08x %08x %08x; times %.2f %.2f %.2f; fade %d; past %.1f %.1f %.1f %.1f; images %llx %llx %llx %llx; %u indices\n", double(deep), double(i.radius), int(i.way), m.name.c_str(), (unsigned long long)m.variant, m.flags, double(m.how[0]), double(m.how[1]), double(m.how[2]), double(m.how[3]), double(m.tint[0]), double(m.tint[1]), double(m.tint[2]), i.paint[0], i.paint[1], i.paint[2], i.paint[3], double(i.times[0]), double(i.times[1]), double(i.times[2]), i.fade, double(m.past[0]), double(m.past[1]), double(m.past[2]), double(m.past[3]), (unsigned long long)m.color, (unsigned long long)m.normal, (unsigned long long)m.masks, (unsigned long long)m.paints, i.count);
        }
    }
    if (const char* const n = std::getenv("NMS_NO_CAST")) for (std::string_view left = n; !left.empty(); left.remove_prefix(std::min(left.size(), left.find(',') + 1 ? left.find(',') + 1 : left.size()))) for (Cascade& c : scene.cascades) { // ground, plants, or pieces by a part of their material's name; several, with commas
        const std::string_view what = left.substr(0, left.find(','));
        if (what == "ground") c.grounds.clear();
        else if (what == "pieces") { // which ground casts, and whether that piece is drawn too
            std::size_t shared = 0;
            for (const Item& i : c.grounds) {
                const bool drawn = std::ranges::any_of(scene.grounds, [&](const Item& o) { return o.mesh.vertices == i.mesh.vertices; });
                shared += drawn;
                std::printf("piece: %s, %.0f large, %u corners, at %.0f %.0f %.0f, %s\n", drawn ? "drawn" : "only casts", double(i.radius), i.count, double(i.world[12] - eye.x), double(i.world[13] - eye.y), double(i.world[14] - eye.z), scene.materials.at(i.material).name.c_str());
            }
            std::printf("pieces: %zu cast, %zu of them drawn, of %zu drawn\n", c.grounds.size(), shared, scene.grounds.size());
        }
        else if (what == "plants") c.many.clear();
        else if (what == "list") for (const Item& i : c.meshes) std::printf("casts: %s, %.1f large, %u indices, at %.0f %.0f %.0f, fade %d\n", scene.materials.at(i.material).name.c_str(), double(i.radius), i.count, double(i.world[12] - eye.x), double(i.world[13] - eye.y), double(i.world[14] - eye.z), int(i.fade));
        else if (what.starts_with("LOD")) std::erase_if(c.grounds, [&](const Item& i) { return scene.materials.at(i.material).name.find(what) != std::string::npos; });
        else std::erase_if(c.meshes, [&](const Item& i) { return scene.materials.at(i.material).name.find(what) != std::string::npos; });
    }
    for (const Cascade& c : scene.cascades) std::printf("shadows of %.0f m: %zu meshes, %zu kinds of plants, %zu pieces of ground\n", double(1 / c.view.projection[0]), c.meshes.size(), c.many.size(), c.grounds.size());
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(SDL_GetError());
    GpuOptions options;
    options.msaa = 1, options.vsync = false, options.multiview = true, options.shading_rate = !std::getenv("NMS_FOVEA"), // (so Vulkan 1.1, as the shaders are built for)
    options.debug = std::getenv("NMS_VALIDATE") != nullptr;
    const auto gpu = GpuContext::create(nullptr, options);
    if (!gpu) throw std::runtime_error("no GPU");
    SDL_GPUDevice* const device = gpu->device();
    // (120% a side, made from frames of 100%.)
    const float larger = std::getenv("NMS_SHOWN") ? std::stof(std::getenv("NMS_SHOWN")) : 1.2f;
    const int shown_w = int(float(width) * larger + 0.5f), shown_h = int(float(height) * larger + 0.5f);
    const int eyes = argc > 6 ? std::clamp(std::atoi(argv[6]), 1, 2) : 1;
    const View camera = scene.view;
    if (eyes > 1) { // (6.3 cm apart)
        EyeLook left, right;
        left.pose = gt3r::render::translate({-0.0315f, 0, 0}), right.pose = gt3r::render::translate({0.0315f, 0, 0});
        right.left = -left.right, right.right = -left.left;
        scene.view = seen_by(camera, left), scene.right = seen_by(camera, right), scene.eyes = 2;
    }
    Temporal temporal(*gpu, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, false, eyes, shown_w, shown_h);
    temporal.set_part(width, height, shown_w, shown_h);
    int frame_said = 0;
    SceneRenderer renderer(*gpu, Temporal::kColor, shown_w, shown_h, eyes, cuts_of(std::getenv("NMS_CUTS") ? std::getenv("NMS_CUTS") : ""));
    if (const char* const d = std::getenv("NMS_DOTS")) renderer.dots = std::uint32_t(std::atoi(d)); // SceneRenderer::Dots
    Loaded resources(device, capture);
    const Uint64 before = SDL_GetTicksNS();
    if (const char* const v = std::getenv("NMS_INDOORS")) { auto& i = scene.cave.indoors; std::sscanf(v, "%f,%f,%f,%f", &i[0], &i[1], &i[2], &i[3]); } // (captures do not have it)
    renderer.light(sky, sun, scene);
    std::printf("the sky's picture: %.2f ms\n", double(SDL_GetTicksNS() - before) / 1e6);
    const SDL_GPUTextureCreateInfo ti{SDL_GPU_TEXTURETYPE_2D_ARRAY, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, Uint32(shown_w), Uint32(shown_h), Uint32(eyes), 1, SDL_GPU_SAMPLECOUNT_1, 0};
    SDL_GPUTexture* const target = SDL_CreateGPUTexture(device, &ti);
    const SDL_GPUTransferBufferCreateInfo bi{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, Uint32(shown_w * shown_h * 4 * eyes), 0};
    SDL_GPUTransferBuffer* const back = SDL_CreateGPUTransferBuffer(device, &bi);
    gt3r::render::TemporalAdded other; // NMS_UPSCALER=<name>: the upscaler by <name>.still.spv and <name>.moves.spv (tools/render/upscaler_steps.py)
    const std::array<std::byte, 16> nothing{};
    if (const char* const name = std::getenv("NMS_UPSCALER")) {
        std::string code[2];
        for (const int moves : {0, 1}) {
            std::ifstream in(name + std::string(moves ? ".moves.spv" : ".still.spv"), std::ios::binary);
            code[moves].assign(std::istreambuf_iterator<char>(in), {});
            if (code[moves].empty()) throw std::runtime_error(std::string("no such upscaler: ") + name);
        }
        const auto of = [&](int moves) { return gt3r::render::ShaderCode{reinterpret_cast<const unsigned char*>(code[moves].data()), code[moves].size(), "", "", "", ""}; };
        const gt3r::render::ShaderCode ways[2][3] = {{of(0), of(0), of(0)}, {of(1), of(1), of(1)}};
        temporal.set_added(ways, 0), other.is = true, other.numbers = nothing;
    }
    TemporalOptions how;
    how.thin = cuts_of(std::getenv("NMS_CUTS") ? std::getenv("NMS_CUTS") : "").thin;
    const float turn = std::getenv("NMS_TURN") ? std::stof(std::getenv("NMS_TURN")) : 0; // degrees a frame
    std::optional<Swaying> swaying; // so many things
    const bool held = std::getenv("NMS_HELD") != nullptr, wind = std::getenv("NMS_WIND") != nullptr;
    if (const char* const n = std::getenv("NMS_SWAY")) swaying.emplace(scene, std::atoi(n));
    if (held && std::atoi(std::getenv("NMS_HELD")) < 2) how.blend = how.moving = how.fresh = 0.02f, how.clamp = how.trusted = 1e3f; // (the plain mean of all its frames: the true picture)
    Uint64 start = 0;
    const bool crawl = std::getenv("NMS_CRAWL") != nullptr;
    std::vector<float> sums, squares;
    std::deque<SDL_GPUFence*> under_way;
    for (int f = 0; f < frames; f++) {
        if (f == 1) SDL_WaitForGPUIdle(device), start = SDL_GetTicksNS(); // (the first has the uploads)
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
        if (std::getenv("NMS_FIRST")) renderer.without = SceneRenderer::Player; // as in a headset: without the player
        if (const char* const w = std::getenv("NMS_WITHOUT")) renderer.without |= std::uint32_t(std::atoi(w)); // SceneRenderer::Part
        if (const char* const lens = std::getenv("NMS_LENS")) { // the headset's outline as a circle this wide, a tangent
            const gt3r::render::Lenses l{{gt3r::render::Lenses::round(std::stof(lens)), gt3r::render::Lenses::round(std::stof(lens))}};
            const Mat4 both[2] = {Mat4::from(scene.view.projection), Mat4::from(scene.eye(scene.eyes - 1).projection)};
            renderer.hidden = l.numbers(both, 0.02f, 1), temporal.lenses = l.numbers(both, 0, 0);
        }
        if (std::getenv("NMS_PARTS") && frame_said++ < 2) {
            renderer.part_done = [&, was = SceneRenderer::Work{}](SDL_GPUCommandBuffer*&, const char* part) mutable {
                const auto& w = renderer.work;
                std::printf("  %-14s %4d draws, %3d indirect, %.3f M triangles\n", part, w.draws - was.draws, w.indirect - was.indirect, double(w.triangles - was.triangles) / 1e6), was = w;
            };
        } else renderer.part_done = nullptr;
        if (wind) resources.lean(scene, held ? 59 : f, held);
        if (swaying) swaying->step(scene, held ? 59 : f, held);
        if (turn != 0 && (f || held)) { // and the head turns and moves
            const float n = float(held ? 59 : f);
            const Mat4 pose = gt3r::render::translate({turn * 0.02f * n, 0, 0}) * gt3r::render::rotate_y(turn * 0.0174533f * n);
            EyeLook left, right;
            left.pose = pose * gt3r::render::translate({eyes > 1 ? -0.0315f : 0, 0, 0}), right.pose = pose * gt3r::render::translate({0.0315f, 0, 0});
            if (eyes > 1) right.left = -left.right, right.right = -left.left;
            scene.view = seen_by(camera, left);
            if (eyes > 1) scene.right = seen_by(camera, right);
        }
        if (const char* const breeze = std::getenv("NMS_BREEZE")) sky.clouds.begins[0] += std::stof(breeze), sky.clouds.wind[0] += std::stof(breeze), renderer.light(sky, sun, scene);
        const EyeViews views = SceneRenderer::views(scene);
        for (; under_way.size() > 1; under_way.pop_front()) SDL_WaitForGPUFences(device, true, &under_way.front(), 1), SDL_ReleaseGPUFence(device, under_way.front()); // (as on the headset)
        renderer.under_way = under_way.size();
        renderer.draw(cmd, scene, resources, temporal.jittered(views, how), temporal.color(), temporal.part(), temporal.bias(how));
        if (const char* const scan = std::getenv("NMS_SCAN")) { // a scan's wave so many meters from the eye
            const auto views = SceneRenderer::views(scene);
            scene.scan = {{views.eye[0].x, views.eye[0].y, views.eye[0].z, 0.005f}, {0.3f, 0.9f, 1, 1}, {1, 0.5f, 0.2f, std::cbrt(std::stof(scan) * 0.005f)}};
        }
        if ((swaying || wind) && !held) renderer.movers(cmd, scene, resources, temporal, views);
        temporal.resolve(cmd, views, target, how, {}, other);
        if ((swaying || wind) && !held && f + 1 == frames) { // how much of the view has the upscaler's dearer shader
            constexpr Uint32 n = gt3r::render::ViewCells::kCells;
            SDL_GPUCommandBuffer* const c = SDL_AcquireGPUCommandBuffer(device);
            SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(c);
            const SDL_GPUTransferBufferCreateInfo ci{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, n * n * Uint32(eyes), 0};
            SDL_GPUTransferBuffer* const cells = SDL_CreateGPUTransferBuffer(device, &ci);
            for (int e = 0; e < eyes; e++) {
                const SDL_GPUTextureRegion from{temporal.moving_cells(), 0, Uint32(e), 0, 0, 0, n, n, 1};
                const SDL_GPUTextureTransferInfo to{cells, n * n * Uint32(e), 0, 0};
                SDL_DownloadFromGPUTexture(copy, &from, &to);
            }
            SDL_EndGPUCopyPass(copy), SDL_SubmitGPUCommandBuffer(c), SDL_WaitForGPUIdle(device); // (of the frame before: this one is not submitted yet)
            const auto* const p = static_cast<const Uint8*>(SDL_MapGPUTransferBuffer(device, cells, false));
            int moves = 0;
            for (Uint32 k = 0; k < n * n * Uint32(eyes); k++) moves += p[k] > 127;
            for (Uint32 r = 0; r < n; r++, std::printf("\n")) for (Uint32 k = 0; k < n; k++) std::printf("%c", p[r * n + k] > 127 ? '#' : '.');
            std::printf("%zu things sway: %.0f%% of the view has the dearer shader\n", swaying ? swaying->count() : 0, 100.0 * moves / (n * n * eyes));
            SDL_UnmapGPUTransferBuffer(device, cells), SDL_ReleaseGPUTransferBuffer(device, cells);
        }
        if (f + 1 == frames) {
            SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
            for (int e = 0; e < eyes; e++) {
                const SDL_GPUTextureRegion from{target, 0, Uint32(e), 0, 0, 0, Uint32(shown_w), Uint32(shown_h), 1};
                const SDL_GPUTextureTransferInfo to{back, Uint32(shown_w * shown_h * 4 * e), 0, 0};
                SDL_DownloadFromGPUTexture(copy, &from, &to);
            }
            SDL_EndGPUCopyPass(copy);
        }
        if (SDL_GPUFence* const fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd)) under_way.push_back(fence);
        const int each = std::getenv("NMS_EACH") ? std::atoi(std::getenv("NMS_EACH")) : 0;
        if ((crawl && f + 8 >= frames) || f + each >= frames) { // NMS_CRAWL=1: how much each pixel changes over the last eight frames (of what stands still: how much it crawls)
            SDL_GPUCommandBuffer* const c = SDL_AcquireGPUCommandBuffer(device);
            SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(c);
            for (int e = 0; e < eyes; e++) {
                const SDL_GPUTextureRegion from{target, 0, Uint32(e), 0, 0, 0, Uint32(shown_w), Uint32(shown_h), 1};
                const SDL_GPUTextureTransferInfo to{back, Uint32(shown_w * shown_h * 4 * e), 0, 0};
                SDL_DownloadFromGPUTexture(copy, &from, &to);
            }
            SDL_EndGPUCopyPass(copy);
            SDL_SubmitGPUCommandBuffer(c), SDL_WaitForGPUIdle(device);
            const auto* const p = static_cast<const Uint8*>(SDL_MapGPUTransferBuffer(device, back, false));
            const std::size_t n = std::size_t(shown_w) * std::size_t(shown_h) * std::size_t(eyes);
            if (f + each >= frames) if (std::FILE* const one = std::fopen((std::string(argv[2]) + "." + std::to_string(f) + ".ppm").c_str(), "wb")) {
                std::fprintf(one, "P6\n%d %d\n255\n", shown_w, shown_h);
                for (std::size_t k = 0; k < n / std::size_t(eyes); k++) std::fwrite(p + k * 4, 1, 3, one);
                std::fclose(one);
            }
            sums.resize(n), squares.resize(n);
            for (std::size_t k = 0; k < n; k++) { const float l = 0.3f * float(p[k * 4]) + 0.6f * float(p[k * 4 + 1]) + 0.1f * float(p[k * 4 + 2]); sums[k] += l, squares[k] += l * l; }
            SDL_UnmapGPUTransferBuffer(device, back);
        }
    }
    if (crawl) {
        double all = 0;
        std::size_t much = 0;
        for (std::size_t k = 0; k < sums.size(); k++) { const float v = std::sqrt(std::max(squares[k] / 8 - sums[k] * sums[k] / 64, 0.f)); all += double(v), much += v > 6; }
        std::printf("crawls: %.3f levels of 255, %.2f%% by more than 6\n", all / double(sums.size()), 100 * double(much) / double(sums.size()));
    }
    SDL_WaitForGPUIdle(device);
    std::printf("%s\n", renderer.surroundings().c_str());
    std::printf("%d drawn, %d left out, %d particles, %.2f M triangles, %d meshes simpler, %d too small, %d hidden, %d walls; %.2f ms a frame (%dx%d shown as %dx%d)\n", renderer.drawn, renderer.left_out, renderer.work.particles, renderer.work.triangles / 1e6, renderer.work.simpler, renderer.work.small, renderer.work.hidden, renderer.work.walls, frames > 1 ? double(SDL_GetTicksNS() - start) / 1e6 / (frames - 1) : 0, width, height, shown_w, shown_h);
    const auto* const px = static_cast<const Uint8*>(SDL_MapGPUTransferBuffer(device, back, false));
    std::FILE* const out = std::fopen(argv[2], "wb");
    if (!out) throw std::runtime_error("cannot write the picture");
    std::fprintf(out, "P6\n%d %d\n255\n", shown_w * eyes, shown_h);
    for (int y = 0; y < shown_h; y++) for (int e = 0; e < eyes; e++) for (int x = 0; x < shown_w; x++) std::fwrite(px + (std::size_t(e * shown_h + y) * std::size_t(shown_w) + std::size_t(x)) * 4, 1, 3, out);
    if (const char* const used = std::getenv("NMS_USED")) resources.list(used);
    std::fclose(out);
    SDL_UnmapGPUTransferBuffer(device, back);
    SDL_ReleaseGPUTransferBuffer(device, back), SDL_ReleaseGPUTexture(device, target);
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) return std::fputs("scene_view <scene.bin> <picture.ppm> [width height] [frames] [eyes]\n", stderr), 2;
    try { return run(argc, argv); } catch (const std::exception& e) { return std::fprintf(stderr, "scene_view: %s\n", e.what()), 1; }
}
