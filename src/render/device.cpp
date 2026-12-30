// One Vulkan instance and device for the game and for SDL_GPU, without a change to SDL: this library is what SDL (and an OpenXR
// runtime, which SDL gives the same function) takes for Vulkan's loader. SDL makes its device on a thread of its own, begun when the game
// makes its instance; what the game asked for is added there, and the game's two calls get the same handles as answers.

#include "render/device.h"

#include "render/gpu_context.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace nms {
namespace {

PFN_vkGetInstanceProcAddr loader; // the system's
PFN_vkGetDeviceProcAddr device_loader;

std::mutex lock;
std::condition_variable changed;
pthread_mutex_t* queue_lock;
const VkInstanceCreateInfo* game_instance;
const VkDeviceCreateInfo* game_device;
VkPhysicalDevice game_card;
VkInstance the_instance;
VkDevice the_device;
uint32_t the_family;
bool tried, ended; // the device was asked for; SDL's thread is through
VkResult result = VK_ERROR_INITIALIZATION_FAILED;
std::unique_ptr<gt3r::render::GpuContext> context;
thread_local VkImageUsageFlags more_usage;
thread_local VkImage last_image;
thread_local VkDeviceMemory last_memory;
thread_local std::uint32_t first_level; // of a borrowed image: the first to be seen
thread_local std::uint64_t borrowed; // the game's, that SDL is to take for one it makes
thread_local bool made_it;           // what those are for is made. What SDL makes after it, before it returns, is of its own: it closes gaps in its memory as it submits
void one_more() { if (made_it) borrowed = 0, more_usage = 0; made_it = true; }

template <class F> F instance_function(const char* name) { return reinterpret_cast<F>(loader(the_instance, name)); }
template <class F> F of_device(const char* name) { return reinterpret_cast<F>(device_loader(the_device, name)); }

void add(std::vector<const char*>& all, const char* const* names, uint32_t count) {
    for (uint32_t k = 0; k < count; k++)
        if (std::none_of(all.begin(), all.end(), [&](const char* have) { return !std::strcmp(have, names[k]); })) all.push_back(names[k]);
}
void add_features(VkPhysicalDeviceFeatures& to, const VkPhysicalDeviceFeatures& from) {
    auto* const a = reinterpret_cast<VkBool32*>(&to);
    const auto* const b = reinterpret_cast<const VkBool32*>(&from);
    for (size_t k = 0; k < sizeof to / sizeof *a; k++) a[k] |= b[k];
}

// What the card does not have is named and left out: the game's own drawing, which would want it, is mostly not done.
void keep_what_is_there(VkPhysicalDevice card, VkPhysicalDeviceFeatures& features, std::vector<const char*>& extensions) {
    VkPhysicalDeviceFeatures has{};
    instance_function<PFN_vkGetPhysicalDeviceFeatures>("vkGetPhysicalDeviceFeatures")(card, &has);
    auto* const want = reinterpret_cast<VkBool32*>(&features);
    const auto* const can = reinterpret_cast<const VkBool32*>(&has);
    for (size_t k = 0; k < sizeof has / sizeof *can; k++) if (want[k] && !can[k]) want[k] = VK_FALSE, std::fprintf(stderr, "render: the card is without feature %zu of VkPhysicalDeviceFeatures\n", k);
    const auto list = instance_function<PFN_vkEnumerateDeviceExtensionProperties>("vkEnumerateDeviceExtensionProperties");
    uint32_t n = 0;
    list(card, nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> all(n);
    list(card, nullptr, &n, all.data());
    std::erase_if(extensions, [&](const char* name) {
        const bool gone = std::none_of(all.begin(), all.end(), [&](const VkExtensionProperties& e) { return !std::strcmp(e.extensionName, name); });
        if (gone) std::fprintf(stderr, "render: the card is without %s\n", name);
        return gone;
    });
}

// ---- What SDL gets in place of the driver's own

VkResult create_instance(const VkInstanceCreateInfo* asked, const VkAllocationCallbacks*, VkInstance* made) {
    std::lock_guard hold(lock);
    if (!the_instance) { // (SDL makes one to see whether it can, and then another)
        VkApplicationInfo app = asked->pApplicationInfo ? *asked->pApplicationInfo : VkApplicationInfo{VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr, nullptr, 0, nullptr, 0, VK_API_VERSION_1_0};
        if (game_instance->pApplicationInfo) app.apiVersion = std::max(app.apiVersion, game_instance->pApplicationInfo->apiVersion);
        std::vector<const char*> extensions, layers;
        for (const VkInstanceCreateInfo* i : {asked, game_instance}) add(extensions, i->ppEnabledExtensionNames, i->enabledExtensionCount), add(layers, i->ppEnabledLayerNames, i->enabledLayerCount);
        VkInstanceCreateInfo info = *asked;
        info.pApplicationInfo = &app;
        info.enabledExtensionCount = uint32_t(extensions.size()), info.ppEnabledExtensionNames = extensions.data();
        info.enabledLayerCount = uint32_t(layers.size()), info.ppEnabledLayerNames = layers.data();
        const VkResult r = reinterpret_cast<PFN_vkCreateInstance>(loader(nullptr, "vkCreateInstance"))(&info, nullptr, &the_instance);
        if (r != VK_SUCCESS) return the_instance = nullptr, r;
        device_loader = instance_function<PFN_vkGetDeviceProcAddr>("vkGetDeviceProcAddr");
        changed.notify_all();
    }
    *made = the_instance;
    return VK_SUCCESS;
}
void destroy_instance(VkInstance, const VkAllocationCallbacks*) {} // (it is the game's, too)
void destroy_device(VkDevice, const VkAllocationCallbacks*) {}

VkResult create_device(VkPhysicalDevice card, const VkDeviceCreateInfo* asked, const VkAllocationCallbacks*, VkDevice* made) {
    std::unique_lock hold(lock);
    if (tried) return VK_ERROR_INITIALIZATION_FAILED;
    changed.wait(hold, [] { return game_device; });
    tried = true;
    if (card != game_card) return std::fprintf(stderr, "render: the game chose another graphics card than SDL\n"), VK_ERROR_INITIALIZATION_FAILED;

    // The game's structures, with what SDL and the headset's runtime want put into them, or after them.
    VkPhysicalDeviceFeatures features{};
    VkPhysicalDeviceVulkan11Features* v11 = nullptr;
    std::vector<VkStructureType> there;
    VkBaseOutStructure* last = nullptr;
    for (auto* s = static_cast<VkBaseOutStructure*>(const_cast<void*>(game_device->pNext)); s; s = s->pNext) {
        there.push_back(s->sType), last = s;
        if (s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES) v11 = reinterpret_cast<VkPhysicalDeviceVulkan11Features*>(s);
        if (s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2) return std::fprintf(stderr, "render: the game asks for features in a way not seen before\n"), VK_ERROR_INITIALIZATION_FAILED;
    }
    if (game_device->pEnabledFeatures) add_features(features, *game_device->pEnabledFeatures);
    if (asked->pEnabledFeatures) add_features(features, *asked->pEnabledFeatures);
    VkDeviceCreateInfo info = *game_device;
    VkPhysicalDeviceVulkan11Features had{};
    if (v11) had = *v11;
    VkBaseOutStructure* const end = last;
    for (auto *s = static_cast<VkBaseOutStructure*>(const_cast<void*>(asked->pNext)), *next = s; s; s = next) {
        next = s->pNext;
        if (s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2) { add_features(features, reinterpret_cast<VkPhysicalDeviceFeatures2*>(s)->features); continue; }
        if (v11) { // (these may not be there beside it)
            if (s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES) { v11->multiview |= reinterpret_cast<VkPhysicalDeviceMultiviewFeatures*>(s)->multiview; continue; }
            if (s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SAMPLER_YCBCR_CONVERSION_FEATURES) { v11->samplerYcbcrConversion |= reinterpret_cast<VkPhysicalDeviceSamplerYcbcrConversionFeatures*>(s)->samplerYcbcrConversion; continue; }
            if (s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_16BIT_STORAGE_FEATURES || s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROTECTED_MEMORY_FEATURES || s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DRAW_PARAMETERS_FEATURES ||
                s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VARIABLE_POINTERS_FEATURES) continue; // (SDL lists them, and wants none of what is in them)
        }
        if (std::find(there.begin(), there.end(), s->sType) != there.end()) { std::fprintf(stderr, "render: both ask for structure %d; the game's is taken\n", s->sType); continue; }
        s->pNext = nullptr;
        if (last) last->pNext = s; else info.pNext = s;
        last = s;
    }
    std::vector<const char*> extensions;
    for (const VkDeviceCreateInfo* i : {game_device, asked}) add(extensions, i->ppEnabledExtensionNames, i->enabledExtensionCount);
    keep_what_is_there(card, features, extensions);
    info.enabledExtensionCount = uint32_t(extensions.size()), info.ppEnabledExtensionNames = extensions.data();
    info.pEnabledFeatures = &features;
    // The queues: the first of its family is SDL's, and the game's.
    std::vector<VkDeviceQueueCreateInfo> queues(game_device->pQueueCreateInfos, game_device->pQueueCreateInfos + game_device->queueCreateInfoCount);
    the_family = asked->pQueueCreateInfos[0].queueFamilyIndex;
    if (std::none_of(queues.begin(), queues.end(), [](const VkDeviceQueueCreateInfo& q) { return q.queueFamilyIndex == the_family; })) queues.push_back(asked->pQueueCreateInfos[0]);
    info.queueCreateInfoCount = uint32_t(queues.size()), info.pQueueCreateInfos = queues.data();

    const VkResult r = instance_function<PFN_vkCreateDevice>("vkCreateDevice")(card, &info, nullptr, &the_device);
    if (end) end->pNext = nullptr; // (the game's memory as it was)
    if (v11) { VkBaseOutStructure* const after = static_cast<VkBaseOutStructure*>(v11->pNext); *v11 = had, v11->pNext = after; }
    std::fprintf(stderr, "render: one device for the game and SDL, %zu extensions, %d\n", extensions.size(), r);
    if (r != VK_SUCCESS) return the_device = nullptr, r;
    *made = the_device;
    return r;
}

// (SDL wants memory for what is borrowed: it gets a little, of a kind it has nothing else in, so that it never moves these to close gaps.)
void little(VkMemoryRequirements* need) {
    static const std::uint32_t unused = [] {
        VkPhysicalDeviceMemoryProperties kinds;
        instance_function<PFN_vkGetPhysicalDeviceMemoryProperties>("vkGetPhysicalDeviceMemoryProperties")(game_card, &kinds);
        std::uint32_t bits = 0;
        for (std::uint32_t k = 0; k < kinds.memoryTypeCount; k++) if (!kinds.memoryTypes[k].propertyFlags) bits |= 1u << k;
        return bits;
    }();
    need->size = 256, need->alignment = 256;
    if (need->memoryTypeBits & unused) need->memoryTypeBits &= unused;
}
constexpr VkDeviceSize kWhole = 64 << 20; // SDL's LARGE_ALLOCATION_INCREMENT
void image_needs(VkDevice d, VkImage i, VkMemoryRequirements* need) {
    static const auto real = of_device<PFN_vkGetImageMemoryRequirements>("vkGetImageMemoryRequirements");
    real(d, i, need);
    if (borrowed || (more_usage && last_memory)) little(need);
    if (!borrowed && more_usage && last_memory) need->size = kWhole; // (all of an allocation: without gaps it is never moved. The others' has none while none of them is released)
}
VkResult allocate(VkDevice d, const VkMemoryAllocateInfo* asked, const VkAllocationCallbacks* a, VkDeviceMemory* made) {
    static const auto real = of_device<PFN_vkAllocateMemory>("vkAllocateMemory");
    VkMemoryAllocateInfo info = *asked;
    if (more_usage && last_memory) info.allocationSize = 256; // (nothing is ever in it)
    return real(d, &info, a, made);
}
void buffer_needs(VkDevice d, VkBuffer b, VkMemoryRequirements* need) {
    static const auto real = of_device<PFN_vkGetBufferMemoryRequirements>("vkGetBufferMemoryRequirements");
    real(d, b, need);
    if (borrowed) little(need);
}
VkResult bind_image(VkDevice d, VkImage i, VkDeviceMemory m, VkDeviceSize at) {
    static const auto real = of_device<PFN_vkBindImageMemory>("vkBindImageMemory");
    return borrowed || (more_usage && last_memory) ? VK_SUCCESS : real(d, i, m, at);
}
VkResult bind_buffer(VkDevice d, VkBuffer b, VkDeviceMemory m, VkDeviceSize at) {
    static const auto real = of_device<PFN_vkBindBufferMemory>("vkBindBufferMemory");
    return borrowed ? VK_SUCCESS : real(d, b, m, at);
}
void barrier(VkCommandBuffer c, VkPipelineStageFlags from, VkPipelineStageFlags to, VkDependencyFlags f, uint32_t n, const VkMemoryBarrier* m, uint32_t bn, const VkBufferMemoryBarrier* b, uint32_t in, const VkImageMemoryBarrier* i) {
    static const auto real = of_device<PFN_vkCmdPipelineBarrier>("vkCmdPipelineBarrier");
    if (!borrowed) real(c, from, to, f, n, m, bn, b, in, i); // (else SDL's first, from no layout: what is in the image would be lost)
}
VkResult create_buffer(VkDevice to, const VkBufferCreateInfo* asked, const VkAllocationCallbacks* a, VkBuffer* made) {
    static const auto real = of_device<PFN_vkCreateBuffer>("vkCreateBuffer");
    one_more();
    if (borrowed) return *made = reinterpret_cast<VkBuffer>(borrowed), VK_SUCCESS;
    return real(to, asked, a, made);
}
VkResult create_image(VkDevice to, const VkImageCreateInfo* asked, const VkAllocationCallbacks* a, VkImage* made) {
    one_more();
    if (borrowed) return *made = reinterpret_cast<VkImage>(borrowed), VK_SUCCESS;
    static const auto real = of_device<PFN_vkCreateImage>("vkCreateImage");
    VkImageCreateInfo info = *asked;
    info.usage |= more_usage;
    const VkResult r = real(to, &info, a, made);
    if (r != VK_SUCCESS || !more_usage) return r;
    // The game's own: it keeps the image's number, so SDL may not move it to close gaps, as it does with what is in its memory. It gets memory of its own.
    VkMemoryRequirements need;
    of_device<PFN_vkGetImageMemoryRequirements>("vkGetImageMemoryRequirements")(to, *made, &need);
    VkPhysicalDeviceMemoryProperties kinds;
    instance_function<PFN_vkGetPhysicalDeviceMemoryProperties>("vkGetPhysicalDeviceMemoryProperties")(game_card, &kinds);
    std::uint32_t kind = 0;
    while (kind < kinds.memoryTypeCount && !(need.memoryTypeBits >> kind & 1 && kinds.memoryTypes[kind].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) kind++;
    const VkMemoryAllocateInfo own{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, need.size, kind};
    VkResult held = kind < kinds.memoryTypeCount ? of_device<PFN_vkAllocateMemory>("vkAllocateMemory")(to, &own, nullptr, &last_memory) : VK_ERROR_OUT_OF_DEVICE_MEMORY;
    if (held == VK_SUCCESS) held = of_device<PFN_vkBindImageMemory>("vkBindImageMemory")(to, *made, last_memory, 0);
    if (held != VK_SUCCESS) return of_device<PFN_vkDestroyImage>("vkDestroyImage")(to, *made, nullptr), held;
    return last_image = *made, VK_SUCCESS;
}
VkResult create_view(VkDevice d, const VkImageViewCreateInfo* asked, const VkAllocationCallbacks* a, VkImageView* made) {
    static const auto real = of_device<PFN_vkCreateImageView>("vkCreateImageView");
    VkImageViewCreateInfo info = *asked;
    if (first_level && borrowed && info.image == reinterpret_cast<VkImage>(borrowed)) info.subresourceRange.baseMipLevel = first_level, info.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
    return real(d, &info, a, made);
}

struct Held {
    Held() { pthread_mutex_lock(queue_lock); }
    ~Held() { pthread_mutex_unlock(queue_lock); }
};
VkResult queue_submit(VkQueue q, uint32_t n, const VkSubmitInfo* i, VkFence f) {
    static const auto real = of_device<PFN_vkQueueSubmit>("vkQueueSubmit");
    const Held held;
    return real(q, n, i, f);
}
VkResult queue_wait(VkQueue q) {
    static const auto real = of_device<PFN_vkQueueWaitIdle>("vkQueueWaitIdle");
    const Held held;
    return real(q);
}
VkResult device_wait(VkDevice d) {
    static const auto real = of_device<PFN_vkDeviceWaitIdle>("vkDeviceWaitIdle");
    const Held held;
    return real(d);
}
VkResult queue_present(VkQueue q, const VkPresentInfoKHR* i) {
    static const auto real = of_device<PFN_vkQueuePresentKHR>("vkQueuePresentKHR");
    const Held held;
    return real(q, i);
}

PFN_vkVoidFunction for_instance(VkInstance from, const char* name);
PFN_vkVoidFunction for_device(VkDevice from, const char* name);
PFN_vkVoidFunction own(const char* name) {
#define OWN(vk, ours) if (!std::strcmp(name, #vk)) return reinterpret_cast<PFN_vkVoidFunction>(static_cast<PFN_##vk>(ours));
    OWN(vkGetInstanceProcAddr, for_instance) OWN(vkGetDeviceProcAddr, for_device)
    OWN(vkCreateInstance, create_instance) OWN(vkDestroyInstance, destroy_instance) OWN(vkCreateDevice, create_device) OWN(vkDestroyDevice, destroy_device)
    OWN(vkAllocateMemory, allocate) OWN(vkCreateImage, create_image) OWN(vkCreateImageView, create_view) OWN(vkCreateBuffer, create_buffer) OWN(vkGetImageMemoryRequirements, image_needs) OWN(vkGetBufferMemoryRequirements, buffer_needs)
    OWN(vkBindImageMemory, bind_image) OWN(vkBindBufferMemory, bind_buffer) OWN(vkCmdPipelineBarrier, barrier)
    OWN(vkQueueSubmit, queue_submit) OWN(vkQueueWaitIdle, queue_wait) OWN(vkDeviceWaitIdle, device_wait) OWN(vkQueuePresentKHR, queue_present)
#undef OWN
    return nullptr;
}
PFN_vkVoidFunction for_instance(VkInstance from, const char* name) {
    if (const PFN_vkVoidFunction f = own(name)) return f;
    // (Another way to the queue would go around the lock: an OpenXR runtime may use it.)
    if (!std::strncmp(name, "vkQueue", 7)) std::fprintf(stderr, "render: %s is handed out without the queue's lock\n", name);
    return loader(from, name);
}
PFN_vkVoidFunction for_device(VkDevice from, const char* name) {
    if (const PFN_vkVoidFunction f = own(name)) return f;
    if (!std::strncmp(name, "vkQueue", 7)) std::fprintf(stderr, "render: %s is handed out without the queue's lock\n", name);
    return device_loader(from, name);
}

void open() {
    Dl_info about{};
    dladdr(reinterpret_cast<void*>(&open), &about);
    SDL_SetHint(SDL_HINT_VULKAN_LIBRARY, about.dli_fname);
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
#ifndef SDL_PLATFORM_ANDROID
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen"); // (no window yet, on the PC)
#endif
    std::unique_ptr<gt3r::render::GpuContext> made;
    if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        gt3r::render::GpuOptions options;
        options.msaa = 1, options.vsync = false, options.multiview = true;
        options.debug = SDL_getenv("NMS_VALIDATE") != nullptr;
        if (const char* v = SDL_getenv("NMS_VR"); v && !SDL_strcmp(v, "xr")) options.xr = options.xr_multiview = true; // (through the OpenXR runtime)
        made = gt3r::render::GpuContext::create(nullptr, options);
    }
    if (!made) std::fprintf(stderr, "render: no device: %s\n", SDL_GetError());
    const std::lock_guard hold(lock);
    context = std::move(made), ended = true;
    if (context && the_device) result = VK_SUCCESS;
    changed.notify_all();
}

} // namespace

VkResult make_instance(const VkInstanceCreateInfo* asked, pthread_mutex_t* queue, VkInstance* made) {
    std::unique_lock hold(lock);
    if (the_instance) return *made = the_instance, VK_SUCCESS;
#ifdef SDL_PLATFORM_ANDROID
    void* const library = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
#else
    void* const library = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
#endif
    loader = library ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(library, "vkGetInstanceProcAddr")) : nullptr;
    if (!loader) return VK_ERROR_INITIALIZATION_FAILED;
    game_instance = asked, queue_lock = queue;
    std::thread(open).detach();
    changed.wait(hold, [] { return the_instance || ended; });
    // (Only create_instance() above reads what `asked` points to, and it is through.)
    if (!the_instance) return VK_ERROR_INITIALIZATION_FAILED;
    *made = the_instance;
    return VK_SUCCESS;
}

VkResult make_device(VkPhysicalDevice card, const VkDeviceCreateInfo* asked, VkDevice* made) {
    std::unique_lock hold(lock);
    if (game_device) return VK_ERROR_INITIALIZATION_FAILED; // (the game makes one)
    game_card = card, game_device = asked;
    changed.notify_all();
    changed.wait(hold, [] { return ended; });
    if (result == VK_SUCCESS) *made = the_device;
    return result;
}

gt3r::render::GpuContext* gpu() { return context.get(); }
VkDevice device() { return the_device; }
uint32_t queue_family() { return the_family; }
void with_queue(const std::function<void()>& what) { const Held held; what(); }
PFN_vkVoidFunction device_function(const char* name) { return device_loader(the_device, name); }

SDL_GPUTexture* make_texture(const SDL_GPUTextureCreateInfo& info, VkImageUsageFlags usage, VkImage* image, VkDeviceMemory* memory) {
    made_it = false, more_usage = usage, last_image = VK_NULL_HANDLE, last_memory = VK_NULL_HANDLE;
    SDL_GPUTexture* const t = SDL_CreateGPUTexture(context->device(), &info);
    more_usage = 0, *image = last_image, *memory = last_memory;
    return t;
}

SDL_GPUBuffer* borrow(VkBuffer buffer, Uint32 size) {
    const SDL_GPUBufferCreateInfo info{SDL_GPU_BUFFERUSAGE_VERTEX | SDL_GPU_BUFFERUSAGE_INDEX | SDL_GPU_BUFFERUSAGE_INDIRECT | SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, size, 0};
    made_it = false, borrowed = reinterpret_cast<std::uint64_t>(buffer);
    SDL_GPUBuffer* const b = SDL_CreateGPUBuffer(context->device(), &info);
    borrowed = 0;
    return b;
}
SDL_GPUTexture* borrow(VkImage image, const SDL_GPUTextureCreateInfo& info, Uint32 from) {
    first_level = from;
    made_it = false, borrowed = reinterpret_cast<std::uint64_t>(image);
    SDL_GPUTexture* const t = SDL_CreateGPUTexture(context->device(), &info);
    borrowed = 0, first_level = 0;
    return t;
}

} // namespace nms

// What SDL looks for in Vulkan's library.
extern "C" __attribute__((visibility("default"))) PFN_vkVoidFunction vkGetInstanceProcAddr(VkInstance from, const char* name) { return nms::for_instance(from, name); }
