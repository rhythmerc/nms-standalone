#pragma once

// What the engine hands to its draw functions, read out of its memory: the meshes and pieces of ground it found visible, with
// their materials. The places are build 27085133's (docs/PLAN.md, "The visible objects").

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace nms {

using Address = std::uint64_t;

// The game's memory: its own while it runs, or what tools/recomp/runtime/scene.c wrote down of it.
class Memory {
public:
    virtual ~Memory() = default;
    bool read(Address at, void* to, std::size_t size) const {
        if (!here_) return fetch(at, to, size);
        if (at < 0x10000 || at >> 47) return false;
        std::memcpy(to, reinterpret_cast<const void*>(at), size);
        return true;
    }
    template <class T> T get(Address at) const { T v{}; read(at, &v, sizeof v); return v; }
protected:
    explicit Memory(bool here = false) : here_(here) {}
private:
    virtual bool fetch(Address at, void* to, std::size_t size) const = 0;
    const bool here_; // the addresses are this process's: read in place, without a call (there are tens of thousands a frame)
};

// A light of their own inside caves: its color and strength; where it shines, and how much of it there is instead of the sun. The engine sets it in the one shader
// with which it draws what is all round for the light from there.
// `indoors`: a light from all sides that it lays over that picture under a roof, its color and how much of it (0: none).
struct CaveLight { std::array<float, 4> color{}, along{}, indoors{}; };
CaveLight cave_light(const Memory& memory);

struct Material {
    std::string name;
    std::uint64_t variant = 0; // of the shader it is made for: its features' bits, or for some a hash
    enum : std::uint64_t { kGroundTinted = 0x16c449429c694cdf }; // grass: the ground's colors, the texture for its light and dark
    bool vertex_colors() const { return flags & kColors; }
    bool skinned() const { return variant >> 1 & 1 || hashed(); } // (of those with a hash all whose meshes have bones)
    bool hashed() const;
    bool unlit() const { return variant >> 6 & 1 && !hashed(); }
    float around() const { return variant >> 25 & 1 && !hashed() ? how[1] / 3.14159265f : 0; } // of a particle: how much what is all round lights it
    bool whole = false;  // it has no holes: its picture's alpha is something else (where fur grows, paint), not where there is none
    std::array<float, 4> past{}; // what is farther along this direction than its w is not there (hands end at the wrist, what is called or teleported comes bit by bit); all 0: nothing is
    std::array<float, 4> ghost{}, ghost_own{}, ghost_color{}; // how it looks as what is not there yet (shaders/ghost.frag); the last's w 0: it is not that
    bool decal = false;  // a picture thrown from a box on what stands in it (shaders/decal.frag)
    bool shines = false; // of the class of lamps and signs that is laid over what is behind it; the others that shine are added to it
    std::uint64_t color = 0, normal = 0, masks = 0, substance = 0, substance_normal = 0, paints = 0; // the images (Vulkan's numbers for them); 0: none
    std::array<float, 4> tint{1, 1, 1, 1};
    std::array<float, 4> how{1, 0.5f, 0, 0}, more{};               // rough, how much it mirrors, metal, how much light goes through; how much it glows
    // What its masks' second channel is, metal or how much light goes through (plants, crystals), and whether its normals are drawn towards its upright (grass).
    // Then what its mesh's shader does, also where `variant` is a hash: takes the vertices' colors, steps through its picture's parts, slides over it.
    enum Flags : unsigned { kMetal = 2, kThrough = 4, kPainted = 512, kColors = 1024, kSteps = 32768, kSlides = 65536, kOwnSurface = 1 << 26 }; // (the last: of a decal: how rough and metal it is comes with it)
    unsigned flags = kMetal;                                       // the engine's numbers for these; without any of them it has the masks' as metal
    bool painted() const { return flags & kPainted && paints; }    // `paints` says which of the piece's own colors a place has (Item::paint), if any
    bool many_pictures() const { return variant >> 54 & 1 && !hashed(); } // its pictures have several layers, the piece says which (Item::layer)
    bool ground_tinted() const { return hashed() ? variant == kGroundTinted : variant >> 55 & 1; }
    bool upright() const { return hashed() ? variant == kGroundTinted || variant == 0x3a6ce5ddee08aa2c : (variant >> 57 & 1) && (variant >> 2 & 1); }
    int through() const { return !(flags & kThrough) ? 0 : variant == 0x2b08d0d296832d08 ? 2 : variant == 0x72915a3182592afa || variant == 0x3c88062e45710164 || variant == 0x2afd54f85960b07f ? 3 : 1; } // 2, 3: less where it faces the eye
    // Of the display and the menus: whether its alpha counts, whether that is its picture's, whether `tint`'s fades it, and whether it says how much of what is behind shows instead.
    enum Panel : unsigned { kSeen = 1, kSeenByPicture = 4, kFades = 8, kClear = 16, kParts = 32, kInverse = 64 }; // (kParts: `past` counts)
    unsigned panel = 0;
    unsigned layers = 3;                                           // the lamps that light it (Lamp::layers)
    float own = 1;                                                 // of a particle's color; the rest is what is behind it, bent
    std::array<float, 4> scroll{};                                 // its picture's coordinates, a second; of one that steps: a part's sizes, parts a second, or which one
    std::array<float, 2> slid(float time) const;                   // by how much they are, over `time`
    std::array<float, 4> card{};                                   // of the pictures of what is far (Scene::cards): one over their width and height, how high their middle is, how many a side; the last below 0: also from below
    std::array<float, 4> tiles{};                                  // the ground's: scales of the noise its tiles are mixed by
};

struct Mesh {
    std::uint64_t vertices = 0, places = 0, indices = 0; // buffers; `places`: position and texture coordinates, four half floats each
    std::uint32_t stride = 0, frame_at = 0;              // of `vertices`, and where in one its packed normal is
    std::uint32_t color_at = ~0u;                        // and its color, if it has one
    std::uint32_t joints_at = ~0u, weights_at = ~0u;     // and what moves it: four bones' numbers, bytes, and their shares, half floats
};

struct Item {
    std::array<float, 16> world;  // column-major
    std::array<float, 16> was;    // in the last frame
    Mesh mesh;
    std::uint32_t count = 0;      // indices; for the ground vertices, three a triangle
    bool wide = false;            // 32-bit indices
    Address material = 0;
    enum Way : std::uint8_t { Solid, Added, Through, Light, Ghost, Decal } way = Solid; // how it is put over what is behind it
    std::array<float, 4> times{1, 1, 1, 1}; // its color, by the values the engine gives the piece (light, not as shown)
    std::array<std::uint32_t, 4> paint{};   // Material::painted(): red in the highest byte, then green, blue
    float layer = 0;                        // Material::many_pictures()
    bool gas = false;             // of Scene::globes: it has no ground
    bool decal = false;           // its material's
    float radius = 0;             // of a ball round its place that holds it, meters; 0: not known
    float below = 0;              // of the ground's pieces: how far any of it reaches below its place, meters; at most the radius
    std::uint8_t fade = 255;      // how much of it is there while it comes or goes, or changes for a finer one: 170 none, 255 all; from 0 on the other's share, all at 85
    std::uint32_t bones = 0, bone_rows = 0; // where in Scene::bones; 0 rows: not moved by any
};

// All of a kind of plant or rock near by, drawn at once: the engine's compute job wrote which of them are seen, and how many.
struct Many {
    Item item;                                            // `world`: within one of them; `count` is not used
    std::uint64_t which = 0, numbers = 0, arguments = 0; // buffers: where each is (176 bytes), the numbers of those seen, the draws' arguments
    std::uint32_t numbers_at = 0, arguments_at = 0;       // bytes
    std::array<float, 3> moved{};                         // added to their places
    std::uint32_t seen = 0, first = 0;                    // how many the draws' arguments say, and from which number on; 0: not known here
    float widest = 0, nearest = 0;                        // the largest one's radius, meters; the largest radius over distance. 0: not known
    std::array<float, 3> middle{};                        // of a ball that holds all that are seen
    float reach = 0;                                      // its radius; 0: not known
};

struct Ground { // what all of a planet's ground shares
    std::array<std::array<float, 4>, 23> average{}, palette{}; // by tile: hue, saturation, value
    std::array<float, 3> planet{};
    std::array<float, 4> scales{};                             // of the noise that mixes its tiles
    float distance = 0;                                        // from the eye, about: far off it is one color
    bool known = false;
};

struct View { std::array<float, 16> view, projection; }; // column-major, depth reversed

// One call of a draw function: the entries of its list.
struct List {
    std::string context; // the shaders asked for, e.g. LIT_DEFER
    enum Kind { Meshes, Ground, ManyOfOne, Stars, Particles, Emitters, Lines, Paths, Grids } kind = Meshes;
    std::vector<Address> entries;
    std::uint32_t pass = 0; // what the call draws into, of_pass()
    bool around() const { return kind == Ground && context == "REFL_DUALP_GGX"; }
    bool rocks() const { return kind == Ground && context == "LIT_DEFER_ASTEROID"; }
    bool panel() const { return kind == Meshes && context == "LIT_FRWD_NS_NP"; } // the display and the menus
    bool globe() const { return kind == Meshes && context.starts_with("PLANET"); } // planets as they are seen from afar
    bool ring() const { return kind == Meshes && context.starts_with("RINGS"); }
    bool galaxy() const { return (kind == Stars && context == "PSTREAM_STARS") || kind == Paths; }
    bool body() const { return kind == Meshes && context == "DEPTHONLY_FRWRD" && pass != 2; } // what can hide those (2: the world's depth)
    bool casts() const { return context == "SHADOW_FADE" || context == "SHADOW_INSTANCE_FADE"; }
};

// What casts shadows on a square around the player, as the sun sees it: `view`'s projection has neither perspective nor a reversed depth, but OpenGL's.
struct Cascade {
    View view{};
    std::vector<Item> meshes, grounds;
    std::vector<Many> many;
};

struct Lamp { // (lamps.h)
    std::array<float, 3> at{};
    float reach = 0;
    std::array<float, 3> along{}; // where it points
    float narrow = -2;            // the cosine of its cone's half angle; -2: it shines all round
    std::array<float, 3> color{}; // Rec. 709, times its strength
    unsigned falloff = 0;         // 0: none but at the end of its reach; 1: one over the distance; 3: over its square; 2: between the two
    bool soft = false;            // the cone is brightest in its middle, as a torch is
    unsigned layers = 15;         // it lights what has one of these in its material's mask
};

// All of a system's stars in one buffer, 48 bytes each: 16: where, seen from the middle, 32: color and a number of its own. A twentieth of them after
// another, by the sides of a body of twenty triangles.
struct Stars {
    std::uint64_t places = 0; // buffer
    std::uint32_t count = 0, side = 0;
    std::array<float, 16> turned{};
};

// The galaxy, as it is shown on its map and while a system is loaded: three buffers of points, 48 bytes each (render/shaders/galaxy.glsl).
struct Galaxy {
    struct Points { std::uint64_t buffer = 0; std::uint32_t count = 0; } stars, haze, dark;
    std::array<float, 2> fade{};  // from which distance on, over one over how much
    std::array<float, 3> drift{}; // of the noise in its haze
    float time = 0;
    std::uint64_t wave = 0, spot = 0, plasma = 0, sparkle = 0, flare = 0, birth = 0; // images
    bool graded = false; // what follows is known (galaxy_colors)
    std::array<std::array<float, 4>, 10> palette{};
    std::array<float, 4> scale{}, cells{}, colors{}, air{}, grade{}, edge{};
};
struct Path { // a line of some pixels' width
    std::vector<std::array<float, 4>> points, colors;
    float width = 0;
    std::uint64_t picture = 0;
};

struct Particle {
    std::array<float, 3> at{};
    float size = 0;               // half its side
    std::array<float, 4> color{}; // Rec. 709, linear
    float turned = 0, picture = 0; // radians; which of its material's pictures, one after another
    float tall = 0;                // as `size`, upwards; less than 0 for either: mirrored
};
struct Emitter { // of dust, smoke, sparks
    Address material = 0;
    float soft = 0;     // how fast it fades in, a meter, from where it meets something
    bool added = false; // to what is behind it
    bool air = false;   // of the weather: gone near the eye
    std::array<float, 2> off{};        // where its middle is on the square, in halves of a side
    enum { Facing, Fixed, Turning } stands = Facing; // Turning: about `up`, towards the eye
    std::array<float, 3> across{}, up{}; // unless it faces the eye
    float edge = 0;                    // seen from the side it fades out: the sine under which it is gone
    std::vector<Particle> particles;
};

struct Line { // a beam
    std::array<float, 3> from{}, to{};
    float width = 0, length = 0;
    std::array<float, 4> color{};
    float shakes = 0;             // of its lightning, as the tool has it now
    std::uint64_t picture = 0, lightning = 0, noise = 0; // images
    std::array<float, 4> how{}, bolt{}, more{}; // gLaserParams, gTextureParams, gAdditionalParams
};

struct Grid { // the edges of a deposit in the ground, which a scan shows
    std::array<float, 16> world{};
    std::uint64_t corners = 0, indices = 0; // the game's buffers: eight of 24 bytes and 18 numbers of two bytes for each edge
    std::uint32_t count = 0;                // of the numbers
    std::uint64_t picture = 0;
    std::array<float, 4> from{}, now{}, spots{}; // gScanParamsPosVec4, ..Cfg1, ..Cfg2
};

struct Scan { std::array<float, 4> from{}, front{}, inside{}; }; // the wave of one (shaders/scan.frag); front's [3] 0: there is none

struct Scene {
    std::vector<Cascade> cascades; // the smallest first
    View view{}, right{}; // the eye's; with `eyes` 2 the left one's, and the right one's
    int eyes = 1;
    const View& eye(int k) const { return k ? right : view; }
    float time = -1; // the engine's clock for what moves by it, seconds; less than 0: not known
    CaveLight cave;
    std::vector<Item> meshes, grounds, over; // over: what is drawn after all that is solid
    std::vector<Item> rocks;                 // asteroids: pieces as the ground's
    Ground rock;                             // their color (its first tile)
    std::vector<Item> around;                // the ground on all sides, also where the view does not reach
    std::vector<Item> globes, rings;         // planets seen from afar, and what is round some of them: where they are, and their materials (sky.h)
    std::vector<Item> panels, body;          // the display and the menus, one over the other as they come; and the player's own body, which can hide them
    std::vector<Many> many, cards;           // cards: those so far off that a flat picture stands for each (Material::card)
    std::vector<Lamp> lamps;
    Stars stars;
    std::vector<Stars> neighbors;            // the nearest systems' suns, each alone in a buffer; brighter, and in its color
    Galaxy galaxy;
    std::vector<Path> paths;
    std::vector<Emitter> emitters;
    std::vector<Line> lines;
    std::vector<Grid> grids;
    Scan scan;
    std::vector<std::array<float, 4>> bones; // rows of matrices, three a bone; after an item's own as many of the last frame's
    std::unordered_map<Address, Material> materials;
};

bool nothing_of(const Item& item, const Scene& scene); // all of it is past Material::past, or faded out (with its radius known)
bool moved(const Item& item, const Scene& scene); // by itself, since the last frame
bool wanted(const List& list); // of the lists in a frame, those that show the scene once, solid; and the shadows'
Item mesh_item(const Memory& memory, Address entry, const Mesh& mesh);
Item ground_item(const Memory& memory, Address entry, std::uint64_t vertices);
void add_bones(const Memory& memory, Address entry, Scene& scene, Item& item);
Many many_item(const Memory& memory, Address entry, const Mesh& mesh, std::span<const std::byte> record); // `record`: the runtime's (scene.c, Many); item.count 0: not to be drawn
bool mesh_layout(const Memory& memory, Address entry, Mesh& mesh); // `stride` and `frame_at`
// An entry of a list, whatever its kind, put into `scene` with its material and bones. `there`: how many vertices the ground's buffer has room for.
struct Buffers { std::uint64_t vertices = 0, places = 0, indices = 0; std::span<const std::byte> many; };
void add_entry(const Memory& memory, List::Kind kind, Address entry, Address group, const Buffers& buffers, std::uint32_t there, Scene& scene);
// A list's own scene into the frame's. `view`: the list's.
void join(Scene& frame, Scene&& part, const List& list, const View& view);
View view_of(const Memory& memory, Address call);
std::uint32_t of_pass(const Memory& memory, Address call);
std::array<View, 2> eyes_of(const Memory& memory, Address frame); // both eyes', from what a call's memory points to; also where no list has them, as in the menus
Material material_of(const Memory& memory, Address material);
Address number_at(const Memory& memory, Address resource, std::string_view name); // where a shader or a material keeps four of its numbers, or 0
bool of_galaxy(const Memory& memory, Address resource); // it holds the numbers galaxy_colors() reads
void galaxy_colors(const Memory& memory, Address resource, Galaxy& to);
struct Rims { std::array<std::array<float, 4>, 6> at{}, color{}; }; // of each planet round here: its middle and radius; the color of its air before its own edge, by the sun whatever the time is here
bool rims_of(const Memory& memory, Address resource, Rims& to); // false: it is no shader that has them
Ground ground_of(const Memory& memory, Address material); // from its atmosphere's
// A material's numbers (its hash and name for each), and its pictures: Vulkan's numbers for the images, 0 for none.
// What the game lays over a whole eye, once the world is drawn: the numbers and pictures of its material kEffects (shaders/effects.frag says what they are).
inline constexpr std::string_view kEffects = "MATERIALS/UI.MATERIAL.MBIN";
struct Effects {
    std::array<float, 4> edges{9, 10, 0, 0}, low{}, hit{}, fade{}, light{1, 1, 1, 0};
    std::uint64_t effect = 0, bumps = 0, clear = 0, camouflage = 0, camouflage_bumps = 0;
    bool any() const { return edges[0] < 0.8f || edges[2] > 0 || fade[3] > 0 || reads(); }
    bool reads() const; // needs the picture itself
};
Effects effects_of(const Memory& memory, Address material);
void each_value(const Memory& memory, Address material, const std::function<void(std::uint64_t, std::string_view, const std::array<float, 4>&)>& tell);
void each_picture(const Memory& memory, Address material, const std::function<void(std::string_view, std::uint64_t)>& tell);

} // namespace nms
