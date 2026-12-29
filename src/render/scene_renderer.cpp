#include "render/scene_renderer.h"

#include "render/gpu_context.h"
#include "render/shaders/compiled/ground_frag.h"
#include "render/shaders/compiled/ground_vert.h"
#include "render/shaders/compiled/mesh_frag.h"
#include "render/shaders/compiled/mesh_vert.h"
#include "render/shaders/compiled/mesh_vert_many.h"
#include "render/shaders/compiled/mesh_vert_skinned.h"
#include "render/shaders/compiled/sky_frag.h"
#include "render/shaders/compiled/sky_vert.h"
#include "render/temporal.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace nms {
namespace {

using gt3r::render::EyeViews;
using gt3r::render::Mat4;
using gt3r::render::Vec3;
constexpr SDL_GPUTextureFormat kDepth = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;

struct FrameBlock { Mat4 view_proj; float eye[4]; };
struct LightBlock { float sun[4], sun_color[4], up[4], eye[4], forward[4]; std::array<std::array<float, 4>, 3> ambient; std::array<float, 4> fog, fog_color, low, low_color; float planet[4], tables[4]; };
struct SpaceBlock { float to_sun[4]; std::array<std::array<float, 4>, 2> space; };
struct CornersBlock { float middle[4], right[4], top[4]; };
struct ObjectBlock { std::array<float, 16> world; float moved[4]; std::uint32_t first[4]; std::array<float, 4> scales; };
struct SurfaceBlock { float tint[4], has[4], ground[2][4]; };
struct PlanetBlock { float planet[4], average[23][4], palette[23][4]; };

template <size_t N> SDL_GPUShader* shader(gt3r::render::GpuContext& gpu, const unsigned char (&spv)[N], bool vertex, Uint32 buffers = 0) {
    SDL_GPUShader* const s = gpu.create_shader({spv, N, nullptr, nullptr, nullptr, nullptr}, vertex, vertex ? 0 : 5, 2, buffers);
    if (!s) throw std::runtime_error(std::string("shader: ") + SDL_GetError());
    return s;
}

void rgb(const std::array<float, 4>& hsv, float (&to)[4]) {
    for (int c = 0; c < 3; c++) {
        const float h = hsv[0] + (c == 0 ? 1.f : c == 1 ? 2.f / 3 : 1.f / 3), t = std::clamp(std::abs((h - std::floor(h)) * 6 - 3) - 1, 0.f, 1.f);
        to[c] = hsv[2] * (1 + (t - 1) * hsv[1]);
    }
}
void set(float (&to)[4], const Vec3& v, float w) { to[0] = v.x, to[1] = v.y, to[2] = v.z, to[3] = w; }

} // namespace

SceneRenderer::SceneRenderer(gt3r::render::GpuContext& gpu, SDL_GPUTextureFormat color, int width, int height) : gpu_(gpu), device_(gpu.device()), format_(color) {
    mesh_vert_ = shader(gpu, mesh_vert_spv, true), many_vert_ = shader(gpu, mesh_vert_many_spv, true, 2), skinned_vert_ = shader(gpu, mesh_vert_skinned_spv, true, 1), mesh_frag_ = shader(gpu, mesh_frag_spv, false);
    ground_vert_ = shader(gpu, ground_vert_spv, true), ground_frag_ = shader(gpu, ground_frag_spv, false);
    sky_vert_ = shader(gpu, sky_vert_spv, true), sky_frag_ = shader(gpu, sky_frag_spv, false), sky_ = make(sky_vert_, sky_frag_, {});
    const SDL_GPUVertexBufferDescription buffer{0, 24, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
    const SDL_GPUVertexAttribute attributes[] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 0}, {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 8}, {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 16}};
    ground_ = make(ground_vert_, ground_frag_, {&buffer, 1, attributes, 3});

    SDL_GPUTextureCreateInfo t{SDL_GPU_TEXTURETYPE_2D, kDepth, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, Uint32(width), Uint32(height), 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    depth_ = SDL_CreateGPUTexture(device_, &t);
    t = {SDL_GPU_TEXTURETYPE_2D_ARRAY, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1, 1, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    none_ = SDL_CreateGPUTexture(device_, &t);
    t = {SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREUSAGE_SAMPLER, SkyPicture::kSize, SkyPicture::kSize, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    sky_map_ = SDL_CreateGPUTexture(device_, &t);
    t = {SDL_GPU_TEXTURETYPE_3D, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1, 1, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    no_table_ = SDL_CreateGPUTexture(device_, &t);
    const SDL_GPUTransferBufferCreateInfo u{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, sizeof SkyPicture::half, 0};
    sky_up_ = SDL_CreateGPUTransferBuffer(device_, &u);
    SDL_GPUSamplerCreateInfo s{};
    s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR;
    s.address_mode_u = s.address_mode_v = s.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    clamped_ = SDL_CreateGPUSampler(device_, &s);
    if (!depth_ || !none_ || !sky_map_ || !no_table_ || !sky_up_ || !clamped_) throw std::runtime_error(std::string("scene textures: ") + SDL_GetError());
}

SceneRenderer::~SceneRenderer() {
    for (const auto& [key, p] : meshes_) SDL_ReleaseGPUGraphicsPipeline(device_, p);
    SDL_ReleaseGPUGraphicsPipeline(device_, ground_), SDL_ReleaseGPUGraphicsPipeline(device_, sky_);
    for (SDL_GPUShader* s : {mesh_vert_, many_vert_, skinned_vert_, mesh_frag_, ground_vert_, ground_frag_, sky_vert_, sky_frag_}) SDL_ReleaseGPUShader(device_, s);
    for (SDL_GPUTexture* t : {depth_, none_, sky_map_, no_table_}) SDL_ReleaseGPUTexture(device_, t);
    SDL_ReleaseGPUTransferBuffer(device_, sky_up_), SDL_ReleaseGPUSampler(device_, clamped_);
    if (sampler_) SDL_ReleaseGPUSampler(device_, sampler_);
    if (bones_) SDL_ReleaseGPUBuffer(device_, bones_), SDL_ReleaseGPUTransferBuffer(device_, bones_up_);
}

SDL_GPUGraphicsPipeline* SceneRenderer::make(SDL_GPUShader* vertex, SDL_GPUShader* fragment, const SDL_GPUVertexInputState& input) {
    SDL_GPUColorTargetDescription color{};
    color.format = format_;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex, info.fragment_shader = fragment;
    info.vertex_input_state = input;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL, info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
    info.depth_stencil_state.enable_depth_test = info.depth_stencil_state.enable_depth_write = true;
    info.target_info.color_target_descriptions = &color, info.target_info.num_color_targets = 1;
    info.target_info.depth_stencil_format = kDepth, info.target_info.has_depth_stencil_target = true;
    SDL_GPUGraphicsPipeline* const p = SDL_CreateGPUGraphicsPipeline(device_, &info);
    if (!p) throw std::runtime_error(std::string("pipeline: ") + SDL_GetError());
    return p;
}

SDL_GPUGraphicsPipeline* SceneRenderer::mesh_pipeline(const Mesh& mesh, Kind kind) {
    SDL_GPUGraphicsPipeline*& p = meshes_[{mesh.stride, mesh.frame_at, mesh.color_at, kind == Kind::Skinned ? mesh.joints_at << 8 | mesh.weights_at : 0, std::uint32_t(kind)}];
    if (p) return p;
    const SDL_GPUVertexBufferDescription buffers[] = {{0, 16, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0}, {1, mesh.stride, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0}};
    const SDL_GPUVertexAttribute attributes[] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 0}, {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, 8}, {2, 1, SDL_GPU_VERTEXELEMENTFORMAT_UINT, mesh.frame_at},
        {3, 1, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, mesh.color_at == ~0u ? 0 : mesh.color_at}, // (none: not looked at)
        {4, 1, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4, mesh.joints_at}, {5, 1, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, mesh.weights_at}};
    return p = make(kind == Kind::Many ? many_vert_ : kind == Kind::Skinned ? skinned_vert_ : mesh_vert_, mesh_frag_, {buffers, 2, attributes, kind == Kind::Skinned ? 6u : 4u});
}

EyeViews SceneRenderer::views(const Scene& scene) {
    const Mat4 view = Mat4::from(scene.view.view), projection = Mat4::from(scene.view.projection);
    EyeViews v;
    v.view_proj[0] = v.view_proj[1] = projection * view;
    const Vec3 t{view.at(0, 3), view.at(1, 3), view.at(2, 3)};
    const auto back = [&](int c) { return -(view.at(0, c) * t.x + view.at(1, c) * t.y + view.at(2, c) * t.z); };
    v.eye[0] = v.eye[1] = {back(0), back(1), back(2)};
    return v;
}

void SceneRenderer::upload_bones(SDL_GPUCommandBuffer* cmd, const Scene& scene) {
    const auto size = std::uint32_t(scene.bones.size() * sizeof scene.bones[0]);
    if (!size) return;
    if (size > bones_room_) {
        if (bones_) SDL_ReleaseGPUBuffer(device_, bones_), SDL_ReleaseGPUTransferBuffer(device_, bones_up_);
        bones_room_ = std::max(size + size / 2, 1u << 16);
        const SDL_GPUBufferCreateInfo b{SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, bones_room_, 0};
        const SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bones_room_, 0};
        bones_ = SDL_CreateGPUBuffer(device_, &b), bones_up_ = SDL_CreateGPUTransferBuffer(device_, &t);
        if (!bones_ || !bones_up_) throw std::runtime_error(std::string("bones: ") + SDL_GetError());
    }
    std::memcpy(SDL_MapGPUTransferBuffer(device_, bones_up_, true), scene.bones.data(), size);
    SDL_UnmapGPUTransferBuffer(device_, bones_up_);
    SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUTransferBufferLocation from{bones_up_, 0};
    const SDL_GPUBufferRegion to{bones_, 0, size};
    SDL_UploadToGPUBuffer(copy, &from, &to, true);
    SDL_EndGPUCopyPass(copy);
}

void SceneRenderer::light(const Sky& sky, const Sunlight& sun, const Scene& scene) {
    const Vec3 eye = views(scene).eye[0];
    std::array<float, 3> ground{0.1f, 0.1f, 0.1f};
    if (sky.ground.known) { // about what it is on the whole: the first tile's
        float c[4];
        rgb(sky.ground.palette[0], c);
        ground = wide({c[0] * c[0], c[1] * c[1], c[2] * c[2]});
    }
    sky_is_ = sky, sun_is_ = sun, picture_ = sky_picture(sky, sun, {eye.x, eye.y, eye.z}, ground), sky_new_ = true;
}

void SceneRenderer::draw(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, const EyeViews& views, SDL_GPUTexture* color, const SDL_Rect& part, float bias) {
    if (!sampler_ || bias != bias_) {
        if (sampler_) SDL_ReleaseGPUSampler(device_, sampler_);
        SDL_GPUSamplerCreateInfo s{};
        s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR, s.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
        s.mip_lod_bias = bias_ = bias, s.max_lod = 16, s.enable_anisotropy = gpu_.anisotropy_supported(), s.max_anisotropy = 4;
        sampler_ = SDL_CreateGPUSampler(device_, &s);
    }
    drawn = left_out = 0;
    const Vec3 eye = views.eye[0];
    const Vec3 planet{sky_is_.planet[0], sky_is_.planet[1], sky_is_.planet[2]};
    FrameBlock frame{views.view_proj[0], {}};
    set(frame.eye, eye, 1);
    LightBlock light{};
    const float over = 1 / 3.14159265f * sun_is_.strength;
    const auto sunlight = wide(sun_is_.color);
    set(light.sun, {sun_is_.towards[0], sun_is_.towards[1], sun_is_.towards[2]}, 0), set(light.sun_color, {sunlight[0] * over, sunlight[1] * over, sunlight[2] * over}, 0);
    set(light.up, gt3r::render::normalize(eye - planet), 0), set(light.eye, eye, 1), set(light.forward, {picture_.forward[0], picture_.forward[1], picture_.forward[2]}, 0);
    light.ambient = picture_.ambient, light.fog = sky_is_.fog, light.fog_color = sky_is_.fog_color, light.low = sky_is_.low_fog, light.low_color = sky_is_.low_fog_color;
    for (std::size_t c = 0; c < 3; c++) light.low_color[c] *= sun_is_.color[c];
    set(light.planet, planet, sky_is_.radius + std::max(sky_is_.water[0], 0.f));
    // (Of the tables after the first the one that counts most: more than one only while the weather changes.)
    std::size_t most = 1;
    for (std::size_t k = 2; k < 4; k++) if (sky_is_.table_strength[k - 1] > sky_is_.table_strength[most - 1]) most = k;
    SDL_GPUTexture *const table = resources.texture(sky_is_.tables[0]).texture, *const table_over = resources.texture(sky_is_.tables[most]).texture;
    light.tables[0] = table_over ? sky_is_.table_strength[most - 1] : 0, light.tables[1] = table ? 1.f : 0.f;

    if (sky_new_) {
        std::memcpy(SDL_MapGPUTransferBuffer(device_, sky_up_, true), picture_.half.data(), sizeof picture_.half);
        SDL_UnmapGPUTransferBuffer(device_, sky_up_);
        SDL_GPUCopyPass* const copy = SDL_BeginGPUCopyPass(cmd);
        const SDL_GPUTextureTransferInfo from{sky_up_, 0, 0, 0};
        const SDL_GPUTextureRegion to{sky_map_, 0, 0, 0, 0, 0, SkyPicture::kSize, SkyPicture::kSize, 1};
        SDL_UploadToGPUTexture(copy, &from, &to, true);
        SDL_EndGPUCopyPass(copy);
        sky_new_ = false;
    }
    upload_bones(cmd, scene);
    SDL_GPUColorTargetInfo ct{};
    ct.texture = color, ct.load_op = SDL_GPU_LOADOP_CLEAR, ct.store_op = SDL_GPU_STOREOP_STORE, ct.clear_color = {0, 0, 0, 0};
    SDL_GPUDepthStencilTargetInfo dt{};
    dt.texture = depth_, dt.clear_depth = 0, dt.load_op = SDL_GPU_LOADOP_CLEAR, dt.store_op = SDL_GPU_STOREOP_DONT_CARE;
    dt.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE, dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* const pass = SDL_BeginGPURenderPass(cmd, &ct, 1, &dt);
    if (!pass) throw std::runtime_error(std::string("scene pass: ") + SDL_GetError());
    const SDL_GPUViewport viewport{float(part.x), float(part.y), float(part.w), float(part.h), 0, 1};
    SDL_SetGPUViewport(pass, &viewport), SDL_SetGPUScissor(pass, &part);
    SDL_PushGPUVertexUniformData(cmd, 0, &frame, sizeof frame);
    SDL_PushGPUFragmentUniformData(cmd, 0, &light, sizeof light);

    const auto bind = [&](const Resources::Texture& a, const Resources::Texture& b) {
        const SDL_GPUTextureSamplerBinding t[] = {{a.texture ? a.texture : none_, sampler_}, {b.texture ? b.texture : none_, sampler_}, {sky_map_, clamped_}, {table ? table : no_table_, clamped_}, {table_over ? table_over : no_table_, clamped_}};
        SDL_BindGPUFragmentSamplers(pass, 0, t, 5);
    };
    SDL_GPUGraphicsPipeline* bound = nullptr;
    const auto mesh = [&](const Item& i, const Many* many) {
        SDL_GPUBuffer *const vertices = resources.buffer(i.mesh.vertices), *const places = resources.buffer(i.mesh.places), *const indices = resources.buffer(i.mesh.indices);
        SDL_GPUBuffer* const more[] = {many ? resources.buffer(many->which) : nullptr, many ? resources.buffer(many->numbers) : nullptr};
        SDL_GPUBuffer* const arguments = many ? resources.buffer(many->arguments) : nullptr;
        if (!vertices || !places || !indices || !i.count || (many && (!more[0] || !more[1] || !arguments))) { left_out++; return; }
        if (SDL_GPUGraphicsPipeline* const p = mesh_pipeline(i.mesh, many ? Kind::Many : i.bone_rows ? Kind::Skinned : Kind::One); p != bound) SDL_BindGPUGraphicsPipeline(pass, bound = p);
        const Material& m = scene.materials.at(i.material);
        const auto base = resources.texture(m.color), normal = resources.texture(m.normal);
        bind(base, normal);
        SurfaceBlock surface{};
        std::memcpy(surface.tint, m.tint.data(), sizeof surface.tint);
        surface.has[0] = base.texture ? 1.f : 0.f, surface.has[1] = normal.texture ? 1.f : 0.f, surface.has[2] = 1;
        const bool grass = many && m.variant == Material::kGroundTinted && sky_is_.ground.known;
        surface.has[3] = grass ? 2.f : i.mesh.color_at != ~0u && m.vertex_colors() ? 1.f : 0.f;
        if (grass) for (int k = 0; k < 2; k++) rgb(sky_is_.ground.palette[std::size_t(1 + 2 * k)], surface.ground[k]);
        SDL_PushGPUFragmentUniformData(cmd, 1, &surface, sizeof surface);
        const SDL_GPUBufferBinding v[] = {{places, 0}, {vertices, 0}}, x{indices, 0};
        SDL_BindGPUVertexBuffers(pass, 0, v, 2);
        SDL_BindGPUIndexBuffer(pass, &x, i.wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT);
        if (many) {
            const ObjectBlock block{i.world, {many->moved[0], many->moved[1], many->moved[2], 0}, {many->numbers_at / 4, 0, 0, 0}, grass ? std::array<float, 4>{0.001f, 0.01f, 0.6f, 0.19f} : std::array<float, 4>{}}; // (the ground materials' numbers)
            SDL_PushGPUVertexUniformData(cmd, 1, &block, sizeof block);
            SDL_BindGPUVertexStorageBuffers(pass, 0, more, 2);
            SDL_DrawGPUIndexedPrimitivesIndirect(pass, arguments, many->arguments_at, 1);
        } else {
            const ObjectBlock block{i.world, {}, {i.bones, 0, 0, 0}, {}};
            SDL_PushGPUVertexUniformData(cmd, 1, &block, sizeof block);
            if (i.bone_rows) SDL_BindGPUVertexStorageBuffers(pass, 0, &bones_, 1);
            SDL_DrawGPUIndexedPrimitives(pass, i.count, 1, 0, 0, 0);
        }
        drawn++;
    };
    for (const Item& i : scene.meshes) mesh(i, nullptr);
    for (const Many& i : scene.many) mesh(i.item, &i);
    if (sky_is_.ground.known) {
        PlanetBlock planet{};
        std::memcpy(planet.planet, sky_is_.ground.planet.data(), 12);
        std::memcpy(planet.average, sky_is_.ground.average.data(), sizeof planet.average), std::memcpy(planet.palette, sky_is_.ground.palette.data(), sizeof planet.palette);
        SDL_PushGPUFragmentUniformData(cmd, 1, &planet, sizeof planet);
        SDL_BindGPUGraphicsPipeline(pass, ground_);
        Address last = 0;
        for (const Item& i : scene.grounds) {
            SDL_GPUBuffer* const vertices = resources.buffer(i.mesh.vertices);
            if (!vertices || !i.count) { left_out++; continue; }
            if (i.material != last) {
                const Material& m = scene.materials.at(i.material);
                bind(resources.texture(m.color), resources.texture(m.substance)), last = i.material;
            }
            SDL_PushGPUVertexUniformData(cmd, 1, i.world.data(), sizeof i.world);
            const SDL_GPUBufferBinding v{vertices, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &v, 1);
            SDL_DrawGPUPrimitives(pass, i.count, 1, 0, 0);
            drawn++;
        }
    } else left_out += int(scene.grounds.size());
    if (sky_is_.known) { // last: only where nothing stands before it
        const View& v = scene.view;
        const auto row = [&](std::size_t r) { return Vec3{v.view[r], v.view[4 + r], v.view[8 + r]}; };
        const Vec3 right = row(0), top = row(1), back = row(2);
        CornersBlock corners{};
        set(corners.middle, right * (v.projection[8] / v.projection[0]) + top * (v.projection[9] / v.projection[5]) - back, 0);
        set(corners.right, right * (1 / v.projection[0]), 0), set(corners.top, top * (1 / v.projection[5]), 0);
        SDL_BindGPUGraphicsPipeline(pass, sky_);
        bind({}, {});
        SpaceBlock space{{}, sky_is_.space};
        set(space.to_sun, {sky_is_.sun[0], sky_is_.sun[1], sky_is_.sun[2]}, 0);
        SDL_PushGPUFragmentUniformData(cmd, 1, &space, sizeof space);
        SDL_PushGPUVertexUniformData(cmd, 1, &corners, sizeof corners);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    }
    SDL_EndGPURenderPass(pass);
}

} // namespace nms
