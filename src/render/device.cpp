// One Vulkan instance and device for the game and for SDL_GPU, without a change to SDL: this library is what SDL (and an OpenXR
// runtime, which SDL gives the same function) takes for Vulkan's loader. SDL makes its device on a thread of its own, begun when the game
// makes its instance; what the game asked for is added there, and the game's two calls get the same handles as answers.

#include "render/device.h"

#include "render/gpu_context.h"
#include "render/registers.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>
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
// The game's structures of switches: how large, and the extension they come with (none: Vulkan's own, by its version).
struct Switches { VkStructureType type; size_t size; const char* extension; };
constexpr Switches kSwitches[] = {
    {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, sizeof(VkPhysicalDeviceVulkan11Features), nullptr},
    {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, sizeof(VkPhysicalDeviceVulkan12Features), nullptr},
    {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, sizeof(VkPhysicalDeviceVulkan13Features), nullptr},
    {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES, sizeof(VkPhysicalDeviceSubgroupSizeControlFeatures), VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME},
    {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_INTEGER_DOT_PRODUCT_FEATURES, sizeof(VkPhysicalDeviceShaderIntegerDotProductFeatures), VK_KHR_SHADER_INTEGER_DOT_PRODUCT_EXTENSION_NAME},
    {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADING_RATE_FEATURES_KHR, sizeof(VkPhysicalDeviceFragmentShadingRateFeaturesKHR), VK_KHR_FRAGMENT_SHADING_RATE_EXTENSION_NAME},
    {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES, sizeof(VkPhysicalDeviceDynamicRenderingFeatures), VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME},
    {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES, sizeof(VkPhysicalDeviceSynchronization2Features), VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME},
    {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR, sizeof(VkPhysicalDeviceComputeShaderDerivativesFeaturesKHR), VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME},
    {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR, sizeof(VkPhysicalDeviceCooperativeMatrixFeaturesKHR), VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME},
};
// Switches off in the chain what the card is without, for as long as this lives: the chain is the game's memory.
class Kept {
public:
    Kept(VkPhysicalDevice card, const void* chain) {
        for (auto* s = static_cast<VkBaseOutStructure*>(const_cast<void*>(chain)); s; s = s->pNext) {
            const auto of = std::find_if(std::begin(kSwitches), std::end(kSwitches), [&](const Switches& k) { return k.type == s->sType; });
            if (of == std::end(kSwitches)) { std::fprintf(stderr, "render: structure %d is not checked against the card\n", s->sType); continue; }
            constexpr size_t kHead = sizeof(VkBaseOutStructure);
            was_.push_back({s, std::vector<VkBool32>((of->size - kHead) / sizeof(VkBool32))});
            std::vector<VkBool32>& was = was_.back().second;
            VkBool32* const now = reinterpret_cast<VkBool32*>(reinterpret_cast<std::byte*>(s) + kHead);
            std::copy_n(now, was.size(), was.begin());
            std::vector<std::uint64_t> room(of->size / 8 + 1); // (all nothing: what the card does not know stays so)
            auto* const has = reinterpret_cast<VkBaseOutStructure*>(room.data());
            has->sType = s->sType;
            VkPhysicalDeviceFeatures2 all{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, has, {}};
            instance_function<PFN_vkGetPhysicalDeviceFeatures2>("vkGetPhysicalDeviceFeatures2")(card, &all);
            const VkBool32* const can = reinterpret_cast<const VkBool32*>(reinterpret_cast<const std::byte*>(has) + kHead);
            for (size_t k = 0; k < was.size(); k++) if (now[k] == VK_TRUE && !can[k]) now[k] = VK_FALSE, std::fprintf(stderr, "render: the card is without switch %zu of structure %d (%s)\n", k, s->sType, of->extension ? of->extension : "core");
        }
    }
    ~Kept() { for (const auto& [s, was] : was_) std::copy(was.begin(), was.end(), reinterpret_cast<VkBool32*>(reinterpret_cast<std::byte*>(s) + sizeof(VkBaseOutStructure))); }
    Kept(const Kept&) = delete;
    Kept& operator=(const Kept&) = delete;
private:
    std::vector<std::pair<VkBaseOutStructure*, std::vector<VkBool32>>> was_;
};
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

    const Kept kept(card, game_device->pNext);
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
    VkPhysicalDevicePipelineExecutablePropertiesFeaturesKHR tells{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_EXECUTABLE_PROPERTIES_FEATURES_KHR, nullptr, VK_TRUE};
    if (registers::wanted()) {
        const char* const name = VK_KHR_PIPELINE_EXECUTABLE_PROPERTIES_EXTENSION_NAME;
        add(extensions, &name, 1);
        if (last) last->pNext = reinterpret_cast<VkBaseOutStructure*>(&tells); else info.pNext = &tells;
    }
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

// SDL wants memory for what is borrowed, and gets a little that nothing is ever in. SDL may have nothing of its own beside it: to close gaps it moves all that shares an
// allocation, and would go on with a copy of what is the game's; and it would put its own things where such a one was given back. So SDL is told of one kind of memory
// more than the card has, and only these are in it.
constexpr VkDeviceSize kWhole = 64 << 20; // SDL's LARGE_ALLOCATION_INCREMENT
constexpr VkDeviceSize kLittle = 256;
std::uint32_t apart = ~0u, in_truth; // that kind's number, and the card's own that it stands for
void memory_kinds(VkPhysicalDevice card, VkPhysicalDeviceMemoryProperties* all) {
    instance_function<PFN_vkGetPhysicalDeviceMemoryProperties>("vkGetPhysicalDeviceMemoryProperties")(card, all);
    if (all->memoryTypeCount == VK_MAX_MEMORY_TYPES) { std::fprintf(stderr, "render: no room for a kind of memory of our own\n"); return; }
    for (in_truth = 0; in_truth + 1 < all->memoryTypeCount && all->memoryTypes[in_truth].propertyFlags != VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;) in_truth++;
    apart = all->memoryTypeCount++;
    all->memoryTypes[apart] = {VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, all->memoryTypes[in_truth].heapIndex};
}
void little(VkMemoryRequirements* need) {
    need->size = kLittle, need->alignment = kLittle;
    if (apart != ~0u) need->memoryTypeBits = 1u << apart;
}
void image_needs(VkDevice d, VkImage i, VkMemoryRequirements* need) {
    static const auto real = of_device<PFN_vkGetImageMemoryRequirements>("vkGetImageMemoryRequirements");
    real(d, i, need);
    if (borrowed || (more_usage && last_memory)) little(need);
    if (!borrowed && more_usage && last_memory) need->size = kWhole; // (all of an allocation: without gaps it is never moved. The others' has none while none of them is released)
}
// NMS_MEMORY: what our side holds of the card, and each picture and buffer of a megabyte or more
std::mutex holding;
std::unordered_map<VkDeviceMemory, VkDeviceSize> blocks;
VkDeviceSize held_now = 0;
bool counted() { static const bool on = std::getenv("NMS_MEMORY") != nullptr; return on; }
VkResult allocate(VkDevice d, const VkMemoryAllocateInfo* asked, const VkAllocationCallbacks* a, VkDeviceMemory* made) {
    static const auto real = of_device<PFN_vkAllocateMemory>("vkAllocateMemory");
    VkMemoryAllocateInfo info = *asked;
    if (info.memoryTypeIndex == apart) info.memoryTypeIndex = in_truth, info.allocationSize = kLittle;
    const VkResult r = real(d, &info, a, made);
    if (r == VK_SUCCESS && counted()) {
        const std::lock_guard hold(holding);
        blocks[*made] = info.allocationSize, held_now += info.allocationSize;
        if (info.allocationSize > kLittle) std::fprintf(stderr, "render: memory: %.0f MB more of kind %u: %.0f in all\n", double(info.allocationSize) / 1048576, info.memoryTypeIndex, double(held_now) / 1048576);
    }
    return r;
}
void give_back(VkDevice d, VkDeviceMemory m, const VkAllocationCallbacks* a) {
    static const auto real = of_device<PFN_vkFreeMemory>("vkFreeMemory");
    if (counted()) {
        const std::lock_guard hold(holding);
        if (const auto at = blocks.find(m); at != blocks.end()) {
            if (at->second > kLittle) std::fprintf(stderr, "render: memory: %.0f MB back\n", double(at->second) / 1048576);
            held_now -= at->second, blocks.erase(at);
        }
    }
    real(d, m, a);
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
    if (counted() && asked->size >= 1 << 20) std::fprintf(stderr, "render: memory: buffer %.1f MB, use %#x\n", double(asked->size) / 1048576, asked->usage);
    return real(to, asked, a, made);
}
VkResult create_image(VkDevice to, const VkImageCreateInfo* asked, const VkAllocationCallbacks* a, VkImage* made) {
    one_more();
    if (borrowed) return *made = reinterpret_cast<VkImage>(borrowed), VK_SUCCESS;
    static const auto real = of_device<PFN_vkCreateImage>("vkCreateImage");
    VkImageCreateInfo info = *asked;
    info.usage |= more_usage;
    const VkResult r = real(to, &info, a, made);
    if (r == VK_SUCCESS && counted()) {
        VkMemoryRequirements need;
        of_device<PFN_vkGetImageMemoryRequirements>("vkGetImageMemoryRequirements")(to, *made, &need);
        if (need.size >= 1 << 20) std::fprintf(stderr, "render: memory: picture %.1f MB: %u x %u x %u, %u layers, %u levels, format %d, use %#x\n", double(need.size) / 1048576, info.extent.width, info.extent.height, info.extent.depth, info.arrayLayers, info.mipLevels, info.format, info.usage);
    }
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

struct Held { // (again on the same thread: the headset's runtime may submit by way of us, in a call it is given the queue for)
    static thread_local int times;
    Held() { if (!times++) pthread_mutex_lock(queue_lock); }
    ~Held() { if (!--times) pthread_mutex_unlock(queue_lock); }
};
thread_local int Held::times = 0;
VkResult queue_submit(VkQueue q, uint32_t n, const VkSubmitInfo* i, VkFence f) {
    static const auto real = of_device<PFN_vkQueueSubmit>("vkQueueSubmit");
    const Held held;
    if (the_game) the_game->before();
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
    OWN(vkCreateInstance, create_instance) OWN(vkDestroyInstance, destroy_instance) OWN(vkCreateDevice, create_device) OWN(vkGetPhysicalDeviceMemoryProperties, memory_kinds) OWN(vkDestroyDevice, destroy_device)
    OWN(vkAllocateMemory, allocate) OWN(vkFreeMemory, give_back) OWN(vkCreateImage, create_image) OWN(vkCreateImageView, create_view) OWN(vkCreateBuffer, create_buffer) OWN(vkGetImageMemoryRequirements, image_needs) OWN(vkGetBufferMemoryRequirements, buffer_needs)
    OWN(vkBindImageMemory, bind_image) OWN(vkBindBufferMemory, bind_buffer) OWN(vkCmdPipelineBarrier, barrier)
    OWN(vkQueueSubmit, queue_submit) OWN(vkQueueWaitIdle, queue_wait) OWN(vkDeviceWaitIdle, device_wait) OWN(vkQueuePresentKHR, queue_present)
    if (registers::wanted()) {
        registers::known().of = device_loader;
        OWN(vkCreateShaderModule, registers::create_shader) OWN(vkCreateGraphicsPipelines, registers::create_graphics) OWN(vkCreateComputePipelines, registers::create_compute)
    }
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
        options.msaa = 1, options.vsync = false, options.multiview = true, options.shading_rate = !std::getenv("NMS_DENSITY"); // (NMS_DENSITY: density maps in its place, for the cut fovea=)
        if (const char* const home = std::getenv("NMS_HOME")) options.pipeline_cache = std::string(home) + "/drawn.cache"; // (what the driver has made of our shaders; the game's own: pipelines.c)
        options.debug = std::getenv("NMS_VALIDATE") != nullptr;
        // (Not SDL_getenv: SDL keeps the environment as it found it, and on a headset the app adds to it later.)
        if (const char* v = std::getenv("NMS_VR"); v && !SDL_strcmp(v, "xr")) options.xr = options.xr_multiview = true; // (through the OpenXR runtime)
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

const NmsGame* the_game;
SDL_GPUBuffer* borrow(VkBuffer buffer, Uint32 size) {
    const SDL_GPUBufferCreateInfo info{SDL_GPU_BUFFERUSAGE_VERTEX | SDL_GPU_BUFFERUSAGE_INDEX | SDL_GPU_BUFFERUSAGE_INDIRECT | SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ | SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ, size, 0};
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
