// What the game's menu (NanoVG's draws, in the pass of 2320x1080) is made of, and how much of it changes from frame to frame.
//   NMS_MENU=<n>:<count>    for so many frames from frame n: its draws, how many differ from the frame before (corners, or the values given to the shader), and how often its
//                           triangles cover the picture. For the first of them also its largest draws. The areas are before NanoVG's own clipping, which is done in the shader.
#define _GNU_SOURCE
#include "windows.h"
#define VK_NO_PROTOTYPES
#include <math.h>
#include <vulkan/vulkan_core.h>

enum { HASH = 1 << 18, DRAWS = 8192 };
typedef struct { uint64_t of, memory, at; uint8_t* mapped; uint32_t topology; uint64_t buffer[4], from[4], range[4]; uint8_t moves[4]; } Thing; // a memory, a buffer, a pipeline, a descriptor set
typedef struct { float value[48]; uint32_t topology, count, first; const uint8_t* corners; const uint8_t* values[4]; uint32_t size[4]; uint64_t shape, look; float area; } Draw;
static Thing things[HASH];
static Draw draws[DRAWS], before[DRAWS];
static uint32_t count, count_before, from, frames, shown_large;
static int state = -1, in;
static uint64_t pass_of, pipeline, vertices, vertices_from, sets[4];
static uint32_t offset[4][4];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
uint32_t vulkan_frame(void);
int menu_wanted(void) {
    if (state < 0) { const char* s = getenv("NMS_MENU"), *p = s ? strchr(s, ':') : NULL; if (p) from = (uint32_t)atoi(s), frames = (uint32_t)atoi(p + 1); state = p != NULL; }
    return state;
}
static Thing* thing(uint64_t h) {
    uint32_t i = (uint32_t)((h ^ h >> 21) * 2654435761u >> 7) % HASH;
    while (things[i].of && things[i].of != h) i = (i + 1) % HASH;
    things[i].of = h;
    return &things[i];
}
static const uint8_t* bytes_of(uint64_t buffer, uint64_t at) { const Thing *b = thing(buffer), *m = thing(b->memory); return m->mapped ? m->mapped + b->at + at : NULL; }
static uint64_t hash(uint64_t h, const uint8_t* p, size_t n) { for (size_t k = 0; p && k < n; k++) h = (h ^ p[k]) * 1099511628211ull; return h; }
static void say(void) {
    double area = 0, wide = 0; uint32_t shapes = 0, looks = 0, unknown = 0, word[48] = {0};
    for (uint32_t k = 0; k < count; k++) {
        Draw* d = &draws[k];
        d->shape = hash(14695981039346656037ull + d->topology, d->corners, (size_t)d->count * 16), d->look = 14695981039346656037ull, d->area = 0;
        if (d->values[0]) memcpy(d->value, d->values[0], d->size[0] < sizeof d->value ? d->size[0] : sizeof d->value);
        d->value[2] = d->value[3] = 0; // (filling after the picture's size: whatever was there, as is all past the 48 values)
        d->look = hash(d->look, (const uint8_t*)d->value, sizeof d->value);
        for (int w = 0; w < 48 && k < count_before; w++) if (memcmp(&d->value[w], &before[k].value[w], 4)) word[w]++;
        if (!d->corners || !d->values[0]) unknown++;
        const float* v = (const float*)d->corners;
        for (uint32_t t = 0; v && t + 2 < d->count; t += d->topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST ? 3 : 1) {
            const float *a = v + (d->topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN ? 0 : t * 4), *b = v + (t + 1) * 4, *c = v + (t + 2) * 4;
            d->area += fabsf((b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])) / 2;
        }
        area += d->area; if (d->area > 100000) wide += d->area;
        if (k >= count_before || before[k].shape != d->shape) shapes++;
        if (k >= count_before || before[k].look != d->look) looks++;
    }
    fprintf(stderr, "menu: frame %u: %u draws (%u before), %u with other corners, %u with other values, %u not known; %.2f times the picture, %.2f of it by draws of over 100000\n", vulkan_frame(), count, count_before, shapes, looks, unknown, area / (2320. * 1080), wide / (2320. * 1080));
    if (looks && count_before) { fprintf(stderr, "menu:   values that differ, by place:"); for (int w = 0; w < 48; w++) if (word[w]) fprintf(stderr, " %d:%u", w, word[w]); fprintf(stderr, "\n"); }
    for (int n = 0; !shown_large && n < 24; n++) {
        Draw* most = &draws[0];
        for (uint32_t k = 1; k < count; k++) if (draws[k].area > most->area) most = &draws[k];
        const float* v = (const float*)most->corners;
        if (!v) break;
        fprintf(stderr, "menu:   draw %u, topology %u, %u corners, area %.0f, from %.0f %.0f; values", (uint32_t)(most - draws), most->topology, most->count, most->area, v[0], v[1]);
        for (int s = 0; s < 4; s++) if (most->values[s]) { fprintf(stderr, " |%u:", most->size[s]); for (uint32_t k = 0; k < most->size[s] / 4 && k < 48; k++) fprintf(stderr, " %.3g", ((const float*)most->values[s])[k]); }
        fprintf(stderr, "\n"), most->area = 0;
    }
    shown_large = 1;
    memcpy(before, draws, sizeof before), count_before = count;
}
#define T(type, n) ((const type*)A(n))
#define IS(n) !strcmp(name, "vk" n)
void menu_note(CPU* c, const char* name) { // after the call; its arguments are still where they were
    if (state != 1) return;
    pthread_mutex_lock(&lock);
    if (IS("MapMemory")) { if (!(uint32_t)c->rax) thing(A(1))->mapped = (uint8_t*)rd64(A(5)) - A(2); }
    else if (IS("BindBufferMemory")) { Thing* b = thing(A(1)); b->memory = A(2), b->at = A(3); }
    else if (IS("BindBufferMemory2") || IS("BindBufferMemory2KHR")) { const VkBindBufferMemoryInfo* i = T(VkBindBufferMemoryInfo, 2); for (uint32_t k = 0; k < U(1); k++) { Thing* b = thing((uint64_t)i[k].buffer); b->memory = (uint64_t)i[k].memory, b->at = i[k].memoryOffset; } }
    else if (IS("CreateGraphicsPipelines")) { const VkGraphicsPipelineCreateInfo* i = T(VkGraphicsPipelineCreateInfo, 3); for (uint32_t k = 0; k < U(2); k++) if (i[k].pInputAssemblyState) thing(rd64(A(5) + 8 * k))->topology = i[k].pInputAssemblyState->topology; }
    else if (IS("UpdateDescriptorSets")) {
        const VkWriteDescriptorSet* w = T(VkWriteDescriptorSet, 2);
        for (uint32_t k = 0; k < U(1); k++) if (w[k].descriptorType >= VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER && w[k].descriptorType <= VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC && w[k].dstBinding < 4) {
            Thing* s = thing((uint64_t)w[k].dstSet); const uint32_t b = w[k].dstBinding;
            s->buffer[b] = (uint64_t)w[k].pBufferInfo->buffer, s->from[b] = w[k].pBufferInfo->offset, s->range[b] = w[k].pBufferInfo->range, s->moves[b] = w[k].descriptorType >= VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        }
    }
    else if (vulkan_frame() - from >= frames) {}
    else if (!strncmp(name, "vkCmdBeginRenderPass", 20)) { const VkRenderPassBeginInfo* i = T(VkRenderPassBeginInfo, 1); if (i->renderArea.extent.width == 2320) pass_of = A(0), in = 1; }
    else if (in && A(0) == pass_of) {
        if (!strncmp(name, "vkCmdEndRenderPass", 18)) in = 0;
        else if (IS("CmdBindPipeline")) pipeline = A(2);
        else if (IS("CmdBindVertexBuffers")) { if (!U(1)) vertices = rd64(A(3)), vertices_from = rd64(A(4)); }
        else if (IS("CmdBindDescriptorSets")) {
            const uint64_t* s = T(uint64_t, 5); const uint32_t* o = T(uint32_t, 7); uint32_t next = 0;
            for (uint32_t k = 0; k < U(4); k++) if (U(3) + k < 4) { sets[U(3) + k] = s[k]; for (int b = 0; b < 4; b++) offset[U(3) + k][b] = thing(s[k])->moves[b] && next < U(6) ? o[next++] : 0; }
        }
        else if (IS("CmdDraw") && count < DRAWS) {
            Draw* d = &draws[count++]; int n = 0;
            *d = (Draw){.topology = thing(pipeline)->topology, .count = U(1), .first = U(3), .corners = bytes_of(vertices, vertices_from + (uint64_t)U(3) * 16)};
            for (int k = 0; k < 4; k++) for (int b = 0; b < 4 && sets[k]; b++) { const Thing* s = thing(sets[k]); if (s->buffer[b] && n < 4) d->values[n] = bytes_of(s->buffer[b], s->from[b] + offset[k][b]), d->size[n++] = s->range[b] < 512 ? (uint32_t)s->range[b] : 512; }
        }
    }
    else if (IS("QueueSubmit") && count) say(), count = 0;
    pthread_mutex_unlock(&lock);
}
