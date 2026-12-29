// Writes down what the game draws in a frame, for tools/assets/frame.py: every pass, draw, copy and compute job, and what they use.
//   NMS_FRAME=<n>:<file>    everything that is made up to frame n, then the commands submitted for it. Slow while it is on.
//                           And before them ("used"), how often each pipeline drew or computed until then, how large its target was, and its first and last frame.
//                           And after it ("frames:"), by which of the game's functions the frame's draws were made: names.sh.
#define _GNU_SOURCE
#include "windows.h"
#define VK_NO_PROTOTYPES
#include <stdarg.h>
#include <execinfo.h>
#include <vulkan/vulkan_core.h>

typedef struct { uint64_t of; char* text; size_t size, room; uint64_t bound; uint32_t w, h; } Buffer;
typedef struct { uint64_t what; uint32_t w, h, times, first, last; char kind; } Used;
enum { USED = 65536 };
static Used used[USED];
enum { BUFFERS = 8192 };
static Buffer buffers[BUFFERS]; // by command buffer
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static FILE* out;
static uint32_t wanted, now;
static int state = -1; // -1 not looked, 0 off, 1 on, 2 done

int frame_recording(void) {
    if (state >= 0) return state == 1;
    const char *s = getenv("NMS_FRAME"), *p = s ? strchr(s, ':') : NULL;
    if (p) wanted = (uint32_t)strtoul(s, NULL, 10), out = fopen(p + 1, "w");
    return state = out != NULL;
}
static Buffer* of(uint64_t h) {
    uint32_t i = (uint32_t)((h >> 4) * 2654435761u) % BUFFERS;
    while (buffers[i].of && buffers[i].of != h) i = (i + 1) % BUFFERS;
    buffers[i].of = h;
    return &buffers[i];
}
static void add(Buffer* b, const char* form, ...) {
    if (b->room - b->size < 1024) b->text = realloc(b->text, b->room = b->room * 2 + 65536);
    va_list v;
    va_start(v, form);
    const int n = vsnprintf(b->text + b->size, b->room - b->size, form, v);
    va_end(v);
    if (n > 0) b->size += (size_t)n < b->room - b->size ? (size_t)n : b->room - b->size - 1;
}
static void use(char kind, uint64_t what, uint32_t w, uint32_t h) {
    uint32_t i = (uint32_t)(((what >> 4) ^ w * 31u ^ h * 7919u ^ (uint32_t)kind) * 2654435761u) % USED;
    while (used[i].kind && (used[i].what != what || used[i].w != w || used[i].h != h || used[i].kind != kind)) i = (i + 1) % USED;
    if (!used[i].kind) used[i] = (Used){what, w, h, 0, now, now, kind};
    used[i].times++, used[i].last = now;
}
typedef struct { void* at[24]; int depth; uint32_t times, indirect; } Way;
static Way ways[512];
static void way(uint32_t indirect) {
    void* at[26];
    const int n = backtrace(at, 26) - 2; // (without this and frame_note)
    for (int i = 0; i < 512 && n > 0; i++) {
        if (ways[i].times && (ways[i].depth != n || memcmp(ways[i].at, at + 2, (size_t)n * sizeof *at))) continue;
        if (!ways[i].times) memcpy(ways[i].at, at + 2, (size_t)n * sizeof *at), ways[i].depth = n;
        ways[i].times++, ways[i].indirect += indirect;
        return;
    }
}
static void say_ways(void) {
    extern const char __executable_start;
    for (int i = 0; i < 512 && ways[i].times; i++) {
        fprintf(stderr, "%u draws, %u of them indirect, frames:", ways[i].times, ways[i].indirect);
        for (int k = 0; k < ways[i].depth; k++) fprintf(stderr, " +%#lx", (uintptr_t)ways[i].at[k] - (uintptr_t)&__executable_start);
        fprintf(stderr, "\n");
    }
}
#define SAY(...) fprintf(out, __VA_ARGS__)
#define T(type, n) ((const type*)A(n))
#define MADE(n) rd64(A(n))

static void stages(const VkPipelineShaderStageCreateInfo* s, uint32_t n) { for (uint32_t i = 0; i < n; i++) SAY(" %x=%#lx", s[i].stage, (uint64_t)s[i].module); }
void frame_shown(uint32_t frame) { // after the frame numbered so was handed over: the next one's commands follow
    pthread_mutex_lock(&lock);
    if (state == 1) { now = frame + 1; if (now == wanted) { for (int i = 0; i < USED; i++) if (used[i].kind) SAY("used %c %#lx %u %u %u %u %u\n", used[i].kind, used[i].what, used[i].w, used[i].h, used[i].times, used[i].first, used[i].last); SAY("frame\n"); } if (now > wanted) SAY("end\n"), fclose(out), say_ways(), state = 2, fprintf(stderr, "vulkan: the frame is written\n"); }
    pthread_mutex_unlock(&lock);
}
void frame_note(CPU* c, const char* name) { // after the call; its arguments are still where they were
    pthread_mutex_lock(&lock);
    if (state != 1) goto done;
#define IS(n) !strcmp(name, "vk" n)
    if (!strncmp(name, "vkCmd", 5)) {
        Buffer* b = of(A(0));
        name += 5;
        if (!strcmp(name, "BeginRenderPass")) b->w = T(VkRenderPassBeginInfo, 1)->renderArea.extent.width, b->h = T(VkRenderPassBeginInfo, 1)->renderArea.extent.height;
        else if (!strcmp(name, "BindPipeline")) b->bound = A(2);
        else if (!strncmp(name, "Draw", 4)) { use('d', b->bound, b->w, b->h); if (now == wanted) way(strstr(name, "Indirect") != NULL); }
        else if (!strncmp(name, "Dispatch", 8)) use('c', b->bound, 0, 0);
        else if (!strncmp(name, "Copy", 4)) use(!strcmp(name, "CopyImageToBuffer") ? 'r' : !strcmp(name, "CopyBufferToImage") ? 't' : !strcmp(name, "CopyBuffer") ? 'b' : 'i', 0, 0, 0);
        if (!strcmp(name, "BeginRenderPass")) {
            const VkRenderPassBeginInfo* i = T(VkRenderPassBeginInfo, 1);
            add(b, "pass %#lx %#lx %u %u\n", (uint64_t)i->renderPass, (uint64_t)i->framebuffer, i->renderArea.extent.width, i->renderArea.extent.height);
        } else if (!strcmp(name, "BeginRenderingKHR")) {
            const VkRenderingInfo* i = T(VkRenderingInfo, 1);
            add(b, "rendering %u %u", i->renderArea.extent.width, i->renderArea.extent.height);
            for (uint32_t k = 0; k < i->colorAttachmentCount; k++) add(b, " %#lx", (uint64_t)i->pColorAttachments[k].imageView);
            add(b, "\n");
        } else if (!strcmp(name, "EndRenderPass") || !strcmp(name, "EndRenderingKHR")) add(b, "endpass\n");
        else if (!strcmp(name, "BindPipeline")) add(b, "pipeline %#lx\n", A(2));
        else if (!strcmp(name, "Draw") || !strcmp(name, "DrawIndexed")) add(b, "draw %u %u\n", U(1), U(2));
        else if (!strcmp(name, "DrawIndirect") || !strcmp(name, "DrawIndexedIndirect")) add(b, "indirect %#lx %lu %u\n", A(1), A(2), U(3));
        else if (!strcmp(name, "Dispatch")) add(b, "dispatch %u %u %u\n", U(1), U(2), U(3));
        else if (!strcmp(name, "DispatchIndirect")) add(b, "dispatchindirect %#lx %lu\n", A(1), A(2));
        else if (!strcmp(name, "ExecuteCommands")) { for (uint32_t k = 0; k < U(1); k++) add(b, "execute %#lx\n", rd64(A(2) + 8 * k)); }
        else if (!strcmp(name, "BeginDebugUtilsLabelEXT")) add(b, "label %.200s\n", T(VkDebugUtilsLabelEXT, 1)->pLabelName);
        else if (!strcmp(name, "EndDebugUtilsLabelEXT")) add(b, "endlabel\n");
        else if (!strcmp(name, "BindVertexBuffers")) add(b, "vertices %u\n", U(2));
        else if (!strcmp(name, "BindDescriptorSets")) add(b, "sets %u\n", U(5));
        else if (!strcmp(name, "PipelineBarrier")) add(b, "barrier %u %u %u\n", U(5), U(7), U(9 - 1));
        else if (!strcmp(name, "CopyImage") || !strcmp(name, "BlitImage") || !strcmp(name, "ResolveImage")) add(b, "%s %#lx %#lx\n", name, A(1), A(3));
        else if (!strncmp(name, "Copy", 4) || !strncmp(name, "Clear", 5) || !strcmp(name, "FillBuffer") || !strcmp(name, "UpdateBuffer")) add(b, "%s\n", name);
    } else if (IS("BeginCommandBuffer")) of(A(0))->size = 0;
    else if (IS("QueueSubmit") && now == wanted) {
        const VkSubmitInfo* s = T(VkSubmitInfo, 2);
        for (uint32_t i = 0; i < U(1); i++) {
            SAY("submit %#lx\n", A(0));
            for (uint32_t k = 0; k < s[i].commandBufferCount; k++) {
                const Buffer* b = of((uint64_t)s[i].pCommandBuffers[k]);
                SAY("commands %#lx\n%.*s", b->of, (int)b->size, b->text ? b->text : "");
                for (const char* at = b->text; at && at < b->text + b->size; at = strchr(at, '\n') + 1) if (!strncmp(at, "execute ", 8)) { const Buffer* e = of(strtoull(at + 8, NULL, 16)); SAY("commands %#lx secondary\n%.*s", e->of, (int)e->size, e->text ? e->text : ""); }
            }
        }
    } else if (IS("CreateImage")) {
        const VkImageCreateInfo* i = T(VkImageCreateInfo, 1);
        SAY("image %#lx %d %u %u %u %u %u %u %#x\n", MADE(3), i->format, i->extent.width, i->extent.height, i->extent.depth, i->mipLevels, i->arrayLayers, i->samples, i->usage);
    } else if (IS("CreateImageView")) {
        const VkImageViewCreateInfo* i = T(VkImageViewCreateInfo, 1);
        SAY("view %#lx %#lx %d %u\n", MADE(3), (uint64_t)i->image, i->format, i->subresourceRange.baseMipLevel);
    } else if (IS("CreateRenderPass")) {
        const VkRenderPassCreateInfo* i = T(VkRenderPassCreateInfo, 1);
        SAY("renderpass %#lx %u", MADE(3), i->subpassCount);
        for (uint32_t k = 0; k < i->attachmentCount; k++) SAY(" %d:%d:%d", i->pAttachments[k].format, i->pAttachments[k].loadOp, i->pAttachments[k].storeOp);
        SAY("\n");
    } else if (IS("CreateRenderPass2") || IS("CreateRenderPass2KHR")) {
        const VkRenderPassCreateInfo2* i = T(VkRenderPassCreateInfo2, 1);
        SAY("renderpass %#lx %u", MADE(3), i->subpassCount);
        for (uint32_t k = 0; k < i->attachmentCount; k++) SAY(" %d:%d:%d", i->pAttachments[k].format, i->pAttachments[k].loadOp, i->pAttachments[k].storeOp);
        SAY("\n");
    } else if (IS("CreateFramebuffer")) {
        const VkFramebufferCreateInfo* i = T(VkFramebufferCreateInfo, 1);
        SAY("framebuffer %#lx %u %u", MADE(3), i->width, i->height);
        for (uint32_t k = 0; k < i->attachmentCount; k++) SAY(" %#lx", (uint64_t)i->pAttachments[k]);
        SAY("\n");
    } else if (IS("CreateShaderModule")) {
        const VkShaderModuleCreateInfo* i = T(VkShaderModuleCreateInfo, 1);
        uint64_t h = 14695981039346656037ull;
        for (size_t k = 0; k < i->codeSize / 4; k++) h = (h ^ i->pCode[k]) * 1099511628211ull;
        SAY("shader %#lx %016lx %lu\n", MADE(3), h, i->codeSize);
    } else if (IS("CreateGraphicsPipelines")) {
        const VkGraphicsPipelineCreateInfo* i = T(VkGraphicsPipelineCreateInfo, 3);
        for (uint32_t k = 0; k < U(2); k++) {
            uint32_t stride = 0;
            if (i[k].pVertexInputState) for (uint32_t v = 0; v < i[k].pVertexInputState->vertexBindingDescriptionCount; v++) stride += i[k].pVertexInputState->pVertexBindingDescriptions[v].stride;
            const VkPipelineColorBlendStateCreateInfo* m = i[k].pColorBlendState;
            SAY("graphics %#lx topology=%d stride=%u blend=%d", rd64(A(5) + 8 * k), i[k].pInputAssemblyState ? i[k].pInputAssemblyState->topology : -1, stride, m && m->attachmentCount ? m->pAttachments[0].blendEnable : 0);
            if (m && m->attachmentCount && m->pAttachments[0].blendEnable) SAY(" factors=%d:%d:%d", m->pAttachments[0].srcColorBlendFactor, m->pAttachments[0].dstColorBlendFactor, m->pAttachments[0].colorBlendOp);
            stages(i[k].pStages, i[k].stageCount);
            SAY("\n");
        }
    } else if (IS("CreateComputePipelines")) {
        const VkComputePipelineCreateInfo* i = T(VkComputePipelineCreateInfo, 3);
        for (uint32_t k = 0; k < U(2); k++) { SAY("compute %#lx", rd64(A(5) + 8 * k)); stages(&i[k].stage, 1); SAY("\n"); }
    }
done:
    pthread_mutex_unlock(&lock);
}
