#pragma once

// Draws what the engine found visible (scene/items.h) with our own shaders, into a color picture that render/temporal.h of the
// shared engine blends: linear color, the depth (reversed) in alpha.

#include "render/density.h"
#include "render/lenses.h"
#include "render/glow.h"
#include "render/behind.h"
#include "render/nook.h"
#include "render/occlusion.h"
#include "scene/sky.h"

#include "render/math3d.h"

#include <SDL3/SDL_gpu.h>

#include <functional>
#include <map>
#include <memory>

namespace gt3r::render { class GpuContext; class Temporal; struct EyeViews; }

namespace nms {

// Where the game's buffers and pictures are, by its numbers for them. A picture is an array, of one layer or more.
class Resources {
public:
    struct Texture { SDL_GPUTexture* texture = nullptr; bool solid = false, drawn = false; }; // solid: it is known to have no holes (scene/holes.h); drawn: by the game itself, as a cockpit's screens: its values are as shown, its alpha means nothing
    virtual ~Resources() = default;
    virtual SDL_GPUBuffer* buffer(std::uint64_t which) = 0;
    virtual Texture texture(std::uint64_t which) = 0;
    // A mesh's triangles where its details closer together than its width over `across` are one; indices as wide as its own. Not `known`: only the whole mesh is there.
    struct Simpler { SDL_GPUBuffer* indices = nullptr; std::uint32_t count = 0; bool known = false; std::uint32_t first = 0; };
    virtual Simpler simpler(const Item&, int /*across*/) { return {}; }
    // A piece of ground with its corners shared (the engine's render/weld.h; bytes 16 to 19 of each are not read by our shaders); none: it is drawn as it is.
    // Many pieces may be in the same two buffers: what is there is then drawn at once.
    struct Shared { SDL_GPUBuffer *vertices = nullptr, *indices = nullptr; std::uint32_t first_index = 0; std::int32_t first_vertex = 0; bool wide = false; };
    virtual Shared shared(const Item&) { return {}; }
};

// What a headset's own GPU leaves out or does with less (docs/QUEST.md). The first two for any number of eyes, the others for two.
struct Cuts {
    bool shadow_plants = false; // plants cast shadows only on the nearest square
    bool shadow_turns = false;  // the two larger squares are drawn in turns, one a frame
    int shadow_rest = 1;        // and with that, the largest only in one of so many of its turns (it begins 80 m off; what moves nearer by would be seen to go in steps)
    int sky_rest = 1;           // the sky's picture and the light from it are made again only when what they come from has changed, or after so many frames
    int shadow_size = 2048;     // a square's side
    bool shadow_seen = false;   // nothing casts in a square whose shadow is wholly in the next smaller one, or where the eyes do not look nor soon may
    float shadow_detail = 0;    // as `detail`, in a square's texels
    float shadow_small = 0;     // things fewer texels of a square across cast no shadow in it
    bool lean = false;          // simpler shaders (LEAN in shaders/), and nothing of what is near
    bool depth_first = false;   // with lean: the depth of plants and objects before their light, so that nothing hidden is lit
    float lamp_small = 0;       // lamps that reach less than this share of how far away they are light nothing
    float small = 0;            // objects that are fewer pixels across are left out
    float detail = 0;           // details of meshes this many pixels wide fall together; 0: all are drawn
    bool lens = false;          // nothing is drawn where no lens shows it (SceneRenderer::hidden)
    bool behind = false;        // (lean, two eyes) objects, ground and plants that what was drawn before hides are not drawn (behind.h)
    bool dry = true;            // with dark: what is above the sea is drawn by shaders that have nothing of it
    bool dark = false;          // with lean: what no lamp can reach is drawn by shaders that look for none
    bool moving_parts = true;   // the upscaler's dearer shader only where something moves by itself, else in all of the view if anything does
    int msaa = 1;               // samples a pixel, 2 or 4 (with lean): instead of the upscaler
    float sway = 30;            // plants no more meters away are looked at for how the wind moved them, for the upscaler; 0: none, and those that sway are a blur
    float thin = 0.8f;          // TemporalOptions::thin: grass, masts, a station's struts
    bool nearest_first = false; // with depth_first: the ground before all else and then the objects without holes, each once and the nearest first; only what has holes has its depth first
    bool combine = true;        // copies of a mesh in one draw
    int empty = 0;              // so many draws of nothing in the scene's pass, each by a call of its own; less than 0: all by one. The driver counts what is drawn by way of a buffer when it chooses how to draw a pass (docs/QUEST.md)
    int empty_over = 0;         // as `empty`, by one call: in the passes of smoke and particles
    int lists = 0;              // with lean: plants by lists of our own (shaders/plants.comp), finer and coarser ones apart; of the five sizes, the nearest first, so many have their depth drawn first. 0: as the game lists them
    std::array<int, 3> coarse{}; // plants, ground and rocks, the other objects: one color for 2 pixels side by side (1) or 2 x 2 (2); their edges stay (not with msaa).
    float smoke = 0;            // with lean: particles that only cover what is behind them (smoke, dust) at half the size a side, from this share of half the picture's height on for half of one; 0: none
    float walls = 0;            // with nearest_first: the depth of what has no holes and looks this large (its radius over how far off it is) before the ground; 0: of nothing
    bool meadow = false;     // with depth_first: grass is lit at its corners (mesh.vert, LIT)
    bool puffs = false;      // particles are drawn emitter by emitter, not all of them by how far off they are
    bool glow = false;       // the glow's pictures begin with an eighth of the size a side, not a fourth
    float grass = 0;         // the share of far grass that is left out, from where its motion is no longer followed (`sway`, 7.5 m at least) to three times as far; each tuft by a number of its own, and shrinking away
    float grass_from = 0;    // from how many meters on, instead
    float nook = 0;          // with meadow: how strongly grass hides the light from grass and the ground (nook.h); 0: not
    float nook_around = 0.6f; // meters
    bool nook_ground = true;  // the ground under it, too
    bool blocks = true;       // with coarse: the jitter moves by whole pixels, too (the engine's TemporalOptions::blocks)
    bool edges = true;        // with coarse: the ground's triangles of two tiles have a color for each pixel all the same, where the device can
    int fovea = 0;              // the scene is shaded less densely away from the middle (SceneRenderer::seen): 1 little, 3 much
    int fovea_shown = 0;        // and the upscaler (the viewer's own, not this renderer's)
    bool operator==(const Cuts&) const = default;
};

class SceneRenderer {
public:
    SceneRenderer(gt3r::render::GpuContext& gpu, SDL_GPUTextureFormat color, int width, int height, int eyes = 1, const Cuts& cuts = {}); // eyes 2: Scene::eyes is, too, and both are drawn in one pass into two layers of every picture; throws std::runtime_error
    ~SceneRenderer();
    SceneRenderer(const SceneRenderer&) = delete;
    SceneRenderer& operator=(const SceneRenderer&) = delete;

    // Whether one can go over to other cuts as it is, and that.
    static bool alike(Cuts a, const Cuts& b) {
        a.behind = b.behind, a.dry = b.dry, a.walls = b.walls, a.smoke = b.smoke, a.lists = b.lists, a.empty = b.empty, a.empty_over = b.empty_over, a.coarse = b.coarse, a.blocks = b.blocks, a.edges = b.edges, a.grass = b.grass, a.grass_from = b.grass_from, a.nook = b.nook, a.nook_around = b.nook_around, a.nook_ground = b.nook_ground, a.meadow = b.meadow, a.shadow_rest = b.shadow_rest, a.sky_rest = b.sky_rest, a.shadow_detail = b.shadow_detail, a.shadow_small = b.shadow_small, a.glow = b.glow, a.puffs = b.puffs, a.detail = b.detail, a.small = b.small, a.lamp_small = b.lamp_small, a.sway = b.sway, a.nearest_first = b.nearest_first;
        return a == b;
    }
    void use(const Cuts& cuts) { cuts_ = cuts; }
    std::size_t under_way = ~std::size_t(0); // before draw(): how many frames before it the card may still be at (Behind)
    static gt3r::render::EyeViews views(const Scene& scene); // without jitter
    void light(const Sky& sky, const Sunlight& sun, const Scene& scene); // for the draws from now on; again when they have changed
    std::string surroundings() const; // what the light from all sides was last made of, for the log
    // `part`: of `color`. `views`: what is drawn from, with jitter.
    void shifted(const gt3r::render::Vec3& by); // the world's origin moved since the last frame: what was at p is at p + by now
    void draw(SDL_GPUCommandBuffer*& cmd, const Scene& scene, Resources& resources, const gt3r::render::EyeViews& views, SDL_GPUTexture* color, const SDL_Rect& part, float bias);
    // After draw(), of the same scene: what moved by itself, for the upscaler (Temporal::movers).
    void movers(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, gt3r::render::Temporal& temporal, const gt3r::render::EyeViews& views);
    int drawn = 0, left_out = 0; // of the last draw(): items; and those whose buffers were not there
    struct Work { int passes = 0, draws = 0, indirect = 0, particles = 0, small = 0, outside = 0, hidden = 0, simpler = 0, no_shadow = 0, walls = 0; std::uint64_t triangles = 0; } work; // of the last draw() and movers(), all passes; triangles: without the indirect draws'
    int moving = 0;                // of the last movers()
    // For measuring: parts of the frame to leave out, and what is told when a part has been written down (it may hand in `cmd` and begin another).
    enum Part : std::uint32_t { Shadows = 1, SkyMaps = 2, Near = 4, Meshes = 8, Plants = 16, Pieces = 32, Heaven = 64, Over = 128, Particles = 256, Glows = 512, Lamps = 1024, Player = 2048, Cards = 4096, Grass = 8192, PlantsLit = 16384, PlantsOf = 32768 /* and up: of each of the five sizes (kSizes) */, Smoke = 1u << 20 /* what is drawn at half the size */, Specks = 1u << 21 /* and the other particles */, ShadowOf = 1u << 22 /* and up: of each of the three squares */, ShadowPlants = 1u << 25, ShadowGround = 1u << 26, ShadowSkinned = 1u << 27 }; // (the player: whatever stands within 6 m of the eye on its own; in a headset one is in it)
    std::uint32_t without = 0;
    // How what is mixed by the upscaler (the ground's tiles, a plant's pictures, what comes and goes, the clouds) is dealt out to the pixels. Evenly: so that any few frames in
    // a row have evenly spread numbers, else each fifth has about the same again; blue: by blue noise, grain and not a slope's grid.
    enum Dots : std::uint32_t { DotsEvenly = 1, DotsBlue = 2 };
    std::uint32_t dots = DotsEvenly | DotsBlue;
    std::vector<Globe> globes; // planets seen from afar, for the next draw()
    std::vector<Ring> rings;
    gt3r::render::EyeReach seen[2]; // what the eyes see (Cuts::fovea)
    float shaded = 1;               // of the last draw(): how much of the scene's fragments its density map has shaded
    gt3r::render::Lenses::Numbers hidden; // what the lenses show, with depth 1 (Cuts::lens)
    std::function<void(SDL_GPUCommandBuffer*& cmd, const char* part)> part_done;

private:
    static constexpr int kClouds = 1024, kCloudStrips = 32; // their map's side; a frame draws one strip of the next, and that is shown only when it is whole
    static constexpr int kNebulae = 1024, kNebulaStrips = 32; // (they drift slowly)
    enum class Depth { Both, First, After, Once, Mark }; // what a pipeline is for: with its color, before it, once it is there, with its color and no holes, or only its depth, in both pictures
    enum class Kind : std::uint32_t { One, Many, Skinned };
    SDL_GPUGraphicsPipeline* mover_pipeline(const Mesh& mesh, bool skinned, bool many = false);
    void bind_perlin(SDL_GPURenderPass* pass, Resources& resources); // for the vertex shaders that ask for the ground's kind (noise.glsl)
    // Copies of a mesh that are drawn at once; where they are: rows_, four rows each, from `first` on.
    struct Copies { const Item* item = nullptr; int across = 0; std::uint32_t lit_by = 0; bool solid = false; std::uint32_t first = 0, count = 0; std::vector<const Item*> all; bool dry = false; };
    using Plan = std::vector<Copies>;
    enum class By { Look, Shape, Order }; // what one draw's copies share: all; for shadows, the shape, and the color's holes if it has any; as Look, but only one after another
    struct Wanted { const Item* item; int across; std::uint32_t lit_by; bool dry = false; };
    struct Stretch { const Item* item = nullptr; int kind = 0; Resources::Shared in; std::uint32_t first = 0, count = 0; }; // of the ground: draws in commands_, or if it shares no buffers one piece, `first` where it is
    std::vector<Stretch> plan_ground(const std::vector<std::pair<const Item*, int>>& items, bool alike, Resources& resources); // with its kind: 1 no lamp reaches it, 2 it is above the sea; alike: whatever their materials are
    void draw_ground(SDL_GPURenderPass* pass, const Stretch& pieces, Resources& resources);
    void make_air(SDL_GPUCommandBuffer* cmd, const Scene& scene, const void* light, std::uint32_t light_size);
    static constexpr std::uint32_t kAirWide = 32, kAirHigh = 64, kAirSlices = 32; // (light.glsl has the first and the last)
    SDL_GPUComputePipeline* air_ = nullptr;
    SDL_GPUTexture* air_map_ = nullptr; // with lean
    std::vector<SDL_GPUIndexedIndirectDrawCommand> commands_;
    std::vector<Stretch> shadow_ground_[3];
    // A buffer written anew each frame.
    struct Fresh { SDL_GPUBuffer* buffer = nullptr; SDL_GPUTransferBuffer* up = nullptr; std::uint32_t room = 0; };
    void upload(SDL_GPUCommandBuffer* cmd, Fresh& to, std::span<const std::byte> bytes, SDL_GPUBufferUsageFlags usage);
    Fresh rows_there_, commands_there_, plants_there_; // plants_there_: the draws' arguments, that plants.comp counts in
    static constexpr std::uint32_t kSizes = 5, kListed = 8192; // (plants.comp)
    SDL_GPUComputePipeline* lister_ = nullptr;
    SDL_GPUBuffer* lists_ = nullptr;
    std::uint32_t lists_room_ = 0;
    struct Listed { std::array<Resources::Simpler, kSizes> sizes{}; std::uint32_t at = 0; }; // at: which of the lists is its first
    std::unordered_map<const Item*, Listed> listed_; // this frame's
    void list_plants(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, float pixels);
    Plan plan(const std::vector<Wanted>& items, By by, const Scene& scene, Resources& resources);
    void plan_shadows(const Scene& scene, Resources& resources);
    // `shadow_detail` and `shadow_small` of a square: no more than 2 and 3 for the nearest, and where there is but one (a cockpit, where each small part's shadow is seen).
    float shadow_least(float cut, float near, std::size_t square, const Scene& scene) const { return square && scene.cascades.size() > 2 ? cut : std::min(cut, near); }
    bool turn(int square, const Scene& scene) const { return !cuts_.shadow_turns || scene.cascades.size() < 3 || !squared_ || !square || (square == 1 ? !(frame_ & 1) : frame_ % unsigned(2 * cuts_.shadow_rest) == 1); } // it is drawn in this frame
    int across(float width, float detail) const; // how finely what is so many pixels wide is to be drawn (Resources::simpler); 0: whole
    void draw_piece(SDL_GPURenderPass* pass, const Item& i, SDL_GPUBuffer* vertices, Resources& resources);
    void draw_shadows(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources);
    struct CloudPlace { double x = 0, z = 0; float high = 0; }; // how far the low ones have come, and how high the eye is
    static std::array<float, 4> cloud_then(const CloudPlace& now, const CloudPlace& then); // clouds_moved.glsl
    void draw_clouds(SDL_GPUCommandBuffer* cmd, Resources& resources);
    // The ground on all sides now and then, for what lights and is mirrored: drawn apart from the frame, and fetched when it is done. `light`: the frame's, for the shader.
    void draw_around(const Scene& scene, Resources& resources, const void* light, std::uint32_t light_size, const SDL_GPUTextureSamplerBinding (&maps)[11]);
    bool fetch_around();
    void picture(); // of the sky, for the light it has now
    void draw_waves(SDL_GPUCommandBuffer* cmd, float time, const gt3r::render::Vec3& x, const gt3r::render::Vec3& z);
    void draw_nebulae(SDL_GPUCommandBuffer* cmd, Resources& resources, float time);
    void upload_particles(SDL_GPUCommandBuffer* cmd, const Scene& scene, const std::vector<Lamp>& lamps);
    void draw_particles(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, SDL_GPUTexture* color, const SDL_Rect& part, const Plan& over, const std::function<void(SDL_GPURenderPass*, const Resources::Texture&)>& bind); // over what draw() has made: they need its depth
    SDL_GPUGraphicsPipeline* mesh_pipeline(const Mesh& mesh, Kind kind, int shadow = 0, Item::Way way = Item::Solid, Depth when = Depth::Both, bool dark = false, bool meadow = false, bool dry = false); // meadow: grass lit at its corners // shadow: 1 with holes, 2 without
    void bake(SDL_GPUCommandBuffer* cmd, const void* light, std::uint32_t light_size, SDL_GPUTexture* table, SDL_GPUTexture* table_over, float over); // the color tables and the film in one: as far off, and as right here
    SDL_GPUGraphicsPipeline* make(SDL_GPUShader* vertex, SDL_GPUShader* fragment, const SDL_GPUVertexInputState& input, SDL_GPUTextureFormat to = SDL_GPU_TEXTUREFORMAT_INVALID, SDL_GPUTextureFormat depth = SDL_GPU_TEXTUREFORMAT_INVALID, bool shadow = false, Item::Way way = Item::Solid, bool depthless = false, bool once = false, Depth when = Depth::Both); // once: a picture that is not an eye's, drawn once for both

    gt3r::render::GpuContext& gpu_;
    SDL_GPUDevice* device_;
    SDL_GPUTextureFormat format_;
    SDL_GPUShader *card_vert_ = nullptr, *card_frag_ = nullptr, *rock_vert_ = nullptr, *rock_frag_ = nullptr, *mesh_vert_ = nullptr, *many_vert_ = nullptr, *skinned_vert_ = nullptr, *skinned_cast_vert_ = nullptr, *many_cast_vert_ = nullptr, *cast_vert_ = nullptr, *mesh_frag_ = nullptr, *mover_vert_ = nullptr, *mover_skinned_vert_ = nullptr, *mover_many_vert_ = nullptr, *unsampled_frag_ = nullptr, *mover_frag_ = nullptr, *ground_vert_ = nullptr, *ground_cast_vert_ = nullptr, *ground_frag_ = nullptr;
    std::map<std::array<std::uint32_t, 5>, SDL_GPUGraphicsPipeline*> meshes_, movers_;
    // A pipeline takes the headset's driver 50 to 300 ms, and which ones a place needs shows only when something of it comes into view. So what was ever needed is kept as numbers in
    // <NMS_HOME>/drawn.txt, and made when the renderer is: the mesh's layout, and `how` the rest of what mesh_pipeline() and mover_pipeline() are asked, with the cuts it was for.
    struct Needed { std::uint32_t stride, frame_at, color_at, joints_at, weights_at, how; };
    void make_needed();
    void needed(const Mesh& mesh, std::uint32_t how, std::uint64_t since); // it was made just now
    std::uint32_t how_cut() const;
    bool ahead_ = false; // make_needed() is at it
    std::unordered_map<const Item*, int> fine_; // what draw() drew, and how finely (across()), for movers() after it
    SDL_GPUTexture* samples_[3]{}; // with msaa: colors, what is bright, depth
    SDL_GPUGraphicsPipeline* unsampled_ = nullptr;
    SDL_GPUShader *mesh_dark_frag_ = nullptr, *mesh_whole_dark_frag_ = nullptr, *ground_dark_frag_ = nullptr, *cover_frag_ = nullptr; // Cuts::dark, Cuts::msaa
    struct { std::array<SDL_GPUShader*, 2> mesh{}, whole{}, meadow{}, ground{}; } dry_; // Cuts::dry: for what lamps reach, and for what they do not
    SDL_GPUGraphicsPipeline *ground_dark_ = nullptr, *ground_dry_[2] = {};
    SDL_GPUGraphicsPipeline *ground_ = nullptr, *rocks_ = nullptr, *cards_ = nullptr, *sky_ = nullptr, *ground_shadow_ = nullptr, *clouds_ = nullptr, *clouds_even_ = nullptr, *space_ = nullptr, *stars_ = nullptr;
    SDL_GPUShader *stars_vert_ = nullptr, *stars_frag_ = nullptr;
    SDL_GPUShader *globe_vert_ = nullptr, *globe_frag_ = nullptr, *globe_air_frag_ = nullptr, *ring_vert_ = nullptr, *ring_frag_ = nullptr;
    SDL_GPUShader *sea_vert_ = nullptr, *sea_frag_ = nullptr, *sea_mark_frag_ = nullptr;
    SDL_GPUGraphicsPipeline *sea_ = nullptr, *sea_mark_ = nullptr; // its surface; its depth for the upscaler, before that
    SDL_GPUGraphicsPipeline *globe_ = nullptr, *globe_air_ = nullptr, *rings_ = nullptr;
    SDL_GPUShader *sky_vert_ = nullptr, *sky_frag_ = nullptr, *shadow_frag_ = nullptr, *shadow_solid_frag_ = nullptr, *clouds_vert_ = nullptr, *clouds_frag_ = nullptr, *clouds_even_frag_ = nullptr, *space_frag_ = nullptr;
    SDL_GPUShader *around_vert_ = nullptr, *around_frag_ = nullptr;
    SDL_GPUGraphicsPipeline* around_ = nullptr;
    SDL_GPUTexture *around_map_ = nullptr, *around_depth_ = nullptr;
    void weigh_ground(const Scene& scene, Resources& resources);
    std::array<float, 23> heights_; // of the ground's pictures, each on the whole
    SDL_GPUShader* heights_frag_ = nullptr;
    SDL_GPUGraphicsPipeline* weigh_ = nullptr;
    SDL_GPUTexture* heights_map_ = nullptr;
    SDL_GPUTransferBuffer* heights_back_ = nullptr;
    SDL_GPUFence* heights_fence_ = nullptr;
    SDL_GPUTexture* heights_of_ = nullptr; // (which textures they are of, and since when)
    std::uint32_t heights_frame_ = 0;
    SDL_GPUTransferBuffer* around_back_ = nullptr;
    SDL_GPUFence* around_fence_ = nullptr; // while one is being drawn
    Around around_is_, around_next_;
    int eyes_ = 1;
    Cuts cuts_;
    std::array<gt3r::render::Mat4, 3> squares_{}; // as they were drawn
    bool squared_ = false;                        // all of them were
    SDL_GPUShader *many_lit_vert_ = nullptr, *meadow_frags_[2] = {}, *mesh_whole_frag_ = nullptr, *bake_frag_ = nullptr;
    SDL_GPUGraphicsPipeline* hide_ = nullptr;
    std::unique_ptr<gt3r::render::DensityMaps> density_;
    SDL_GPUGraphicsPipeline* bake_ = nullptr;
    SDL_GPUShader* clouds_over_frag_ = nullptr;
    SDL_GPUGraphicsPipeline* clouds_over_ = nullptr; // the sky's clouds, before a planet
    static constexpr int kBaked = 4; // the color tables and the film in one, for so many shares of the second table, above one another (light.glsl, shown())
    SDL_GPUTexture* baked_ = nullptr;
    SDL_GPUTexture* baked_of_[2]{};
    int to_bake_ = 0; // a bit for each
    float baked_over_ = -1;
    SDL_GPURenderPass* begin(SDL_GPUCommandBuffer* cmd, const SDL_GPUColorTargetInfo* colors, Uint32 count, const SDL_GPUDepthStencilTargetInfo* depth, const SDL_Rect& part) const; // of all eyes; nothing outside `part`, where it begins at the top left
    void done(SDL_GPUCommandBuffer*& cmd, const char* part) const { if (part_done) part_done(cmd, part); }
    std::uint32_t frame_ = 0, around_frame_ = 0;
    std::array<float, 3> around_eye_{}, around_sun_{}, eye_{}, ground_is_{};
    std::array<std::array<float, 4>, 3> around_light_{};
    unsigned around_pieces_ = 0, around_taken_ = 0;
    static constexpr Uint32 kWaves = 128, kCaustics = 256;
    SDL_GPUTexture* caustics_map_ = nullptr;
    SDL_GPUGraphicsPipeline* caustics_ = nullptr;
    SDL_GPUShader* caustics_frag_ = nullptr;
    bool draw_caustics(SDL_GPUCommandBuffer* cmd, Resources& resources, float time); // false: its pictures are not there
    SDL_GPUShader* waves_frag_ = nullptr;
    SDL_GPUGraphicsPipeline* waves_ = nullptr;
    SDL_GPUTexture* waves_map_ = nullptr;
    std::array<float, 4> indoors_{}; // CaveLight's
    float around_cave_ = 0; // how much of the caves' own light was in it
    Sky sky_is_;
    Sunlight sun_is_;
    SkyPicture picture_;
    bool sky_new_ = false, starry_ = true;
    std::vector<float> sky_from_; // what the picture was made from, and how many frames ago
    int sky_age_ = 0;
    SDL_GPUTexture *sky_map_ = nullptr, *mirrored_ = nullptr, *no_table_ = nullptr, *film_ = nullptr, *even_noise_ = nullptr;
    bool filmed_ = false; // film_ is made
    SDL_GPUTransferBuffer* sky_up_ = nullptr;
    SDL_GPUSampler *clamped_ = nullptr, *compared_ = nullptr, *wrapped_ = nullptr, *nearest_ = nullptr;
    SDL_GPUTexture *shadows_ = nullptr, *cloud_maps_[2]{}, *cloud_shown_[2]{}, *nebula_map_ = nullptr, *depth_ = nullptr, *surface_ = nullptr, *none_ = nullptr;
    bool shadowed_ = false, clouded_ = false;
    std::uint32_t nebula_frame_ = 0; // the same of the nebulae's; and of which system it is
    float nebula_of_ = 0;
    std::uint32_t cloud_frame_ = 0; // since the map was begun
    std::array<std::array<float, 4>, 11> cloud_look_{};   // the clouds as the next began, so that all its strips are of one moment
    CloudPlace cloud_now_, cloud_rest_, cloud_next_at_, cloud_last_at_, cloud_shown_at_[2];
    int cloud_last_ = 0, cloud_from_ = 0; // which of cloud_maps_ is whole, the other is drawn from it; which of cloud_shown_ is turning into the other meanwhile
    std::vector<std::array<float, 4>> rows_; // the scene's bones, then where the copies are
    Plan shadow_plans_[3];
    SDL_GPUShader *particles_vert_ = nullptr, *particles_frag_ = nullptr, *particles_half_frag_ = nullptr, *smoke_frag_ = nullptr, *decal_vert_ = nullptr, *decal_frag_ = nullptr;
    SDL_GPUGraphicsPipeline* decals_ = nullptr;
    SDL_GPUGraphicsPipeline *particles_ = nullptr, *added_ = nullptr, *half_ = nullptr, *smoke_ = nullptr; // half_: for half_picture_; smoke_: that over the scene
    SDL_GPUShader *line_vert_ = nullptr, *line_frag_ = nullptr, *ghost_frag_ = nullptr, *grid_vert_ = nullptr, *grid_frag_ = nullptr, *wave_frag_ = nullptr;
    SDL_GPUGraphicsPipeline *lines_ = nullptr, *grids_ = nullptr, *wave_ = nullptr;
    SDL_GPUBuffer* particle_buffer_ = nullptr;
    SDL_GPUTransferBuffer* particles_up_ = nullptr;
    std::uint32_t particles_room_ = 0; // bytes
    struct Run { std::uint64_t picture; bool added, half; std::uint32_t first, count; };
    SDL_GPUTexture* half_picture_ = nullptr;
    std::array<float, 4> half_box_{}; // where in the picture there is any: -1..1, up
    std::vector<Run> runs_; // of particles with one picture, the farthest first
    SDL_GPUSampler* sampler_ = nullptr;
    float bias_ = 0;
    int work_frames_ = 0;
    bool rated_ = false; // the ground says itself which of its triangles have a color for several pixels (Cuts::edges)
    std::unique_ptr<Glow> glow_;
    std::unique_ptr<gt3r::render::Occlusion> near_; // of the last frame
    std::unique_ptr<Nook> nook_;
    bool hides() const { return behind_ && cuts_.behind && eyes_ == 2 && cuts_.msaa <= 1; }
    std::unique_ptr<Behind> behind_;
    gt3r::render::Mat4 last_projection_[2], last_looks_[2]; // and how that was seen
    SDL_Rect last_part_{};
    int width_, height_;
    std::uint32_t near_frame_ = 0;
    gt3r::render::Mat4 last_view_[2]{};
};

} // namespace nms
