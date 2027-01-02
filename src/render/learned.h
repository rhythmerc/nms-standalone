#pragma once

// What the running game's own meshes, pictures and pieces of ground are like: each is read back from the card once, when it is first seen, and
// looked at on a thread of its own. Until then nothing is known of it, and it is drawn whole, wherever it is.

#include "render/scene_renderer.h"
#include "scene/shapes.h"

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace nms {

class Learned {
public:
    explicit Learned(SDL_GPUDevice* device);
    ~Learned();
    Learned(const Learned&) = delete;
    Learned& operator=(const Learned&) = delete;

    struct Bytes { SDL_GPUBuffer* buffer = nullptr; std::uint32_t size = 0; };
    using Find = std::function<Bytes(std::uint64_t)>; // the game's buffer of that number

    // Each asks for what is not known yet.
    float radius(const Item& mesh, const Find& find);   // in the world, about its place; 0: not known
    void ground(Item& piece, const Find& find, const std::array<float, 3>* planet); // its radius, and how far below its place it reaches (without the planet's middle: as far)
    Resources::Simpler simpler(const Item& mesh, int across) const;
    Resources::Shared shared(const Item& piece) const;
    bool solid(std::uint64_t picture, SDL_GPUTexture* texture, std::uint32_t format, std::uint32_t width, std::uint32_t height); // (Vulkan's format)

    // Once a frame, before what is known is asked for: what the last frame's commands read back is handed to the thread (they must be through), and what it has found out is put on the card.
    void begin(SDL_GPUCommandBuffer* cmd, std::uint32_t number, std::uint32_t done); // number: how many frames were submitted before this; done: with how many the card is
    void read_back(SDL_GPUCommandBuffer* cmd); // some of what was asked for
    bool reads(std::uint64_t which) const; // the last frame copies from it
    void gone(std::uint64_t which);            // a buffer or picture the game has destroyed, or written anew

    struct Count { int meshes = 0, pictures = 0, pieces = 0, waiting = 0; std::uint64_t bytes = 0; } count; // known; all that was read

private:
    static constexpr std::uint32_t kEach = 4u << 20, kMost = 32u << 20; // bytes a frame; of one thing alone
    static constexpr std::uint32_t kAgain = 120; // frames: some small pictures are not filled yet when they are first drawn, so each is looked at twice
    static constexpr std::uint32_t kPage = 16u << 20;
    struct Key {
        std::uint64_t a, b;
        std::uint32_t count;
        bool operator==(const Key&) const = default;
    };
    struct Hash { std::size_t operator()(const Key& k) const { std::uint64_t h = (k.a * 0x9e3779b97f4a7c15u ^ k.b) * 0x9e3779b97f4a7c15u ^ k.count; return std::size_t(h ^ h >> 31); } };
    enum class What { Mesh, Picture, Piece };
    struct Level { std::uint32_t first = 0, count = 0; bool known = false; };
    static constexpr int kLevels = 8; // 4, 8 .. 512 across
    struct Page { SDL_GPUBuffer* buffer = nullptr; std::vector<std::array<std::uint32_t, 2>> free; }; // from, to; in order
    struct Room { int page = -1; std::uint32_t at = 0, size = 0; };
    struct Entry {
        std::uint64_t id = 0; // of what was asked; 0: it cannot be known
        bool known = false, solid = false, wide = false, twice = false;
        float radius = 0, below = 0;
        std::array<Level, kLevels> levels{};
        Room vertices, indices;
    };
    struct Job {
        std::uint64_t id = 0;
        What what{};
        Key key{};
        std::array<float, 3> up{}; // of a piece; 0: not known
        bool wide = false;
        std::uint32_t format = 0, width = 0, height = 0;
        SDL_GPUTexture* texture = nullptr;
        Bytes from[2];
        std::uint32_t at[2]{}, size = 0; // in what is read back
        std::vector<std::byte> bytes;
    };
    struct Result { Job job; Entry found; std::vector<std::byte> vertices, indices; }; // (without the job's bytes)

    Entry* ask(Job job); // null: known not to work
    void work();
    static Result look_at(const Job& job);
    Room room(std::vector<Page>& pages, std::uint32_t size, std::uint32_t each, SDL_GPUBufferUsageFlags usage);
    void leave(std::vector<Page>& pages, Room& room);

    SDL_GPUDevice* device_;
    std::unordered_map<Key, Entry, Hash> known_;
    std::unordered_multimap<std::uint64_t, Key> by_name_; // which entries are of a buffer or picture
    std::uint64_t next_ = 0;
    std::uint32_t frame_ = 0;
    std::deque<Job> asked_;
    std::deque<std::pair<std::uint32_t, Job>> again_; // from which frame on
    std::vector<Job> reading_;
    std::uint32_t number_ = 0, read_in_ = 0; // this frame's; that of the frame `reading_` is copied in
    std::vector<Page> vertices_, indices_;
    SDL_GPUTransferBuffer *back_ = nullptr, *up_ = nullptr;

    std::mutex lock_;
    std::condition_variable more_;
    std::deque<Job> todo_;
    std::deque<Result> done_;
    bool over_ = false;
    std::thread thread_;
};

} // namespace nms
