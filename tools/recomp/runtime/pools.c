// The game's small blocks (up to 128 KB, 14 sizes, 1004 MB): it links every free one to the next when it starts, which takes 760 MB of memory for nothing yet.
// Here what it has not come to is given back, and linked again shortly before it does. (0x142C9C2E0 takes a block: lift_all.py lets it call us first.)
#include "windows.h"
#include <sys/mman.h>

typedef struct { int32_t count, size; uint64_t head, base; int32_t _18, _1c, taken, used; } Pool; // head: the first free one's number, above it a count of changes; each free one begins with the next one's number, the last with -1
typedef struct { int32_t count, _4; Pool* pools; } Pools;
enum { SIZES = 32, AHEAD = 256 }; // blocks: more than there are threads that may be taking one
static Pools* ours;
static uint32_t linked[SIZES]; // the blocks before this one are linked
static pthread_mutex_t linking = PTHREAD_MUTEX_INITIALIZER;

static uint32_t step(const Pool* p) { const uint32_t n = (1u << 20) / (uint32_t)p->size; return n < AHEAD ? AHEAD : n; }
static void link_to(int k, uint32_t to) { // (what the game writes itself; the one at `to` - 1 leads on already)
    const Pool* p = &ours->pools[k];
    if (to > (uint32_t)p->count) to = (uint32_t)p->count;
    for (uint32_t i = linked[k]; i < to; i++) wr32(p->base + (uint64_t)i * (uint32_t)p->size, i + 1 < (uint32_t)p->count ? i + 1 : ~0u);
    __atomic_store_n(&linked[k], to, __ATOMIC_RELEASE);
}
static int close_to_end(int k) { const uint32_t h = (uint32_t)__atomic_load_n(&ours->pools[k].head, __ATOMIC_ACQUIRE), l = __atomic_load_n(&linked[k], __ATOMIC_ACQUIRE); return h != ~0u && h + AHEAD >= l && l < (uint32_t)ours->pools[k].count; }

void pools_ready(CPU* c) { // (rcx: the pools, edx: how many bytes are asked for)
    Pools* const of = P(Pools, 0);
    if (!ours) { // (the first of all blocks: there is one thread yet)
        if (getenv("NMS_ALL_LINKED") || of->count > SIZES) return;
        ours = of;
        for (int k = 0; k < of->count; k++) {
            const Pool* p = &of->pools[k];
            if (p->taken || (uint32_t)p->head) { linked[k] = (uint32_t)p->count; continue; } // (not as we know it)
            const uint64_t from = (p->base + (uint64_t)step(p) * (uint32_t)p->size + 4095) & ~4095ull, to = (p->base + (uint64_t)p->count * (uint32_t)p->size) & ~4095ull;
            linked[k] = (uint32_t)p->count;
            if (from < to && !madvise((void*)from, to - from, MADV_DONTNEED)) linked[k] = step(p);
        }
    }
    if (of != ours) return;
    for (int k = 0; k < ours->count; k++) if ((uint32_t)ours->pools[k].size >= U(1) && close_to_end(k)) {
        pthread_mutex_lock(&linking);
        while (close_to_end(k)) link_to(k, linked[k] + step(&ours->pools[k]));
        pthread_mutex_unlock(&linking);
    }
}
