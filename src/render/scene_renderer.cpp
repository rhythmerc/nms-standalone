#include "render/scene_renderer.h"

#include "render/even_noise.h"
#include "scene/film.h"
#include "scene/lamps.h"

#include "render/gpu_context.h"
#include "render/swapped.h"
#include "render/shaders/compiled/decal_vert.h"
#include "render/shaders/compiled/decal_vert_eyes.h"
#include "render/shaders/compiled/decal_frag.h"
#include "render/shaders/compiled/decal_frag_eyes.h"
#include "render/shaders/compiled/decal_frag_eyes_lean.h"
#include "render/shaders/compiled/bake_frag.h"
#include "render/shaders/compiled/heights_frag.h"
#include "render/shaders/compiled/clouds_frag.h"
#include "render/shaders/compiled/clouds_even_frag.h"
#include "render/shaders/compiled/clouds_vert.h"
#include "render/shaders/compiled/space_frag.h"
#include "render/shaders/compiled/around_frag.h"
#include "render/shaders/compiled/caustics_frag.h"
#include "render/shaders/compiled/waves_frag.h"
#include "render/shaders/compiled/around_vert.h"
#include "render/shaders/compiled/ground_frag.h"
#include "render/shaders/compiled/ground_frag_eyes.h"
#include "render/shaders/compiled/ground_frag_eyes_lean.h"
#include "render/shaders/compiled/ground_frag_dark_eyes_lean.h"
#include "render/shaders/compiled/mesh_vert_skinned_cast.h"
#include "render/shaders/compiled/mesh_vert_skinned_cast_eyes.h"
#include "render/shaders/compiled/mesh_frag_dry_eyes_lean.h"
#include "render/shaders/compiled/mesh_frag_dark_dry_eyes_lean.h"
#include "render/shaders/compiled/mesh_frag_cover_dry_eyes_lean.h"
#include "render/shaders/compiled/mesh_frag_dark_cover_dry_eyes_lean.h"
#include "render/shaders/compiled/mesh_frag_whole_dry_eyes_lean.h"
#include "render/shaders/compiled/mesh_frag_whole_dark_dry_eyes_lean.h"
#include "render/shaders/compiled/mesh_frag_whole_meadow_dry_eyes_lean.h"
#include "render/shaders/compiled/mesh_frag_whole_dark_meadow_dry_eyes_lean.h"
#include "render/shaders/compiled/ground_frag_dry_eyes_lean.h"
#include "render/shaders/compiled/ground_frag_dark_dry_eyes_lean.h"
#include "render/shaders/compiled/ground_vert.h"
#include "render/shaders/compiled/ground_vert_cast.h"
#include "render/shaders/compiled/ground_vert_eyes.h"
#include "render/shaders/compiled/ground_vert_rated_eyes_lean.h"
#include "render/shaders/compiled/rock_frag.h"
#include "render/shaders/compiled/rock_frag_eyes.h"
#include "render/shaders/compiled/rock_frag_eyes_lean.h"
#include "render/shaders/compiled/rock_vert.h"
#include "render/shaders/compiled/rock_vert_eyes.h"
#include "render/shaders/compiled/mesh_frag.h"
#include "render/shaders/compiled/mesh_frag_eyes.h"
#include "render/shaders/compiled/mesh_frag_eyes_lean.h"
#include "render/shaders/compiled/mesh_frag_dark_eyes_lean.h"
#include "render/shaders/compiled/mesh_frag_whole_dark_eyes_lean.h"
#include "render/shaders/compiled/mesh_frag_whole_dark_meadow_eyes_lean.h"
#include "render/shaders/compiled/mesh_frag_whole_eyes_lean.h"
#include "render/shaders/compiled/mesh_frag_whole_meadow_eyes_lean.h"
#include "render/shaders/compiled/mesh_vert_many_lit_eyes_lean.h"
#include "render/shaders/compiled/mesh_vert.h"
#include "render/shaders/compiled/mesh_vert_eyes.h"
#include "render/shaders/compiled/mesh_vert_cast.h"
#include "render/shaders/compiled/mesh_vert_cast_eyes.h"
#include "render/shaders/compiled/impostor_vert.h"
#include "render/shaders/compiled/impostor_vert_eyes.h"
#include "render/shaders/compiled/impostor_frag.h"
#include "render/shaders/compiled/impostor_frag_eyes.h"
#include "render/shaders/compiled/impostor_frag_eyes_lean.h"
#include "render/shaders/compiled/mesh_vert_many.h"
#include "render/shaders/compiled/mesh_vert_many_cast.h"
#include "render/shaders/compiled/mesh_vert_many_cast_eyes.h"
#include "render/shaders/compiled/mesh_vert_many_eyes.h"
#include "render/shaders/compiled/mesh_vert_skinned.h"
#include "render/shaders/compiled/mesh_vert_skinned_eyes.h"
#include "render/shaders/compiled/unsampled_frag_eyes.h"
#include "render/shaders/compiled/mover_vert.h"
#include "render/shaders/compiled/mover_vert_eyes.h"
#include "render/shaders/compiled/mover_vert_many.h"
#include "render/shaders/compiled/mover_vert_many_eyes.h"
#include "render/shaders/compiled/mover_vert_skinned.h"
#include "render/shaders/compiled/mover_vert_skinned_eyes.h"
#include "render/shaders/compiled/particles_frag.h"
#include "render/shaders/compiled/particles_frag_eyes.h"
#include "render/shaders/compiled/particles_frag_eyes_lean.h"
#include "render/shaders/compiled/particles_frag_half_eyes_lean.h"
#include "render/shaders/compiled/plants_comp.h"
#include "render/shaders/compiled/air_comp.h"
#include "render/shaders/compiled/smoke_frag_eyes.h"
#include "render/shaders/compiled/particles_vert.h"
#include "render/shaders/compiled/particles_vert_eyes.h"
#include "render/shaders/compiled/ghost_frag.h"
#include "render/shaders/compiled/ghost_frag_eyes.h"
#include "render/shaders/compiled/ghost_frag_eyes_lean.h"
#include "render/shaders/compiled/grid_frag.h"
#include "render/shaders/compiled/grid_frag_eyes.h"
#include "render/shaders/compiled/grid_frag_eyes_lean.h"
#include "render/shaders/compiled/grid_vert.h"
#include "render/shaders/compiled/grid_vert_eyes.h"
#include "render/shaders/compiled/scan_frag.h"
#include "render/shaders/compiled/scan_frag_eyes.h"
#include "render/shaders/compiled/scan_frag_eyes_lean.h"
#include "render/shaders/compiled/line_frag.h"
#include "render/shaders/compiled/line_frag_eyes.h"
#include "render/shaders/compiled/line_frag_eyes_lean.h"
#include "render/shaders/compiled/line_vert.h"
#include "render/shaders/compiled/line_vert_eyes.h"
#include "render/shaders/compiled/shadow_frag.h"
#include "render/shaders/compiled/shadow_frag_cover.h"
#include "render/shaders/compiled/mesh_frag_cover_eyes_lean.h"
#include "render/shaders/compiled/mesh_frag_dark_cover_eyes_lean.h"
#include "render/shaders/compiled/shadow_solid_frag.h"
#include "render/shaders/compiled/globe_frag.h"
#include "render/shaders/compiled/globe_frag_air.h"
#include "render/shaders/compiled/globe_frag_air_eyes.h"
#include "render/shaders/compiled/globe_frag_air_eyes_lean.h"
#include "render/shaders/compiled/globe_frag_eyes.h"
#include "render/shaders/compiled/globe_frag_eyes_lean.h"
#include "render/shaders/compiled/globe_vert.h"
#include "render/shaders/compiled/sea_vert.h"
#include "render/shaders/compiled/sea_vert_eyes.h"
#include "render/shaders/compiled/sea_frag.h"
#include "render/shaders/compiled/sea_frag_eyes.h"
#include "render/shaders/compiled/sea_frag_eyes_lean.h"
#include "render/shaders/compiled/sea_frag_mark.h"
#include "render/shaders/compiled/sea_frag_mark_eyes.h"
#include "render/shaders/compiled/globe_vert_eyes.h"
#include "render/shaders/compiled/ring_frag.h"
#include "render/shaders/compiled/ring_frag_eyes.h"
#include "render/shaders/compiled/ring_frag_eyes_lean.h"
#include "render/shaders/compiled/ring_vert.h"
#include "render/shaders/compiled/ring_vert_eyes.h"
#include "render/shaders/compiled/sky_frag.h"
#include "render/shaders/compiled/sky_frag_eyes.h"
#include "render/shaders/compiled/sky_frag_eyes_lean.h"
#include "render/shaders/compiled/sky_frag_over.h"
#include "render/shaders/compiled/sky_frag_over_eyes.h"
#include "render/shaders/compiled/sky_frag_over_eyes_lean.h"
#include "render/shaders/compiled/sky_vert.h"
#include "render/shaders/compiled/sky_vert_eyes.h"
#include "render/shaders/compiled/stars_frag.h"
#include "render/shaders/compiled/stars_frag_eyes.h"
#include "render/shaders/compiled/stars_frag_eyes_lean.h"
#include "render/shaders/compiled/stars_vert.h"
#include "render/shaders/compiled/stars_vert_eyes.h"
#include "render/shaders/generated/movers_frag.h"
#include "render/temporal.h"

#include <optional>
#include <numbers>
#include <algorithm>
#include <map>
#include <bit>
#include <cmath>
#include <cstring>
#include <span>
#include <stdexcept>
#include <unordered_map>

namespace nms {
namespace {

using gt3r::render::EyeViews;
using gt3r::render::Mat4;
using gt3r::render::Vec3;
constexpr SDL_GPUTextureFormat kDepth = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;

struct FrameBlock { Mat4 view_proj[2]; float eye[2][4]; };
// How what carries the player, a ship or another vehicle, has moved since the last frame: from where it is now to where it was. Nothing when none does.
static std::optional<std::array<double, 16>> carried(const Scene& scene, const Vec3& eye) {
    for (const Item& i : scene.meshes) {
        if (i.world == i.was || std::hypot(i.world[12] - eye.x, i.world[13] - eye.y, i.world[14] - eye.z) > 3) continue;
        const auto m = scene.materials.find(i.material);
        if (m == scene.materials.end() || (m->second.name.find("COCKPIT") == std::string::npos && m->second.name.find("VEHICLES/") == std::string::npos)) continue;
        std::array<double, 16> d{};
        const double size = double(i.world[0]) * i.world[0] + double(i.world[1]) * i.world[1] + double(i.world[2]) * i.world[2];
        if (!(size > 0)) continue;
        for (std::size_t r = 0; r < 3; r++) {
            for (std::size_t c = 0; c < 3; c++) for (std::size_t k = 0; k < 3; k++) d[4 * c + r] += double(i.was[4 * k + r]) * i.world[4 * k + c] / size;
            d[12 + r] = double(i.was[12 + r]) - (d[r] * i.world[12] + d[4 + r] * i.world[13] + d[8 + r] * i.world[14]);
        }
        d[15] = 1;
        return d;
    }
    return std::nullopt;
}
struct LightBlock { float sun[4], sun_color[4], up[4], eye[2][4], forward[4]; std::array<std::array<float, 4>, 3> ambient; std::array<float, 4> upright, fog, fog_color, low, low_color; float planet[4], tables[4]; Mat4 shadow[3]; float shadow_how[4]; std::array<float, 4> cloud_x, cloud_z, cloud_how, cloud_sun; Mat4 last_view[2], carried_view[2]; float glow_how[4]; std::array<float, 4> sea_lost, sea_sent, sea_dims, sea_how, sea_glows, sea_x, sea_z; float air_at[4], dots_now[4], dots_how[4]; };
struct SeaBlock { float under[4], aside[4], ahead[4], rings[4]; };
constexpr int kSeaRings = 40, kSeaAround = 64;
struct CloudBlock { std::array<float, 4> light, sun_color, base_color, eye, heights, shape, step, at, at_noise, at_detail, then; };
constexpr float kCloudReach = 1.745f; // the clouds' map ends this far from straight up: a little below level
struct SunBlock { float to[4], shine[4], aside[4], toward[4], away[4]; };
struct SpaceBlock { SunBlock suns[3]; float how[4]; std::array<std::array<float, 4>, 3> cloud_axis, far; std::array<float, 4> cloud_now, cloud_then[2], high_light, high_sun, high_base, high_how, high_at; };
struct BallBlock { float at[4], how[4]; };
struct GlobeBlock { float at[4], to_sun[4], air[4]; Globe::Four upper, upper_how, color, solar, horizon, gradient, average, palette, sea, cloud, cloud_power, cloud_color; float space[3][4], sun_shine[4]; Globe::Four flow; float sun_at[4], how[4]; Globe::Four rim; };
struct RingPlaceBlock { float at[4], up[4], size[4]; };
struct RingBlock { float at[4], axis[4], to_sun[4]; std::array<float, 4> size, how, color[2]; float space[4]; };
struct NebulaBlock { Space::Four cloud_color, color[4], grain, how, now; };
struct StarsBlock { std::array<float, 16> turned; float size[4]; };
struct ParticleVertex { std::array<float, 3> at; float size; std::array<float, 4> color; float how[4], step[4]; std::array<float, 3> across; float tall; std::array<float, 3> up; float fixed; };
struct LineBlock { float from[4], to[4]; };
struct GridBlock { std::array<float, 16> world; float wide[4]; };
struct ScanBlock { std::array<float, 4> from, now, spots; float depth[4]; };
struct WaveBlock { float middle[2][4], right[2][4], top[2][4]; std::array<float, 4> from, front, inside; float depth[4]; };
struct BeamBlock { std::array<float, 4> color; float bolt[4], shake[4], depth[4]; };
struct FacingBlock { float right[4], top[4], back[4], to_sun[4], sun_color[4], depth[4]; std::array<std::array<float, 4>, 3> ambient; };
struct DecalBlock { float middle[2][4], right[2][4], top[2][4]; Mat4 to_box; float facing[4], how[4]; std::uint32_t kinds[4]; float depth[4]; };
struct CornersBlock { float middle[2][4], right[2][4], top[2][4]; };
struct ObjectBlock { std::array<float, 16> world; float moved[4]; std::uint32_t first[4]; std::array<float, 4> scales, made_of; };
struct SurfaceBlock { float tint[4], has[4], ground[2][4]; std::array<float, 4> how; float more[4]; std::uint32_t kinds[4]; std::array<float, 4> past; float fade[4]; std::array<std::uint32_t, 4> paint; };
struct LampBlock { float tiles[4], at[LampTiles::kLamps][4], along[LampTiles::kLamps][4], color[LampTiles::kLamps][4]; LampTiles which; LampDepths deep; };
static_assert(sizeof(LampBlock) <= 4096); // (what SDL has room for in one)
struct TilesBlock { float average[23][4], palette[23][4], whole[4]; std::uint32_t layers[4]; float heights[46][4]; };
struct AroundBlock { float side[4], ahead[4], up[4], eye[4], palette[23][4]; };
struct RockBlock { std::array<float, 4> average, palette; std::uint32_t layers[4]; };
struct GroundBlock { float middle[4]; std::array<float, 4> scales; };
struct PieceBlock { std::array<float, 16> world; float middle[4]; std::array<float, 4> scales; };
struct MoverViews { Mat4 now[2], last[2]; };
struct MoverBlock { std::array<float, 16> world, was; std::uint32_t first[4]; };

template <size_t N> SDL_GPUShader* shader(gt3r::render::GpuContext& gpu, const unsigned char (&spv)[N], bool vertex, Uint32 buffers = 0, Uint32 samplers = 11, Uint32 uniforms = 2, Uint32 vertex_samplers = 0) {
    SDL_GPUShader* const s = gpu.create_shader(swapped(spv, N), vertex, vertex ? vertex_samplers : samplers, uniforms, buffers);
    if (!s) throw std::runtime_error(std::string("shader: ") + SDL_GetError());
    return s;
}

// Of one shader's two kinds, for one eye and for both.
template <size_t N, size_t M> SDL_GPUShader* shader(gt3r::render::GpuContext& gpu, const unsigned char (&one)[N], const unsigned char (&both)[M], int eyes, bool vertex, Uint32 buffers = 0, Uint32 samplers = 11, Uint32 uniforms = 2, Uint32 vertex_samplers = 0) {
    return eyes > 1 ? shader(gpu, both, vertex, buffers, samplers, uniforms, vertex_samplers) : shader(gpu, one, vertex, buffers, samplers, uniforms, vertex_samplers);
}

Mat4 square(const View& v) { return Mat4{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0.5f, 0, 0, 0, 0.5f, 1}} * Mat4::from(v.projection) * Mat4::from(v.view); } // (its depth from OpenGL's -1..1 to 0..1)
void rgb(const std::array<float, 4>& hsv, float (&to)[4]) {
    for (int c = 0; c < 3; c++) {
        const float h = hsv[0] + (c == 0 ? 1.f : c == 1 ? 2.f / 3 : 1.f / 3), t = std::clamp(std::abs((h - std::floor(h)) * 6 - 3) - 1, 0.f, 1.f);
        to[c] = hsv[2] * (1 + (t - 1) * hsv[1]);
    }
}
float golden(std::uint32_t turn, double by = 0.6180339887498949) { const double at = double(turn) * by; return float(at - std::floor(at)); } // (any few in a row are spread about evenly over 0..1)
void set(float (&to)[4], const Vec3& v, float w) { to[0] = v.x, to[1] = v.y, to[2] = v.z, to[3] = w; }

// A system has up to three suns. The engine gives one color, and the others' are that one's in other hues, as is what each makes of space's color.
int suns_of(const Sky& sky, std::array<SunBlock, 3>& suns) {
    const Space& s = sky.nebulae;
    const auto of = [](const Space::Four& c, std::array<int, 3> k = {0, 1, 2}) { return Vec3{c[std::size_t(k[0])], c[std::size_t(k[1])], c[std::size_t(k[2])]}; };
    const auto size = [](const Space::Four& v) { return v[0] * v[0] + v[1] * v[1] + v[2] * v[2]; };
    if (size(s.suns[0]) < 0.5f) { // (not told)
        set(suns[0].to, {sky.sun[0], sky.sun[1], sky.sun[2]}, 0), set(suns[0].aside, of(sky.space[0]) * 0.9f, 0), set(suns[0].toward, of(sky.space[1]) * 0.9f, 0), set(suns[0].away, of(sky.space[0]) * 0.9f, 0);
        return 1;
    }
    const int count = std::clamp(int(s.sky[0][3] + 0.5f), 1, 3);
    const float share = 0.9f / float(count);
    const Vec3 a[3] = {of(s.sky[0]), of(s.sky[1], {2, 0, 1}), of(s.sky[1], {2, 1, 0})}, b[3] = {of(s.sky[1]), of(s.sky[0], {2, 1, 0}), of(s.sky[2], {0, 2, 1})}, c[3] = {of(s.sky[2]), of(s.sky[2], {1, 0, 2}), of(s.sky[0], {2, 1, 0})};
    for (int k = 0; k < count; k++) {
        const float narrow[3] = {s.sky[2][3], s.suns[1][3], s.suns[2][3]}, strong[3] = {0.9f, 0.7f, 0.3f};
        Vec3 color = of(s.sun_color) * 0.8f;
        if (count > 1) {
            const Vec3 one = of(s.sun_color), cubed{one.x * one.x * one.x, one.y * one.y * one.y, one.z * one.z * one.z};
            const float most = std::max({cubed.x, cubed.y, cubed.z}), least = std::min({cubed.x, cubed.y, cubed.z}), wide_ = std::max(most - least, 1e-7f);
            float hue = (most == cubed.x ? (cubed.y - cubed.z) / wide_ : most == cubed.y ? 2 + (cubed.z - cubed.x) / wide_ : 4 + (cubed.x - cubed.y) / wide_) / 6 + 1 + float(k) / float(count);
            const auto part = [&](float off) { const float t = hue + off; return least + (most - least) * std::clamp(std::abs((t - std::floor(t)) * 6 - 3) - 1, 0.f, 1.f); };
            color = Vec3{part(1), part(2.f / 3), part(1.f / 3)} * strong[k];
        }
        set(suns[std::size_t(k)].to, gt3r::render::normalize(of(s.suns[k])), std::clamp(narrow[k], 0.f, 0.99995f)), set(suns[std::size_t(k)].shine, color, 0);
        set(suns[std::size_t(k)].aside, a[k] * share, 0), set(suns[std::size_t(k)].toward, b[k] * share, 0), set(suns[std::size_t(k)].away, c[k] * share, 0);
    }
    return count;
}

} // namespace

SceneRenderer::SceneRenderer(gt3r::render::GpuContext& gpu, SDL_GPUTextureFormat color, int width, int height, int eyes, const Cuts& cuts) : gpu_(gpu), device_(gpu.device()), format_(color), eyes_(eyes), cuts_(cuts) {
    if (cuts.fovea > 0 && eyes > 1) density_ = std::make_unique<gt3r::render::DensityMaps>(gpu, width, height); // (before any pipeline)
    if (cuts.lean && eyes < 2) throw std::runtime_error("the lean shaders are for two eyes");
    if (cuts.depth_first && !cuts.lean) throw std::runtime_error("depth first is for the lean shaders");
    mesh_vert_ = shader(gpu, mesh_vert_spv, mesh_vert_eyes_spv, eyes, true), cast_vert_ = shader(gpu, mesh_vert_cast_spv, mesh_vert_cast_eyes_spv, eyes, true), many_vert_ = shader(gpu, mesh_vert_many_spv, mesh_vert_many_eyes_spv, eyes, true, 2, 0, 2, 1), many_cast_vert_ = shader(gpu, mesh_vert_many_cast_spv, mesh_vert_many_cast_eyes_spv, eyes, true, 2, 0, 2, 1), skinned_vert_ = shader(gpu, mesh_vert_skinned_spv, mesh_vert_skinned_eyes_spv, eyes, true, 1), mesh_frag_ = cuts.lean && cuts.msaa > 1 ? shader(gpu, mesh_frag_cover_eyes_lean_spv, false, 0, 14, 3) : cuts.lean ? shader(gpu, mesh_frag_eyes_lean_spv, false, 0, 14, 3) : shader(gpu, mesh_frag_spv, mesh_frag_eyes_spv, eyes, false, 0, 14, 3);
#ifdef SDL_PROP_GPU_DEVICE_TRIANGLE_SHADING_RATE_BOOLEAN
    rated_ = cuts.lean && eyes > 1 && SDL_GetBooleanProperty(SDL_GetGPUDeviceProperties(gpu.device()), SDL_PROP_GPU_DEVICE_TRIANGLE_SHADING_RATE_BOOLEAN, false);
#endif
    skinned_cast_vert_ = shader(gpu, mesh_vert_skinned_cast_spv, mesh_vert_skinned_cast_eyes_spv, eyes, true, 1);
    ground_vert_ = rated_ ? shader(gpu, ground_vert_rated_eyes_lean_spv, true, 0, 0, 2, 1) : shader(gpu, ground_vert_spv, ground_vert_eyes_spv, eyes, true, 0, 0, 2, 1), ground_cast_vert_ = shader(gpu, ground_vert_cast_spv, true), ground_frag_ = cuts.lean ? shader(gpu, ground_frag_eyes_lean_spv, false, 0, 14, 3) : shader(gpu, ground_frag_spv, ground_frag_eyes_spv, eyes, false, 0, 14, 3);
    rock_vert_ = shader(gpu, rock_vert_spv, rock_vert_eyes_spv, eyes, true, 0, 0, 1), rock_frag_ = cuts.lean ? shader(gpu, rock_frag_eyes_lean_spv, false, 0, 13, 3) : shader(gpu, rock_frag_spv, rock_frag_eyes_spv, eyes, false, 0, 13, 3);
    if (cuts.depth_first) many_lit_vert_ = shader(gpu, mesh_vert_many_lit_eyes_lean_spv, true, 2, 0, 4, 6), meadow_frags_[0] = shader(gpu, mesh_frag_whole_meadow_eyes_lean_spv, false, 0, 14, 3), meadow_frags_[1] = shader(gpu, mesh_frag_whole_dark_meadow_eyes_lean_spv, false, 0, 14, 3);
    if (cuts.depth_first) mesh_whole_frag_ = shader(gpu, mesh_frag_whole_eyes_lean_spv, false, 0, 14, 3);
    if (cuts.dark && cuts.lean) {
        mesh_dark_frag_ = cuts.msaa > 1 ? shader(gpu, mesh_frag_dark_cover_eyes_lean_spv, false, 0, 14, 3) : shader(gpu, mesh_frag_dark_eyes_lean_spv, false, 0, 14, 3);
        mesh_whole_dark_frag_ = shader(gpu, mesh_frag_whole_dark_eyes_lean_spv, false, 0, 14, 3);
        ground_dark_frag_ = shader(gpu, ground_frag_dark_eyes_lean_spv, false, 0, 14, 3);
        const auto two = [&](auto& lit, auto& unlit, std::array<SDL_GPUShader*, 2>& to) { to = {shader(gpu, lit, false, 0, 14, 3), shader(gpu, unlit, false, 0, 14, 3)}; };
        if (cuts.msaa > 1) two(mesh_frag_cover_dry_eyes_lean_spv, mesh_frag_dark_cover_dry_eyes_lean_spv, dry_.mesh);
        else two(mesh_frag_dry_eyes_lean_spv, mesh_frag_dark_dry_eyes_lean_spv, dry_.mesh);
        two(mesh_frag_whole_dry_eyes_lean_spv, mesh_frag_whole_dark_dry_eyes_lean_spv, dry_.whole), two(mesh_frag_whole_meadow_dry_eyes_lean_spv, mesh_frag_whole_dark_meadow_dry_eyes_lean_spv, dry_.meadow), two(ground_frag_dry_eyes_lean_spv, ground_frag_dark_dry_eyes_lean_spv, dry_.ground);
    }
    if (cuts.msaa > 1) cover_frag_ = shader(gpu, shadow_frag_cover_spv, false, 0, 1, 0);
    shadow_frag_ = shader(gpu, shadow_frag_spv, false, 0, 1, 0), shadow_solid_frag_ = shader(gpu, shadow_solid_frag_spv, false, 0, 0, 0);
    mover_many_vert_ = shader(gpu, mover_vert_many_spv, mover_vert_many_eyes_spv, eyes, true, 2);
    mover_vert_ = shader(gpu, mover_vert_spv, mover_vert_eyes_spv, eyes, true), mover_skinned_vert_ = shader(gpu, mover_vert_skinned_spv, mover_vert_skinned_eyes_spv, eyes, true, 1), mover_frag_ = shader(gpu, gt3r::render::shaders::movers_frag_spv, false, 0, 1, 1);
    sky_vert_ = shader(gpu, sky_vert_spv, sky_vert_eyes_spv, eyes, true), sky_frag_ = cuts.lean ? shader(gpu, sky_frag_eyes_lean_spv, false, 0, 14) : shader(gpu, sky_frag_spv, sky_frag_eyes_spv, eyes, false, 0, 14), sky_ = make(sky_vert_, sky_frag_, {});
    globe_vert_ = shader(gpu, globe_vert_spv, globe_vert_eyes_spv, eyes, true), ring_vert_ = shader(gpu, ring_vert_spv, ring_vert_eyes_spv, eyes, true);
    globe_frag_ = cuts.lean ? shader(gpu, globe_frag_eyes_lean_spv, false, 0, 13) : shader(gpu, globe_frag_spv, globe_frag_eyes_spv, eyes, false, 0, 13);
    globe_air_frag_ = cuts.lean ? shader(gpu, globe_frag_air_eyes_lean_spv, false) : shader(gpu, globe_frag_air_spv, globe_frag_air_eyes_spv, eyes, false);
    ring_frag_ = cuts.lean ? shader(gpu, ring_frag_eyes_lean_spv, false) : shader(gpu, ring_frag_spv, ring_frag_eyes_spv, eyes, false);
    globe_ = make(globe_vert_, globe_frag_, {});
    sea_vert_ = shader(gpu, sea_vert_spv, sea_vert_eyes_spv, eyes, true), sea_mark_frag_ = shader(gpu, sea_frag_mark_spv, sea_frag_mark_eyes_spv, eyes, false);
    sea_frag_ = cuts.lean ? shader(gpu, sea_frag_eyes_lean_spv, false, 0, 15) : shader(gpu, sea_frag_spv, sea_frag_eyes_spv, eyes, false, 0, 15);
    sea_ = make(sea_vert_, sea_frag_, {}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Through, false, false, Depth::Both), sea_mark_ = make(sea_vert_, sea_mark_frag_, {}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Solid, false, false, Depth::Mark);
    clouds_over_frag_ = cuts.lean ? shader(gpu, sky_frag_over_eyes_lean_spv, false, 0, 14) : shader(gpu, sky_frag_over_spv, sky_frag_over_eyes_spv, eyes, false, 0, 14);
    clouds_over_ = make(globe_vert_, clouds_over_frag_, {}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Through, false, false, Depth::After);
    globe_air_ = make(globe_vert_, globe_air_frag_, {}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Through);
    rings_ = make(ring_vert_, ring_frag_, {}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Through);
    {
        const SDL_GPUVertexBufferDescription b{0, 48, SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0};
        const SDL_GPUVertexAttribute a[] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 16}, {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 32}, {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0}};
        stars_vert_ = shader(gpu, stars_vert_spv, stars_vert_eyes_spv, eyes, true), stars_frag_ = cuts.lean ? shader(gpu, stars_frag_eyes_lean_spv, false, 0, 14) : shader(gpu, stars_frag_spv, stars_frag_eyes_spv, eyes, false, 0, 14), stars_ = make(stars_vert_, stars_frag_, {&b, 1, a, 3}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Added);
    }
    {
        const SDL_GPUVertexBufferDescription b{0, sizeof(ParticleVertex), SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0};
        SDL_GPUVertexAttribute a[6];
        for (Uint32 k = 0; k < 6; k++) a[k] = {k, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 16 * k};
        particles_vert_ = shader(gpu, particles_vert_spv, particles_vert_eyes_spv, eyes, true, 0, 0, 3), particles_frag_ = cuts.lean ? shader(gpu, particles_frag_eyes_lean_spv, false) : shader(gpu, particles_frag_spv, particles_frag_eyes_spv, eyes, false);
        particles_ = make(particles_vert_, particles_frag_, {&b, 1, a, 6}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Through, true), added_ = make(particles_vert_, particles_frag_, {&b, 1, a, 6}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Added, true);
        if (cuts.lean) {
            particles_half_frag_ = shader(gpu, particles_frag_half_eyes_lean_spv, false), smoke_frag_ = shader(gpu, smoke_frag_eyes_spv, false, 0, 2, 2);
            half_ = make(particles_vert_, particles_half_frag_, {&b, 1, a, 6}, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Through, true);
            const SDL_GPUTextureCreateInfo t{SDL_GPU_TEXTURETYPE_2D_ARRAY, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, Uint32(width + 1) / 2, Uint32(height + 1) / 2, Uint32(eyes), 1, SDL_GPU_SAMPLECOUNT_1, 0};
            half_picture_ = SDL_CreateGPUTexture(device_, &t);
            if (!half_picture_) throw std::runtime_error(std::string("smoke: ") + SDL_GetError());
        }
        decal_vert_ = shader(gpu, decal_vert_spv, decal_vert_eyes_spv, eyes, true), decal_frag_ = cuts.lean ? shader(gpu, decal_frag_eyes_lean_spv, false, 0, 12, 3) : shader(gpu, decal_frag_spv, decal_frag_eyes_spv, eyes, false, 0, 12, 3);
        const SDL_GPUVertexBufferDescription corners{0, 16, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        const SDL_GPUVertexAttribute place{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 0};
        decals_ = make(decal_vert_, decal_frag_, {&corners, 1, &place, 1}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Through, true);
        line_vert_ = shader(gpu, line_vert_spv, line_vert_eyes_spv, eyes, true), line_frag_ = cuts.lean ? shader(gpu, line_frag_eyes_lean_spv, false, 0, 13) : shader(gpu, line_frag_spv, line_frag_eyes_spv, eyes, false, 0, 13);
        ghost_frag_ = cuts.lean ? shader(gpu, ghost_frag_eyes_lean_spv, false, 0, 12) : shader(gpu, ghost_frag_spv, ghost_frag_eyes_spv, eyes, false, 0, 12);
        lines_ = make(line_vert_, line_frag_, {}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Added, true);
        grid_vert_ = shader(gpu, grid_vert_spv, grid_vert_eyes_spv, eyes, true), grid_frag_ = cuts.lean ? shader(gpu, grid_frag_eyes_lean_spv, false) : shader(gpu, grid_frag_spv, grid_frag_eyes_spv, eyes, false);
        const SDL_GPUVertexBufferDescription ends{0, 24, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        const SDL_GPUVertexAttribute end[] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 0}, {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 8}, {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 16}};
        grids_ = make(grid_vert_, grid_frag_, {&ends, 1, end, 3}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Added, true);
    }
    clouds_vert_ = shader(gpu, clouds_vert_spv, true, 0, 0, 0), clouds_frag_ = shader(gpu, clouds_frag_spv, false, 0, 7, 1), clouds_even_frag_ = shader(gpu, clouds_even_frag_spv, false, 0, 1, 0), space_frag_ = shader(gpu, space_frag_spv, false, 0, 1, 1);
    {
        SDL_GPUColorTargetDescription c{};
        c.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = clouds_vert_, info.fragment_shader = clouds_frag_, info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.target_info.color_target_descriptions = &c, info.target_info.num_color_targets = 1;
        info.rasterizer_state.enable_depth_clip = true;
        clouds_ = SDL_CreateGPUGraphicsPipeline(device_, &info);
        info.fragment_shader = clouds_even_frag_;
        clouds_even_ = SDL_CreateGPUGraphicsPipeline(device_, &info);
        info.fragment_shader = space_frag_;
        space_ = SDL_CreateGPUGraphicsPipeline(device_, &info);
        SDL_GPUTextureCreateInfo m{SDL_GPU_TEXTURETYPE_2D, c.format, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, kClouds, kClouds, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
        for (SDL_GPUTexture** const map : {&cloud_maps_[0], &cloud_maps_[1], &cloud_shown_[0], &cloud_shown_[1]}) *map = SDL_CreateGPUTexture(device_, &m);
        {
            waves_frag_ = shader(gpu, waves_frag_spv, false, 0, 0, 1), info.fragment_shader = waves_frag_;
            SDL_GPUColorTargetDescription w = c;
            w.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, info.target_info.color_target_descriptions = &w;
            waves_ = SDL_CreateGPUGraphicsPipeline(device_, &info);
            const SDL_GPUTextureCreateInfo t{SDL_GPU_TEXTURETYPE_2D_ARRAY, w.format, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, kWaves, kWaves, 3, 8, SDL_GPU_SAMPLECOUNT_1, 0};
            waves_map_ = SDL_CreateGPUTexture(device_, &t);
            caustics_frag_ = shader(gpu, caustics_frag_spv, false, 0, 2, 1), info.fragment_shader = caustics_frag_;
            w.format = SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT, caustics_ = SDL_CreateGPUGraphicsPipeline(device_, &info);
            const SDL_GPUTextureCreateInfo l{SDL_GPU_TEXTURETYPE_2D, w.format, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, kCaustics, kCaustics, 1, 6, SDL_GPU_SAMPLECOUNT_1, 0};
            caustics_map_ = SDL_CreateGPUTexture(device_, &l);
            if (!caustics_ || !caustics_map_ || !waves_ || !waves_map_) throw std::runtime_error(std::string("waves: ") + SDL_GetError());
        }
        m.width = m.height = kNebulae;
        nebula_map_ = SDL_CreateGPUTexture(device_, &m);
        SDL_GPUSamplerCreateInfo s{};
        s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR, s.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR, s.max_lod = 16;
        wrapped_ = SDL_CreateGPUSampler(device_, &s);
        if (!clouds_ || !cloud_maps_[0] || !cloud_maps_[1] || !cloud_shown_[0] || !cloud_shown_[1] || !clouds_even_ || !space_ || !nebula_map_ || !wrapped_) throw std::runtime_error(std::string("clouds: ") + SDL_GetError());
    }
    const SDL_GPUVertexBufferDescription buffer{0, 24, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0}, pieces[] = {buffer, {1, 64, SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0}};
    const SDL_GPUVertexAttribute attributes[] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 0}, {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 8}, {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 16}, {3, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 48}};
    const SDL_GPUVertexAttribute cast[] = {attributes[0], attributes[3]};
    if (cuts.lens) {
        SDL_GPUShader* const outline = gt3r::render::Temporal::lenses_shader(gpu, eyes);
        hide_ = make(outline, shadow_solid_frag_, {}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Solid, false, false, Depth::First);
        SDL_ReleaseGPUShader(device_, outline);
    }
    ground_ = make(ground_vert_, ground_frag_, {pieces, 2, attributes, 4});
    const SDL_GPUVertexAttribute turned[] = {attributes[0], attributes[2], {3, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0}, {4, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 16}, {5, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 32}, {6, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 48}};
    rocks_ = make(rock_vert_, rock_frag_, {pieces, 2, turned, 6});
    card_vert_ = shader(gpu, impostor_vert_spv, impostor_vert_eyes_spv, eyes, true, 2), card_frag_ = cuts.lean ? shader(gpu, impostor_frag_eyes_lean_spv, false, 0, 14, 3) : shader(gpu, impostor_frag_spv, impostor_frag_eyes_spv, eyes, false, 0, 14, 3);
    cards_ = make(card_vert_, card_frag_, {});
    if (ground_dark_frag_) ground_dark_ = make(ground_vert_, ground_dark_frag_, {pieces, 2, attributes, 4});
    for (std::size_t k = 0; k < 2; k++) if (dry_.ground[k]) ground_dry_[k] = make(ground_vert_, dry_.ground[k], {pieces, 2, attributes, 4});

    ground_shadow_ = make(ground_cast_vert_, shadow_solid_frag_, {pieces, 2, cast, 2}, SDL_GPU_TEXTUREFORMAT_INVALID, kDepth, true);
    {
        around_vert_ = shader(gpu, around_vert_spv, true, 0, 0, 2, 1), around_frag_ = shader(gpu, around_frag_spv, false, 0, 11, 2);
        around_ = make(around_vert_, around_frag_, {&buffer, 1, attributes, 3}, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, kDepth, false, Item::Solid, false, true);
        SDL_GPUTextureCreateInfo t{SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, Around::kSize, Around::kSize, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
        around_map_ = SDL_CreateGPUTexture(device_, &t);
        t.format = kDepth, t.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        around_depth_ = SDL_CreateGPUTexture(device_, &t);
        const SDL_GPUTransferBufferCreateInfo b{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, Around::kSize * Around::kSize * 8, 0};
        around_back_ = SDL_CreateGPUTransferBuffer(device_, &b);
        if (!around_map_ || !around_depth_ || !around_back_) throw std::runtime_error(std::string("surroundings: ") + SDL_GetError());
    }

    SDL_GPUTextureCreateInfo t{eyes > 1 ? SDL_GPU_TEXTURETYPE_2D_ARRAY : SDL_GPU_TEXTURETYPE_2D, kDepth, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, Uint32(width), Uint32(height), Uint32(eyes), 1, SDL_GPU_SAMPLECOUNT_1, 0};
    t.usage |= SDL_GPU_TEXTUREUSAGE_SAMPLER; // (particles)
    depth_ = SDL_CreateGPUTexture(device_, &t);
    t.format = gt3r::render::Occlusion::kSurface, t.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    surface_ = SDL_CreateGPUTexture(device_, &t);
    if (cuts.msaa > 1) {
        if (eyes < 2) throw std::runtime_error("several samples a pixel: only for two eyes");
        t.sample_count = cuts.msaa > 2 ? SDL_GPU_SAMPLECOUNT_4 : SDL_GPU_SAMPLECOUNT_2, t.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        t.format = format_, samples_[0] = SDL_CreateGPUTexture(device_, &t);
        t.format = Glow::kFormat, samples_[1] = SDL_CreateGPUTexture(device_, &t);
        t.format = kDepth, t.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, samples_[2] = SDL_CreateGPUTexture(device_, &t);
        if (!samples_[0] || !samples_[1] || !samples_[2]) throw std::runtime_error(std::string("several samples a pixel: ") + SDL_GetError());
        unsampled_frag_ = shader(gpu, unsampled_frag_eyes_spv, false, 0, 1, 0);
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = clouds_vert_, info.fragment_shader = unsampled_frag_, info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.enable_depth_clip = true;
        info.depth_stencil_state = {.compare_op = SDL_GPU_COMPAREOP_ALWAYS, .enable_depth_test = true, .enable_depth_write = true};
        info.target_info.depth_stencil_format = kDepth, info.target_info.has_depth_stencil_target = true;
        info.props = SDL_CreateProperties(), SDL_SetNumberProperty(info.props, SDL_PROP_GPU_GRAPHICSPIPELINE_CREATE_VIEW_COUNT_NUMBER, eyes);
        unsampled_ = SDL_CreateGPUGraphicsPipeline(device_, &info);
        SDL_DestroyProperties(info.props);
        if (!unsampled_) throw std::runtime_error(std::string("several samples a pixel: ") + SDL_GetError());
    }
    t = {SDL_GPU_TEXTURETYPE_2D_ARRAY, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1, 1, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    none_ = SDL_CreateGPUTexture(device_, &t);
    t = {SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREUSAGE_SAMPLER, SkyPicture::kSize, SkyPicture::kSize, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    sky_map_ = SDL_CreateGPUTexture(device_, &t);
    t.width = SkyPicture::kSide, t.height = SkyPicture::kSide * SkyPicture::kRough;
    mirrored_ = SDL_CreateGPUTexture(device_, &t);
    t = {SDL_GPU_TEXTURETYPE_3D, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1, 1, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    no_table_ = SDL_CreateGPUTexture(device_, &t);
    t.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, t.width = t.height = t.layer_count_or_depth = Film::kSize;
    film_ = SDL_CreateGPUTexture(device_, &t);
    t = {SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, kEvenNoise, kEvenNoise, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    even_noise_ = SDL_CreateGPUTexture(device_, &t);
    t = {SDL_GPU_TEXTURETYPE_2D_ARRAY, kDepth, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, Uint32(cuts.shadow_size), Uint32(cuts.shadow_size), 3, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    shadows_ = SDL_CreateGPUTexture(device_, &t);
    const SDL_GPUTransferBufferCreateInfo u{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, sizeof SkyPicture::half + sizeof SkyPicture::mirrored, 0};
    sky_up_ = SDL_CreateGPUTransferBuffer(device_, &u);
    SDL_GPUSamplerCreateInfo s{};
    s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR;
    s.address_mode_u = s.address_mode_v = s.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    clamped_ = SDL_CreateGPUSampler(device_, &s);
    s.enable_compare = true, s.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    compared_ = SDL_CreateGPUSampler(device_, &s);
    s = {};
    s.address_mode_u = s.address_mode_v = s.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    nearest_ = SDL_CreateGPUSampler(device_, &s);
    if (cuts.lean) {
        bake_frag_ = shader(gpu, bake_frag_spv, false);
        bake_ = make(clouds_vert_, bake_frag_, {}, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, kDepth, false, Item::Solid, true, true);
        t = {SDL_GPU_TEXTURETYPE_3D, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, Film::kSize, Film::kSize, Film::kSize * kBaked, 1, SDL_GPU_SAMPLECOUNT_1, 0};
        baked_ = SDL_CreateGPUTexture(device_, &t);
        heights_.fill(0.5f);
        heights_frag_ = shader(gpu, heights_frag_spv, false, 0, 2, 0);
        weigh_ = make(clouds_vert_, heights_frag_, {}, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, kDepth, false, Item::Solid, true, true);
        const SDL_GPUTextureCreateInfo row{SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, Uint32(heights_.size()), 1, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
        const SDL_GPUTransferBufferCreateInfo back{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, Uint32(heights_.size() * 8), 0};
        heights_map_ = SDL_CreateGPUTexture(device_, &row), heights_back_ = SDL_CreateGPUTransferBuffer(device_, &back);
        if (!heights_map_ || !heights_back_) throw std::runtime_error(std::string("the ground's heights: ") + SDL_GetError());
        if (!baked_) throw std::runtime_error(std::string("tables: ") + SDL_GetError());
    }
    if (!depth_ || !surface_ || !none_ || !sky_map_ || !mirrored_ || !no_table_ || !film_ || !even_noise_ || !sky_up_ || !clamped_ || !compared_ || !nearest_ || !shadows_) throw std::runtime_error(std::string("scene textures: ") + SDL_GetError());
    glow_ = std::make_unique<Glow>(gpu, clouds_vert_, width, height, eyes);
    if (cuts.lean) {
        SDL_GPUComputePipelineCreateInfo c{};
        const auto code = swapped(plants_comp_spv, sizeof plants_comp_spv);
        c.code = code.spv, c.code_size = code.spv_size, c.entrypoint = "main", c.format = SDL_GPU_SHADERFORMAT_SPIRV;
        c.num_readonly_storage_buffers = 4, c.num_readwrite_storage_buffers = 2, c.num_uniform_buffers = 2, c.threadcount_x = 64, c.threadcount_y = c.threadcount_z = 1;
        if (!(lister_ = SDL_CreateGPUComputePipeline(device_, &c))) throw std::runtime_error(std::string("the plants' lists: ") + SDL_GetError());
        behind_ = std::make_unique<Behind>(device_, eyes_);
        SDL_GPUComputePipelineCreateInfo a{};
        a.code = air_comp_spv, a.code_size = sizeof air_comp_spv, a.entrypoint = "main", a.format = SDL_GPU_SHADERFORMAT_SPIRV;
        a.num_samplers = 2, a.num_readwrite_storage_textures = 1, a.num_uniform_buffers = 2, a.threadcount_x = a.threadcount_y = 8, a.threadcount_z = 1;
        SDL_GPUTextureCreateInfo t{};
        t.type = SDL_GPU_TEXTURETYPE_3D, t.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, t.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE;
        t.width = kAirWide * 6, t.height = kAirHigh, t.layer_count_or_depth = kAirSlices, t.num_levels = 1;
        if (!(air_ = SDL_CreateGPUComputePipeline(device_, &a)) || !(air_map_ = SDL_CreateGPUTexture(device_, &t))) throw std::runtime_error(std::string("the air: ") + SDL_GetError());
    }
    wave_frag_ = cuts.lean ? shader(gpu, scan_frag_eyes_lean_spv, false) : shader(gpu, scan_frag_spv, scan_frag_eyes_spv, eyes, false), wave_ = make(clouds_vert_, wave_frag_, {}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Through, true);
    if (smoke_frag_) smoke_ = make(clouds_vert_, smoke_frag_, {}, SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPU_TEXTUREFORMAT_INVALID, false, Item::Through, true);
    near_ = std::make_unique<gt3r::render::Occlusion>(gpu, (width + 1) / 2, (height + 1) / 2, eyes), width_ = width, height_ = height;
    if (cuts.lean) nook_ = std::make_unique<Nook>(gpu, clouds_vert_, width, height, eyes);
    make_needed();
}

SceneRenderer::~SceneRenderer() {
    for (const auto* all : {&meshes_, &movers_}) for (const auto& [key, p] : *all) SDL_ReleaseGPUGraphicsPipeline(device_, p);
    SDL_ReleaseGPUGraphicsPipeline(device_, grids_), SDL_ReleaseGPUGraphicsPipeline(device_, wave_), SDL_ReleaseGPUGraphicsPipeline(device_, caustics_), SDL_ReleaseGPUGraphicsPipeline(device_, waves_), SDL_ReleaseGPUGraphicsPipeline(device_, ground_), SDL_ReleaseGPUGraphicsPipeline(device_, clouds_even_), SDL_ReleaseGPUGraphicsPipeline(device_, sky_), SDL_ReleaseGPUGraphicsPipeline(device_, globe_), SDL_ReleaseGPUGraphicsPipeline(device_, clouds_over_), SDL_ReleaseGPUGraphicsPipeline(device_, sea_), SDL_ReleaseGPUGraphicsPipeline(device_, sea_mark_), SDL_ReleaseGPUGraphicsPipeline(device_, globe_air_), SDL_ReleaseGPUGraphicsPipeline(device_, rings_), SDL_ReleaseGPUGraphicsPipeline(device_, ground_shadow_), SDL_ReleaseGPUGraphicsPipeline(device_, clouds_), SDL_ReleaseGPUGraphicsPipeline(device_, space_), SDL_ReleaseGPUGraphicsPipeline(device_, stars_), SDL_ReleaseGPUGraphicsPipeline(device_, particles_), SDL_ReleaseGPUGraphicsPipeline(device_, added_), SDL_ReleaseGPUGraphicsPipeline(device_, lines_), SDL_ReleaseGPUGraphicsPipeline(device_, around_);
    if (around_fence_) SDL_ReleaseGPUFence(device_, around_fence_);
    if (heights_fence_) SDL_ReleaseGPUFence(device_, heights_fence_);
    SDL_ReleaseGPUTransferBuffer(device_, heights_back_), SDL_ReleaseGPUTexture(device_, heights_map_), SDL_ReleaseGPUGraphicsPipeline(device_, weigh_), SDL_ReleaseGPUShader(device_, heights_frag_);
    SDL_ReleaseGPUTransferBuffer(device_, around_back_);
    SDL_ReleaseGPUGraphicsPipeline(device_, bake_), SDL_ReleaseGPUGraphicsPipeline(device_, hide_), SDL_ReleaseGPUShader(device_, bake_frag_), SDL_ReleaseGPUShader(device_, mesh_whole_frag_);
    for (SDL_GPUShader* const s : {many_lit_vert_, meadow_frags_[0], meadow_frags_[1]}) SDL_ReleaseGPUShader(device_, s);
    for (const auto& of : {dry_.mesh, dry_.whole, dry_.meadow, dry_.ground}) for (SDL_GPUShader* const s : of) SDL_ReleaseGPUShader(device_, s);
    for (SDL_GPUGraphicsPipeline* const p : ground_dry_) SDL_ReleaseGPUGraphicsPipeline(device_, p);
    SDL_ReleaseGPUGraphicsPipeline(device_, ground_dark_), SDL_ReleaseGPUGraphicsPipeline(device_, rocks_), SDL_ReleaseGPUGraphicsPipeline(device_, cards_);
    for (SDL_GPUShader* const s : {mesh_dark_frag_, mesh_whole_dark_frag_, ground_dark_frag_, cover_frag_, ghost_frag_}) SDL_ReleaseGPUShader(device_, s);
    SDL_ReleaseGPUGraphicsPipeline(device_, decals_);
    SDL_ReleaseGPUGraphicsPipeline(device_, half_), SDL_ReleaseGPUGraphicsPipeline(device_, smoke_), SDL_ReleaseGPUTexture(device_, half_picture_);
    for (SDL_GPUShader* s : {grid_vert_, grid_frag_, wave_frag_, caustics_frag_, waves_frag_, many_cast_vert_, particles_half_frag_, smoke_frag_, clouds_over_frag_, decal_vert_, decal_frag_, sea_vert_, sea_frag_, sea_mark_frag_, globe_vert_, globe_frag_, globe_air_frag_, ring_vert_, ring_frag_, card_vert_, card_frag_, rock_vert_, rock_frag_, mesh_vert_, cast_vert_, many_vert_, skinned_vert_, skinned_cast_vert_, mesh_frag_, mover_vert_, mover_skinned_vert_, mover_many_vert_, mover_frag_, ground_vert_, ground_cast_vert_, ground_frag_, sky_vert_, sky_frag_, stars_vert_, stars_frag_, particles_vert_, particles_frag_, line_vert_, line_frag_, shadow_frag_, shadow_solid_frag_, clouds_vert_, clouds_frag_, clouds_even_frag_, space_frag_, around_vert_, around_frag_}) SDL_ReleaseGPUShader(device_, s);
    for (SDL_GPUTexture* t : samples_) if (t) SDL_ReleaseGPUTexture(device_, t);
    if (unsampled_) SDL_ReleaseGPUGraphicsPipeline(device_, unsampled_), SDL_ReleaseGPUShader(device_, unsampled_frag_);
    for (SDL_GPUTexture* t : {caustics_map_, waves_map_, cloud_maps_[0], cloud_maps_[1], cloud_shown_[0], cloud_shown_[1], nebula_map_, shadows_, depth_, surface_, none_, sky_map_, mirrored_, no_table_, film_, even_noise_, around_map_, around_depth_, baked_}) SDL_ReleaseGPUTexture(device_, t);
    SDL_ReleaseGPUTransferBuffer(device_, sky_up_), SDL_ReleaseGPUSampler(device_, clamped_), SDL_ReleaseGPUSampler(device_, compared_), SDL_ReleaseGPUSampler(device_, nearest_), SDL_ReleaseGPUSampler(device_, wrapped_);
    if (sampler_) SDL_ReleaseGPUSampler(device_, sampler_);
    SDL_ReleaseGPUComputePipeline(device_, air_), SDL_ReleaseGPUTexture(device_, air_map_);
    SDL_ReleaseGPUComputePipeline(device_, lister_), SDL_ReleaseGPUBuffer(device_, lists_);
    for (const Fresh& f : {rows_there_, commands_there_, plants_there_}) if (f.buffer) SDL_ReleaseGPUBuffer(device_, f.buffer), SDL_ReleaseGPUTransferBuffer(device_, f.up);
    if (particle_buffer_) SDL_ReleaseGPUBuffer(device_, particle_buffer_), SDL_ReleaseGPUTransferBuffer(device_, particles_up_);
}

SDL_GPUGraphicsPipeline* SceneRenderer::make(SDL_GPUShader* vertex, SDL_GPUShader* fragment, const SDL_GPUVertexInputState& input, SDL_GPUTextureFormat to, SDL_GPUTextureFormat depth, bool shadow, Item::Way way, bool depthless, bool once, Depth when) {
    SDL_GPUColorTargetDescription color[3]{};
    color[0].format = to == SDL_GPU_TEXTUREFORMAT_INVALID ? format_ : to, color[1].format = Glow::kFormat, color[2].format = gt3r::render::Occlusion::kSurface;
    if (way != Item::Solid) for (auto& c : color) {
        c.blend_state = {SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_GPU_BLENDOP_ADD, SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDOP_ADD, 0, true, false, 0, 0}; // (alpha: the depth of what is solid stays)
    }
    if (way == Item::Through && depthless && to != SDL_GPU_TEXTUREFORMAT_INVALID) color[0].blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE, color[0].blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA; // (half_picture_: how much covers what is behind)
    if (way == Item::Ghost) color[0].blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_CONSTANT_COLOR, color[0].blend_state.alpha_blend_op = SDL_GPU_BLENDOP_SUBTRACT; // (the depth behind it below 0, and a little less: laid over it, as light.glsl's laid_depth has it. It is drawn once a pixel.)
    if (way == Item::Added && depthless) { // (its alpha: light.glsl, laid_depth)
        color[0].blend_state = {SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDOP_ADD, SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDOP_MIN, 0, true, false, 0, 0};
        color[1].blend_state = {SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDOP_ADD, SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDOP_ADD, 0, true, false, 0, 0};
    }
    if (way != Item::Solid) color[2].blend_state = {}, color[2].blend_state.enable_color_write_mask = true; // (nothing: what is solid stays)
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex, info.fragment_shader = fragment;
    info.vertex_input_state = input;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL, info.rasterizer_state.cull_mode = shadow && vertex == ground_cast_vert_ ? SDL_GPU_CULLMODE_FRONT : SDL_GPU_CULLMODE_NONE; // (ground casts from one side: the rims between its pieces, which hang down to hide gaps, would throw stripes on what is beside them)
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.rasterizer_state.enable_depth_clip = true;
    info.depth_stencil_state.compare_op = shadow ? SDL_GPU_COMPAREOP_LESS_OR_EQUAL : SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
    info.depth_stencil_state.enable_depth_test = !depthless, info.depth_stencil_state.enable_depth_write = way == Item::Solid || way == Item::Ghost;
    info.target_info.color_target_descriptions = color, info.target_info.num_color_targets = shadow ? 0 : to != SDL_GPU_TEXTUREFORMAT_INVALID ? 1 : depthless || cuts_.lean ? 2 : 3; // (without a depth picture: the particles' pass)
    if (when == Depth::First) for (auto& c : color) c.blend_state = {}, c.blend_state.enable_color_write_mask = true;
    if (when == Depth::Mark) for (auto& c : color) c.blend_state = {}, c.blend_state.enable_color_write_mask = true, c.blend_state.color_write_mask = &c == color ? SDL_GPU_COLORCOMPONENT_A : 0;
    if (when == Depth::After) info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_EQUAL, info.depth_stencil_state.enable_depth_write = false;
    info.target_info.depth_stencil_format = depth == SDL_GPU_TEXTUREFORMAT_INVALID ? kDepth : depth, info.target_info.has_depth_stencil_target = !depthless;
    if (cuts_.msaa > 1 && to == SDL_GPU_TEXTUREFORMAT_INVALID && !shadow && !depthless) info.multisample_state.sample_count = cuts_.msaa > 2 ? SDL_GPU_SAMPLECOUNT_4 : SDL_GPU_SAMPLECOUNT_2; // (the scene's own pass)
    if (eyes_ > 1 && !shadow && !once)
        info.props = SDL_CreateProperties(), SDL_SetNumberProperty(info.props, SDL_PROP_GPU_GRAPHICSPIPELINE_CREATE_VIEW_COUNT_NUMBER, eyes_);
    if (info.props && density_ && !depthless && to == SDL_GPU_TEXTUREFORMAT_INVALID) SDL_SetBooleanProperty(info.props, SDL_PROP_GPU_GRAPHICSPIPELINE_CREATE_FRAGMENT_DENSITY_MAP_BOOLEAN, true); // (the scene's own pass)
    SDL_GPUGraphicsPipeline* const p = SDL_CreateGPUGraphicsPipeline(device_, &info);
    if (info.props) SDL_DestroyProperties(info.props);
    if (!p) throw std::runtime_error(std::string("pipeline: ") + SDL_GetError());
    return p;
}

SDL_GPUGraphicsPipeline* SceneRenderer::mesh_pipeline(const Mesh& mesh, Kind kind, int shadow, Item::Way way, Depth when, bool dark, bool meadow, bool dry) {
    dark = dark && mesh_dark_frag_ && !shadow, dry = dry && dry_.mesh[0] && !shadow && way != Item::Ghost;
    const bool cast = shadow && kind != Kind::Skinned; // (of its buffers only that of the places counts)
    SDL_GPUGraphicsPipeline*& p = meshes_[{cast ? 0 : mesh.stride, cast ? 0 : mesh.frame_at, cast ? 0 : mesh.color_at, kind == Kind::Skinned ? mesh.joints_at << 8 | mesh.weights_at : 0, std::uint32_t(kind) + 4u * std::uint32_t(shadow) + (way == Item::Solid ? 0u : 16u) + (way == Item::Ghost ? 512u : 0u) + 32u * std::uint32_t(when) + 256u * dark + 1024u * meadow + 2048u * dry}];
    if (p) return p;
    const std::uint64_t since = SDL_GetTicksNS();
    const std::uint32_t how = std::uint32_t(kind) | std::uint32_t(shadow) << 4 | std::uint32_t(way) << 8 | std::uint32_t(when) << 12 | std::uint32_t(dark) << 16 | std::uint32_t(meadow) << 17 | std::uint32_t(dry) << 18;
    // Buffers: its places, the rest of each corner (not to cast), and where the copies are (plants have that from elsewhere).
    const Uint32 last = cast ? 1 : 2;
    const SDL_GPUVertexBufferDescription rest{1, mesh.stride, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0}, copies{last, 64, SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0};
    std::vector<SDL_GPUVertexBufferDescription> buffers{{0, 16, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0}};
    std::vector<SDL_GPUVertexAttribute> a{{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 0}, {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 8}};
    if (!cast) {
        buffers.push_back(rest);
        a.push_back({2, 1, SDL_GPU_VERTEXELEMENTFORMAT_UINT, mesh.frame_at}), a.push_back({3, 1, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, mesh.color_at == ~0u ? 0 : mesh.color_at}); // (none: not looked at)
    }
    if (kind == Kind::Skinned) a.push_back({4, 1, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4, mesh.joints_at}), a.push_back({5, 1, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, mesh.weights_at});
    if (kind != Kind::Many) {
        buffers.push_back(copies), a.push_back({6, last, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0});
        for (Uint32 k = 1; k < 4; k++) a.push_back({6 + k, last, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 16 * k});
    }
    p = make(kind == Kind::Many ? cast ? many_cast_vert_ : meadow ? many_lit_vert_ : many_vert_ : kind == Kind::Skinned ? shadow ? skinned_cast_vert_ : skinned_vert_ : cast ? cast_vert_ : mesh_vert_, shadow == 1 ? (cover_frag_ && when == Depth::First ? cover_frag_ : shadow_frag_) : shadow ? shadow_solid_frag_ : way == Item::Ghost ? ghost_frag_ : dry ? (meadow ? dry_.meadow : when == Depth::After || when == Depth::Once ? dry_.whole : dry_.mesh)[dark] : meadow ? meadow_frags_[dark] : when == Depth::After || when == Depth::Once ? (dark ? mesh_whole_dark_frag_ : mesh_whole_frag_) : dark ? mesh_dark_frag_ : mesh_frag_, {buffers.data(), Uint32(buffers.size()), a.data(), Uint32(a.size())}, SDL_GPU_TEXTUREFORMAT_INVALID, kDepth, shadow && when == Depth::Both, way, false, false, when);
    needed(mesh, how, since);
    return p;
}

namespace {
std::string needed_file() { const char* const home = std::getenv("NMS_HOME"); return home ? std::string(home) + "/drawn.txt" : std::string(); }
}

std::uint32_t SceneRenderer::how_cut() const { return (std::uint32_t(eyes_ > 1) | std::uint32_t(cuts_.lean) << 1 | std::uint32_t(cuts_.depth_first) << 2 | std::uint32_t(cuts_.msaa > 1) << 3 | std::uint32_t(cuts_.dark) << 4) << 20; }

void SceneRenderer::needed(const Mesh& m, std::uint32_t how, std::uint64_t since) {
    if (ahead_) return;
    std::fprintf(stderr, "render: a pipeline made late, in %.0f ms: %u %u %u %u %u %x\n", double(SDL_GetTicksNS() - since) / 1e6, m.stride, m.frame_at, m.color_at, m.joints_at, m.weights_at, how | how_cut());
    const std::string file = needed_file();
    if (std::FILE* const f = file.empty() ? nullptr : std::fopen(file.c_str(), "a")) std::fprintf(f, "%u %u %u %u %u %x\n", m.stride, m.frame_at, m.color_at, m.joints_at, m.weights_at, how | how_cut()), std::fclose(f);
}

void SceneRenderer::make_needed() {
    std::vector<Needed> all;
    Needed n;
    const std::string file = needed_file();
    if (std::FILE* const f = file.empty() ? nullptr : std::fopen(file.c_str(), "r")) {
        while (all.size() < 1000 && std::fscanf(f, "%u %u %u %u %u %x", &n.stride, &n.frame_at, &n.color_at, &n.joints_at, &n.weights_at, &n.how) == 6) all.push_back(n);
        std::fclose(f);
    }
    // For a start without that file, with the headset's cuts: the layouts the game's meshes have, each with what was seen to be asked of its like.
    if (how_cut() == 0x1700000) {
        constexpr std::uint32_t no = ~0u, plain[][5] = {{4, 0, no, no, no}, {8, 4, 0, no, no}, {20, 16, 0, 4, 8}}, skinned[][5] = {{20, 16, 0, 4, 8}, {16, 12, no, 0, 4}};
        constexpr std::uint32_t asked[] = {0x10, 0x11, 0x20, 0x21, 0x100, 0x300, 0x10300, 0x1010, 0x1011, 0x1020, 0x1021, 0x2000, 0x2001, 0x3000, 0x10100, 0x12000, 0x12001, 0x13000, 0x80000000, 0x80000002};
        constexpr std::uint32_t asked_skinned[] = {0x12, 0x22, 0x302, 0x10302, 0x80000000, 0x1012, 0x1022, 0x1422, 0x2000, 0x2002, 0x2402, 0x3002, 0x12002, 0x13002, 0x80000001};
        for (const auto& l : plain) for (const std::uint32_t how : asked) all.push_back({l[0], l[1], l[2], l[3], l[4], how | how_cut()});
        for (const auto& l : skinned) for (const std::uint32_t how : asked_skinned) all.push_back({l[0], l[1], l[2], l[3], l[4], how | how_cut()});
    }
    if (dry_.mesh[0]) for (std::size_t k = 0, n = all.size(); k < n; k++) if (Needed more = all[k]; !(more.how & 0x800400f0) && (more.how >> 8 & 15) != std::uint32_t(Item::Ghost)) more.how |= 1u << 18, all.push_back(more); // (each of what has a color also above the sea)
    const std::uint64_t since = SDL_GetTicksNS();
    ahead_ = true;
    for (const Needed& k : all) {
        Mesh m;
        m.stride = k.stride, m.frame_at = k.frame_at, m.color_at = k.color_at, m.joints_at = k.joints_at, m.weights_at = k.weights_at;
        const std::uint32_t kind = k.how & 15, shadow = k.how >> 4 & 15, way = k.how >> 8 & 15, when = k.how >> 12 & 15;
        if ((k.how & 0x1f00000) != how_cut() || m.stride > 256 || kind > 2 || shadow > 2 || way > std::uint32_t(Item::Ghost) || when > std::uint32_t(Depth::Mark)) continue; // (for other cuts, or not ours)
        if (k.how >> 31) mover_pipeline(m, k.how & 1, k.how & 2);
        else mesh_pipeline(m, Kind(kind), int(shadow), Item::Way(way), Depth(when), k.how >> 16 & 1, k.how >> 17 & 1, k.how >> 18 & 1);
    }
    ahead_ = false;
    std::fprintf(stderr, "render: %zu pipelines made ahead, in %.0f ms\n", meshes_.size() + movers_.size(), double(SDL_GetTicksNS() - since) / 1e6);
}

EyeViews SceneRenderer::views(const Scene& scene) {
    EyeViews v;
    v.count = scene.eyes;
    for (int k = 0; k < 2; k++) {
        const View& of = scene.eye(k < scene.eyes ? k : 0);
        const Mat4 view = Mat4::from(of.view);
        v.view_proj[k] = Mat4::from(of.projection) * view;
        const Vec3 t{view.at(0, 3), view.at(1, 3), view.at(2, 3)};
        const auto back = [&](int c) { return -(view.at(0, c) * t.x + view.at(1, c) * t.y + view.at(2, c) * t.z); };
        v.eye[k] = {back(0), back(1), back(2)};
    }
    return v;
}

SDL_GPURenderPass* SceneRenderer::begin(SDL_GPUCommandBuffer* cmd, const SDL_GPUColorTargetInfo* colors, Uint32 count, const SDL_GPUDepthStencilTargetInfo* depth, const SDL_Rect& part) const {
#ifdef SDL_GPU_RENDER_PASS_AREA
    if (!part.x && !part.y && (part.w < width_ || part.h < height_)) SDL_UseGPURenderPassArea(cmd, Uint32(part.w), Uint32(part.h));
#endif
    return SDL_BeginGPURenderPassWithViews(cmd, colors, count, depth, Uint32(eyes_));
}

void SceneRenderer::upload(SDL_GPUCommandBuffer* cmd, Fresh& to, std::span<const std::byte> bytes, SDL_GPUBufferUsageFlags usage) {
    const auto size = std::uint32_t(bytes.size());
    if (!size) return;
    if (size > to.room) {
        if (to.buffer) SDL_ReleaseGPUBuffer(device_, to.buffer), SDL_ReleaseGPUTransferBuffer(device_, to.up);
        to.room = std::max(size + size / 2, 1u << 16);
        const SDL_GPUBufferCreateInfo b{usage, to.room, 0};
        const SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, to.room, 0};
        to.buffer = SDL_CreateGPUBuffer(device_, &b), to.up = SDL_CreateGPUTransferBuffer(device_, &t);
        if (!to.buffer || !to.up) throw std::runtime_error(std::string("a frame's buffer: ") + SDL_GetError());
    }
    void* const at = SDL_MapGPUTransferBuffer(device_, to.up, true);
    if (!at) throw std::runtime_error(std::string("a frame's buffer: ") + SDL_GetError());
    std::memcpy(at, bytes.data(), size);
    SDL_UnmapGPUTransferBuffer(device_, to.up);
    SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUTransferBufferLocation from{to.up, 0};
    const SDL_GPUBufferRegion in{to.buffer, 0, size};
    SDL_UploadToGPUBuffer(copy, &from, &in, true);
    SDL_EndGPUCopyPass(copy);
}

void SceneRenderer::list_plants(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, float pixels) {
    listed_.clear();
    if (!lister_ || cuts_.lists <= 0 || without & Plants) return;
    std::vector<const Many*> all;
    std::vector<std::array<std::uint32_t, 5>> draws;
    for (const Many& m : scene.many) {
        if (!m.item.count || !resources.buffer(m.which) || !resources.buffer(m.numbers) || !resources.buffer(m.arguments)) continue;
        Listed& l = listed_[&m.item];
        l.at = std::uint32_t(draws.size());
        for (std::uint32_t k = 1; k < kSizes; k++) if (const auto s = resources.simpler(m.item, 256 >> k); s.known) l.sizes[k] = s;
        for (std::uint32_t k = 0; k < 2 * kSizes; k++) { const auto& s = l.sizes[k % kSizes]; draws.push_back({s.known ? s.count : m.item.count, 0, s.first, 0, 0}); }
        all.push_back(&m);
    }
    if (all.empty()) return;
    upload(cmd, plants_there_, std::as_bytes(std::span(draws)), SDL_GPU_BUFFERUSAGE_INDIRECT | SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ | SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE);
    if (const auto size = std::uint32_t(draws.size()) * kListed * 4; size > lists_room_) {
        SDL_ReleaseGPUBuffer(device_, lists_);
        const SDL_GPUBufferCreateInfo b{SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ | SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE, lists_room_ = size + size / 4, 0};
        if (!(lists_ = SDL_CreateGPUBuffer(device_, &b))) throw std::runtime_error(std::string("the plants' lists: ") + SDL_GetError());
    }
    const SDL_GPUStorageBufferReadWriteBinding to[] = {{lists_, false}, {plants_there_.buffer, false}};
    SDL_GPUComputePass* const pass = SDL_BeginGPUComputePass(cmd, nullptr, 0, to, 2);
    if (!pass) throw std::runtime_error(std::string("the plants' lists: ") + SDL_GetError());
    SDL_BindGPUComputePipeline(pass, lister_);
    const EyeViews now = views(scene);
    const Vec3 eye = now.eye[0];
    const Behind::Block then = hides() ? behind_->block(now.eye) : Behind::Block{};
    SDL_PushGPUComputeUniformData(cmd, 1, &then, sizeof then);
    for (const Many* const m : all) {
        SDL_GPUBuffer* const from[] = {resources.buffer(m->which), resources.buffer(m->numbers), resources.buffer(m->arguments), behind_->cells()};
        SDL_BindGPUComputeStorageBuffers(pass, 0, from, 4);
        const std::uint32_t first = listed_.at(&m->item).at;
        const bool grass = scene.materials.at(m->item.material).ground_tinted() && sky_is_.ground.known;
        const struct { float eye[4], moved[4]; std::uint32_t at[4]; float how[4]; std::uint32_t room[4]; } block{{eye.x, eye.y, eye.z, pixels}, {m->moved[0], m->moved[1], m->moved[2], grass ? cuts_.grass : 0},
            {m->numbers_at / 4, m->arguments_at / 4, first * kListed, first * 5}, {(cuts_.grass_from > 0 ? cuts_.grass_from : std::max(cuts_.sway, 7.5f)), m->item.radius, cuts_.sway, cuts_.detail}, {kListed, 0, 0, 0}};
        SDL_PushGPUComputeUniformData(cmd, 0, &block, sizeof block);
        SDL_DispatchGPUCompute(pass, ((m->seen ? m->seen : kListed) + 63) / 64, 1, 1);
    }
    SDL_EndGPUComputePass(pass);
    work.passes++;
}

// What is between each eye and what it sees (shaders/air.comp), for all that is drawn by the lean shaders.
void SceneRenderer::make_air(SDL_GPUCommandBuffer* cmd, const Scene& scene, const void* light, std::uint32_t light_size) {
    float rays[6][4]{};
    for (int k = 0; k < 2; k++) {
        const View& v = scene.eye(k);
        const auto &m = v.view, &p = v.projection;
        const auto way = [&](float x, float y) { // of a place in the picture, -1..1
            const float a = (x + p[8]) / p[0], b = (y + p[9]) / p[5];
            return Vec3{a * m[0] + b * m[1] - m[2], a * m[4] + b * m[5] - m[6], a * m[8] + b * m[9] - m[10]};
        };
        const Vec3 from = way(-1, 1);
        set(rays[3 * k], from, 0), set(rays[3 * k + 1], way(1, 1) - from, 0), set(rays[3 * k + 2], way(-1, -1) - from, 0);
    }
    const SDL_GPUStorageTextureReadWriteBinding to{air_map_, 0, 0, true};
    SDL_GPUComputePass* const pass = SDL_BeginGPUComputePass(cmd, &to, 1, nullptr, 0);
    if (!pass) throw std::runtime_error(std::string("the air: ") + SDL_GetError());
    const SDL_GPUTextureSamplerBinding maps[] = {{sky_map_, clamped_}, {mirrored_, clamped_}};
    SDL_BindGPUComputePipeline(pass, air_), SDL_BindGPUComputeSamplers(pass, 0, maps, 2);
    SDL_PushGPUComputeUniformData(cmd, 0, light, light_size), SDL_PushGPUComputeUniformData(cmd, 1, rays, sizeof rays);
    SDL_DispatchGPUCompute(pass, kAirWide * 2 / 8, kAirHigh / 8, kAirSlices);
    SDL_EndGPUComputePass(pass);
    work.passes++;
}

void SceneRenderer::upload_particles(SDL_GPUCommandBuffer* cmd, const Scene& scene, const std::vector<Lamp>& lamps) {
    runs_.clear(), half_box_ = {1, 1, -1, -1};
    struct One { float far; const Emitter* of; const Particle* it; bool half; float middle; };
    std::vector<One> all;
    const auto outside_of = [](const Particle& q, const View& of) {
        const auto &v = of.view, &p = of.projection;
        const float x = v[0] * q.at[0] + v[4] * q.at[1] + v[8] * q.at[2] + v[12], y = v[1] * q.at[0] + v[5] * q.at[1] + v[9] * q.at[2] + v[13], far = -(v[2] * q.at[0] + v[6] * q.at[1] + v[10] * q.at[2] + v[14]);
        const float r = 2 * (std::abs(q.size) + std::abs(q.tall)); // (its middle may be at its side)
        return far + r <= 0 || std::abs(p[0] * x - p[8] * far) > far + r * (1 + p[0]) || std::abs(p[5] * y - p[9] * far) > far + r * (1 + p[5]);
    };
    const auto outside = [&](const Particle& q) { return outside_of(q, scene.view) && (scene.eyes < 2 || outside_of(q, scene.right)); };
    const Vec3 eye = views(scene).eye[0];
    for (const Emitter& e : scene.emitters) for (const Particle& q : e.particles) if (q.color[3] >= 0.0026f && !outside(q)) { // (particles.frag leaves out what is fainter)
        const float far = gt3r::render::length(Vec3{q.at[0], q.at[1], q.at[2]} - eye);
        const bool half = half_ && cuts_.smoke > 0 && !e.added && !e.air && std::max(std::abs(q.size), std::abs(q.tall)) * scene.view.projection[5] > cuts_.smoke * far && !scene.materials.at(e.material).unlit();
        if (without & (half ? Smoke : Specks)) continue;
        all.push_back({far, &e, &q, half, 0});
        if (half) for (int k = 0; k < scene.eyes; k++) {
            const auto &v = scene.eye(k).view, &p = scene.eye(k).projection;
            const float x = v[0] * q.at[0] + v[4] * q.at[1] + v[8] * q.at[2] + v[12], y = v[1] * q.at[0] + v[5] * q.at[1] + v[9] * q.at[2] + v[13], z = -(v[2] * q.at[0] + v[6] * q.at[1] + v[10] * q.at[2] + v[14]);
            const float r = std::hypot(q.size, q.tall) + std::hypot(e.off[0] * q.size, e.off[1] * q.tall), near = z - r; // (as far as a corner goes)
            std::array<float, 4> b{-1, -1, 1, 1};
            if (near > 0.1f) for (const float d : {near, z + r}) for (int s = -1; s <= 1; s += 2) {
                const float at[2] = {p[0] * (x + float(s) * r) / d - p[8], p[5] * (y + float(s) * r) / d - p[9]};
                if (d == near && s < 0) b = {at[0], at[1], at[0], at[1]};
                for (std::size_t a = 0; a < 2; a++) b[a] = std::min(b[a], at[a]), b[a + 2] = std::max(b[a + 2], at[a]);
            }
            for (std::size_t a = 0; a < 2; a++) half_box_[a] = std::min(half_box_[a], b[a]), half_box_[a + 2] = std::max(half_box_[a + 2], b[a + 2]);
        }
    }
    work.particles = int(all.size());
    if (all.empty()) return;
    static const bool tell = std::getenv("NMS_SPECKS") != nullptr; // what there is, by how much of the left eye's picture it may cover
    static int told = 0;
    if (tell && told++ % 300 == 299) {
        for (const Cascade& c : scene.cascades) std::fprintf(stderr, "specks: a square of shadows, %.1f m to its side, %zu meshes, %zu of plants\n", 1 / std::abs(c.view.projection[0]), c.meshes.size(), c.many.size());
        struct Sum { int n = 0; float area = 0, least = 1e9f, most = 0, seen = 0; };
        std::map<std::tuple<std::uint64_t, bool, bool, bool, bool>, Sum> by;
        for (const One& o : all) {
            const float wide = std::abs(o.it->size) * scene.view.projection[0] / std::max(o.far, 0.1f), tall = std::abs(o.it->tall) * scene.view.projection[5] / std::max(o.far, 0.1f);
            Sum& to = by[{scene.materials.at(o.of->material).color, o.half, o.of->added, o.of->air, scene.materials.at(o.of->material).unlit()}];
            to.n++, to.area += std::min(wide * tall, 1.f), to.least = std::min(to.least, o.far), to.most = std::max(to.most, o.far), to.seen += o.it->color[3];
        }
        for (const auto& [k, v] : by) std::fprintf(stderr, "specks: %#llx%s%s%s%s: %d, %.3f of the picture, %.1f to %.1f m, alpha %.3f\n", (unsigned long long)std::get<0>(k), std::get<1>(k) ? ", half" : "", std::get<2>(k) ? ", added" : "", std::get<3>(k) ? ", air" : "", std::get<4>(k) ? ", unlit" : "", v.n, v.area, v.least, v.most, v.seen / float(v.n));
    }
    // An emitter's particles one after another, the farthest emitter first, by the middle of them: of two columns of smoke side by side each would else take turns with the other, a draw for each puff.
    if (cuts_.puffs) {
        for (std::size_t k = 0, from = 0; k < all.size(); k++) if (k + 1 == all.size() || all[k + 1].of != all[k].of) {
            float sum = 0;
            for (std::size_t j = from; j <= k; j++) sum += all[j].far;
            for (std::size_t j = from; j <= k; j++) all[j].middle = sum / float(k + 1 - from);
            from = k + 1;
        }
        std::sort(all.begin(), all.end(), [](const One& a, const One& b) { return a.half != b.half ? a.half : a.middle != b.middle ? a.middle > b.middle : a.of != b.of ? a.of < b.of : a.far > b.far; });
    } else std::sort(all.begin(), all.end(), [](const One& a, const One& b) { return a.half != b.half ? a.half : a.far > b.far; });
    const auto size = std::uint32_t(all.size() * sizeof(ParticleVertex));
    if (size > particles_room_) {
        if (particle_buffer_) SDL_ReleaseGPUBuffer(device_, particle_buffer_), SDL_ReleaseGPUTransferBuffer(device_, particles_up_);
        particles_room_ = std::max(size + size / 2, 1u << 16);
        const SDL_GPUBufferCreateInfo b{SDL_GPU_BUFFERUSAGE_VERTEX, particles_room_, 0};
        const SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, particles_room_, 0};
        particle_buffer_ = SDL_CreateGPUBuffer(device_, &b), particles_up_ = SDL_CreateGPUTransferBuffer(device_, &t);
        if (!particle_buffer_ || !particles_up_) throw std::runtime_error(std::string("particles: ") + SDL_GetError());
    }
    auto* to = static_cast<ParticleVertex*>(SDL_MapGPUTransferBuffer(device_, particles_up_, true));
    for (std::uint32_t i = 0; i < all.size(); i++) {
        const Emitter& e = *all[i].of;
        const Particle& q = *all[i].it;
        const Material& m = scene.materials.at(e.material);
        const bool many = m.scroll[0] > 0;
        // Which of its lamps it has, if any reaches it: each corner goes through all there are.
        const float corner = std::hypot(q.size, q.tall) + std::hypot(e.off[0] * q.size, e.off[1] * q.tall);
        const bool lit = !m.unlit() && std::ranges::any_of(lamps, [&](const Lamp& l) { return l.layers & m.layers && gt3r::render::length(Vec3{l.at[0], l.at[1], l.at[2]} - Vec3{q.at[0], q.at[1], q.at[2]}) < l.reach + corner; });
        ParticleVertex o{q.at, q.size, q.color, {q.turned, q.picture, (e.soft > 0 ? e.soft : 1) * (e.air ? -1.f : 1.f), m.unlit() ? -1.f : float((lit ? m.layers : 0) + 16 * unsigned(std::clamp(m.around(), 0.f, 8.f) * 32 + 0.5f))}, {many ? m.scroll[0] : 1, many ? m.scroll[1] : 1, e.off[0] * std::abs(q.size), e.off[1] * std::abs(q.tall)}, e.across, q.tall, e.up, 0};
        if (e.stands != Emitter::Facing) {
            const Vec3 to = gt3r::render::normalize(eye - Vec3{q.at[0], q.at[1], q.at[2]}), up{e.up[0], e.up[1], e.up[2]};
            Vec3 across{e.across[0], e.across[1], e.across[2]};
            if (e.stands == Emitter::Turning) across = gt3r::render::normalize(gt3r::render::cross(up, to));
            float side = gt3r::render::length(gt3r::render::cross(to, up));
            if (e.stands == Emitter::Fixed) side = std::min(side, gt3r::render::length(gt3r::render::cross(to, across)));
            o.fixed = 1, o.across = {across.x, across.y, across.z};
            if (side < 1) o.color[3] *= std::max(0.f, (side - e.edge) / (1 - e.edge));
        }
        *to++ = o;
        if (runs_.empty() || runs_.back().picture != m.color || runs_.back().added != e.added || runs_.back().half != all[i].half) runs_.push_back({m.color, e.added, all[i].half, i, 0});
        runs_.back().count++;
    }
    SDL_UnmapGPUTransferBuffer(device_, particles_up_);
    if (tell && told % 300 == 0) std::fprintf(stderr, "specks: %zu in %zu draws\n", all.size(), runs_.size());
    SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUTransferBufferLocation from{particles_up_, 0};
    const SDL_GPUBufferRegion region{particle_buffer_, 0, size};
    SDL_UploadToGPUBuffer(copy, &from, &region, true);
    SDL_EndGPUCopyPass(copy);
}

void SceneRenderer::draw_particles(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, SDL_GPUTexture* color, const SDL_Rect& part, const Plan& over, const std::function<void(SDL_GPURenderPass*, const Resources::Texture&)>& bind) {
    const bool thrown = std::ranges::any_of(over, [](const Copies& c) { return c.item->way == Item::Decal; });
    if (runs_.empty() && scene.lines.empty() && scene.grids.empty() && scene.scan.front[3] <= 0 && !thrown) return;
    const auto &v = scene.view.view, &p = scene.view.projection;
    FacingBlock f{};
    set(f.right, {v[0], v[4], v[8]}, 0), set(f.top, {v[1], v[5], v[9]}, 0), set(f.back, {v[2], v[6], v[10]}, 0);
    set(f.to_sun, {sun_is_.towards[0], sun_is_.towards[1], sun_is_.towards[2]}, 0), set(f.sun_color, {sun_is_.color[0], sun_is_.color[1], sun_is_.color[2]}, 0);
    f.ambient = picture_.ambient;
    for (auto& c : f.ambient) for (int a = 0; a < 3; a++) c[std::size_t(a)] *= 0.8f; // (as light.glsl's all_round())
    f.depth[0] = p[10], f.depth[1] = p[14]; // (the picture's depth is p14 / distance - p10)
    const SDL_GPUBufferBinding of_particles{particle_buffer_, 0};
    const auto run = [&](SDL_GPURenderPass* pass, const Run& r, SDL_GPUGraphicsPipeline* with) {
        const auto picture = resources.texture(r.picture);
        if (!picture.texture) { left_out++; return; }
        SDL_BindGPUGraphicsPipeline(pass, with);
        bind(pass, picture);
        const float how[4] = {r.added ? 1.f : 0.f};
        SDL_PushGPUFragmentUniformData(cmd, 1, how, sizeof how);
        SDL_DrawGPUPrimitives(pass, 6, r.count, 0, r.first), work.draws++, work.triangles += 2 * r.count;
    };
    SDL_Rect smoke{}; // where there is any, in the scene's pixels
    if (!runs_.empty() && runs_.front().half) {
        const auto pixel = [](float at, int from, int size) { return from + int(std::clamp((at + 1) / 2, 0.f, 1.f) * float(size)); };
        const int l = pixel(half_box_[0], part.x, part.w), r = pixel(half_box_[2], part.x, part.w) + 1, t = pixel(-half_box_[3], part.y, part.h), b = pixel(-half_box_[1], part.y, part.h) + 1;
        smoke = {l, t, std::min(r, part.x + part.w) - l, std::min(b, part.y + part.h) - t};
    }
    if (smoke.w > 0 && smoke.h > 0) {
        const SDL_Rect all{part.x / 2, part.y / 2, (part.x + part.w + 1) / 2 - part.x / 2, (part.y + part.h + 1) / 2 - part.y / 2};
        SDL_GPUColorTargetInfo to{};
        to.texture = half_picture_, to.load_op = SDL_GPU_LOADOP_CLEAR, to.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* const pass = begin(cmd, &to, 1, nullptr, all);
        if (!pass) throw std::runtime_error(std::string("smoke: ") + SDL_GetError());
        work.passes++;
        const SDL_GPUViewport viewport{float(part.x) / 2, float(part.y) / 2, float(part.w) / 2, float(part.h) / 2, 0, 1};
        SDL_SetGPUViewport(pass, &viewport), SDL_SetGPUScissor(pass, &all);
        SDL_PushGPUVertexUniformData(cmd, 1, &f, sizeof f);
        SDL_BindGPUVertexBuffers(pass, 0, &of_particles, 1);
        for (const Run& r : runs_) if (r.half) run(pass, r, half_);
        if (cuts_.empty_over > 0) SDL_DrawGPUPrimitivesIndirect(pass, commands_there_.buffer, 0, std::uint32_t(cuts_.empty_over));
        SDL_EndGPURenderPass(pass);
    }
    SDL_GPUColorTargetInfo ct[2]{};
    ct[0].texture = color, ct[1].texture = glow_->bright();
    for (auto& t : ct) t.load_op = SDL_GPU_LOADOP_LOAD, t.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* const pass = begin(cmd, ct, 2, nullptr, part);
    if (!pass) throw std::runtime_error(std::string("particles: ") + SDL_GetError());
    work.passes++;
    const SDL_GPUViewport viewport{float(part.x), float(part.y), float(part.w), float(part.h), 0, 1};
    SDL_SetGPUViewport(pass, &viewport), SDL_SetGPUScissor(pass, &part);
    const auto ways = [&](auto& b) { // from the eyes to what the picture shows
        for (int k = 0; k < eyes_; k++) {
            const View& e = scene.eye(k);
            const auto row = [&](std::size_t r) { return Vec3{e.view[r], e.view[4 + r], e.view[8 + r]}; };
            set(b.middle[k], row(0) * (e.projection[8] / e.projection[0]) + row(1) * (e.projection[9] / e.projection[5]) - row(2), k ? float(part.y) : float(part.x));
            set(b.right[k], row(0) * (1 / e.projection[0]), 0), set(b.top[k], row(1) * (1 / e.projection[5]), 0);
        }
        b.middle[1][3] = float(part.y), b.right[0][3] = 2 / float(part.w), b.right[1][3] = 2 / float(part.h), b.depth[0] = p[14], b.depth[1] = p[10];
    };
    if (thrown) {
        DecalBlock b{};
        ways(b);
        SDL_BindGPUGraphicsPipeline(pass, decals_);
        for (const Copies& c : over) if (c.item->way == Item::Decal) {
            const Item& first = *c.item;
            const Material& m = scene.materials.at(first.material);
            const auto picture = resources.texture(m.color), masks = resources.texture(m.masks);
            SDL_GPUBuffer *const places = resources.buffer(first.mesh.places), *const indices = resources.buffer(first.mesh.indices);
            if (!picture.texture || !places || !indices) { left_out++; continue; }
            bind(pass, picture);
            const bool shines = m.flags & Material::kOwnSurface && masks.texture;
            const SDL_GPUTextureSamplerBinding more{shines ? masks.texture : none_, sampler_};
            SDL_BindGPUFragmentSamplers(pass, 11, &more, 1);
            const SDL_GPUBufferBinding v0{places, 0}, x{indices, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &v0, 1);
            SDL_BindGPUIndexBuffer(pass, &x, first.wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT);
            for (const Item* const i : c.all.empty() ? std::vector<const Item*>{c.item} : c.all) {
                const Vec3 a{i->world[0], i->world[1], i->world[2]}, t{i->world[4], i->world[5], i->world[6]}, z{i->world[8], i->world[9], i->world[10]};
                b.to_box = gt3r::render::inverse(Mat4::from(i->world));
                set(b.facing, gt3r::render::normalize(z), gt3r::render::dot(gt3r::render::cross(a, t), z) < 0 ? 1.f : 0.f);
                const float there = float(i->fade) * 3 / 255 - 2;
                b.how[0] = m.flags & Material::kOwnSurface ? m.how[0] : 1.f, b.how[1] = m.flags & Material::kOwnSurface ? m.how[2] : 0, b.how[3] = shines ? 1.f : 0.f;
                b.how[2] = std::clamp(there < 0 ? there + 2 : there, 0.f, 1.f) * (m.panel & Material::kSeen && m.panel & Material::kFades ? m.tint[3] : 1.f);
                b.kinds[0] = m.layers, b.kinds[1] = c.lit_by;
                b.kinds[2] = !(m.panel & Material::kSeen) ? 0 : (m.panel & Material::kSeenByPicture ? 1u : 0u) | (m.panel & Material::kInverse ? 2u : 0u) | (m.panel & Material::kClear ? 4u : 0u);
                SDL_PushGPUVertexUniformData(cmd, 1, &i->world, sizeof i->world), SDL_PushGPUFragmentUniformData(cmd, 1, &b, sizeof b);
                SDL_DrawGPUIndexedPrimitives(pass, first.count, 1, 0, 0, 0), work.draws++, work.triangles += first.count / 3, drawn++;
            }
        }
    }
    if (scene.scan.front[3] > 0) {
        WaveBlock b{};
        ways(b), b.from = scene.scan.from, b.front = scene.scan.front, b.inside = scene.scan.inside;
        SDL_BindGPUGraphicsPipeline(pass, wave_), bind(pass, {none_});
        SDL_PushGPUFragmentUniformData(cmd, 1, &b, sizeof b);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0), work.draws++;
    }
    if (smoke.w > 0 && smoke.h > 0) {
        const struct { float depth[4]; int last[4]; } how{{p[10]}, {(part.x + part.w - 1) / 2, (part.y + part.h - 1) / 2, 0, 0}};
        const SDL_GPUTextureSamplerBinding t[] = {{half_picture_, clamped_}, {depth_, clamped_}};
        SDL_BindGPUGraphicsPipeline(pass, smoke_), SDL_BindGPUFragmentSamplers(pass, 0, t, 2);
        SDL_PushGPUFragmentUniformData(cmd, 1, &how, sizeof how);
        SDL_SetGPUScissor(pass, &smoke);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0), work.draws++;
        SDL_SetGPUScissor(pass, &part);
    }
    SDL_PushGPUVertexUniformData(cmd, 1, &f, sizeof f);
    if (!runs_.empty()) SDL_BindGPUVertexBuffers(pass, 0, &of_particles, 1);
    for (const Run& r : runs_) if (!r.half) run(pass, r, r.added ? added_ : particles_);
    if (!scene.lines.empty()) SDL_BindGPUGraphicsPipeline(pass, lines_);
    for (const Line& l : scene.lines) {
        const auto picture = resources.texture(l.picture), lightning = resources.texture(l.lightning), noise = resources.texture(l.noise);
        if (!picture.texture) { left_out++; continue; }
        bind(pass, picture);
        const SDL_GPUTextureSamplerBinding more[] = {{lightning.texture ? lightning.texture : none_, wrapped_}, {noise.texture ? noise.texture : none_, wrapped_}};
        SDL_BindGPUFragmentSamplers(pass, 11, more, 2);
        const LineBlock ends{{l.from[0], l.from[1], l.from[2], 0.27f * l.width}, {l.to[0], l.to[1], l.to[2], l.length}}; // (the game makes it as wide on the picture as this is at its usual field of view)
        const float shakes = std::min(l.bolt[3], l.shakes - 18), thin = 1100 / (shakes * shakes + 1);
        const BeamBlock b{l.color, {lightning.texture && noise.texture && l.bolt[0] > 0 ? l.how[2] : 0, l.bolt[0], l.bolt[1], 0.5f}, {l.how[3] * shakes, l.bolt[2], thin, l.more[0]}, {p[14], p[10]}};
        SDL_PushGPUVertexUniformData(cmd, 1, &ends, sizeof ends), SDL_PushGPUFragmentUniformData(cmd, 1, &b, sizeof b);
        SDL_DrawGPUPrimitives(pass, 18, 1, 0, 0), work.draws++, work.triangles += 6;
    }
    bool on = false;
    for (const Grid& g : scene.grids) {
        const auto picture = resources.texture(g.picture);
        SDL_GPUBuffer *const corners = resources.buffer(g.corners), *const indices = resources.buffer(g.indices);
        if (!picture.texture || !corners || !indices) { left_out++; continue; }
        if (!on) SDL_BindGPUGraphicsPipeline(pass, grids_), on = true;
        bind(pass, picture);
        const SDL_GPUBufferBinding v{corners, 0}, x{indices, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &v, 1), SDL_BindGPUIndexBuffer(pass, &x, SDL_GPU_INDEXELEMENTSIZE_16BIT);
        const GridBlock where{g.world, {0.27f}};
        const ScanBlock how{g.from, g.now, g.spots, {p[14], p[10], 0.1f, 20000}};
        SDL_PushGPUVertexUniformData(cmd, 1, &where, sizeof where), SDL_PushGPUFragmentUniformData(cmd, 1, &how, sizeof how);
        SDL_DrawGPUIndexedPrimitives(pass, g.count, 1, 0, 0, 0), work.draws++, work.triangles += g.count / 3;
    }
    if (cuts_.empty_over > 0 && !runs_.empty()) SDL_DrawGPUPrimitivesIndirect(pass, commands_there_.buffer, 0, std::uint32_t(cuts_.empty_over)); // (by the last pipeline)
    SDL_EndGPURenderPass(pass);
}

void SceneRenderer::bind_perlin(SDL_GPURenderPass* pass, Resources& resources) {
    SDL_GPUTexture* const t = resources.texture(sky_is_.perlin).texture;
    const SDL_GPUTextureSamplerBinding b{t ? t : no_table_, wrapped_};
    SDL_BindGPUVertexSamplers(pass, 0, &b, 1);
}

int SceneRenderer::across(float width, float detail) const {
    if (detail <= 0 || width <= 0) return 0;
    int across = 4;
    while (float(across) * detail < width) if ((across *= 2) > 512) return 0;
    return across;
}

SceneRenderer::Plan SceneRenderer::plan(const std::vector<Wanted>& items, By by, const Scene& scene, Resources& resources) {
    using Key = std::array<std::uint64_t, 10>;
    struct Hash { std::size_t operator()(const Key& k) const { std::uint64_t h = 0; for (const std::uint64_t v : k) h = (h ^ v) * 0x9e3779b97f4a7c15u, h ^= h >> 29; return std::size_t(h); } };
    std::unordered_map<Key, std::size_t, Hash> known;
    std::unordered_map<Address, Resources::Texture> colors;
    Plan plan;
    Key last{};
    for (const Wanted& w : items) {
        const Item& i = *w.item;
        if (!i.count) continue;
        Key key{i.mesh.places, i.mesh.indices, std::uint64_t(i.count) | std::uint64_t(w.across) << 32, std::uint64_t(i.fade) << 48 | std::uint64_t(w.lit_by) << 8 | unsigned(i.way) << 1 | (i.bone_rows ? 1u : 0u), i.material, i.mesh.vertices, 0,
                std::uint64_t(i.paint[0]) << 32 | i.paint[1], (std::uint64_t(i.paint[2]) << 32 | i.paint[3]) ^ std::uint64_t(std::bit_cast<std::uint32_t>(i.layer)) << 20, w.dry};
        for (const float t : i.times) key[6] = key[6] << 16 | std::uint64_t(std::clamp(t, 0.f, 15.f) * 4096);
        bool solid = false;
        if (by == By::Shape) {
            const auto [c, is_new] = colors.try_emplace(i.material);
            const Material& m = scene.materials.at(i.material);
            const std::uint64_t color = m.color;
            if (is_new && !m.whole) c->second = resources.texture(color);
            solid = !c->second.texture || c->second.solid;
            key[3] &= 1, key[4] = solid ? 0 : color, key[5] = i.bone_rows ? i.mesh.vertices : 0, key[6] = key[7] = key[8] = key[9] = 0;
        }
        std::size_t at = plan.size();
        if (cuts_.combine) {
            if (by != By::Order) at = known.try_emplace(key, at).first->second;
            else if (at && key == last) at--;
            last = key;
        }
        if (at == plan.size()) plan.push_back({&i, w.across, w.lit_by, solid, 0, 0, {}, w.dry});
        plan[at].all.push_back(&i);
    }
    for (Copies& c : plan) {
        c.first = std::uint32_t(rows_.size() / 4), c.count = std::uint32_t(c.all.size());
        for (const Item* i : c.all) for (std::size_t k = 0; k < 4; k++) {
            const float* const w = &i->world[4 * k];
            rows_.push_back({w[0], w[1], w[2], k ? 0.f : std::bit_cast<float>(i->bones)}); // (an affine matrix's last row is known)
        }
    }
    return plan;
}

void SceneRenderer::draw_piece(SDL_GPURenderPass* pass, const Item& i, SDL_GPUBuffer* vertices, Resources& resources) {
    const Resources::Shared s = resources.shared(i);
    const SDL_GPUBufferBinding v{s.vertices ? s.vertices : vertices, 0}, x{s.indices, 0};
    SDL_BindGPUVertexBuffers(pass, 0, &v, 1);
    if (s.vertices) SDL_BindGPUIndexBuffer(pass, &x, s.wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT), SDL_DrawGPUIndexedPrimitives(pass, i.count, 1, s.first_index, s.first_vertex, 0);
    else SDL_DrawGPUPrimitives(pass, i.count, 1, 0, 0);
    work.draws++, work.triangles += i.count / 3;
}

std::vector<SceneRenderer::Stretch> SceneRenderer::plan_ground(const std::vector<std::pair<const Item*, int>>& items, bool alike, Resources& resources) {
    std::vector<Stretch> plan;
    std::vector<std::vector<SDL_GPUIndexedIndirectDrawCommand>> draws; // of each
    for (const auto& [i, kind] : items) {
        if (!i->count) continue;
        const Resources::Shared in = resources.shared(*i);
        const auto place = std::uint32_t(rows_.size() / 4);
        for (std::size_t k = 0; k < 4; k++) rows_.push_back({i->world[4 * k], i->world[4 * k + 1], i->world[4 * k + 2], 0});
        const auto same = [&](const Stretch& s) { return s.in.vertices && s.in.vertices == in.vertices && s.in.indices == in.indices && s.in.wide == in.wide && s.kind == kind && (alike || s.item->material == i->material); };
        auto of = cuts_.combine ? std::ranges::find_if(plan, same) : plan.end();
        if (of == plan.end()) plan.push_back({i, kind, in, place, 0}), draws.emplace_back(), of = plan.end() - 1;
        of->count++;
        if (in.vertices) draws[std::size_t(of - plan.begin())].push_back({i->count, 1, in.first_index, in.first_vertex, place});
    }
    for (std::size_t k = 0; k < plan.size(); k++) if (plan[k].in.vertices) plan[k].first = std::uint32_t(commands_.size()), commands_.insert(commands_.end(), draws[k].begin(), draws[k].end());
    return plan;
}

void SceneRenderer::draw_ground(SDL_GPURenderPass* pass, const Stretch& s, Resources& resources) {
    const SDL_GPUBufferBinding v[] = {{s.in.vertices ? s.in.vertices : resources.buffer(s.item->mesh.vertices), 0}, {rows_there_.buffer, 0}}, x{s.in.indices, 0};
    if (!v[0].buffer) { left_out++; return; }
    SDL_BindGPUVertexBuffers(pass, 0, v, 2);
    if (!s.in.vertices) SDL_DrawGPUPrimitives(pass, s.item->count, 1, 0, s.first), work.triangles += s.item->count / 3;
    else {
        SDL_BindGPUIndexBuffer(pass, &x, s.in.wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT);
        SDL_DrawGPUIndexedPrimitivesIndirect(pass, commands_there_.buffer, s.first * Uint32(sizeof commands_[0]), s.count);
        for (std::uint32_t k = 0; k < s.count; k++) work.triangles += commands_[s.first + k].num_indices / 3;
    }
    work.draws++;
}

void SceneRenderer::plan_shadows(const Scene& scene, Resources& resources) {
    // Each eye's four sides, turned out by 20 degrees: a square may be two frames old, and a head turns.
    std::vector<std::pair<std::array<Vec3, 4>, Vec3>> sides;
    const auto views = SceneRenderer::views(scene);
    for (int e = 0; e < eyes_; e++) {
        const Mat4& m = views.view_proj[e];
        const Vec3 ahead = gt3r::render::normalize({m.at(3, 0), m.at(3, 1), m.at(3, 2)});
        auto& [side, eye] = sides.emplace_back();
        eye = views.eye[e];
        for (int r = 0; r < 4; r++) {
            const float s = r & 1 ? -1.f : 1.f;
            const Vec3 n = gt3r::render::normalize({m.at(3, 0) + s * m.at(r / 2, 0), m.at(3, 1) + s * m.at(r / 2, 1), m.at(3, 2) + s * m.at(r / 2, 2)});
            const float along = gt3r::render::dot(n, ahead), angle = std::min(std::asin(std::clamp(along, -1.f, 1.f)) + 0.35f, 1.5f);
            side[std::size_t(r)] = gt3r::render::normalize(n - ahead * along) * std::cos(angle) + ahead * std::sin(angle);
        }
    }
    for (std::size_t k = 0; k < 3; k++) {
        shadow_plans_[k].clear(), shadow_ground_[k].clear();
        const std::size_t none = 3 - std::min<std::size_t>(scene.cascades.size(), 3); // (in space there is one, round the ship: the last)
        if (k < none || without & Shadows || !turn(int(k), scene)) continue;
        const Cascade& c = scene.cascades[k - none];
        const float texels = std::abs(c.view.projection[0]) * float(cuts_.shadow_size); // a ball's width in the square, over its radius
        // Whether what is in a ball need not cast: its shadow is as wide as itself, and goes on without an end.
        const Mat4 within = square(scene.cascades[k > none ? k - none - 1 : 0].view), mine = square(c.view);
        const Vec3 travel = gt3r::render::normalize({mine.at(2, 0), mine.at(2, 1), mine.at(2, 2)}); // the light's
        const float smallest = shadow_least(cuts_.shadow_small, 3, k, scene), detail = shadow_least(cuts_.shadow_detail, 2, k, scene);
        const auto needless = [&](const Item& i) {
            if (i.radius <= 0) return false; // (not known)
            if (i.radius * texels < smallest) return true;
            if (!cuts_.shadow_seen) return false;
            const Vec3 at{i.world[12], i.world[13], i.world[14]};
            // (A tenth is left: the squares move with the player, and the larger ones are not drawn in every frame.)
            const auto inside = [&](int r) { const Vec3 a{within.at(r, 0), within.at(r, 1), within.at(r, 2)}; return std::abs(gt3r::render::dot(a, at) + within.at(r, 3)) + i.radius * gt3r::render::length(a) < 0.9f; };
            if (k > none && inside(0) && inside(1)) return true;
            for (const auto& [side, eye] : sides) if (std::ranges::none_of(side, [&](const Vec3& n) { return gt3r::render::dot(n, at - eye) < -i.radius && gt3r::render::dot(n, travel) <= 0; })) return false;
            return true;
        };
        std::vector<Wanted> all;
        for (const Item& i : c.meshes) if (needless(i)) work.no_shadow++; else all.push_back({&i, across(i.radius * texels, detail), 0});
        shadow_plans_[k] = plan(all, By::Shape, scene, resources);
        std::vector<std::pair<const Item*, int>> pieces;
        for (const Item& i : c.grounds) if (needless(i)) work.no_shadow++; else pieces.emplace_back(&i, 0);
        shadow_ground_[k] = plan_ground(pieces, true, resources);
    }
}

void SceneRenderer::draw_shadows(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources) {
    shadowed_ = !scene.cascades.empty();
    const int none = 3 - int(std::min<std::size_t>(scene.cascades.size(), 3));
    if (!shadowed_) return;
    SDL_GPUDepthStencilTargetInfo dt{};
    dt.texture = shadows_, dt.clear_depth = 1, dt.load_op = SDL_GPU_LOADOP_CLEAR, dt.store_op = SDL_GPU_STOREOP_STORE;
    dt.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE, dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    for (int k = 0; k < 3; k++) {
        if (k < none) { squares_[std::size_t(k)] = Mat4{{1e4f, 0, 0, 0, 0, 1e4f, 0, 0, 0, 0, 1, 0, 1e9f, 1e9f, 0, 1}}; continue; } // (nothing is in it)
        if (!turn(k, scene)) continue;
        dt.layer = Uint8(k);
        SDL_GPURenderPass* const pass = SDL_BeginGPURenderPass(cmd, nullptr, 0, &dt);
        work.passes++;
        if (!pass) throw std::runtime_error(std::string("shadow pass: ") + SDL_GetError());
        bind_perlin(pass, resources);
        const Cascade& c = scene.cascades[std::size_t(k - none)];
        FrameBlock frame{};
        frame.view_proj[0] = frame.view_proj[1] = squares_[std::size_t(k)] = square(c.view);
        SDL_PushGPUVertexUniformData(cmd, 0, &frame, sizeof frame);
        SDL_GPUGraphicsPipeline* bound = nullptr;
        const float texels = std::abs(c.view.projection[0]) * float(cuts_.shadow_size); // a ball's width in the square, over its radius
        const auto mesh = [&](const Item& i, const Many* many, const Copies* copies) {
            const int fine = copies ? copies->across : many->seen ? across(many->widest * texels, shadow_least(cuts_.shadow_detail, 2, std::size_t(k), scene)) : 0;
            const Resources::Simpler s = fine ? resources.simpler(i, fine) : Resources::Simpler{};
            if (s.known && !s.count) return;
            const Kind kind = many ? Kind::Many : i.bone_rows ? Kind::Skinned : Kind::One;
            SDL_GPUBuffer *const vertices = kind == Kind::One ? nullptr : resources.buffer(i.mesh.vertices), *const places = resources.buffer(i.mesh.places), *const indices = s.known ? s.indices : resources.buffer(i.mesh.indices);
            SDL_GPUBuffer* const more[] = {many ? resources.buffer(many->which) : nullptr, many ? resources.buffer(many->numbers) : nullptr};
            SDL_GPUBuffer* const arguments = many ? resources.buffer(many->arguments) : nullptr;
            if ((!vertices && kind != Kind::One) || !places || !indices || !i.count || (many && (!more[0] || !more[1] || !arguments))) return;
            const Material& m = scene.materials.at(i.material);
            const auto picture = m.whole || (copies && copies->solid) ? Resources::Texture{} : resources.texture(m.color);
            SDL_GPUTexture* const color = picture.texture;
            const bool holes = color && !picture.solid;
            if (SDL_GPUGraphicsPipeline* const p = mesh_pipeline(i.mesh, kind, holes ? 1 : 2); p != bound) SDL_BindGPUGraphicsPipeline(pass, bound = p);
            if (holes) { const SDL_GPUTextureSamplerBinding t{color, sampler_}; SDL_BindGPUFragmentSamplers(pass, 0, &t, 1); }
            const SDL_GPUBufferBinding there{rows_there_.buffer, 0}, v[] = {{places, 0}, kind == Kind::One ? there : SDL_GPUBufferBinding{vertices, 0}, there}, x{indices, 0};
            SDL_BindGPUVertexBuffers(pass, 0, v, kind == Kind::Skinned ? 3 : 2);
            SDL_BindGPUIndexBuffer(pass, &x, i.wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT);
            const std::uint32_t count = s.known ? s.count : i.count;
            if (!many) {
                if (kind == Kind::Skinned) SDL_BindGPUVertexStorageBuffers(pass, 0, &rows_there_.buffer, 1);
                SDL_DrawGPUIndexedPrimitives(pass, count, copies->count, s.first, 0, copies->first), work.draws++, work.triangles += std::uint64_t(count / 3) * copies->count;
                return;
            }
            ObjectBlock block{i.world, {}, {many->numbers_at / 4, 0, 0, 0}, {}};
            std::copy_n(many->moved.begin(), 3, block.moved);
            SDL_PushGPUVertexUniformData(cmd, 1, &block, sizeof block);
            SDL_BindGPUVertexStorageBuffers(pass, 0, more, 2);
            if (s.known) SDL_DrawGPUIndexedPrimitives(pass, count, many->seen, s.first, 0, many->first), work.draws++, work.triangles += count / 3 * int(many->seen);
            else SDL_DrawGPUIndexedPrimitivesIndirect(pass, arguments, many->arguments_at, 1), work.indirect++, work.triangles += i.count / 3 * int(many->seen);
        };
        const bool any = !(without & ShadowOf << k);
        if (any) for (const Copies& i : shadow_plans_[k]) if (!(without & ShadowSkinned && i.item->bone_rows)) mesh(*i.item, nullptr, &i);
        if (any && !(without & ShadowPlants)) if (!cuts_.shadow_plants || k == 0) for (const Many& i : c.many) mesh(i.item, &i, nullptr);
        SDL_BindGPUGraphicsPipeline(pass, ground_shadow_);
        if (any && !(without & ShadowGround)) for (const Stretch& p : shadow_ground_[k]) draw_ground(pass, p, resources);
        SDL_EndGPURenderPass(pass);
    }
    squared_ = !none;
}

void SceneRenderer::bake(SDL_GPUCommandBuffer* cmd, const void* light, std::uint32_t light_size, SDL_GPUTexture* table, SDL_GPUTexture* table_over, float over) {
    // What is right here knows nothing of the second table, and with none all is as far off: the last.
    if (baked_of_[0] != table || baked_of_[1] != table_over || (over > 0) != (baked_over_ > 0)) to_bake_ = over > 0 ? (1 << kBaked) - 1 : 1 << (kBaked - 1);
    else if (baked_over_ != over) to_bake_ |= ((1 << kBaked) - 1) & ~1;
    const bool all = baked_of_[0] != table || baked_of_[1] != table_over || (over > 0) != (baked_over_ > 0);
    baked_of_[0] = table, baked_of_[1] = table_over, baked_over_ = over;
    if (!to_bake_) return;
    const SDL_GPUTextureSamplerBinding maps[11] = {{none_, sampler_}, {none_, sampler_}, {sky_map_, clamped_}, {table ? table : no_table_, clamped_}, {table_over ? table_over : no_table_, clamped_}, {shadows_, compared_}, {none_, wrapped_}, {mirrored_, clamped_}, {mirrored_, clamped_}, {sky_map_, nearest_}, {film_, clamped_}};
    const auto make = [&](int which) {
        for (int k = 0; k < Film::kSize; k++) {
            SDL_GPUColorTargetInfo ct{};
            ct.texture = baked_, ct.layer_or_depth_plane = Uint32(which * Film::kSize + k), ct.load_op = SDL_GPU_LOADOP_DONT_CARE, ct.store_op = SDL_GPU_STOREOP_STORE;
            SDL_GPURenderPass* const pass = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
            if (!pass) throw std::runtime_error(std::string("tables: ") + SDL_GetError());
            const float slice[4] = {float(k) / float(Film::kSize - 1), float(which) / float(kBaked - 1), 0, 0};
            SDL_BindGPUGraphicsPipeline(pass, bake_), SDL_BindGPUFragmentSamplers(pass, 0, maps, 11);
            SDL_PushGPUFragmentUniformData(cmd, 0, light, light_size), SDL_PushGPUFragmentUniformData(cmd, 1, slice, sizeof slice);
            SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
            SDL_EndGPURenderPass(pass);
        }
    };
    // (While its share changes, as on the way into another place: one a frame, the farthest first.)
    for (int k = kBaked - 1; k >= 0; k--) if (to_bake_ >> k & 1) { make(k), to_bake_ &= ~(1 << k); if (!all) break; }
}

std::array<float, 4> SceneRenderer::cloud_then(const CloudPlace& now, const CloudPlace& then) {
    const auto by = [](double d) { constexpr double kRound = 12500.0 * 1275; d -= std::round(d / kRound) * kRound; return std::abs(d) < 5000 ? float(d) : 0.f; }; // (the engine begins again there)
    return {by(now.x - then.x), by(now.z - then.z), then.high, 0};
}

void SceneRenderer::draw_clouds(SDL_GPUCommandBuffer* cmd, Resources& resources) {
    const Clouds& c = sky_is_.clouds;
    SDL_GPUTextureSamplerBinding t[8];
    clouded_ = c.known;
    for (std::size_t k = 0; clouded_ && k < 6; k++) {
        t[k] = {resources.texture(c.pictures[k]).texture, k == 1 || k == 2 ? clamped_ : wrapped_};
        clouded_ = t[k].texture != nullptr;
    }
    if (!clouded_) { cloud_frame_ = 0; return; }
    std::move(t + 4, t + 6, t + 3); // (without the high ones' picture: heaven.glsl)
    t[5] = {even_noise_, nearest_}, t[6] = {cloud_maps_[cloud_last_], clamped_};
    // How far they have come: with the wind, told finely, and what is left of it as the eye's own way, told in whole meters and so evened out.
    const double rest[2] = {double(c.begins[0]) - double(c.wind[0]), double(c.begins[2]) - double(c.wind[1])};
    double* const even[2] = {&cloud_rest_.x, &cloud_rest_.z};
    for (int k = 0; k < 2; k++) { const double by = rest[k] - *even[k]; *even[k] += std::abs(by) > 100 || !cloud_frame_ ? by : by * 0.1; }
    cloud_now_ = {cloud_rest_.x + double(c.wind[0]), cloud_rest_.z + double(c.wind[1]), c.eye[1]};
    // (Places are far from zero: only what is left of whole pictures counts.)
    const auto begin = [&](float each, double winds) {
        const auto part = [&](double x) { return float(x * double(each) - std::floor(x * double(each))); };
        return std::array<float, 4>{part(cloud_now_.x - double(c.wind[0]) * winds), 0, part(cloud_now_.z - double(c.wind[1]) * winds), 0};
    };
    const bool whole = cloud_frame_ < 8; // (the first are for a picture without grain)
    const std::uint32_t turn = dots & DotsEvenly ? whole ? cloud_frame_ : 8 + (cloud_frame_ - 8) / kCloudStrips : cloud_frame_ & 1023; // (a strip comes again after all others)
    CloudBlock b{};
    b.light = c.light, b.sun_color = c.sun_color, b.base_color = c.base_color;
    b.sun_color[3] = 1 + c.scattering[3];
    b.eye = {dots & DotsBlue ? 1.f : 0.f, c.eye[1], 0, sky_is_.radius}, b.heights = {c.heights[1], c.heights[2], c.heights[3], kCloudReach};
    b.shape = {c.shape[2], c.shape[3], c.detail[3], c.how[0]}, b.step = {c.how[2], c.how[3], golden(turn), c.detail[2]};
    const auto low = begin(8e-5f, 0), high = begin(8e-5f, 1);
    b.at = {low[0], low[2], high[0], high[2]}, b.at_noise = begin(1 / 1275.f, 0.5), b.at_detail = begin(1 / 127.5f, 1);

    b.then = cloud_then(cloud_now_, cloud_last_at_);
    b.eye[2] = whole ? 1 / float(cloud_frame_ + 1) : 0.5f;
    const int strip = kClouds / kCloudStrips, at = whole ? 0 : int((cloud_frame_ - 8) % kCloudStrips);
    static_assert(sizeof b == sizeof cloud_look_);
    if (at == 0) std::memcpy(&cloud_look_, &b, sizeof b), cloud_next_at_ = cloud_now_;
    else { const float dice = b.step[2], blue = b.eye[0]; std::memcpy(&b, &cloud_look_, sizeof b), b.step[2] = dice, b.eye[0] = blue; }
    const SDL_Rect part{0, at * strip, kClouds, whole ? kClouds : strip};
    SDL_GPUColorTargetInfo ct{};
    ct.texture = cloud_maps_[1 - cloud_last_], ct.load_op = whole ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD, ct.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* const pass = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
    if (!pass) throw std::runtime_error(std::string("cloud pass: ") + SDL_GetError());
    SDL_SetGPUScissor(pass, &part);
    SDL_BindGPUGraphicsPipeline(pass, clouds_);
    SDL_BindGPUFragmentSamplers(pass, 0, t, 7);
    SDL_PushGPUFragmentUniformData(cmd, 0, &b, sizeof b);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0), work.passes++, work.draws++;
    SDL_EndGPURenderPass(pass);
    cloud_frame_++;
    if (!whole && at + 1 < kCloudStrips) return;
    // It is whole: shown from the next frame on, in place of what the sky has just turned away from.
    cloud_last_ = 1 - cloud_last_, cloud_last_at_ = cloud_next_at_;
    for (int k = 0; k < (cloud_frame_ == 8 ? 2 : 1); k++) { // (the first is turned into itself)
        ct.texture = cloud_shown_[cloud_from_], ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
        SDL_GPURenderPass* const even = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
        if (!even) throw std::runtime_error(std::string("cloud pass: ") + SDL_GetError());
        const SDL_GPUTextureSamplerBinding from{cloud_maps_[cloud_last_], clamped_};
        SDL_BindGPUGraphicsPipeline(even, clouds_even_), SDL_BindGPUFragmentSamplers(even, 0, &from, 1);
        SDL_DrawGPUPrimitives(even, 3, 1, 0, 0), work.passes++, work.draws++;
        SDL_EndGPURenderPass(even);
        cloud_shown_at_[cloud_from_] = cloud_last_at_, cloud_from_ = 1 - cloud_from_;
    }
}

bool SceneRenderer::draw_caustics(SDL_GPUCommandBuffer* cmd, Resources& resources, float time) {
    const Water& sea = sky_is_.sea;
    SDL_GPUTexture *const lines = resources.texture(sea.pictures[3]).texture, *const turns = resources.texture(sea.pictures[4]).texture;
    if (!lines || !turns) return false;
    SDL_GPUColorTargetInfo ct{};
    ct.texture = caustics_map_, ct.load_op = SDL_GPU_LOADOP_DONT_CARE, ct.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* const pass = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
    if (!pass) throw std::runtime_error(std::string("caustics: ") + SDL_GetError());
    const struct { std::array<float, 4> color; float how[4]; } b{sea.caustics, {std::fmod(time, 1000.f)}}; // (after 1000 s all of its ways are whole numbers)
    const SDL_GPUTextureSamplerBinding t[] = {{lines, wrapped_}, {turns, wrapped_}};
    SDL_BindGPUGraphicsPipeline(pass, caustics_), SDL_BindGPUFragmentSamplers(pass, 0, t, 2), SDL_PushGPUFragmentUniformData(cmd, 0, &b, sizeof b);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0), work.passes++, work.draws++;
    SDL_EndGPURenderPass(pass);
    SDL_GenerateMipmapsForGPUTexture(cmd, caustics_map_);
    return true;
}

void SceneRenderer::draw_waves(SDL_GPUCommandBuffer* cmd, float time, const Vec3& x, const Vec3& z) {
    static const std::vector<Wave> usual = [] { // as steep by length as a lake's were: for a scene without the game's own
        std::vector<Wave> all;
        constexpr float steep[] = {0.034f, 0.068f, 0.110f, 0.135f, 0.145f, 0.106f, 0.038f, 0.043f, 0.048f, 0.016f};
        for (int k = 0; k < 10; k++) for (int i = 0; i < 12; i++) {
            const float turn = float(all.size()) * 2.3999632f;
            all.push_back({{std::cos(turn), std::sin(turn), 0, 0}, steep[k] * std::sqrt(2 / 12.f), 0.125f * std::exp2(float(k) + float(i) / 12), turn * 3.7f, 0});
        }
        return all;
    }();
    const bool known = !sky_is_.sea.waves.empty();
    struct { float waves[64][4], how[4]; } b[3]{};
    constexpr double kSizes[] = {500, 50, 6.25}, kTurn = 2 * std::numbers::pi;
    constexpr float kDeep = 8; // (near a shore the game's waves get lower the longer they are. How deep it is where is not known here: as over this much everywhere)
    for (const Wave& w : known ? sky_is_.sea.waves : usual) {
        const std::size_t to = w.length > 12.5f ? 0 : w.length > 1.5625f ? 1 : 2;
        int n = int(b[to].how[0]);
        if (n >= 64) continue;
        const double k = kTurn / double(w.length), a = known ? double(gt3r::render::dot({w.along[0], w.along[1], w.along[2]}, x)) : double(w.along[0]), c = known ? double(gt3r::render::dot({w.along[0], w.along[1], w.along[2]}, z)) : double(w.along[1]);
        const double i = std::round(a * kSizes[to] / double(w.length)), j = std::round(c * kSizes[to] / double(w.length)); // (so that it goes on where the picture repeats)
        if (i == 0 && j == 0) continue;
        float* const o = b[to].waves[n];
        o[0] = float(i), o[1] = float(j), o[2] = w.steep * std::clamp(float(k) * kDeep / std::numbers::pi_v<float>, 0.08f, 1.f), o[3] = float(std::fmod(double(w.phase) - std::sqrt(9.81 * k) * double(time), kTurn));
        b[to].how[0] = float(n + 1);
    }
    for (Uint32 k = 0; k < 3; k++) {
        b[k].how[1] = float(kSizes[k] / kTurn);
        SDL_GPUColorTargetInfo ct{};
        ct.texture = waves_map_, ct.layer_or_depth_plane = k, ct.load_op = SDL_GPU_LOADOP_DONT_CARE, ct.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* const pass = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
        if (!pass) throw std::runtime_error(std::string("waves: ") + SDL_GetError());
        SDL_BindGPUGraphicsPipeline(pass, waves_), SDL_PushGPUFragmentUniformData(cmd, 0, &b[k], sizeof b[k]);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0), work.passes++, work.draws++;
        SDL_EndGPURenderPass(pass);
    }
    SDL_GenerateMipmapsForGPUTexture(cmd, waves_map_);
}

void SceneRenderer::draw_nebulae(SDL_GPUCommandBuffer* cmd, Resources& resources, float time) {
    const Space& s = sky_is_.nebulae;
    const SDL_GPUTextureSamplerBinding noise{resources.texture(sky_is_.noise).texture, wrapped_};
    if (!s.nebulae() || !noise.texture) { nebula_frame_ = 0; return; }
    const NebulaBlock b{s.cloud_color, {s.nebula[0], s.nebula[1], s.nebula[2], s.nebula[3]}, s.grain, s.how, {time}};
    const bool whole = nebula_frame_ == 0;
    const int strip = kNebulae / kNebulaStrips;
    const SDL_Rect part{0, whole ? 0 : int(nebula_frame_ % kNebulaStrips) * strip, kNebulae, whole ? kNebulae : strip};
    SDL_GPUColorTargetInfo ct{};
    ct.texture = nebula_map_, ct.load_op = whole ? SDL_GPU_LOADOP_DONT_CARE : SDL_GPU_LOADOP_LOAD, ct.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* const pass = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
    if (!pass) throw std::runtime_error(std::string("nebula pass: ") + SDL_GetError());
    SDL_SetGPUScissor(pass, &part);
    SDL_BindGPUGraphicsPipeline(pass, space_);
    SDL_BindGPUFragmentSamplers(pass, 0, &noise, 1);
    SDL_PushGPUFragmentUniformData(cmd, 0, &b, sizeof b);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0), work.passes++, work.draws++;
    SDL_EndGPURenderPass(pass);
    nebula_frame_++;
}

void SceneRenderer::light(const Sky& sky, const Sunlight& sun, const Scene& scene) {
    const Vec3 eye = views(scene).eye[0];
    std::array<float, 3> ground{0.1f, 0.1f, 0.1f};
    if (sky.ground.known) { // about what it is on the whole: its first tiles'
        std::array<float, 3> sum{};
        constexpr std::size_t kTiles = 8;
        for (std::size_t i = 0; i < kTiles; i++) {
            float c[4];
            rgb(sky.ground.palette[i], c);
            for (std::size_t k = 0; k < 3; k++) sum[k] += c[k] * c[k] / float(kTiles);
        }
        ground = wide(sum);
    }
    indoors_ = scene.cave.indoors;
    sky_is_ = sky, sun_is_ = sun, eye_ = {eye.x, eye.y, eye.z}, ground_is_ = ground;
    if (const float out = above_air(sky, eye_); out > 0) { // no haze but the air's, and no clouds from their own side
        sky_is_.fog[1] *= 1 - out, sky_is_.low_fog[3] *= 1 - out;
        if (out >= 1) sky_is_.clouds.known = false;
    }
    const bool around = fetch_around();
    // (All but the places are colors, strengths and directions: a 250th of one cannot be seen. The eye's place counts from the planet's middle, in its radii.)
    std::vector<float> from;
    const auto add = [&](const auto& v) { from.insert(from.end(), v.begin(), v.end()); };
    const Sky& s = sky_is_;
    for (const auto* v : {&s.scattering, &s.horizon, &s.color, &s.upper, &s.upper_how, &s.solar, &s.sunlight, &s.gradient, &s.space[0], &s.space[1]}) add(*v);
    add(indoors_), add(s.sun), add(sun.towards), add(sun.color), add(ground_is_), from.push_back(sun.strength), from.push_back(s.strength);
    for (std::size_t k = 0; k < 3; k++) from.push_back((eye_[k] - s.planet[k]) / s.radius);
    const bool same = from.size() == sky_from_.size() && std::ranges::equal(from, sky_from_, [](float a, float b) { return std::abs(a - b) <= 0.004f * std::max(std::abs(a), std::abs(b)) + 1e-4f; });
    if (same && !around && ++sky_age_ < cuts_.sky_rest) return;
    sky_from_ = std::move(from), sky_age_ = 0;
    picture();
}
void SceneRenderer::picture() { picture_ = sky_picture(sky_is_, sun_is_, eye_, ground_is_, around_is_, indoors_), sky_new_ = true;
    // By day no star shines through the air: where it hides at least 0.998 of what is behind it on all sides (0x3bfc as a half float) none can change a pixel.
    starry_ = std::ranges::any_of(picture_.half, [](const auto& t) { return t[3] < 0x3bfc || t[3] > 0x7c00; });
}

std::string SceneRenderer::surroundings() const {
    std::size_t rock = 0;
    for (const auto& t : around_is_.half) rock += t[3] > 0x3800 && t[3] < 0x7c00;
    const auto &c = around_light_[0], &a = around_light_[1], &in = around_light_[2];
    char s[400];
    std::snprintf(s, sizeof s, "render: surroundings: %u pictures, the last of %u pieces, %zu of %zu places rock; caves' light %.3f %.3f %.3f x %.3f along %.2f %.2f %.2f, %.2f of it; indoors %.4f %.4f %.4f x %.3f; from all sides %.4f %.4f %.4f", around_taken_, around_pieces_, rock, around_is_.half.size(), double(c[0]), double(c[1]), double(c[2]), double(c[3]), double(a[0]), double(a[1]), double(a[2]), double(a[3]), double(in[0]), double(in[1]), double(in[2]), double(in[3]), double(picture_.ambient[0][3]), double(picture_.ambient[1][3]), double(picture_.ambient[2][3]));
    return s;
}

bool SceneRenderer::fetch_around() {
    if (!around_fence_ || !SDL_QueryGPUFence(device_, around_fence_)) return false;
    SDL_ReleaseGPUFence(device_, around_fence_), around_fence_ = nullptr;
    const void* const from = SDL_MapGPUTransferBuffer(device_, around_back_, false);
    if (!from) return false;
    around_is_ = around_next_, around_is_.half.resize(Around::kSize * Around::kSize);
    std::memcpy(around_is_.half.data(), from, Around::kSize * Around::kSize * 8);
    SDL_UnmapGPUTransferBuffer(device_, around_back_);
    if (const char* const file = std::getenv("NMS_AROUND")) if (std::FILE* const f = std::fopen(file, "wb")) { // to compare with the game's own (runtime/passes.c)
        for (const auto* v : {&around_is_.side, &around_is_.ahead, &around_is_.up}) std::fwrite(v->data(), 4, 3, f);
        std::fwrite(around_is_.half.data(), 8, around_is_.half.size(), f), std::fclose(f);
    }
    return true;
}

void SceneRenderer::weigh_ground(const Scene& scene, Resources& resources) {
    if (!weigh_ || scene.grounds.empty() || frame_ < 2) return;
    if (heights_fence_) {
        if (!SDL_QueryGPUFence(device_, heights_fence_)) return;
        SDL_ReleaseGPUFence(device_, heights_fence_), heights_fence_ = nullptr;
        if (const auto* const from = static_cast<const Uint16*>(SDL_MapGPUTransferBuffer(device_, heights_back_, false))) {
            for (std::size_t k = 0; k < heights_.size(); k++) { // (halves from 0 to 1)
                const int e = from[4 * k] >> 10 & 31;
                heights_[k] = e ? std::ldexp(float(from[4 * k] & 1023) / 1024 + 1, e - 15) : 0;
            }
            SDL_UnmapGPUTransferBuffer(device_, heights_back_);
        }
    }
    const Material& m = scene.materials.at(scene.grounds.front().material);
    SDL_GPUTexture *const tiles = resources.texture(m.normal).texture, *const substances = resources.texture(m.substance_normal).texture;
    if (!tiles || !substances || (tiles == heights_of_ && frame_ - heights_frame_ < 600)) return;
    SDL_GPUCommandBuffer* const cmd = SDL_AcquireGPUCommandBuffer(device_);
    if (!cmd) return;
    SDL_GPUColorTargetInfo ct{};
    ct.texture = heights_map_, ct.load_op = SDL_GPU_LOADOP_DONT_CARE, ct.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* const pass = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
    if (!pass) { SDL_CancelGPUCommandBuffer(cmd); return; }
    const SDL_GPUTextureSamplerBinding maps[] = {{tiles, sampler_}, {substances, sampler_}};
    SDL_BindGPUGraphicsPipeline(pass, weigh_), SDL_BindGPUFragmentSamplers(pass, 0, maps, 2);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
    SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUTextureRegion from{heights_map_, 0, 0, 0, 0, 0, Uint32(heights_.size()), 1, 1};
    const SDL_GPUTextureTransferInfo to{heights_back_, 0, 0, 0};
    SDL_DownloadFromGPUTexture(copy, &from, &to);
    SDL_EndGPUCopyPass(copy);
    heights_of_ = tiles, heights_frame_ = frame_, heights_fence_ = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
}

void SceneRenderer::draw_around(const Scene& scene, Resources& resources, const void* light, std::uint32_t light_size, const SDL_GPUTextureSamplerBinding (&maps)[11]) {
    // (From the second frame on: the first has the uploads in it. The second picture has the first one's light in its own.)
    const Vec3 eye{eye_[0], eye_[1], eye_[2]}, was{around_eye_[0], around_eye_[1], around_eye_[2]};
    const auto &s = sun_is_.towards, &o = around_sun_;
    const Material* const rock = scene.around.empty() ? nullptr : &scene.materials.at(scene.around.front().material);
    const float in_cave = rock ? std::clamp(scene.cave.along[3], 0.f, 1.f) : 0;
    const bool old = around_is_.half.empty() || frame_ - around_frame_ > (around_frame_ < 16 ? 4u : 300u) || gt3r::render::length(eye - was) > 25 || s[0] * o[0] + s[1] * o[1] + s[2] * o[2] < 0.9995f || std::abs(in_cave - around_cave_) > 0.04f;
    if (frame_ < 2 || around_fence_ || !old || scene.around.empty() || !sky_is_.ground.known) return;
    around_frame_ = frame_, around_eye_ = eye_, around_sun_ = sun_is_.towards, around_cave_ = in_cave;
    const auto& g = sky_is_.ground;
    const Vec3 up = gt3r::render::normalize(eye - Vec3{sky_is_.planet[0], sky_is_.planet[1], sky_is_.planet[2]}), ahead{picture_.forward[0], picture_.forward[1], picture_.forward[2]}, side = gt3r::render::cross(up, ahead);
    around_next_.up = {up.x, up.y, up.z}, around_next_.ahead = picture_.forward, around_next_.side = {side.x, side.y, side.z};
    SDL_GPUCommandBuffer* const cmd = SDL_AcquireGPUCommandBuffer(device_);
    if (!cmd) return;
    AroundBlock b{};
    set(b.side, side, Around::kReach), set(b.ahead, ahead, 0), set(b.up, up, 0), set(b.eye, eye, 0);
    for (std::size_t k = 0; k < 23; k++) { rgb(g.palette[k], b.palette[k]); for (int c = 0; c < 3; c++) { float& x = b.palette[k][c]; x = x * (x * (x * 0.305306011f + 0.682171111f) + 0.012522878f); } }
    SDL_GPUColorTargetInfo ct{};
    ct.texture = around_map_, ct.load_op = SDL_GPU_LOADOP_CLEAR, ct.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo dt{};
    dt.texture = around_depth_, dt.load_op = SDL_GPU_LOADOP_CLEAR, dt.store_op = SDL_GPU_STOREOP_DONT_CARE, dt.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE, dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* const pass = SDL_BeginGPURenderPass(cmd, &ct, 1, &dt);
    if (!pass) { SDL_CancelGPUCommandBuffer(cmd); return; }
    SDL_BindGPUGraphicsPipeline(pass, around_);
    bind_perlin(pass, resources);
    SDL_BindGPUFragmentSamplers(pass, 0, maps, 11);
    SDL_PushGPUVertexUniformData(cmd, 0, &b, sizeof b), SDL_PushGPUFragmentUniformData(cmd, 0, light, light_size);
    const auto shines = wide({scene.cave.color[0], scene.cave.color[1], scene.cave.color[2]});
    float cave[2][4] = {{shines[0] * scene.cave.color[3], shines[1] * scene.cave.color[3], shines[2] * scene.cave.color[3], in_cave}, {scene.cave.along[0], scene.cave.along[1], scene.cave.along[2], 0}};
    SDL_PushGPUFragmentUniformData(cmd, 1, cave, sizeof cave);
    around_light_ = {scene.cave.color, scene.cave.along, scene.cave.indoors}, around_pieces_ = unsigned(scene.around.size()), around_taken_++;
    for (const Item& i : scene.around) {
        SDL_GPUBuffer* const vertices = resources.buffer(i.mesh.vertices);
        if (!vertices || !i.count) continue;
        const PieceBlock piece{i.world, {g.planet[0], g.planet[1], g.planet[2], 0}, g.scales};
        SDL_PushGPUVertexUniformData(cmd, 1, &piece, sizeof piece);
        draw_piece(pass, i, vertices, resources);
    }
    SDL_EndGPURenderPass(pass), work.passes++;
    SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUTextureRegion from{around_map_, 0, 0, 0, 0, 0, Around::kSize, Around::kSize, 1};
    const SDL_GPUTextureTransferInfo to{around_back_, 0, 0, 0};
    SDL_DownloadFromGPUTexture(copy, &from, &to);
    SDL_EndGPUCopyPass(copy);
    around_fence_ = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
}

// (Both eyes have one set of tiles: a lamp is in a tile that it is in for either.)
static LampTiles tiles_of(std::span<const Lamp> lamps, const Scene& scene) {
    LampTiles t = tiles_of(lamps, scene.view);
    if (scene.eyes > 1) { const LampTiles o = tiles_of(lamps, scene.right); for (std::size_t k = 0; k < t.of.size(); k++) t.of[k] |= o.of[k]; }
    return t;
}

static std::vector<Lamp> lamps_seen(const Scene& scene, bool any, float small) {
    std::vector<Lamp> lamps;
    const Vec3 from = SceneRenderer::views(scene).eye[0];
    const auto large = [&](const Lamp& l) { return l.reach > small * gt3r::render::length(Vec3{l.at[0], l.at[1], l.at[2]} - from); };
    if (any) for (const Lamp& l : scene.lamps) if (small > 0 && !large(l)) continue; else if (const LampTiles t = tiles_of({&l, 1}, scene); std::ranges::any_of(t.of, [](auto b) { return b != 0; })) lamps.push_back(l);
    if (lamps.size() > LampTiles::kLamps) { // the nearest, by how far they reach
        const Vec3 eye = SceneRenderer::views(scene).eye[0];
        const auto far = [&](const Lamp& l) { return gt3r::render::length(Vec3{l.at[0], l.at[1], l.at[2]} - eye) / l.reach; };
        std::sort(lamps.begin(), lamps.end(), [&](const Lamp& a, const Lamp& b) { return far(a) < far(b); });
        lamps.resize(LampTiles::kLamps);
    }
    return lamps;
}
static void push_lamps(SDL_GPUCommandBuffer* cmd, const Scene& scene, const SDL_Rect& part, const std::vector<Lamp>& lamps) {
    LampBlock b{};
    b.tiles[0] = float(LampTiles::kAcross) / float(part.w), b.tiles[1] = float(LampTiles::kDown) / float(part.h), b.tiles[2] = -float(part.x) * b.tiles[0], b.tiles[3] = -float(part.y) * b.tiles[1];
    for (std::size_t i = 0; i < lamps.size(); i++) {
        const Lamp& l = lamps[i];
        const auto c = wide(l.color);
        set(b.at[i], {l.at[0], l.at[1], l.at[2]}, l.reach), set(b.along[i], {l.along[0], l.along[1], l.along[2]}, l.narrow);
        set(b.color[i], Vec3{c[0], c[1], c[2]} * (1 / 3.14159265f), float(l.falloff | l.layers << 2 | unsigned(l.soft) << 6));
    }
    b.which = tiles_of(lamps, scene);
    const EyeViews from = SceneRenderer::views(scene);
    std::array<std::array<float, 3>, 2> eyes{};
    for (std::size_t k = 0; k < 2; k++) eyes[k] = {from.eye[k].x, from.eye[k].y, from.eye[k].z};
    b.deep = depths_of(lamps, eyes);
    SDL_PushGPUFragmentUniformData(cmd, 2, &b, sizeof b), SDL_PushGPUVertexUniformData(cmd, 2, &b, sizeof b); // (particles are lit at their corners)
}

void SceneRenderer::draw(SDL_GPUCommandBuffer*& cmd, const Scene& scene, Resources& resources, const EyeViews& views, SDL_GPUTexture* color, const SDL_Rect& part, float bias) {
    if (!sampler_ || bias != bias_) {
        if (sampler_) SDL_ReleaseGPUSampler(device_, sampler_);
        SDL_GPUSamplerCreateInfo s{};
        s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR, s.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
        s.mip_lod_bias = bias_ = bias, s.max_lod = 16, s.enable_anisotropy = gpu_.anisotropy_supported(), s.max_anisotropy = 4;
        sampler_ = SDL_CreateGPUSampler(device_, &s);
    }
    drawn = left_out = 0, work = {}, frame_++;
    if (fetch_around()) picture();
    const Vec3 eye = views.eye[0];
    const Vec3 planet{sky_is_.planet[0], sky_is_.planet[1], sky_is_.planet[2]};
    FrameBlock frame{};
    for (int k = 0; k < 2; k++) frame.view_proj[k] = views.view_proj[k < eyes_ ? k : 0], set(frame.eye[k], views.eye[k < eyes_ ? k : 0], 1);
    LightBlock light{};
    const float over = 1 / 3.14159265f * sun_is_.strength;
    const auto sunlight = wide(sun_is_.color);
    set(light.sun, {sun_is_.towards[0], sun_is_.towards[1], sun_is_.towards[2]}, 0), set(light.sun_color, {sunlight[0] * over, sunlight[1] * over, sunlight[2] * over}, 0);
    set(light.up, gt3r::render::normalize(eye - planet), 0);
    for (int k = 0; k < 2; k++) set(light.eye[k], views.eye[k < eyes_ ? k : 0], scene.time >= 0 ? scene.time : float(SDL_GetTicks() % 3600000) / 1000);
    set(light.forward, {picture_.forward[0], picture_.forward[1], picture_.forward[2]}, std::clamp(-10 * gt3r::render::dot(gt3r::render::normalize(eye - planet), {sky_is_.sun[0], sky_is_.sun[1], sky_is_.sun[2]}), 0.f, 1.f));
    light.ambient = picture_.ambient, light.upright = {picture_.upright[0], picture_.upright[1], picture_.upright[2], 0}, light.fog = sky_is_.fog, light.fog_color = sky_is_.fog_color, light.low = sky_is_.low_fog, light.low_color = sky_is_.low_fog_color;
    for (std::size_t c = 0; c < 3; c++) light.low_color[c] *= sun_is_.color[c];
    for (auto* const haze : {&light.fog_color, &light.low_color}) { const auto w = wide({(*haze)[0], (*haze)[1], (*haze)[2]}); std::copy_n(w.begin(), 3, haze->begin()); }
    set(light.planet, planet, sky_is_.radius + std::max(sky_is_.water[0], 0.f));
    // (Of the tables after the first the one that counts most: more than one only while the weather changes.)
    std::size_t most = 1;
    for (std::size_t k = 2; k < 4; k++) if (sky_is_.table_strength[k - 1] > sky_is_.table_strength[most - 1]) most = k;
    SDL_GPUTexture *table = resources.texture(sky_is_.tables[0]).texture, *table_over = resources.texture(sky_is_.tables[most]).texture;
    light.tables[0] = table_over ? sky_is_.table_strength[most - 1] : 0, light.tables[1] = table ? 1.f : 0.f;
    static const char* const raw = std::getenv("NMS_RAW");
    light.tables[3] = raw ? std::stof(raw) : 0;
    light.tables[2] = light.tables[0] > 0 ? sky_is_.table_how[most - 1] : 1e9f; // (per meter; with no second table all is as far off)

    if (!filmed_) {
        const Film f = film();
        const Uint32 size = Uint32(f.half.size() * sizeof f.half[0]);
        const SDL_GPUTransferBufferCreateInfo u{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size + Uint32(sizeof kEvenNoiseIs), 0};
        SDL_GPUTransferBuffer* const up = SDL_CreateGPUTransferBuffer(device_, &u);
        if (!up) throw std::runtime_error(std::string("film: ") + SDL_GetError());
        auto* const to_ = static_cast<std::byte*>(SDL_MapGPUTransferBuffer(device_, up, false));
        std::memcpy(to_, f.half.data(), size), std::memcpy(to_ + size, kEvenNoiseIs, sizeof kEvenNoiseIs);
        SDL_UnmapGPUTransferBuffer(device_, up);
        SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
        const SDL_GPUTextureTransferInfo from{up, 0, 0, 0};
        const SDL_GPUTextureRegion to{film_, 0, 0, 0, 0, 0, Film::kSize, Film::kSize, Film::kSize};
        SDL_UploadToGPUTexture(copy, &from, &to, false);
        const SDL_GPUTextureTransferInfo noise{up, size, 0, 0};
        const SDL_GPUTextureRegion all{even_noise_, 0, 0, 0, 0, 0, kEvenNoise, kEvenNoise, 1};
        SDL_UploadToGPUTexture(copy, &noise, &all, false);
        SDL_EndGPUCopyPass(copy);
        SDL_ReleaseGPUTransferBuffer(device_, up);
        filmed_ = true;
    }
    if (cuts_.lean) bake(cmd, &light, sizeof light, table, table_over, light.tables[0]);
    SDL_GPUTexture *const own_table = table, *const own_over = table_over;
    if (cuts_.lean) table = baked_, table_over = no_table_;
    if (sky_new_) {
        auto* const up = static_cast<std::byte*>(SDL_MapGPUTransferBuffer(device_, sky_up_, true));
        std::memcpy(up, picture_.half.data(), sizeof picture_.half), std::memcpy(up + sizeof picture_.half, picture_.mirrored.data(), sizeof picture_.mirrored);
        SDL_UnmapGPUTransferBuffer(device_, sky_up_);
        SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
        const SDL_GPUTextureTransferInfo from{sky_up_, 0, 0, 0};
        const SDL_GPUTextureRegion to{sky_map_, 0, 0, 0, 0, 0, SkyPicture::kSize, SkyPicture::kSize, 1};
        SDL_UploadToGPUTexture(copy, &from, &to, true);
        const SDL_GPUTextureTransferInfo from2{sky_up_, sizeof picture_.half, 0, 0};
        const SDL_GPUTextureRegion to2{mirrored_, 0, 0, 0, 0, 0, SkyPicture::kSide, SkyPicture::kSide * SkyPicture::kRough, 1};
        SDL_UploadToGPUTexture(copy, &from2, &to2, true);
        SDL_EndGPUCopyPass(copy);
        sky_new_ = false;
    }
    const std::vector<Lamp> lamps = lamps_seen(scene, !(without & Lamps), cuts_.lamp_small);
    const float pixels = float(part.h) * scene.view.projection[5]; // a ball's width in these, over its radius over its distance
    const auto width = [&](const Item& i) { // 0: not known; without an end where the eye is within it
        const float far = gt3r::render::length(Vec3{i.world[12], i.world[13], i.world[14]} - eye) - i.radius;
        return i.radius <= 0 ? 0 : far <= 0 ? INFINITY : i.radius * pixels / far;
    };
    // Whether an eye may see a ball there: each side of its view, moved out by the radius.
    const auto in_view_of = [&](const Item& i, int k) {
        const Mat4& m = views.view_proj[k];
        const auto row = [&](int r, int c) { return m.at(3, c) + (r & 1 ? -1.f : 1.f) * m.at(r / 2, c); };
        bool in = true;
        for (int r = 0; r < 4 && in; r++) in = row(r, 0) * i.world[12] + row(r, 1) * i.world[13] + row(r, 2) * i.world[14] + row(r, 3) >= -i.radius * gt3r::render::length({row(r, 0), row(r, 1), row(r, 2)});
        return in;
    };
    const auto in_view = [&](const Item& i) {
        if (i.radius <= 0) return true; // (not known)
        for (int k = 0; k < eyes_; k++) if (in_view_of(i, k)) return true;
        return false;
    };
    // Which of the lamps may light something in a ball, bits. (`radius` 0: not known)
    const auto lamps_near = [&](const Vec3& at, float radius, unsigned layers) {
        std::uint32_t near = 0;
        for (std::size_t k = 0; k < lamps.size(); k++) {
            const Lamp& l = lamps[k];
            if (l.layers & layers && (radius <= 0 || gt3r::render::length(Vec3{l.at[0], l.at[1], l.at[2]} - at) < l.reach + radius)) near |= 1u << k;
        }
        return near;
    };
    // Whether the sea is neither in a ball nor before it: for the shaders that have nothing of it (light.glsl, DRY).
    const Vec3 middle{sky_is_.planet[0], sky_is_.planet[1], sky_is_.planet[2]};
    const auto above_sea = [&, sea = sky_is_.radius + std::max(sky_is_.water[0], 0.f)](const Vec3& at) { return float(std::sqrt(std::pow(double(at.x) - middle.x, 2) + std::pow(double(at.y) - middle.y, 2) + std::pow(double(at.z) - middle.z, 2)) - double(sea)); };
    const bool any_sea = sky_is_.sea.known && sky_is_.known && sky_is_.water[0] > 0 && above_sea(eye) < 4000, from_above = above_sea(views.eye[0]) > 0 && above_sea(views.eye[eyes_ - 1]) > 0;
    const auto dry = [&](const Vec3& at, float radius) { return cuts_.dry && dry_.mesh[0] && (!any_sea || (from_above && radius > 0 && above_sea(at) > radius)); };
    // In whose view it may be, and whether what was drawn before it leaves nothing of it to see.
    if (hides()) behind_->begin(views.eye, under_way);
    const auto out_of_sight = [&](const Item& i) {
        if (!hides() || i.radius <= 0) return false;
        unsigned mine = 0;
        for (int k = 0; k < eyes_; k++) if (in_view_of(i, k)) mine |= 1u << k;
        const bool is = behind_->hides({i.world[12], i.world[13], i.world[14]}, i.radius, mine);
        work.hidden += is;
        return is;
    };
    const float smallest = cuts_.small;
    std::vector<const Item*> large; // of the objects, those large enough, where an eye may look
    for (const Item& i : scene.meshes) {
        if (without & Player && gt3r::render::length(Vec3{i.world[12], i.world[13], i.world[14]} - eye) < 6) continue;
        if (const float w = width(i); w > 0 && w < smallest) work.small++;
        else if (!in_view(i) || nothing_of(i, scene)) work.outside++;
        else if (out_of_sight(i)) continue;
        else large.push_back(&i);
    }
    // What is drawn, in what order, and which copies at once.
    const auto far = [&](const Item& i) { return gt3r::render::length(Vec3{i.world[12], i.world[13], i.world[14]} - eye); };
    fine_.clear();
    const auto wanted = [&](const Item& i) { return Wanted{&i, fine_[&i] = across(width(i), cuts_.detail), lamps_near({i.world[12], i.world[13], i.world[14]}, i.radius, scene.materials.at(i.material).layers), dry({i.world[12], i.world[13], i.world[14]}, i.radius)}; };
    const bool early = cuts_.nearest_first && cuts_.depth_first;
    rows_ = scene.bones, rows_.resize((rows_.size() + 3) / 4 * 4);
    commands_.assign(std::size_t(std::max(std::abs(cuts_.empty), cuts_.empty_over)), {});
    plan_shadows(scene, resources);
    Plan walls, first, others, over_them;
    {
        std::vector<std::pair<float, const Item*>> solid, open;
        std::vector<Wanted> of[3];
        for (const Item* i : large) {
            const Material& m = scene.materials.at(i->material);
            const auto color = early && i->way == Item::Solid && !m.whole ? resources.texture(m.color) : Resources::Texture{};
            if (early && i->way == Item::Solid && i->fade == 255 && m.past == std::array<float, 4>{} && (color.solid || !color.texture)) solid.emplace_back(far(*i) - i->radius, i);
            else of[1].push_back(wanted(*i));
        }
        std::ranges::stable_sort(solid, {}, &std::pair<float, const Item*>::first); // (parts at the same distance keep their order, whatever else is seen)
        for (const auto& [away, i] : solid) of[0].push_back(wanted(*i));
        if (cuts_.walls > 0) { // (indoors the ground and much else is behind them: lit for nothing)
            std::vector<Wanted> near;
            for (const auto& [away, i] : solid) if (i->radius > 0 && i->radius > cuts_.walls * std::max(away, 0.f)) near.push_back(wanted(*i));
            walls = plan(near, By::Look, scene, resources), work.walls = int(near.size());
        }
        if (!(without & Over)) for (const Item& i : scene.over) { if (const float w = width(i); w > 0 && w < smallest) work.small++; else if (in_view(i) && !out_of_sight(i)) open.emplace_back(i.way == Item::Ghost ? -1e9f : -far(i), &i);
        }
        std::ranges::stable_sort(open, {}, &std::pair<float, const Item*>::first);
        for (const auto& [away, i] : open) of[2].push_back(wanted(*i));
        first = plan(of[0], By::Look, scene, resources), others = plan(of[1], By::Look, scene, resources), over_them = plan(of[2], By::Order, scene, resources);
    }
    std::vector<Stretch> ground_plan;
    if (!(without & Pieces) && !scene.grounds.empty()) {
        std::vector<std::pair<float, const Item*>> pieces; // the nearest first, where they hide each other
        for (const Item& i : scene.grounds) if (in_view(i) && !out_of_sight(i)) pieces.emplace_back(cuts_.nearest_first ? far(i) : 0.f, &i);
        if (cuts_.nearest_first) std::ranges::stable_sort(pieces, {}, &std::pair<float, const Item*>::first);
        std::vector<std::pair<const Item*, int>> all;
        const unsigned layers = scene.materials.at(scene.grounds.front().material).layers;
        for (const auto& [away, i] : pieces) all.emplace_back(i, ground_dark_ && !lamps_near({i->world[12], i->world[13], i->world[14]}, i->radius, layers) ? 1 : 0), all.back().second |= dry({i->world[12], i->world[13], i->world[14]}, i->below > 0 ? i->below : i->radius) ? 2 : 0;
        ground_plan = plan_ground(all, false, resources);
        if (static const bool tell = std::getenv("NMS_GROUND") != nullptr; tell && work_frames_++ % 300 == 5) {
            std::map<int, std::array<double, 4>> by; // by distance, doubling: pieces, triangles, dry ones' triangles, radius
            for (const auto& [i, kind] : all) { auto& b = by[int(std::floor(std::log2(std::max(far(*i) - i->radius, 1.f))))]; b[0]++, b[1] += i->count / 3, b[2] += kind & 2 ? i->count / 3 : 0, b[3] += i->radius; }
            for (const auto& [k, b] : by) std::fprintf(stderr, "ground: from %5d m: %4.0f pieces, %7.0f triangles, %7.0f of them dry; radius %.0f\n", 1 << k, b[0], b[1], b[2], b[3] / b[0]);
        }
    }
    std::vector<Stretch> rock_plan;
    if (!(without & Pieces) && !scene.rocks.empty()) {
        std::vector<std::pair<const Item*, int>> all;
        for (const Item& i : scene.rocks) if (in_view(i) && !out_of_sight(i)) all.emplace_back(&i, false);
        rock_plan = plan_ground(all, true, resources);
    }
    if (!hides()) { if (behind_) behind_->restart(); }
    else if (last_part_.w) { // (of the last frame, and now: in the middle of one the card would wait for it)
        Behind::Eye saw[2]{};
        for (int k = 0; k < eyes_; k++) {
            const auto& v = last_looks_[k].m;
            saw[k] = {last_projection_[k], last_looks_[k], {-(v[0] * v[12] + v[1] * v[13] + v[2] * v[14]), -(v[4] * v[12] + v[5] * v[13] + v[6] * v[14]), -(v[8] * v[12] + v[9] * v[13] + v[10] * v[14])}};
        }
        behind_->make(cmd, depth_, width_, height_, last_part_, saw), work.passes++;
    }
    upload(cmd, rows_there_, std::as_bytes(std::span(rows_)), SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ | SDL_GPU_BUFFERUSAGE_VERTEX), upload(cmd, commands_there_, std::as_bytes(std::span(commands_)), SDL_GPU_BUFFERUSAGE_INDIRECT), upload_particles(cmd, scene, lamps), list_plants(cmd, scene, resources, pixels);
    if (without & Shadows) shadowed_ = false; else draw_shadows(cmd, scene, resources);
    done(cmd, "shadows");
    if (shadowed_) {
        for (std::size_t k = 0; k < 3; k++) light.shadow[k] = Mat4{{0.5f, 0, 0, 0, 0, -0.5f, 0, 0, 0, 0, 1, 0, 0.5f, 0.5f, 0, 1}} * squares_[k];
        const float reach = 1 / scene.cascades.back().view.projection[0];
        const float how[4] = {1, 1.f / float(cuts_.shadow_size), reach, 5};
        std::memcpy(light.shadow_how, how, sizeof how);
    }
    if (sky_is_.nebulae.cloud_color[3] != nebula_of_) nebula_of_ = sky_is_.nebulae.cloud_color[3], nebula_frame_ = 0; // (another system's)
    if (!(without & SkyMaps)) draw_nebulae(cmd, resources, scene.time), draw_clouds(cmd, resources);
    done(cmd, "sky's maps");
    SDL_GPUTexture* const cover = clouded_ ? resources.texture(sky_is_.clouds.pictures[0]).texture : nullptr;
    if (clouded_) {
        const Clouds& c = sky_is_.clouds;
        const auto begin = [](float x) { const double p = double(x) * 8e-5; return float(p - std::floor(p)); };
        light.cloud_x = {c.axis[0][0], c.axis[0][1], c.axis[0][2], begin(c.begins[0])}, light.cloud_z = {c.axis[2][0], c.axis[2][1], c.axis[2][2], begin(c.begins[2])};
        light.cloud_how = {sky_is_.radius + 0.5f * (c.heights[1] + c.heights[2]), c.lighting[0] + c.shape[2], c.how[0], 1};
        for (std::size_t k = 0; k < 3; k++) light.cloud_sun[k] = -(c.light[0] * c.axis[0][k] + c.light[1] * c.axis[1][k] + c.light[2] * c.axis[2][k]);
    }
    light.last_view[0] = last_view_[0], light.last_view[1] = last_view_[1], light.glow_how[0] = glow_->made() && !(without & Glows) ? 1.f : 0.f;
    if (const auto by = carried(scene, eye)) {
        for (std::size_t k = 0; k < 2; k++) for (std::size_t c = 0; c < 4; c++) for (std::size_t r = 0; r < 4; r++) {
            double x = 0;
            for (std::size_t n = 0; n < 4; n++) x += double(last_view_[k].m[4 * n + r]) * (*by)[4 * c + n];
            light.carried_view[k].m[4 * c + r] = float(x);
        }
        light.glow_how[3] = 12 * 12;
    }
    Glow::Turned turned{}; // (in a ship by what is in it: that is the nearest, and its lights glow the most)
    for (std::size_t k = 0; k < std::size_t(eyes_); k++) {
        const View& e = scene.eye(int(k));
        const Mat4& was = light.glow_how[3] > 0 ? light.carried_view[k] : light.last_view[k];
        const auto row = [&](std::size_t r) { return Vec3{e.view[r], e.view[4 + r], e.view[8 + r]}; };
        const Vec3 of[3] = {row(0) * (1 / e.projection[0]), row(1) * (1 / e.projection[5]), row(0) * (e.projection[8] / e.projection[0]) + row(1) * (e.projection[9] / e.projection[5]) - row(2)};
        for (std::size_t c = 0; c < 3; c++) for (int r = 0; r < 3; r++) turned[k][3 * c + std::size_t(r)] = was.at(r == 2 ? 3 : r, 0) * of[c].x + was.at(r == 2 ? 3 : r, 1) * of[c].y + was.at(r == 2 ? 3 : r, 2) * of[c].z;
    }
    if (last_part_.w && !(without & Near) && !cuts_.lean) { // what the last frame's depth says of what is near
        gt3r::render::Occlusion::Eye saw[2]{};
        for (int k = 0; k < eyes_; k++) {
            const auto& l = last_looks_[k].m;
            const auto& s = sun_is_.towards;
            saw[k] = {last_projection_[k], last_looks_[k], {l[0] * s[0] + l[4] * s[1] + l[8] * s[2], l[1] * s[0] + l[5] * s[1] + l[9] * s[2], l[2] * s[0] + l[6] * s[1] + l[10] * s[2]}};
        }
        near_->make(cmd, depth_, surface_, width_, height_, last_part_, saw, {}), work.passes += gt3r::render::Occlusion::kPasses, work.draws += gt3r::render::Occlusion::kPasses;
        light.glow_how[1] = 1;
    }
    if (nook_ && (cuts_.nook <= 0 || without & Near || cuts_.msaa > 1)) nook_->restart();
    else if (nook_ && last_part_.w) {
        Nook::Eye saw[2]{};
        for (int k = 0; k < eyes_; k++) saw[k] = {last_projection_[k], last_looks_[k], {light.up[0], light.up[1], light.up[2]}};
        nook_->make(cmd, depth_, width_, height_, last_part_, saw, cuts_.nook_around, cuts_.nook), work.passes++, work.draws++;
        light.glow_how[1] = cuts_.nook_ground ? 2 : 1;
    }
    done(cmd, "what is near");
    const double sea_high = std::sqrt(std::pow(double(eye.x) - planet.x, 2) + std::pow(double(eye.y) - planet.y, 2) + std::pow(double(eye.z) - planet.z, 2)) - double(light.planet[3]);
    if (const Water& sea = sky_is_.sea; sea.known && sky_is_.known && sky_is_.water[0] > 0 && sea_high < 4000) {
        for (std::size_t k = 0; k < 3; k++) light.sea_lost[k] = sea.absorbs[k] * sea.how[1] + sea.scatters[k];
        light.sea_sent = sea.scatters, light.sea_dims = sea.fades, light.sea_lost[3] = sea.glows[3], light.sea_glows = sea.glows;
        const float down = gt3r::render::dot({light.sun[0], light.sun[1], light.sun[2]}, gt3r::render::normalize(eye - planet)), level = std::sqrt(std::max(1 - down * down, 0.f)) * 0.7518f;
        static const float wide = std::getenv("NMS_CAUSTICS") ? std::stof(std::getenv("NMS_CAUSTICS")) : 12.5f;
        light.sea_how = {1, cuts_.lean && draw_caustics(cmd, resources, scene.time) ? wide : 0.f, std::max(std::sqrt(1 - level * level), 0.1f), float(sea_high)};
        for (std::size_t k = 0; k < 2; k++) {
            auto& to = k ? light.sea_z : light.sea_x;
            to = sky_is_.clouds.axis[2 * k];
            to[3] = float(std::fmod(double(sky_is_.clouds.begins[2 * k]), 12500.0));
        }
        draw_waves(cmd, scene.time, {light.sea_x[0], light.sea_x[1], light.sea_x[2]}, {light.sea_z[0], light.sea_z[1], light.sea_z[2]});
    }
    const std::uint32_t turn = near_frame_++;
    light.glow_how[2] = float(turn % 64);
    light.dots_how[0] = dots & DotsBlue ? 1.f : 0.f;
    if (dots & DotsEvenly) std::fill_n(light.dots_now, 4, golden(turn)), light.dots_how[2] = golden(turn);
    else if (dots & DotsBlue) { if (cuts_.msaa < 2) std::fill_n(light.dots_now, 4, golden(turn % 64, 0.5985)); } // (about what moving the slope comes to)
    else if (cuts_.msaa < 2) light.dots_how[1] = float(turn % 64) * 5.588238f; // (without the upscaler the plain slope stands still)
    last_part_ = part;
    for (int k = 0; k < eyes_; k++) last_projection_[k] = Mat4::from(scene.eye(k).projection), last_looks_[k] = Mat4::from(scene.eye(k).view), last_view_[k] = views.view_proj[k];
    if (air_map_) {
        light.air_at[0] = float(part.x), light.air_at[1] = float(part.y), light.air_at[2] = 1 / float(part.w), light.air_at[3] = 1 / float(part.h);
        make_air(cmd, scene, &light, sizeof light);
    }
    SDL_GPUColorTargetInfo ct[3]{};
    ct[0].texture = color, ct[1].texture = glow_->bright(), ct[2].texture = surface_;
    for (auto& t : ct) t.load_op = SDL_GPU_LOADOP_CLEAR, t.store_op = SDL_GPU_STOREOP_STORE, t.clear_color = {0, 0, 0, 0};
    SDL_GPUDepthStencilTargetInfo dt{};
    dt.texture = depth_, dt.clear_depth = 0, dt.load_op = SDL_GPU_LOADOP_CLEAR, dt.store_op = SDL_GPU_STOREOP_STORE; // (for the particles, and the next frame)
    dt.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE, dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    if (cuts_.msaa > 1) {
        for (int k = 0; k < 2; k++) ct[k].resolve_texture = ct[k].texture, ct[k].texture = samples_[k], ct[k].store_op = SDL_GPU_STOREOP_RESOLVE;
        dt.texture = samples_[2], dt.store_op = SDL_GPU_STOREOP_DONT_CARE;
    }
    if (density_) {
        if (!density_->use(cmd, part, seen, gt3r::render::Fovea::level(cuts_.fovea))) throw std::runtime_error(std::string("the density map: ") + SDL_GetError());
        shaded = density_->share();
    }
    SDL_GPURenderPass* const pass = begin(cmd, ct, cuts_.lean ? 2 : 3, &dt, part);
    work.passes++;
    if (!pass) throw std::runtime_error(std::string("scene pass: ") + SDL_GetError());
    bind_perlin(pass, resources);
    if (many_lit_vert_) {
        const SDL_GPUTextureSamplerBinding of_light[] = {{shadows_, compared_}, {cover ? cover : none_, wrapped_}, {mirrored_, clamped_}, {caustics_map_, wrapped_}, {nook_ ? nook_->picture() : near_->picture(), clamped_}};
        SDL_BindGPUVertexSamplers(pass, 1, of_light, 5), SDL_PushGPUVertexUniformData(cmd, 3, &light, sizeof light);
    }
    const SDL_GPUViewport viewport{float(part.x), float(part.y), float(part.w), float(part.h), 0, 1};
    SDL_SetGPUViewport(pass, &viewport), SDL_SetGPUScissor(pass, &part);
    SDL_PushGPUVertexUniformData(cmd, 0, &frame, sizeof frame);
    push_lamps(cmd, scene, part, lamps);
    SDL_PushGPUFragmentUniformData(cmd, 0, &light, sizeof light);

    const SDL_GPUTextureSamplerBinding last{cuts_.lean ? caustics_map_ : film_, cuts_.lean ? wrapped_ : clamped_}; // (light.glsl's film, or LEAN's caustics)
    const auto bind = [&](const Resources::Texture& a, const Resources::Texture& b, const Resources::Texture& c = {}, const Resources::Texture& d = {}, Uint32 count = 11) {
        const SDL_GPUTextureSamplerBinding t[] = {{a.texture ? a.texture : none_, sampler_}, {b.texture ? b.texture : none_, sampler_}, {sky_map_, clamped_}, {table ? table : no_table_, clamped_}, {air_map_ ? air_map_ : table_over ? table_over : no_table_, clamped_}, {shadows_, compared_}, {cover ? cover : none_, wrapped_}, {mirrored_, clamped_}, {glow_->picture(), clamped_}, {nook_ ? nook_->picture() : near_->picture(), nook_ ? clamped_ : nearest_}, last,
            {c.texture ? c.texture : none_, sampler_}, {d.texture ? d.texture : none_, sampler_}};
        SDL_BindGPUFragmentSamplers(pass, 0, t, count);
    };
    const SDL_GPUTextureSamplerBinding dots_from[] = {{none_, sampler_}, {even_noise_, nearest_}};
    SDL_BindGPUFragmentSamplers(pass, 12, dots_from, 2);
    if (hide_ && hidden.how[0] > 0) {
        SDL_BindGPUGraphicsPipeline(pass, hide_);
        SDL_PushGPUVertexUniformData(cmd, 0, &hidden, sizeof hidden);
        SDL_DrawGPUPrimitives(pass, gt3r::render::Lenses::kOutside, 1, gt3r::render::Lenses::kInside, 0);
        SDL_PushGPUVertexUniformData(cmd, 0, &frame, sizeof frame);
    }
    SDL_GPUGraphicsPipeline* bound = nullptr;
    int rate = 0;
    bool emptied = cuts_.empty == 0;
    const auto coarse = [&](int to) {
#ifdef SDL_GPU_SHADING_RATE
        if (cuts_.msaa > 1) to = 0;
        if (to != rate) SDL_SetGPUShadingRate(pass, to ? 2 : 1, to > 1 ? 2 : 1), rate = to;
#endif
    };
    const auto mesh = [&](const Item& i, const Many* many, Depth when = Depth::Both, const Copies* copies = nullptr, int size = -1) { // size: which of its lists' (list_plants)
        const Listed* const list = size >= 0 ? &listed_.at(&i) : nullptr;
        const int fine = list ? 0 : copies ? copies->across : fine_[&i] = many->seen ? across(many->nearest * pixels, cuts_.detail) : 0;
        const Resources::Simpler s = list ? list->sizes[std::size_t(size)] : fine ? resources.simpler(i, fine) : Resources::Simpler{};
        if (s.known && !s.count) return;
        if (many && (without & PlantsLit && when != Depth::First || (size >= 0 && without & PlantsOf << size) || (without & Grass && scene.materials.at(i.material).ground_tinted()))) return;
        work.simpler += s.known && when != Depth::First ? copies ? int(copies->count) : 1 : 0;
        SDL_GPUBuffer *const vertices = resources.buffer(i.mesh.vertices), *const places = resources.buffer(i.mesh.places), *const indices = s.known ? s.indices : resources.buffer(i.mesh.indices);
        SDL_GPUBuffer* const more[] = {many ? resources.buffer(many->which) : nullptr, list ? lists_ : many ? resources.buffer(many->numbers) : nullptr};
        SDL_GPUBuffer* const arguments = many ? resources.buffer(many->arguments) : nullptr;
        if (!vertices || !places || !indices || !i.count || (many && (!more[0] || !more[1] || !arguments))) { left_out += when != Depth::First; return; }
        const Material& m = scene.materials.at(i.material);
        const auto base = resources.texture(m.color);
        const std::uint32_t lit_by = many ? lamps_near({many->middle[0], many->middle[1], many->middle[2]}, many->reach, m.layers) : copies->lit_by;
        const bool grass = many && m.ground_tinted() && sky_is_.ground.known, meadow = grass && when == Depth::After && i.way == Item::Solid && cuts_.meadow && many_lit_vert_; // (lit at its corners)
        if (SDL_GPUGraphicsPipeline* const p = mesh_pipeline(i.mesh, many ? Kind::Many : i.bone_rows ? Kind::Skinned : Kind::One, when != Depth::First ? 0 : base.texture && !base.solid && !m.whole ? 1 : 2, i.way, when, cuts_.dark && !lit_by, meadow, many ? dry({many->middle[0], many->middle[1], many->middle[2]}, many->reach) : copies->dry); p != bound) SDL_BindGPUGraphicsPipeline(pass, bound = p);
        if (many && when == Depth::After) coarse(meadow ? 0 : cuts_.coarse[0]); // (what is lit at its corners costs as little in each pixel)
        if (when == Depth::First) {
            const SDL_GPUTextureSamplerBinding t{base.texture ? base.texture : none_, sampler_};
            SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
        } else {
            const auto normal = resources.texture(m.normal), masks = resources.texture(m.masks);
            const auto paints = m.painted() ? resources.texture(m.paints) : Resources::Texture{};
            bind(base, normal, masks, paints, paints.texture ? 13 : 12);
            if (i.way == Item::Ghost) {
                const std::array<std::array<float, 4>, 5> ghost{{{m.tint[0], m.tint[1], m.tint[2], base.texture ? 1.f : 0.f}, m.ghost, m.ghost_color, m.ghost_own, {float(width_), float(height_), 1 / float(width_), 1 / float(height_)}}};
                SDL_PushGPUFragmentUniformData(cmd, 1, &ghost, sizeof ghost);
            } else {
            SurfaceBlock surface{};
            surface.kinds[3] = lit_by, surface.kinds[0] = m.layers, surface.kinds[1] = masks.texture ? unsigned(m.through()) : 0, surface.kinds[2] = (masks.texture && m.flags & Material::kMetal ? 1u : 0u) | (many && m.upright() ? 2u : 0u);
            surface.ground[0][3] = m.how[3], surface.ground[1][3] = m.more[3];
            for (std::size_t k = 0; k < 4; k++) surface.tint[k] = m.tint[k] * (k == 3 || i.times[k] == 1 ? i.times[k] : std::pow(std::max(i.times[k], 0.f), 1 / 2.2f));
            surface.how = {m.how[0], m.how[1], m.how[2], m.more[0]}, surface.more[0] = masks.texture ? 1.f : 0.f;
            surface.has[0] = !base.texture ? 0.f : base.drawn ? 2.f : 1.f, surface.has[1] = normal.texture ? 1.f : 0.f, surface.has[2] = i.way != Item::Solid ? 0.f : base.drawn || m.whole ? 0.25f : 1.f;
            surface.more[1] = i.way == Item::Light ? 1.f : i.way == Item::Added ? 2.f : i.way == Item::Through ? 3.f : m.unlit() ? 1.f : 0.f, surface.more[2] = m.slid(light.eye[0][3])[0], surface.more[3] = m.slid(light.eye[0][3])[1];
            surface.has[3] = grass ? 2.f : i.mesh.color_at != ~0u && m.vertex_colors() ? 1.f : 0.f;
            surface.past = m.past, surface.fade[0] = float(i.fade) * 3 / 255 - 2, surface.fade[1] = i.layer, surface.fade[2] = paints.texture ? 1.f : 0.f, surface.paint = i.paint;
            if (grass) for (int k = 0; k < 2; k++) rgb(sky_is_.ground.palette[std::size_t(1 + 2 * k)], surface.ground[k]);
            SDL_PushGPUFragmentUniformData(cmd, 1, &surface, sizeof surface);
            }
        }
        const bool cast = when == Depth::First && copies && !i.bone_rows; // (mesh_pipeline)
        const SDL_GPUBufferBinding there{rows_there_.buffer, 0}, v[] = {{places, 0}, cast ? there : SDL_GPUBufferBinding{vertices, 0}, there}, x{indices, 0};
        SDL_BindGPUVertexBuffers(pass, 0, v, cast || many ? 2 : 3);
        SDL_BindGPUIndexBuffer(pass, &x, i.wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT);
        if (many) {
            const ObjectBlock block{i.world, {many->moved[0], many->moved[1], many->moved[2], grass ? cuts_.grass : 0}, {list ? (list->at + std::uint32_t(size)) * kListed : many->numbers_at / 4, 0, 0, std::bit_cast<std::uint32_t>((cuts_.grass_from > 0 ? cuts_.grass_from : std::max(cuts_.sway, 7.5f)))}, grass ? sky_is_.ground.scales : std::array<float, 4>{}, {m.how[0], m.how[1], m.more[3], m.upright() ? 1.f : 0.f}};
            SDL_PushGPUVertexUniformData(cmd, 1, &block, sizeof block);
            SDL_BindGPUVertexStorageBuffers(pass, 0, more, 2);
            if (list) SDL_DrawGPUIndexedPrimitivesIndirect(pass, plants_there_.buffer, (list->at + std::uint32_t(size)) * 20, 1), work.indirect++;
            else if (s.known) SDL_DrawGPUIndexedPrimitives(pass, s.count, many->seen, s.first, 0, many->first), work.draws++, work.triangles += int(s.count / 3 * many->seen);
            else SDL_DrawGPUIndexedPrimitivesIndirect(pass, arguments, many->arguments_at, 1), work.indirect++, work.triangles += int(i.count / 3 * many->seen);
        } else {
            if (i.bone_rows) SDL_BindGPUVertexStorageBuffers(pass, 0, &rows_there_.buffer, 1);
            const std::uint32_t count = s.known ? s.count : i.count;
            if (!emptied) {
                if (cuts_.empty < 0) SDL_DrawGPUIndexedPrimitivesIndirect(pass, commands_there_.buffer, 0, std::uint32_t(-cuts_.empty));
                else for (int k = 0; k < cuts_.empty; k++) SDL_DrawGPUIndexedPrimitivesIndirect(pass, commands_there_.buffer, 0, 1);
                emptied = true;
            }
            SDL_DrawGPUIndexedPrimitives(pass, count, copies->count, s.first, 0, copies->first), work.draws++, work.triangles += std::uint64_t(count / 3) * copies->count;
        }
        drawn += when == Depth::First ? 0 : copies ? int(copies->count) : 1;
    };
    const bool by_triangle = rated_ && cuts_.edges && cuts_.msaa < 2;
    const auto ground = [&] {
        if (without & Pieces) return;
        if (!sky_is_.ground.known) { left_out += int(scene.grounds.size()); return; }
        TilesBlock tiles{};
        tiles.whole[0] = 1 - std::clamp((sky_is_.ground.distance - 2000) / 2000, 0.f, 1.f);
        std::memcpy(tiles.average, sky_is_.ground.average.data(), sizeof tiles.average), std::memcpy(tiles.palette, sky_is_.ground.palette.data(), sizeof tiles.palette);
        for (std::uint32_t t = 0; t < 46; t++) { // (as ground.frag's pictures() and shape_of() have it)
            const std::uint32_t k = t % 23, of[4] = {k, k >= 16 ? k : k + 2, k >= 20 ? k : k + 1, k >= 20 ? k : k >= 16 ? k + 1 : k + 3};
            for (std::size_t p = 0; p < 4; p++) {
                const std::uint32_t q = std::min(of[p] + (k < 16 && t >= 23 ? 8u : 0u), 22u);
                tiles.heights[t][p] = std::clamp((heights_[q] + tiles.palette[q][3] - 0.5f) * std::max(tiles.average[q][3] + 1, 0.f) + 0.5f, 0.f, 1.f);
            }
        }
        tiles.layers[0] = scene.grounds.empty() ? 3 : scene.materials.at(scene.grounds.front().material).layers;
        tiles.layers[1] = lamps_near({}, 0, tiles.layers[0]);
        SDL_PushGPUFragmentUniformData(cmd, 1, &tiles, sizeof tiles);
        SDL_GPUGraphicsPipeline* now = nullptr;
        Address last = 0;
        const GroundBlock block{{sky_is_.ground.planet[0], sky_is_.ground.planet[1], sky_is_.ground.planet[2], by_triangle ? float(cuts_.coarse[1]) : 0.f}, sky_is_.ground.scales};
        SDL_PushGPUVertexUniformData(cmd, 1, &block, sizeof block);
        for (const Stretch& p : ground_plan) {
            SDL_GPUGraphicsPipeline* const kind = p.kind & 2 ? ground_dry_[p.kind & 1] : p.kind ? ground_dark_ : ground_;
            if (kind != now) SDL_BindGPUGraphicsPipeline(pass, now = kind);
            if (p.item->material != last) {
                const Material& m = scene.materials.at(p.item->material);
                bind(resources.texture(m.color), resources.texture(m.substance), resources.texture(m.normal), resources.texture(m.substance_normal), 13), last = p.item->material;
            }
            draw_ground(pass, p, resources);
            drawn += int(p.count);
        }
    };
    const auto rocks = [&] {
        if (rock_plan.empty() || !scene.rock.known) { left_out += int(rock_plan.size()); return; }
        const Material& m = scene.materials.at(scene.rocks.front().material);
        const RockBlock color{scene.rock.average[0], scene.rock.palette[0], {m.layers, lamps_near({}, 0, m.layers), 0, 0}};
        SDL_PushGPUFragmentUniformData(cmd, 1, &color, sizeof color);
        SDL_BindGPUGraphicsPipeline(pass, rocks_);
        bind(resources.texture(m.color), {}, resources.texture(m.normal), {}, 13);
        for (const Stretch& p : rock_plan) draw_ground(pass, p, resources), drawn += int(p.count);
    };
    const auto cards = [&] {
        SDL_GPUGraphicsPipeline* now = nullptr;
        for (const Many& i : scene.cards) {
            const Material& m = scene.materials.at(i.item.material);
            const auto color = resources.texture(m.color), normal = resources.texture(m.normal);
            SDL_GPUBuffer *const more[] = {resources.buffer(i.which), resources.buffer(i.numbers)}, *const arguments = resources.buffer(i.arguments);
            if (!color.texture || !normal.texture || !more[0] || !more[1] || !arguments) { left_out++; continue; }
            if (!now) SDL_BindGPUGraphicsPipeline(pass, now = cards_);
            bind(color, normal, resources.texture(m.masks), {}, 12);
            const struct { float how[4]; std::uint32_t lamps_on[4]; } card{{1 / std::abs(m.card[3]), 0, 0, 0}, {m.layers, 0, 0, 0}};
            SDL_PushGPUFragmentUniformData(cmd, 1, &card, sizeof card);
            const ObjectBlock block{i.item.world, {i.moved[0], i.moved[1], i.moved[2], 0}, {i.numbers_at / 4, 0, 0, 0}, m.card};
            SDL_PushGPUVertexUniformData(cmd, 1, &block, sizeof block);
            SDL_BindGPUVertexStorageBuffers(pass, 0, more, 2);
            SDL_DrawGPUPrimitivesIndirect(pass, arguments, i.arguments_at, 1), work.indirect++, drawn++; // (for a draw with indices: its first four numbers do as well)
        }
    };
    if (!(without & Meshes)) for (const Copies& c : walls) mesh(*c.item, nullptr, Depth::First, &c);
    if (early) coarse(by_triangle ? 0 : cuts_.coarse[1]), ground();
    coarse(cuts_.coarse[2]);
    if (!(without & Meshes)) for (const Copies& c : first) mesh(*c.item, nullptr, Depth::Once, &c);
    for (const Depth when : {Depth::First, Depth::After}) {
        if (when == Depth::First && !cuts_.depth_first) continue;
        const Depth now = cuts_.depth_first ? when : Depth::Both;
        coarse(when == Depth::First ? 0 : cuts_.coarse[2]);
        if (!(without & Meshes)) for (const Copies& c : others) if (c.item->way == Item::Solid || when == Depth::After) mesh(*c.item, nullptr, c.item->way == Item::Solid ? now : Depth::Both, &c);
        coarse(when == Depth::First ? 0 : cuts_.coarse[0]);
        if (!(without & Plants)) for (const Many& i : scene.many) {
            if (!listed_.contains(&i.item)) { mesh(i.item, &i, now); continue; }
            for (int k = 0; k < std::min(cuts_.lists, int(kSizes)); k++) mesh(i.item, &i, now, nullptr, k);
        }
        coarse(0); // (the far ones once, behind the others: with their holes, that are as fine as what is drawn at once)
        if (when == Depth::After && !(without & Plants)) for (const Many& i : scene.many) if (listed_.contains(&i.item)) for (int k = cuts_.lists; k < int(kSizes); k++) mesh(i.item, &i, Depth::Both, nullptr, k);
    }
    if (!early) coarse(by_triangle ? 0 : cuts_.coarse[1]), ground();
    coarse(cuts_.coarse[1]);
    rocks();
    coarse(0);
    if (!(without & (Plants | Cards))) cards();
    // Planets seen from afar: behind all that is near, before space; then their air, over it.
    std::vector<std::pair<BallBlock, GlobeBlock>> far_off;
    std::array<SunBlock, 3> suns{};
    const int sun_count = suns_of(sky_is_, suns);
    if (!(without & Heaven)) {
        const Vec3 from = (views.eye[0] + views.eye[eyes_ - 1]) * 0.5f;
        const float out = above_air(sky_is_, eye_), pixel = 1.5f / (std::abs(scene.view.projection[5]) * float(part.h));
        std::vector<const Globe*> order;
        for (const Globe& g : globes) if (g.radius > 0) order.push_back(&g);
        const auto away = [&](const Globe* g) { return gt3r::render::length(Vec3{g->at[0], g->at[1], g->at[2]} - from) - g->radius; };
        std::sort(order.begin(), order.end(), [&](const Globe* a, const Globe* b) { return away(a) > away(b); });
        for (const Globe* const g : order) {
            const float high = away(g), own = std::clamp((high - 2000) / 1500, 0.f, 1.f), far = std::clamp((high - 5e4f) / 1e5f, 0.f, 1.f), farther = std::clamp((high - 3e5f) / 6e5f, 0.f, 1.f);
            const bool nearest = std::hypot(g->at[0] - sky_is_.planet[0], g->at[1] - sky_is_.planet[1], g->at[2] - sky_is_.planet[2]) < g->radius * 0.1f;
            auto& [ball, b] = far_off.emplace_back();
            set(ball.at, {g->at[0], g->at[1], g->at[2]}, g->radius), set(ball.how, {1, 0, pixel}, 0), set(b.at, {g->at[0], g->at[1], g->at[2]}, g->radius);
            const auto& lit = sun_is_.towards;
            const bool other = lit[0] * lit[0] + lit[1] * lit[1] + lit[2] * lit[2] > 0.5f;
            set(b.to_sun, other ? Vec3{lit[0], lit[1], lit[2]} : Vec3{sky_is_.sun[0], sky_is_.sun[1], sky_is_.sun[2]}, g->strength), set(b.sun_at, {sky_is_.sun[0], sky_is_.sun[1], sky_is_.sun[2]}, out);
            set(b.air, {std::lerp(std::lerp(1.08f, 1.03f, own), 1.01f, far), std::max(std::lerp(g->air[0], g->air[1], farther), 1e-3f) / 12.5f, g->air[2]}, g->air[3]);
            b.upper = g->upper, b.upper_how = g->upper_how, b.color = g->color, b.solar = g->solar, b.horizon = g->horizon, b.gradient = g->gradient, b.average = g->average, b.palette = g->palette;
            b.sea = g->sea, b.cloud = g->cloud, b.cloud_power = g->cloud_power, b.cloud_color = g->cloud_color, b.cloud_color[3] = std::numbers::pi_v<float> / std::max(sun_is_.strength, 1e-3f), b.flow = g->flow, b.rim = g->rim;
            std::copy_n(suns[0].aside, 4, b.space[0]), std::copy_n(suns[0].toward, 4, b.space[1]), std::copy_n(suns[0].away, 4, b.space[2]), std::copy_n(suns[0].shine, 4, b.sun_shine), b.sun_shine[3] = suns[0].to[3];
            b.space[1][3] = sky_is_.space[1][3];
            set(b.how, {g->gas ? 1.f : 0.f, nearest ? out : 1.f, nearest ? 1.f : 0.f}, nearest ? g->fog[2] * std::clamp((high - 1e4f) / 1e4f, 0.f, 1.f) : g->fog[2]);
            Resources::Texture t[5];
            for (std::size_t k = 0; k < 3; k++) t[k] = resources.texture(g->gas ? g->bands[k] : g->pictures[k]);
            for (std::size_t k = 3; k < 5; k++) t[k] = resources.texture(g->pictures[k]);
            if (!t[0].texture || !t[1].texture || !t[2].texture || !t[3].texture || !t[4].texture) { left_out++; continue; }
            SDL_BindGPUGraphicsPipeline(pass, globe_);
            bind(t[0], t[1], {}, {}, 9);
            const SDL_GPUTextureSamplerBinding more[] = {{t[2].texture, sampler_}, last, {t[3].texture, sampler_}, {t[4].texture, sampler_}};
            SDL_BindGPUFragmentSamplers(pass, 9, more, 4);
            SDL_PushGPUVertexUniformData(cmd, 1, &ball, sizeof ball), SDL_PushGPUFragmentUniformData(cmd, 1, &b, sizeof b);
            SDL_DrawGPUPrimitives(pass, 96, 1, 0, 0), work.draws++, work.triangles += 32, drawn++;
        }
    }
    // What shaders/heaven.glsl reads.
    SDL_GPUTexture *const high = clouded_ ? resources.texture(sky_is_.clouds.pictures[3]).texture : nullptr, *const around = clouded_ ? resources.texture(sky_is_.clouds.pictures[2]).texture : nullptr;
    const SDL_GPUTextureSamplerBinding heaven_maps[] = {{cloud_shown_[cloud_from_], clamped_}, {nebula_map_, clamped_}}, heaven_more[] = {{cloud_shown_[1 - cloud_from_], clamped_}, {high ? high : none_, wrapped_}, {around ? around : none_, clamped_}};
    SpaceBlock space{{}, {}, sky_is_.clouds.axis, {}, {}, {}, {}, {}, {}, {}, {}};
    std::copy(suns.begin(), suns.end(), space.suns);
    for (std::size_t k = 0; k < 3; k++) {
        const auto& f = sky_is_.nebulae.frame[k];
        const Vec3 a = gt3r::render::normalize({f[0], f[1], f[2]});
        space.far[k] = {a.x, a.y, a.z, nebula_frame_ ? 1.f : 0.f};
    }
    space.cloud_axis[0][3] = clouded_ ? kCloudReach : 0, space.cloud_axis[1][3] = cloud_frame_ < 8 ? 1 : float((cloud_frame_ - 8) % kCloudStrips) / kCloudStrips;
    if (const Clouds& c = sky_is_.clouds; clouded_) {
        const auto part = [](double x) { x *= 8e-5; return float(x - std::floor(x)); };
        space.cloud_now = {c.eye[1], sky_is_.radius + c.heights[1] * 0.7f + c.heights[2] * 0.3f};
        space.cloud_then[0] = cloud_then(cloud_now_, cloud_shown_at_[cloud_from_]), space.cloud_then[1] = cloud_then(cloud_now_, cloud_shown_at_[1 - cloud_from_]);
        space.high_light = c.light, space.high_sun = c.sun_color, space.high_base = c.base_color;
        for (float& v : space.high_base) v *= 0.5f;
        space.high_how = {sky_is_.radius + c.heights[3], c.shape[3], c.detail[3], c.how[0]}, space.high_at = {part(cloud_rest_.x), part(cloud_rest_.z), sky_is_.radius};
    }
    const float larger = std::clamp(1080.f / float(part.h), 0.5f, 2.f); // (stars, where a pixel is wider)
    set(space.how, {0.5f / (larger * larger), std::max(sky_is_.space[1][3], 1e-3f), float(sun_count)}, 0);
    const auto heavens = [&] { SDL_BindGPUFragmentSamplers(pass, 0, heaven_maps, 2), SDL_BindGPUFragmentSamplers(pass, 11, heaven_more, 3), SDL_PushGPUFragmentUniformData(cmd, 1, &space, sizeof space); };
    if (sky_is_.known && !(without & Heaven)) { // last: only where nothing stands before it
        CornersBlock corners{};
        const auto row = [](const View& v, std::size_t r) { return Vec3{v.view[r], v.view[4 + r], v.view[8 + r]}; };
        for (int k = 0; k < eyes_; k++) {
            const View& v = scene.eye(k);
            const Vec3 right = row(v, 0), top = row(v, 1);
            set(corners.middle[k], right * (v.projection[8] / v.projection[0]) + top * (v.projection[9] / v.projection[5]) - row(v, 2), 0);
            set(corners.right[k], right * (1 / v.projection[0]), 0), set(corners.top[k], top * (1 / v.projection[5]), 0);
        }
        SDL_BindGPUGraphicsPipeline(pass, sky_);
        bind({}, {});
        heavens();
        SDL_PushGPUVertexUniformData(cmd, 1, &corners, sizeof corners);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0), work.draws++;
        if (SDL_GPUBuffer* const places = starry_ && scene.stars.places && scene.stars.side && scene.stars.side * 20 <= scene.stars.count ? resources.buffer(scene.stars.places) : nullptr) {
            StarsBlock b{scene.stars.turned, {larger, float(part.h) / float(part.w), std::max(1.f, float(part.h) / 1080), light.eye[0][3]}};
            SDL_BindGPUGraphicsPipeline(pass, stars_);
            SDL_PushGPUVertexUniformData(cmd, 1, &b, sizeof b);
            // (All twenty sides in one draw: with one for each side in view, the headset's driver lost some of them in the right eye, others in each frame.)
            const SDL_GPUBufferBinding from{places, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &from, 1);
            SDL_DrawGPUPrimitives(pass, 6, scene.stars.side * 20, 0, 0), work.draws++, work.triangles += 40 * scene.stars.side;
            for (const Stars& n : scene.neighbors) if (const SDL_GPUBufferBinding from{resources.buffer(n.places), 0}; from.buffer) {
                b.turned = n.turned;
                SDL_PushGPUVertexUniformData(cmd, 1, &b, sizeof b);
                SDL_BindGPUVertexBuffers(pass, 0, &from, 1);
                SDL_DrawGPUPrimitives(pass, 6, n.count, 0, 0), work.draws++;
            }
        }
        if (clouded_) for (const auto& [ball, b] : far_off) if (b.how[2] <= 0) { // the clouds here go before the planets there
            SDL_BindGPUGraphicsPipeline(pass, clouds_over_);
            bind({}, {});
            SDL_BindGPUFragmentSamplers(pass, 0, heaven_maps, 2), SDL_BindGPUFragmentSamplers(pass, 11, heaven_more, 3);
            SDL_PushGPUVertexUniformData(cmd, 1, &ball, sizeof ball);
            SDL_DrawGPUPrimitives(pass, 96, 1, 0, 0), work.draws++, work.triangles += 32;
        }
        for (auto& [ball, b] : far_off) if (b.how[1] > 0) {
            SDL_BindGPUGraphicsPipeline(pass, globe_air_);
            bind({}, {});
            ball.how[0] = b.air[0], ball.how[1] = 1;
            SDL_PushGPUVertexUniformData(cmd, 1, &ball, sizeof ball), SDL_PushGPUFragmentUniformData(cmd, 1, &b, sizeof b);
            SDL_DrawGPUPrimitives(pass, 96, 1, 0, 0), work.draws++, work.triangles += 32;
        }
        for (const Ring& r : rings) {
            RingPlaceBlock place{};
            RingBlock b{{}, {}, {}, r.size, r.how, {r.color[0], r.color[1]}, {}};
            set(place.at, {r.at[0], r.at[1], r.at[2]}, 0), set(place.up, {r.up[0], r.up[1], r.up[2]}, 0), set(place.size, {r.size[0], r.size[1], 0}, 0);
            set(b.at, {r.at[0], r.at[1], r.at[2]}, r.radius), set(b.axis, {r.up[0], r.up[1], r.up[2]}, 0), set(b.to_sun, {sky_is_.sun[0], sky_is_.sun[1], sky_is_.sun[2]}, 0);
            const Vec3 to = gt3r::render::normalize(Vec3{r.at[0], r.at[1], r.at[2]} - eye), towards{suns[0].to[0], suns[0].to[1], suns[0].to[2]};
            const float c = gt3r::render::dot(to, towards), share = std::pow(std::abs(c), std::max(sky_is_.space[1][3], 1e-3f));
            for (int k = 0; k < 3; k++) b.space[k] = std::lerp(suns[0].aside[k], c > 0 ? suns[0].toward[k] : suns[0].away[k], share);
            b.space[3] = 0.6f; // (as of a planet that far: Globe::fog)
            SDL_BindGPUGraphicsPipeline(pass, rings_);
            bind({}, {});
            SDL_PushGPUVertexUniformData(cmd, 1, &place, sizeof place), SDL_PushGPUFragmentUniformData(cmd, 1, &b, sizeof b);
            SDL_DrawGPUPrimitives(pass, 576, 1, 0, 0), work.draws++, work.triangles += 192;
        }
    }
    if (light.sea_how[0] > 0) { // (after all that is solid, before what is laid over it)
        const double high = sea_high, radius = light.planet[3], far = std::acos(std::min(radius / (radius + std::max(high, 2.0)), 1.0)) * radius * 1.02 + 50;
        const Vec3 up = gt3r::render::normalize(eye - planet), side = gt3r::render::normalize(std::abs(up.x) < 0.7f ? Vec3{1, 0, 0} - up * up.x : Vec3{0, 1, 0} - up * up.y);
        const Vec3 along{up.y * side.z - up.z * side.y, up.z * side.x - up.x * side.z, up.x * side.y - up.y * side.x};
        SeaBlock b{};
        set(b.under, eye - up * float(high), float(radius)), set(b.aside, along, 0), set(b.ahead, side, 0);
        b.rings[0] = std::clamp(float(std::abs(high)) * 0.25f, 0.25f, 200.f), b.rings[1] = kSeaRings, b.rings[2] = float(far), b.rings[3] = kSeaAround;
        SDL_PushGPUVertexUniformData(cmd, 1, &b, sizeof b);
        for (SDL_GPUGraphicsPipeline* const p : {sea_mark_, sea_}) {
            SDL_BindGPUGraphicsPipeline(pass, p);
            const SDL_GPUTextureSamplerBinding waves{waves_map_, wrapped_};
            if (p == sea_) heavens(), SDL_BindGPUFragmentSamplers(pass, 14, &waves, 1);
            SDL_DrawGPUPrimitives(pass, 6 * kSeaRings * kSeaAround, 1, 0, 0), work.draws++, work.triangles += 2 * kSeaRings * kSeaAround;
        }
    }
    bound = nullptr;
    if (std::ranges::any_of(over_them, [](const Copies& c) { return c.item->way == Item::Ghost; })) { // (only what is in front of them shows)
        SDL_SetGPUBlendConstants(pass, {0, 0, 0, -1e-4f});
        for (const Depth when : {Depth::First, Depth::After}) for (const Copies& c : over_them) if (c.item->way == Item::Ghost) mesh(*c.item, nullptr, when, &c);
    }
    for (const Copies& c : over_them) if (c.item->way < Item::Ghost) mesh(*c.item, nullptr, Depth::Both, &c);
    SDL_EndGPURenderPass(pass);
    if (cuts_.msaa > 1) {
        dt.texture = depth_, dt.load_op = SDL_GPU_LOADOP_DONT_CARE, dt.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* const flat = begin(cmd, nullptr, 0, &dt, part);
        if (!flat) throw std::runtime_error(std::string("the samples' depth: ") + SDL_GetError());
        SDL_SetGPUViewport(flat, &viewport), SDL_SetGPUScissor(flat, &part);
        const SDL_GPUTextureSamplerBinding from{color, nearest_};
        SDL_BindGPUGraphicsPipeline(flat, unsampled_), SDL_BindGPUFragmentSamplers(flat, 0, &from, 1);
        SDL_DrawGPUPrimitives(flat, 3, 1, 0, 0);
        SDL_EndGPURenderPass(flat), work.passes++, work.draws++;
    }
    done(cmd, "the scene");
    {
        const SDL_GPUTextureSamplerBinding maps[11] = {{none_, sampler_}, {none_, sampler_}, {sky_map_, clamped_}, {own_table ? own_table : no_table_, clamped_}, {own_over ? own_over : no_table_, clamped_}, {shadows_, compared_}, {cover ? cover : none_, wrapped_}, {mirrored_, clamped_}, {glow_->picture(), clamped_}, {nook_ ? nook_->picture() : near_->picture(), nook_ ? clamped_ : nearest_}, {film_, clamped_}};
        draw_around(scene, resources, &light, sizeof light, maps), weigh_ground(scene, resources);
    }
    if (part_done) { // (another command buffer may know none of it)
        SDL_PushGPUVertexUniformData(cmd, 0, &frame, sizeof frame), SDL_PushGPUFragmentUniformData(cmd, 0, &light, sizeof light);
        push_lamps(cmd, scene, part, lamps);
    }
    if (!(without & Particles)) draw_particles(cmd, scene, resources, color, part, over_them, [&](SDL_GPURenderPass* over_it, const Resources::Texture& picture) {
        const SDL_GPUTextureSamplerBinding t[] = {{picture.texture, sampler_}, {depth_, clamped_}, {sky_map_, clamped_}, {table ? table : no_table_, clamped_}, {air_map_ ? air_map_ : table_over ? table_over : no_table_, clamped_}, {shadows_, compared_}, {cover ? cover : none_, wrapped_}, {mirrored_, clamped_}, {glow_->picture(), clamped_}, {nook_ ? nook_->picture() : near_->picture(), nook_ ? clamped_ : nearest_}, last};
        SDL_BindGPUFragmentSamplers(over_it, 0, t, 11);
    });
    done(cmd, "particles");
    if (!(without & Glows)) glow_->make(cmd, part, turned, cuts_.glow), work.passes += Glow::passes(cuts_.glow), work.draws += Glow::passes(cuts_.glow);
    done(cmd, "glow");
}

SDL_GPUGraphicsPipeline* SceneRenderer::mover_pipeline(const Mesh& mesh, bool skinned, bool many) {
    SDL_GPUGraphicsPipeline*& p = movers_[{mesh.stride, skinned ? mesh.joints_at : 0, skinned ? mesh.weights_at : 0, skinned, many}];
    if (p) return p;
    const std::uint64_t since = SDL_GetTicksNS();
    const SDL_GPUVertexBufferDescription buffers[] = {{0, 16, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0}, {1, mesh.stride, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0}};
    const SDL_GPUVertexAttribute attributes[] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 0}, {4, 1, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4, mesh.joints_at}, {5, 1, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, mesh.weights_at}};
    using gt3r::render::Temporal;
    p = make(many ? mover_many_vert_ : skinned ? mover_skinned_vert_ : mover_vert_, mover_frag_, {buffers, 2, attributes, skinned ? 3u : 1u}, Temporal::kMoved, Temporal::kMovedDepth);
    needed(mesh, 1u << 31 | std::uint32_t(skinned) | std::uint32_t(many) << 1, since);
    return p;
}

void SceneRenderer::shifted(const Vec3& by) {
    const Mat4 back = gt3r::render::translate({-by.x, -by.y, -by.z});
    for (int k = 0; k < eyes_; k++) last_view_[k] = last_view_[k] * back, last_looks_[k] = last_looks_[k] * back;
    if (nook_) nook_->shifted(back);
    if (behind_) behind_->shifted(back);
    for (Mat4& s : squares_) s = s * back; // (those that are not drawn anew in this frame)
}

void SceneRenderer::movers(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, gt3r::render::Temporal& temporal, const EyeViews& views) {
    std::vector<const Item*> all;
    const auto left_out_too = [&](const Item& i) { return without & Player && gt3r::render::length(Vec3{i.world[12], i.world[13], i.world[14]} - views.eye[0]) < 6; }; // (as draw() has it)
    for (const Item& i : scene.meshes) if (i.count && fine_.contains(&i) && moved(i, scene) && !left_out_too(i) && resources.buffer(i.mesh.vertices) && resources.buffer(i.mesh.places) && resources.buffer(i.mesh.indices)) all.push_back(&i);
    moving = int(all.size());
    const float sway = cuts_.sway;
    const bool sways = sway > 0 && !(without & Plants) && !scene.many.empty();
    if (all.empty() && !sways) return;
    work.passes += 2;
    temporal.by_cells = cuts_.moving_parts;
    temporal.movers(cmd, views, [&](SDL_GPURenderPass* pass, const EyeViews& now, const EyeViews& last) {
        const MoverViews both{{now.view_proj[0], now.view_proj[1]}, {last.view_proj[0], last.view_proj[1]}};
        SDL_PushGPUVertexUniformData(cmd, 0, &both, sizeof both);
        SDL_GPUGraphicsPipeline* bound = nullptr;
        for (const Item* i : all) {
            if (SDL_GPUGraphicsPipeline* const p = mover_pipeline(i->mesh, i->bone_rows); p != bound) SDL_BindGPUGraphicsPipeline(pass, bound = p);
            const MoverBlock block{i->world, i->was, {i->bones, i->bones + i->bone_rows, 0, 0}};
            SDL_PushGPUVertexUniformData(cmd, 1, &block, sizeof block);
            if (i->bone_rows) SDL_BindGPUVertexStorageBuffers(pass, 0, &rows_there_.buffer, 1);
            const SDL_GPUBufferBinding v[] = {{resources.buffer(i->mesh.places), 0}, {resources.buffer(i->mesh.vertices), 0}};
            // (The very triangles that were drawn: else their depths are not the frame's, and what moves is not found again.)
            const int fine = fine_.at(i);
            const Resources::Simpler s = fine ? resources.simpler(*i, fine) : Resources::Simpler{};
            if (s.known && !s.count) continue;
            const std::uint32_t count = s.known ? s.count : i->count;
            const SDL_GPUBufferBinding x{s.known ? s.indices : resources.buffer(i->mesh.indices), 0};
            SDL_BindGPUVertexBuffers(pass, 0, v, 2);
            SDL_BindGPUIndexBuffer(pass, &x, i->wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT);
            SDL_DrawGPUIndexedPrimitives(pass, count, 1, s.first, 0, 0), work.draws++, work.triangles += count / 3;
        }
        if (sways) for (const Many& m : scene.many) { // (which of them are near, and lean otherwise than in the last frame, only the card knows)
            if (const auto l = listed_.find(&m.item); l != listed_.end()) {
                SDL_GPUBuffer *const places = resources.buffer(m.item.mesh.places), *const whole = resources.buffer(m.item.mesh.indices), *const more[] = {resources.buffer(m.which), lists_};
                if (!places || !whole || !more[0]) continue;
                if (SDL_GPUGraphicsPipeline* const p = mover_pipeline(m.item.mesh, false, true); p != bound) SDL_BindGPUGraphicsPipeline(pass, bound = p);
                SDL_BindGPUVertexStorageBuffers(pass, 0, more, 2);
                const SDL_GPUBufferBinding v{places, 0};
                SDL_BindGPUVertexBuffers(pass, 0, &v, 1);
                for (std::uint32_t k = 0; k < kSizes; k++) {
                    const Resources::Simpler& s = l->second.sizes[k];
                    if (s.known && !s.count) continue;
                    const std::uint32_t at = l->second.at + kSizes + k;
                    const MoverBlock block{m.item.world, {m.moved[0], m.moved[1], m.moved[2], 1e9f}, {at * kListed, 0, 0, 0}};
                    SDL_PushGPUVertexUniformData(cmd, 1, &block, sizeof block);
                    const SDL_GPUBufferBinding x{s.known ? s.indices : whole, 0};
                    SDL_BindGPUIndexBuffer(pass, &x, m.item.wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT);
                    SDL_DrawGPUIndexedPrimitivesIndirect(pass, plants_there_.buffer, at * 20, 1), work.indirect++;
                }
                continue;
            }
            SDL_GPUBuffer* const more[] = {resources.buffer(m.which), resources.buffer(m.numbers)};
            const auto f = fine_.find(&m.item);
            const Resources::Simpler s = f != fine_.end() && f->second ? resources.simpler(m.item, f->second) : Resources::Simpler{};
            // (`nearest` is how large it looks: none is nearer than half of `widest` over that, as they differ up to twofold in size)
            if ((s.known && !s.count) || (m.seen && m.nearest > 0 && m.widest > m.nearest * 2 * sway)) continue;
            SDL_GPUBuffer *const places = resources.buffer(m.item.mesh.places), *const indices = s.known ? s.indices : resources.buffer(m.item.mesh.indices), *const arguments = resources.buffer(m.arguments);
            if (!m.item.count || !more[0] || !more[1] || !places || !indices || !arguments) continue;
            if (SDL_GPUGraphicsPipeline* const p = mover_pipeline(m.item.mesh, false, true); p != bound) SDL_BindGPUGraphicsPipeline(pass, bound = p);
            const MoverBlock block{m.item.world, {m.moved[0], m.moved[1], m.moved[2], sway}, {m.numbers_at / 4, 0, 0, 0}};
            SDL_PushGPUVertexUniformData(cmd, 1, &block, sizeof block);
            SDL_BindGPUVertexStorageBuffers(pass, 0, more, 2);
            const SDL_GPUBufferBinding v{places, 0}, x{indices, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &v, 1);
            SDL_BindGPUIndexBuffer(pass, &x, m.item.wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT);
            if (s.known) SDL_DrawGPUIndexedPrimitives(pass, s.count, m.seen, s.first, 0, m.first), work.draws++, work.triangles += int(s.count / 3 * m.seen);
            else SDL_DrawGPUIndexedPrimitivesIndirect(pass, arguments, m.arguments_at, 1), work.indirect++;
        }
    });
}

} // namespace nms
