// The game's own picture after each pass of a frame, to see which pass makes what.
//   NMS_PASSES=<n>:<folder>    the color targets of every pass recorded during frame n, as <order>-<target>-<shader's hash>.ppm (up to 1280 wide; bright
//                              values are pressed below white), with -a for the alpha of those that have one, .raw as it was, and list.txt. tools/assets/frame.py knows the hashes.
//   NMS_SAMPLED=<hash>         also all that is sampled with that shader, as it is after its pass: in the list, target 100 and up by binding
#define _GNU_SOURCE
#include "windows.h"
#define VK_NO_PROTOTYPES
#include <math.h>
#include <vulkan/vulkan_core.h>
#include "scene.h"

enum { HASH = 1 << 18, SHOTS = 1024, ROOM = 1400 << 20, TARGETS = 7 };
typedef struct { uint64_t of, a[TARGETS]; uint32_t n, w, h, layers, format, final[8]; } Thing; // an image, a view, a pass, a frame buffer, a pipeline, a command buffer
static Thing things[HASH];
typedef struct { uint64_t commands, shader; uint64_t at; uint32_t w, h, format, target, order; } Shot;
static Shot shots[SHOTS];
static uint32_t shot_count, wanted, submits;
static uint64_t sampled; // the shader
typedef struct { uint64_t set; uint64_t view[32]; uint8_t layout[32]; } Set;
static Set sets[1 << 16];
static Set* set_of(uint64_t h) { uint32_t i = (uint32_t)((h ^ h >> 21) * 2654435761u >> 7) % (1 << 16); while (sets[i].set && sets[i].set != h) i = (i + 1) % (1 << 16); sets[i].set = h; return &sets[i]; }
static uint64_t used;
static VkBuffer buffer;
static uint8_t* bytes;
static char folder[256];
static int state = -1; // 0 off, 1 before the frame, 2 in it, 3 done
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static void* (*host)(const char*);

int passes_wanted(void) {
    if (state < 0) {
        const char *s = getenv("NMS_PASSES"), *p = s ? strchr(s, ':') : NULL;
        if (getenv("NMS_SAMPLED")) sampled = strtoull(getenv("NMS_SAMPLED"), NULL, 16);
        if (p) wanted = (uint32_t)strtoul(s, NULL, 10), snprintf(folder, sizeof folder, "%s", p + 1);
        state = p != NULL;
    }
    return state && state < 3;
}
static Thing* thing(uint64_t h) {
    uint32_t i = (uint32_t)((h ^ h >> 21) * 2654435761u >> 7) % HASH;
    while (things[i].of && things[i].of != h) i = (i + 1) % HASH;
    things[i].of = h;
    return &things[i];
}
static uint32_t size_of(uint32_t f) {
    switch (f) {
        case VK_FORMAT_R8_UNORM: return 1;
        case VK_FORMAT_R8G8_UNORM: case VK_FORMAT_R16_UNORM: case VK_FORMAT_R16_SFLOAT: return 2;
        case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SRGB: case VK_FORMAT_A2B10G10R10_UNORM_PACK32: case VK_FORMAT_B10G11R11_UFLOAT_PACK32: case VK_FORMAT_R16G16_SFLOAT: case VK_FORMAT_R32_SFLOAT: return 4;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return 8;
        case VK_FORMAT_R32G32B32A32_SFLOAT: return 16;
    }
    return 0;
}
#define T(type, n) ((const type*)A(n))
#define IS(n) !strcmp(name, "vk" n)
static void copy_one(VkCommandBuffer b, Thing* commands, uint64_t shader, uint64_t view, VkImageLayout layout, uint32_t target) {
    const uint64_t image = thing(view)->a[0];
    const Thing* i = thing(image);
    const uint32_t each = size_of(i->format), mip = thing(view)->n, w = i->w >> mip ? i->w >> mip : 1, h = i->h >> mip ? i->h >> mip : 1;
    fprintf(stderr, "passes: %016lx samples %u: image %#lx %ux%u format %u, %u layers\n", shader, target - 100, image, w, h, i->format, i->layers);
    const uint64_t size = ((uint64_t)w * h * each + 255) & ~255ull;
    if (!each || w > 1280 || !i->layers || shot_count == SHOTS || used + size > ROOM) return;
    VkImageMemoryBarrier m = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT, layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, (VkImage)image, {VK_IMAGE_ASPECT_COLOR_BIT, mip, 1, 0, 1}};
    const PFN_vkCmdPipelineBarrier barrier = (PFN_vkCmdPipelineBarrier)host("vkCmdPipelineBarrier");
    barrier(b, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &m);
    ((PFN_vkCmdCopyImageToBuffer)host("vkCmdCopyImageToBuffer"))(b, (VkImage)image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &(VkBufferImageCopy){.bufferOffset = used, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, mip, 0, 1}, .imageExtent = {w, h, 1}});
    m.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m.newLayout = layout, m.dstAccessMask |= VK_ACCESS_MEMORY_WRITE_BIT;
    barrier(b, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &m);
    shots[shot_count++] = (Shot){commands->of, shader, used, w, h, i->format, target, 0};
    used += size;
}
static void copy(VkCommandBuffer b, Thing* commands) {
    if (commands->a[4]) {
        const Set* s = set_of(commands->a[4]);
        commands->a[4] = 0;
        for (uint32_t k = 0; k < 32; k++) if (s->view[k]) copy_one(b, commands, sampled, s->view[k], s->layout[k], 100 + k);
    }
    const Thing *pass = thing(commands->a[0]), *frame = thing(commands->a[1]), *pipeline = thing(commands->a[2]);
    for (uint32_t k = 0, target = 0; k < frame->n && k < pass->n && k < TARGETS; k++) {
        const uint64_t image = thing(frame->a[k])->a[0];
        const Thing* i = thing(image);
        const uint32_t each = size_of(i->format), w = frame->w, h = frame->h;
        const uint64_t size = ((uint64_t)w * h * each + 255) & ~255ull;
        if (!each || w > 1280 || i->layers != 1 || shot_count == SHOTS || used + size > ROOM) continue;
        const uint32_t mip = (uint32_t)thing(frame->a[k])->n;
        VkImageMemoryBarrier m = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT, pass->final[k], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
            (VkImage)image, {VK_IMAGE_ASPECT_COLOR_BIT, mip, 1, 0, 1}};
        const PFN_vkCmdPipelineBarrier barrier = (PFN_vkCmdPipelineBarrier)host("vkCmdPipelineBarrier");
        barrier(b, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &m);
        ((PFN_vkCmdCopyImageToBuffer)host("vkCmdCopyImageToBuffer"))(b, (VkImage)image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &(VkBufferImageCopy){.bufferOffset = used, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, mip, 0, 1}, .imageExtent = {w, h, 1}});
        m.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m.newLayout = pass->final[k], m.dstAccessMask |= VK_ACCESS_MEMORY_WRITE_BIT;
        barrier(b, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &m);
        shots[shot_count++] = (Shot){commands->of, pipeline->a[0], used, w, h, i->format, target++, 0};
        used += size;
    }
}
void passes_note(CPU* c, const char* name) { // after the call; its arguments are still where they were
    if (state <= 0 || state > 2) return;
    pthread_mutex_lock(&lock);
    if (IS("CreateImage")) { const VkImageCreateInfo* i = T(VkImageCreateInfo, 1); Thing* t = thing(rd64(A(3))); t->format = i->format, t->w = i->extent.width, t->h = i->extent.height, t->layers = i->samples == 1 ? i->arrayLayers : 0; }
    else if (IS("CreateImageView")) { const VkImageViewCreateInfo* i = T(VkImageViewCreateInfo, 1); Thing* t = thing(rd64(A(3))); t->a[0] = (uint64_t)i->image, t->n = i->subresourceRange.baseMipLevel; }
    else if (IS("CreateRenderPass")) { const VkRenderPassCreateInfo* i = T(VkRenderPassCreateInfo, 1); Thing* t = thing(rd64(A(3))); t->n = i->attachmentCount; for (uint32_t k = 0; k < t->n && k < 8; k++) t->final[k] = i->pAttachments[k].finalLayout; }
    else if (IS("CreateRenderPass2") || IS("CreateRenderPass2KHR")) { const VkRenderPassCreateInfo2* i = T(VkRenderPassCreateInfo2, 1); Thing* t = thing(rd64(A(3))); t->n = i->attachmentCount; for (uint32_t k = 0; k < t->n && k < 8; k++) t->final[k] = i->pAttachments[k].finalLayout; }
    else if (IS("CreateFramebuffer")) { const VkFramebufferCreateInfo* i = T(VkFramebufferCreateInfo, 1); Thing* t = thing(rd64(A(3))); t->n = i->attachmentCount, t->w = i->width, t->h = i->height; for (uint32_t k = 0; k < t->n && k < TARGETS; k++) t->a[k] = (uint64_t)i->pAttachments[k]; }
    else if (IS("CreateShaderModule")) { const VkShaderModuleCreateInfo* i = T(VkShaderModuleCreateInfo, 1); uint64_t h = 14695981039346656037ull; for (size_t k = 0; k < i->codeSize / 4; k++) h = (h ^ i->pCode[k]) * 1099511628211ull; thing(rd64(A(3)))->a[0] = h; }
    else if (IS("CreateGraphicsPipelines")) { const VkGraphicsPipelineCreateInfo* i = T(VkGraphicsPipelineCreateInfo, 3); for (uint32_t k = 0; k < U(2); k++) for (uint32_t s = 0; s < i[k].stageCount; s++) if (i[k].pStages[s].stage == VK_SHADER_STAGE_FRAGMENT_BIT) thing(rd64(A(5) + 8 * k))->a[0] = thing((uint64_t)i[k].pStages[s].module)->a[0]; for (uint32_t k = 0; k < U(2); k++) {
            const VkPipelineColorBlendStateCreateInfo* b = i[k].pColorBlendState; const VkPipelineDepthStencilStateCreateInfo* d = i[k].pDepthStencilState;
            Thing* t = thing(((const uint64_t*)A(5))[k]);
            t->a[1] = 1;
            if (b && b->attachmentCount) { const VkPipelineColorBlendAttachmentState* o = b->pAttachments; t->a[3] = (uint64_t)o->blendEnable | (uint64_t)o->srcColorBlendFactor << 8 | (uint64_t)o->dstColorBlendFactor << 16 | (uint64_t)o->srcAlphaBlendFactor << 24 | (uint64_t)o->dstAlphaBlendFactor << 32; }
            if (d) t->a[4] = (uint64_t)d->depthTestEnable | (uint64_t)d->depthWriteEnable << 1 | (uint64_t)d->depthCompareOp << 8;
        } }
    else if (IS("UpdateDescriptorSets")) {
        const VkWriteDescriptorSet* w = T(VkWriteDescriptorSet, 2);
        for (uint32_t k = 0; k < U(1); k++) if (w[k].pImageInfo && w[k].descriptorType <= VK_DESCRIPTOR_TYPE_STORAGE_IMAGE) for (uint32_t j = 0; j < w[k].descriptorCount && w[k].dstBinding + j < 32; j++) { Set* s = set_of((uint64_t)w[k].dstSet); s->view[w[k].dstBinding + j] = (uint64_t)w[k].pImageInfo[j].imageView, s->layout[w[k].dstBinding + j] = (uint8_t)w[k].pImageInfo[j].imageLayout; }
    }
    if (state == 2) {
        if (!strncmp(name, "vkCmdBeginRenderPass", 20)) { const VkRenderPassBeginInfo* i = T(VkRenderPassBeginInfo, 1); Thing* t = thing(A(0)); t->a[0] = (uint64_t)i->renderPass, t->a[1] = (uint64_t)i->framebuffer, t->a[2] = 0; }
        else if (IS("CmdBindPipeline")) {
            thing(A(0))->a[2] = A(2);
            const Thing* p = thing(A(2)); // (also those in the command buffers that a pass is put together from: list.txt does not have them)
            if (p->a[1]) fprintf(stderr, "passes: bound in %#lx: %016lx, blends %s: %lu %lu, alpha %lu %lu; depth test %lu by %lu, writes %lu\n", A(0), p->a[0], p->a[3] & 1 ? "yes" : "no", p->a[3] >> 8 & 255, p->a[3] >> 16 & 255, p->a[3] >> 24 & 255, p->a[3] >> 32 & 255, p->a[4] & 1, p->a[4] >> 8 & 255, p->a[4] >> 1 & 1);
        }
        else if (!strncmp(name, "vkCmdEndRenderPass", 18)) { Thing* t = thing(A(0)); if (t->a[0]) copy((VkCommandBuffer)A(0), t), t->a[0] = 0; }
        else if (IS("CmdBindDescriptorSets")) { const uint64_t* s = T(uint64_t, 5); for (uint32_t k = 0; k < U(4); k++) if (U(3) + k == 1) thing(A(0))->a[3] = s[k]; }
        else if (sampled && !strncmp(name, "vkCmdDraw", 9)) { Thing* t = thing(A(0)); if (thing(t->a[2])->a[0] == sampled) t->a[4] = t->a[3]; }
        else if (IS("QueueSubmit")) { const VkSubmitInfo* s = T(VkSubmitInfo, 2); for (uint32_t i = 0; i < U(1); i++) for (uint32_t k = 0; k < s[i].commandBufferCount; k++) { submits++; for (uint32_t j = 0; j < shot_count; j++) if (shots[j].commands == (uint64_t)s[i].pCommandBuffers[k] && !shots[j].order) shots[j].order = submits; } }
    }
    pthread_mutex_unlock(&lock);
}
static float small(uint32_t v, int bits) { // an unsigned float of 5 bits of exponent and so many of fraction
    const uint32_t e = v >> bits & 31, m = v & ((1u << bits) - 1);
    return e ? ldexpf(1 + (float)m / (float)(1u << bits), (int)e - 15) : ldexpf((float)m / (float)(1u << bits), -14);
}
static float half(uint16_t v) { return (v >> 15 ? -1.f : 1.f) * small(v & 0x7fff, 10); }
static void read_one(uint32_t f, const uint8_t* p, float o[4]) {
    uint32_t v; const float* r = (const float*)p; const uint16_t* h = (const uint16_t*)p;
    o[3] = 1;
    switch (f) {
        case VK_FORMAT_R8_UNORM: o[0] = o[1] = o[2] = p[0] / 255.f; break;
        case VK_FORMAT_R8G8_UNORM: o[0] = p[0] / 255.f, o[1] = p[1] / 255.f, o[2] = 0; break;
        case VK_FORMAT_R16_UNORM: o[0] = o[1] = o[2] = h[0] / 65535.f; break;
        case VK_FORMAT_R16_SFLOAT: o[0] = o[1] = o[2] = half(h[0]); break;
        case VK_FORMAT_R16G16_SFLOAT: o[0] = half(h[0]), o[1] = half(h[1]), o[2] = 0; break;
        case VK_FORMAT_R32_SFLOAT: o[0] = o[1] = o[2] = r[0]; break;
        case VK_FORMAT_B10G11R11_UFLOAT_PACK32: memcpy(&v, p, 4), o[0] = small(v & 2047, 6), o[1] = small(v >> 11 & 2047, 6), o[2] = small(v >> 22, 5); break;
        case VK_FORMAT_A2B10G10R10_UNORM_PACK32: memcpy(&v, p, 4), o[0] = (v & 1023) / 1023.f, o[1] = (v >> 10 & 1023) / 1023.f, o[2] = (v >> 20 & 1023) / 1023.f, o[3] = (v >> 30) / 3.f; break;
        case VK_FORMAT_R16G16B16A16_SFLOAT: for (int k = 0; k < 4; k++) o[k] = half(h[k]); break;
        case VK_FORMAT_R32G32B32A32_SFLOAT: memcpy(o, r, 16); break;
        default: for (int k = 0; k < 4; k++) o[k] = p[k] / 255.f;
    }
}
void passes_shown(uint32_t frame, VkDevice device, uint32_t kind, void* (*h)(const char*)) {
    if (!passes_wanted()) return;
#define VK(name) const PFN_##name name = (PFN_##name)h(#name)
    VK(vkCreateBuffer); VK(vkAllocateMemory); VK(vkBindBufferMemory); VK(vkMapMemory); VK(vkDeviceWaitIdle);
    pthread_mutex_lock(&lock);
    if (state == 1 && frame >= wanted) {
        VkDeviceMemory memory;
        host = h;
        if (vkCreateBuffer(device, &(VkBufferCreateInfo){VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = ROOM, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT}, NULL, &buffer) || vkAllocateMemory(device, &(VkMemoryAllocateInfo){VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, ROOM, kind}, NULL, &memory)
            || vkBindBufferMemory(device, buffer, memory, 0) || vkMapMemory(device, memory, 0, ROOM, 0, (void**)&bytes)) state = 3, fprintf(stderr, "passes: no memory\n");
        else state = 2;
    } else if (state == 2 && frame > wanted) {
        state = 3;
        vkDeviceWaitIdle(device);
        char path[512];
        snprintf(path, sizeof path, "%s/list.txt", folder);
        FILE* list = fopen(path, "w");
        uint32_t n = 0;
        for (uint32_t o = 1; o <= submits; o++) for (uint32_t j = 0; j < shot_count; j++) if (shots[j].order == o) {
            const Shot* s = &shots[j];
            if (!s->target) n++;
            if (list) fprintf(list, "%03u %u %016lx %ux%u format %u\n", n, s->target, s->shader, s->w, s->h, s->format);
            const uint32_t each = size_of(s->format);
            snprintf(path, sizeof path, "%s/%03u-%u-%016lx.raw", folder, n, s->target, s->shader);
            FILE* const raw = fopen(path, "wb");
            if (raw) fwrite(bytes + s->at, each, (size_t)s->w * s->h, raw), fclose(raw);
            for (int alpha = 0; alpha < (s->format == VK_FORMAT_R16G16B16A16_SFLOAT || s->format == VK_FORMAT_R8G8B8A8_UNORM ? 2 : 1); alpha++) {
                snprintf(path, sizeof path, "%s/%03u-%u-%016lx%s.ppm", folder, n, s->target, s->shader, alpha ? "-a" : "");
                FILE* f = fopen(path, "wb");
                uint8_t row[1280 * 3];
                if (!f) continue;
                fprintf(f, "P6 %u %u 255\n", s->w, s->h);
                for (uint32_t y = 0; y < s->h; y++) {
                    for (uint32_t x = 0; x < s->w; x++) {
                        float v[4];
                        read_one(s->format, bytes + s->at + ((uint64_t)y * s->w + x) * each, v);
                        for (int k = 0; k < 3; k++) { const float t = alpha ? v[3] : v[k]; row[3 * x + (uint32_t)k] = (uint8_t)(255 * (t > 0 ? powf(t / (1 + t), 1 / 2.2f) : 0)); }
                    }
                    fwrite(row, 3, s->w, f);
                }
                fclose(f);
            }
        }
        if (list) fclose(list);
        fprintf(stderr, "passes: written: %u passes, %u targets, %.0f MB\n", n, shot_count, (double)used / 1e6);
    }
    pthread_mutex_unlock(&lock);
}
