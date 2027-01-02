#pragma once

// NMS_REGISTERS=1: what the card's compiler makes of each of our shaders, in the log as each pipeline is made: registers, instructions, whatever it tells
// (VK_KHR_pipeline_executable_properties). A shader goes by the number shaders.sh gives its code; tools/quest/registers.py puts the names to them.

#include <vulkan/vulkan.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace nms::registers {

inline bool wanted() { static const bool is = std::getenv("NMS_REGISTERS") != nullptr; return is; }

struct Known { std::mutex lock; std::unordered_map<VkShaderModule, std::uint64_t> codes; PFN_vkGetDeviceProcAddr of = nullptr; };
inline Known& known() { static Known k; return k; }

template <class F> F real(VkDevice d, const char* name) { return reinterpret_cast<F>(known().of(d, name)); }

inline VkResult create_shader(VkDevice d, const VkShaderModuleCreateInfo* asked, const VkAllocationCallbacks* a, VkShaderModule* made) {
    const VkResult r = real<PFN_vkCreateShaderModule>(d, "vkCreateShaderModule")(d, asked, a, made);
    if (r != VK_SUCCESS) return r;
    std::uint64_t n = 0xcbf29ce484222325ull;
    for (std::size_t k = 0; k < asked->codeSize; k++) n = (n ^ reinterpret_cast<const unsigned char*>(asked->pCode)[k]) * 0x100000001b3ull;
    const std::lock_guard hold(known().lock);
    known().codes[*made] = n;
    return r;
}

inline void tell(VkDevice d, VkPipeline p, const VkPipelineShaderStageCreateInfo* stages, std::uint32_t count) {
    const auto parts = real<PFN_vkGetPipelineExecutablePropertiesKHR>(d, "vkGetPipelineExecutablePropertiesKHR");
    const auto numbers = real<PFN_vkGetPipelineExecutableStatisticsKHR>(d, "vkGetPipelineExecutableStatisticsKHR");
    if (!parts || !numbers) return;
    const VkPipelineInfoKHR of{VK_STRUCTURE_TYPE_PIPELINE_INFO_KHR, nullptr, p};
    std::uint32_t n = 0;
    parts(d, &of, &n, nullptr);
    std::vector<VkPipelineExecutablePropertiesKHR> all(n, {VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_PROPERTIES_KHR, nullptr, 0, {}, {}, 0});
    parts(d, &of, &n, all.data());
    const std::lock_guard hold(known().lock);
    for (std::uint32_t k = 0; k < n; k++) {
        unsigned long long code = 0;
        for (std::uint32_t s = 0; s < count; s++) if (stages[s].stage & all[k].stages) code = known().codes[stages[s].module];
        const VkPipelineExecutableInfoKHR one{VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_INFO_KHR, nullptr, p, k};
        std::uint32_t m = 0;
        numbers(d, &one, &m, nullptr);
        std::vector<VkPipelineExecutableStatisticKHR> v(m, {VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_STATISTIC_KHR, nullptr, {}, {}, {}, {}});
        numbers(d, &one, &m, v.data());
        std::string line;
        for (const auto& s : v) {
            line += std::string("; ") + s.name + " ";
            switch (s.format) {
            case VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_BOOL32_KHR: line += s.value.b32 ? "yes" : "no"; break;
            case VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_INT64_KHR: line += std::to_string(s.value.i64); break;
            case VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_UINT64_KHR: line += std::to_string(s.value.u64); break;
            default: line += std::to_string(s.value.f64);
            }
        }
        std::fprintf(stderr, "registers: %016llx %s%s\n", code, all[k].name, line.c_str());
    }
}

inline VkResult create_graphics(VkDevice d, VkPipelineCache c, std::uint32_t n, const VkGraphicsPipelineCreateInfo* asked, const VkAllocationCallbacks* a, VkPipeline* made) {
    std::vector<VkGraphicsPipelineCreateInfo> all(asked, asked + n);
    for (auto& i : all) i.flags |= VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR;
    const VkResult r = real<PFN_vkCreateGraphicsPipelines>(d, "vkCreateGraphicsPipelines")(d, c, n, all.data(), a, made);
    for (std::uint32_t k = 0; r == VK_SUCCESS && k < n; k++) tell(d, made[k], asked[k].pStages, asked[k].stageCount);
    return r;
}
inline VkResult create_compute(VkDevice d, VkPipelineCache c, std::uint32_t n, const VkComputePipelineCreateInfo* asked, const VkAllocationCallbacks* a, VkPipeline* made) {
    std::vector<VkComputePipelineCreateInfo> all(asked, asked + n);
    for (auto& i : all) i.flags |= VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR;
    const VkResult r = real<PFN_vkCreateComputePipelines>(d, "vkCreateComputePipelines")(d, c, n, all.data(), a, made);
    for (std::uint32_t k = 0; r == VK_SUCCESS && k < n; k++) tell(d, made[k], &asked[k].stage, 1);
    return r;
}

} // namespace nms::registers
