// The game's pipelines, made by the driver only when something that is seen is drawn with one. With our renderer in VR most of what the game draws is left out (vulkan.c, "What nobody sees"), but it
// asks for a pipeline for each of its materials all the same, and on a headset the driver takes minutes and hundreds of megabytes for those. So each is written down here as it was asked for,
// with its shaders' code, and made at its first draw.
// What such a one is made from has to be there until then: render passes, layouts and sets' layouts are never given back.
// The driver's work is kept from one run to the next in <NMS_HOME>/pipelines.cache.
//   NMS_ALL_PIPELINES=1: each at once, as the game asks
#define _GNU_SOURCE
#include "windows.h"
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include "card.h"
#include "pipelines.h"

#define HOST(name) ({ static PFN_##name f_; if (!f_) f_ = (PFN_##name)vulkan_host(#name); f_; })

typedef struct { uint32_t refs; size_t size, room; off_t at; uint32_t* code; } Module; // (the game's, and one for each pipeline that is still to be made)
typedef struct Block { struct Block* next; _Alignas(16) uint8_t data[]; } Block;
typedef struct {
    pthread_mutex_t making;
    _Atomic uint64_t made; // the driver's
    int compute, tried;
    VkDevice device;
    union { VkGraphicsPipelineCreateInfo g; VkComputePipelineCreateInfo c; } info;
    Block* blocks; // what the info points to
    uint32_t which, length; // of a compute job: its shader (pipelines_compute)
} Pipeline;

static struct { _Atomic uint32_t asked, made, failed, at_once; _Atomic uint64_t ns, code, notes; } count;
static int lazy(void) { static int on = -1; if (on < 0) on = getenv("NMS_RENDER") && getenv("NMS_VR") && !getenv("NMS_GAME_DRAWS") && !getenv("NMS_ALL_PIPELINES"); return on; }

// The code, some 180 MB on a planet, is in a file without a name, not in memory: the system can let go of it, and reads it again for the few that are made.
static int code_file(void) {
    static int f = -1;
    static pthread_mutex_t opening = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&opening);
    if (f == -1) {
        char at[4200];
        snprintf(at, sizeof at, "%s/shaders.XXXXXX", getenv("NMS_HOME") ? getenv("NMS_HOME") : ".");
        f = mkstemp(at);
        if (f >= 0) unlink(at); else f = -2;
    }
    pthread_mutex_unlock(&opening);
    return f;
}
static int code_kept(Module* m, const void* code) {
    static _Atomic int64_t end;
    const int f = code_file();
    m->room = (m->size + 4095) & ~4095ull, m->at = end += (int64_t)m->room, m->at -= (off_t)m->room;
    size_t n = 0;
    while (f >= 0 && n < m->size) { const ssize_t k = pwrite(f, (const char*)code + n, m->size - n, m->at + (off_t)n); if (k <= 0) break; n += (size_t)k; }
    void* p = f >= 0 && n == m->size ? mmap(NULL, m->room, PROT_READ, MAP_SHARED, f, m->at) : MAP_FAILED;
    if (p != MAP_FAILED) { m->code = p; return 1; }
    m->room = 0, m->code = malloc(m->size); // (no room for a file)
    if (m->code) memcpy(m->code, code, m->size);
    return m->code != NULL;
}
static void drop(Module* m) {
    if (!m || __atomic_sub_fetch(&m->refs, 1, __ATOMIC_ACQ_REL)) return;
    count.code -= m->size;
    if (m->room) munmap(m->code, m->room), fallocate(code_file(), FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE, m->at, (off_t)m->room); else free(m->code);
    free(m);
}
static void l_module(CPU* c) {
    const VkShaderModuleCreateInfo* i = P(VkShaderModuleCreateInfo, 1);
    Module* m = calloc(1, sizeof *m);
    if (!m) GIVE((uint32_t)VK_ERROR_OUT_OF_HOST_MEMORY);
    m->refs = 1, m->size = i->codeSize;
    if (!code_kept(m, i->pCode)) { free(m); GIVE((uint32_t)VK_ERROR_OUT_OF_HOST_MEMORY); }
    count.code += m->size;
    wr64(A(3), PTR(m));
    GIVE(0);
}
static void l_module_gone(CPU* c) { drop(P(Module, 1)); }

// ---- What was asked, copied
static void* keep(Pipeline* p, const void* from, size_t size) {
    if (!from || !size) return NULL;
    Block* b = malloc(sizeof *b + size);
    if (!b) abort();
    b->next = p->blocks, p->blocks = b, count.notes += size;
    return memcpy(b->data, from, size);
}
#define KEEP(field, n) (field) = keep(p, (field), sizeof *(field) * (n))
// The structures that come with others. One that is not known here: that pipeline is made at once.
static int keep_chain(Pipeline* p, const void** chain) {
    for (const void** at = chain; *at;) {
        const VkBaseInStructure* s = *at;
        size_t size;
        switch (s->sType) {
        case VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO: size = sizeof(VkPipelineRenderingCreateInfo); break;
        case VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_REQUIRED_SUBGROUP_SIZE_CREATE_INFO: size = sizeof(VkPipelineShaderStageRequiredSubgroupSizeCreateInfo); break;
        case VK_STRUCTURE_TYPE_PIPELINE_FRAGMENT_SHADING_RATE_STATE_CREATE_INFO_KHR: size = sizeof(VkPipelineFragmentShadingRateStateCreateInfoKHR); break;
        case VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_DEPTH_CLIP_STATE_CREATE_INFO_EXT: size = sizeof(VkPipelineRasterizationDepthClipStateCreateInfoEXT); break;
        case VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_CONSERVATIVE_STATE_CREATE_INFO_EXT: size = sizeof(VkPipelineRasterizationConservativeStateCreateInfoEXT); break;
        case VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO: *at = s->pNext; continue; // (it is written to)
        default: { static _Atomic int said; if (said++ < 8) fprintf(stderr, "pipelines: structure %d is not known\n", s->sType); return 0; }
        }
        VkBaseInStructure* const mine = keep(p, s, size);
        *at = mine;
        if (s->sType == VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO) { VkPipelineRenderingCreateInfo* r = (void*)mine; KEEP(r->pColorAttachmentFormats, r->colorAttachmentCount); }
        at = (const void**)&mine->pNext;
    }
    return 1;
}
static int keep_stage(Pipeline* p, VkPipelineShaderStageCreateInfo* s) { // (its code is held apart, by the caller)
    if (!keep_chain(p, &s->pNext)) return 0;
    s->pName = keep(p, s->pName, strlen(s->pName) + 1);
    if (s->pSpecializationInfo) {
        VkSpecializationInfo* z = keep(p, s->pSpecializationInfo, sizeof *z);
        s->pSpecializationInfo = z;
        KEEP(z->pMapEntries, z->mapEntryCount), z->pData = keep(p, z->pData, z->dataSize);
    }
    return 1;
}
static int keep_graphics(Pipeline* p) {
    VkGraphicsPipelineCreateInfo* i = &p->info.g;
    if (!keep_chain(p, &i->pNext)) return 0;
    VkPipelineShaderStageCreateInfo* stages = keep(p, i->pStages, sizeof *stages * i->stageCount);
    i->pStages = stages;
    for (uint32_t k = 0; k < i->stageCount; k++) if (!keep_stage(p, &stages[k])) return 0;
    const VkGraphicsPipelineCreateInfo was = *i;
#define COPY(T, name) T* name = keep(p, was.name, sizeof *name); i->name = name; if (name && !keep_chain(p, &name->pNext)) return 0
    int dynamic_view = 0, dynamic_cut = 0;
    for (uint32_t k = 0; was.pDynamicState && k < was.pDynamicState->dynamicStateCount; k++) dynamic_view |= was.pDynamicState->pDynamicStates[k] == VK_DYNAMIC_STATE_VIEWPORT, dynamic_cut |= was.pDynamicState->pDynamicStates[k] == VK_DYNAMIC_STATE_SCISSOR;
    const int fills = was.pRasterizationState && !was.pRasterizationState->rasterizerDiscardEnable; // (else these may point anywhere)
    if (!fills) i->pViewportState = NULL, i->pMultisampleState = NULL, i->pDepthStencilState = NULL, i->pColorBlendState = NULL;
    COPY(VkPipelineVertexInputStateCreateInfo, pVertexInputState);
    if (pVertexInputState) KEEP(pVertexInputState->pVertexBindingDescriptions, pVertexInputState->vertexBindingDescriptionCount), KEEP(pVertexInputState->pVertexAttributeDescriptions, pVertexInputState->vertexAttributeDescriptionCount);
    COPY(VkPipelineInputAssemblyStateCreateInfo, pInputAssemblyState);
    int tessellates = 0;
    for (uint32_t k = 0; k < i->stageCount; k++) tessellates |= stages[k].stage == VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT;
    if (tessellates) { COPY(VkPipelineTessellationStateCreateInfo, pTessellationState); } else i->pTessellationState = NULL;
    COPY(VkPipelineRasterizationStateCreateInfo, pRasterizationState);
    COPY(VkPipelineDynamicStateCreateInfo, pDynamicState);
    if (pDynamicState) KEEP(pDynamicState->pDynamicStates, pDynamicState->dynamicStateCount);
    if (!fills) return 1;
    COPY(VkPipelineViewportStateCreateInfo, pViewportState);
    if (pViewportState) {
        if (dynamic_view) pViewportState->pViewports = NULL; else KEEP(pViewportState->pViewports, pViewportState->viewportCount);
        if (dynamic_cut) pViewportState->pScissors = NULL; else KEEP(pViewportState->pScissors, pViewportState->scissorCount);
    }
    COPY(VkPipelineMultisampleStateCreateInfo, pMultisampleState);
    if (pMultisampleState) KEEP(pMultisampleState->pSampleMask, (pMultisampleState->rasterizationSamples + 31) / 32);
    COPY(VkPipelineDepthStencilStateCreateInfo, pDepthStencilState);
    COPY(VkPipelineColorBlendStateCreateInfo, pColorBlendState);
    if (pColorBlendState) KEEP(pColorBlendState->pAttachments, pColorBlendState->attachmentCount);
    return 1;
#undef COPY
}
static uint32_t stages_of(Pipeline* p, VkPipelineShaderStageCreateInfo** s) { if (p->compute) return *s = &p->info.c.stage, 1; return *s = (VkPipelineShaderStageCreateInfo*)p->info.g.pStages, p->info.g.stageCount; }
static void forget(Pipeline* p) { for (Block* b = p->blocks; b;) { Block* const n = b->next; free(b); b = n; } p->blocks = NULL; }
static void let_go(Pipeline* p) { // of the shaders and the rest: it is made, or will not be
    if (p->tried) return;
    p->tried = 1;
    VkPipelineShaderStageCreateInfo* s;
    for (uint32_t n = stages_of(p, &s), k = 0; k < n; k++) drop((Module*)s[k].module);
    forget(p);
}

// ---- What the driver keeps
static _Atomic uint64_t cache;
static pthread_mutex_t caching = PTHREAD_MUTEX_INITIALIZER;
static VkDevice cached;
static const char* cache_file(const char* more) {
    static _Thread_local char at[4200];
    const char* home = getenv("NMS_HOME");
    snprintf(at, sizeof at, "%s/pipelines.cache%s", home ? home : ".", more);
    return at;
}
static VkPipelineCache cache_of(VkDevice d) {
    if (cache) return (VkPipelineCache)cache;
    pthread_mutex_lock(&caching);
    if (!cache) {
        size_t size = 0;
        void* was = NULL;
        FILE* f = fopen(cache_file(""), "rb");
        if (f) {
            fseek(f, 0, SEEK_END);
            const long n = ftell(f);
            rewind(f);
            if (n > 0 && (was = malloc((size_t)n))) size = fread(was, 1, (size_t)n, f);
            fclose(f);
        }
        VkPipelineCache made = VK_NULL_HANDLE; // (a driver leaves out what another wrote)
        if (HOST(vkCreatePipelineCache)(d, &(VkPipelineCacheCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO, .initialDataSize = size, .pInitialData = was}, NULL, &made)) made = VK_NULL_HANDLE;
        free(was);
        fprintf(stderr, "pipelines: %.1f MB kept from before\n", (double)size / 1048576);
        cached = d, cache = (uint64_t)made;
    }
    pthread_mutex_unlock(&caching);
    return (VkPipelineCache)cache;
}
static void* cache_kept(void* x) { // (on a thread of its own: it can be tens of megabytes)
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10); // behind everything a frame waits for
    static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
    size_t size = 0;
    void* all = NULL;
    if (pthread_mutex_trylock(&one)) return x;
    if (!HOST(vkGetPipelineCacheData)(cached, (VkPipelineCache)cache, &size, NULL) && size && (all = malloc(size)) && !HOST(vkGetPipelineCacheData)(cached, (VkPipelineCache)cache, &size, all)) {
        FILE* f = fopen(cache_file(".new"), "wb");
        const int whole = f && fwrite(all, 1, size, f) == size;
        if (f && !fclose(f) && whole) { char from[4200]; snprintf(from, sizeof from, "%s", cache_file(".new")); rename(from, cache_file("")); }
    }
    free(all);
    pthread_mutex_unlock(&one);
    return x;
}

// ---- Made
static VkResult make(Pipeline* p) { // (with `making` held)
    VkPipelineShaderStageCreateInfo* s;
    const uint32_t n = stages_of(p, &s);
    VkShaderModule real[8] = {0};
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    VkPipelineShaderStageCreateInfo with[8];
    VkResult r = n <= 8 ? VK_SUCCESS : VK_ERROR_UNKNOWN;
    for (uint32_t k = 0; !r && k < n; k++) {
        const Module* m = (const Module*)s[k].module;
        r = HOST(vkCreateShaderModule)(p->device, &(VkShaderModuleCreateInfo){VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, m->size, m->code}, NULL, &real[k]);
        with[k] = s[k], with[k].module = real[k];
    }
    VkPipeline made = VK_NULL_HANDLE;
    if (!r && p->compute) { VkComputePipelineCreateInfo i = p->info.c; i.stage = with[0]; r = HOST(vkCreateComputePipelines)(p->device, cache_of(p->device), 1, &i, NULL, &made); }
    else if (!r) { VkGraphicsPipelineCreateInfo i = p->info.g; i.pStages = with; r = HOST(vkCreateGraphicsPipelines)(p->device, cache_of(p->device), 1, &i, NULL, &made); }
    for (uint32_t k = 0; k < n && k < 8; k++) if (real[k]) HOST(vkDestroyShaderModule)(p->device, real[k], NULL);
    clock_gettime(CLOCK_MONOTONIC, &b);
    count.ns += (uint64_t)((b.tv_sec - a.tv_sec) * 1000000000ll + b.tv_nsec - a.tv_nsec);
    if (r) { if (count.failed++ < 8) fprintf(stderr, "pipelines: the driver answers %d to one\n", r); }
    else p->made = (uint64_t)made, count.made++;
    let_go(p);
    return r;
}
static uint64_t made_of(Pipeline* p) {
    if (!p) return 0;
    if (!p->made) {
        pthread_mutex_lock(&p->making);
        if (!p->made && !p->tried) make(p);
        pthread_mutex_unlock(&p->making);
    }
    return p->made;
}
static void l_create(CPU* c, int compute) { // (device, cache, count, infos, -, where to)
    VkResult all = VK_SUCCESS;
    for (uint32_t k = 0; k < U(2); k++) {
        Pipeline* p = calloc(1, sizeof *p);
        if (!p) abort();
        pthread_mutex_init(&p->making, NULL), p->compute = compute, p->device = P(void, 0);
        int known;
        if (compute) p->info.c = P(VkComputePipelineCreateInfo, 3)[k], known = keep_chain(p, &p->info.c.pNext) && keep_stage(p, &p->info.c.stage);
        else p->info.g = P(VkGraphicsPipelineCreateInfo, 3)[k], known = keep_graphics(p);
        // (Made from another: only a hint to the driver, and that one may not be there.)
        const VkPipelineCreateFlags hints = VK_PIPELINE_CREATE_DERIVATIVE_BIT | VK_PIPELINE_CREATE_ALLOW_DERIVATIVES_BIT;
        if (compute) p->info.c.flags &= ~hints, p->info.c.basePipelineHandle = VK_NULL_HANDLE, p->info.c.basePipelineIndex = -1;
        else p->info.g.flags &= ~hints, p->info.g.basePipelineHandle = VK_NULL_HANDLE, p->info.g.basePipelineIndex = -1;
        if (!known) { // (as it was asked, while all of it is there)
            forget(p);
            if (compute) p->info.c = P(VkComputePipelineCreateInfo, 3)[k], p->info.c.basePipelineHandle = VK_NULL_HANDLE, p->info.c.flags &= ~hints;
            else p->info.g = P(VkGraphicsPipelineCreateInfo, 3)[k], p->info.g.basePipelineHandle = VK_NULL_HANDLE, p->info.g.flags &= ~hints;
        }
        VkPipelineShaderStageCreateInfo* s;
        for (uint32_t n = stages_of(p, &s), j = 0; j < n; j++) __atomic_add_fetch(&((Module*)s[j].module)->refs, 1, __ATOMIC_RELAXED);
        if (compute) {
            const Module* m = (const Module*)p->info.c.stage.module;
            p->which = 2166136261u, p->length = (uint32_t)m->size;
            for (size_t j = 0; j < m->size / 4; j++) p->which = (p->which ^ m->code[j]) * 16777619u;
            const char* to = getenv("NMS_COMPUTES"); // a folder: each, once, as <number>.spv
            char path[512]; if (to) snprintf(path, sizeof path, "%s/%08x.spv", to, p->which);
            FILE* f = to ? fopen(path, "wbx") : NULL;
            if (f) fwrite(m->code, 1, m->size, f), fclose(f);
        }
        count.asked++;
        if (!known) { count.at_once++; const VkResult r = make(p); if (r) all = r; }
        wr64(A(5) + 8 * k, PTR(p));
    }
    GIVE((uint32_t)all);
}
static void l_graphics(CPU* c) { l_create(c, 0); }
static void l_compute(CPU* c) { l_create(c, 1); }
static void l_gone(CPU* c) {
    Pipeline* p = P(Pipeline, 1);
    if (!p) return;
    if (p->made) HOST(vkDestroyPipeline)(P(void, 0), (VkPipeline)p->made, NULL);
    let_go(p), pthread_mutex_destroy(&p->making), free(p);
}

// ---- Bound: what each command buffer is to draw with, until it does
enum { BUFFERS = 1 << 14 };
static struct { _Atomic uint64_t of; _Atomic uint64_t next; } bound[BUFFERS]; // (each is recorded by one thread at a time)
static uint32_t slot(uint64_t of) {
    for (uint32_t i = (uint32_t)((of ^ of >> 21) * 2654435761u) >> 18;; i = (i + 1) % BUFFERS) {
        uint64_t is = bound[i].of;
        if (is == of) return i;
        if (!is && (__atomic_compare_exchange_n((uint64_t*)&bound[i].of, &is, of, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) || is == of)) return i;
    }
}
static _Thread_local Pipeline* computes; // the last one this thread bound for compute jobs
uint32_t pipelines_compute(uint32_t* size) { // which shader that is: a number made of its code, the same on all machines
    if (size) *size = computes ? computes->length : 0;
    return computes ? computes->which : 0;
}
static void l_bind(CPU* c) {
    if (U(1) == VK_PIPELINE_BIND_POINT_COMPUTE) computes = P(Pipeline, 2);
    if (U(1) == VK_PIPELINE_BIND_POINT_GRAPHICS) { bound[slot(A(0))].next = A(2); return; }
    const uint64_t p = made_of(P(Pipeline, 2));
    if (p) HOST(vkCmdBindPipeline)(P(void, 0), (VkPipelineBindPoint)U(1), (VkPipeline)p);
}
void pipelines_begin(uint64_t commands) { if (lazy()) bound[slot(commands)].next = 0; }
int pipelines_draw(uint64_t commands) { // before a draw that is seen: 0 if there is nothing to draw it with
    if (!lazy()) return 1;
    const uint32_t i = slot(commands);
    Pipeline* const p = (Pipeline*)(uintptr_t)bound[i].next;
    if (!p) return 1; // (bound already)
    const uint64_t real = made_of(p);
    if (!real) return 0;
    HOST(vkCmdBindPipeline)((VkCommandBuffer)(uintptr_t)commands, VK_PIPELINE_BIND_POINT_GRAPHICS, (VkPipeline)real);
    bound[i].next = 0;
    return 1;
}
uint64_t pipelines_made(void) { return count.made; }
void pipelines_said(void) {
    static uint32_t kept;
    pthread_t t;
    if (cache && count.made != kept && !pthread_create(&t, NULL, cache_kept, NULL)) pthread_detach(t), kept = count.made;
    if (count.asked) fprintf(stderr, "pipelines: %u asked for, %u made in %.1f s (%u at once, %u failed); notes %.1f MB, shaders' code %.1f MB\n", count.asked, count.made, (double)count.ns / 1e9, count.at_once, count.failed, (double)count.notes / 1048576, (double)count.code / 1048576);
}

static void l_kept(CPU* c) { (void)c; }
static void l_named(CPU* c) { // (an object's name: ours are not the driver's)
    const VkDebugUtilsObjectNameInfoEXT* i = P(VkDebugUtilsObjectNameInfoEXT, 1);
    if (i->objectType == VK_OBJECT_TYPE_PIPELINE || i->objectType == VK_OBJECT_TYPE_SHADER_MODULE) GIVE(0);
    const PFN_vkSetDebugUtilsObjectNameEXT f = (PFN_vkSetDebugUtilsObjectNameEXT)vulkan_host("vkSetDebugUtilsObjectNameEXT");
    GIVE(f ? (uint32_t)f(P(void, 0), i) : 0);
}
static void l_none(CPU* c) { *P(uint32_t, 2) = 0; GIVE(0); }
static const Entry own[] = {{"vkCreateShaderModule", l_module}, {"vkDestroyShaderModule", l_module_gone}, {"vkCreateGraphicsPipelines", l_graphics}, {"vkCreateComputePipelines", l_compute}, {"vkDestroyPipeline", l_gone},
    {"vkCmdBindPipeline", l_bind}, {"vkDestroyRenderPass", l_kept}, {"vkDestroyPipelineLayout", l_kept}, {"vkDestroyDescriptorSetLayout", l_kept}, {"vkSetDebugUtilsObjectNameEXT", l_named},
    {"vkGetPipelineExecutablePropertiesKHR", l_none}, {"vkGetPipelineExecutableStatisticsKHR", l_none}, {"vkGetPipelineExecutableInternalRepresentationsKHR", l_none}, {0}};
Import* pipelines_import(const char* name) { if (!lazy()) return NULL; for (const Entry* e = own; e->name; e++) if (!strcmp(e->name, name)) return e->does; return NULL; }
