// What the headset's own compiler makes of shaders, without the game: registers <vertex .spv> <fragment .spv> [<vertex> <fragment> ...], from `adb shell`.
// Each pair becomes a pipeline for a picture with a layer for each eye, and what VK_KHR_pipeline_executable_properties says of it is printed, as NMS_REGISTERS has it (registers.h).
// Bindings are read out of the shaders; vertex attributes are four floats each. tools/quest/shader_registers.sh builds and runs it.
#include <vulkan/vulkan.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#define GET(name) const auto name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name))

using Code = std::vector<std::uint32_t>;
static Code read(const char* path) { std::ifstream in(path, std::ios::binary); std::string s((std::istreambuf_iterator<char>(in)), {}); Code c(s.size() / 4); std::memcpy(c.data(), s.data(), c.size() * 4); return c; }

struct Shape { std::map<std::pair<std::uint32_t, std::uint32_t>, std::pair<VkDescriptorType, std::uint32_t>> bound; std::map<std::uint32_t, VkFormat> in; std::map<std::uint32_t, bool> out; };
static Shape shape_of(const Code& c) { // (only what our shaders have)
    struct Type { std::uint32_t op = 0, a = 0, b = 0; };
    std::map<std::uint32_t, Type> types; std::map<std::uint32_t, std::uint32_t> set, binding, location, number; std::map<std::uint32_t, bool> buffer_block, built_in;
    Shape s;
    for (std::size_t i = 5; i < c.size(); i += c[i] >> 16) {
        const std::uint32_t op = c[i] & 0xffff, *const a = &c[i + 1];
        if (op == 71) { if (a[1] == 34) set[a[0]] = a[2]; if (a[1] == 33) binding[a[0]] = a[2]; if (a[1] == 30) location[a[0]] = a[2]; if (a[1] == 3) buffer_block[a[0]] = true; if (a[1] == 11) built_in[a[0]] = true; }
        else if (op == 43) number[a[1]] = a[2];
        else if (op >= 19 && op <= 32) { Type t{op, a[1], op == 23 || op == 28 || op == 32 ? a[2] : 0}; if (op == 21) t.b = a[2]; types[a[0]] = t; }
        else if (op == 59) {
            const std::uint32_t storage = a[2]; Type t = types[types[a[0]].b]; std::uint32_t own = types[a[0]].b, count = 1;
            if (location.contains(a[1]) && storage == 3) s.out[location[a[1]]] = true;
            if (location.contains(a[1]) && storage == 1) { Type e = t; if (e.op == 23) e = types[e.a]; s.in[location[a[1]]] = e.op == 21 ? (e.b ? VK_FORMAT_R32G32B32A32_SINT : VK_FORMAT_R32G32B32A32_UINT) : VK_FORMAT_R32G32B32A32_SFLOAT; }
            if (!set.contains(a[1])) continue;
            if (t.op == 28) count = number[t.b], own = t.a, t = types[t.a];
            const VkDescriptorType kind = t.op == 27 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : storage == 12 || buffer_block.contains(own) ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            s.bound[{set[a[1]], binding[a[1]]}] = {kind, count};
        }
    }
    return s;
}

int main(int n, char** v) {
    const VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr, "registers", 0, nullptr, 0, VK_API_VERSION_1_1};
    const VkInstanceCreateInfo ii{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, nullptr, 0, &app, 0, nullptr, 0, nullptr};
    VkInstance instance; if (vkCreateInstance(&ii, nullptr, &instance)) return std::puts("no instance"), 1;
    std::uint32_t one = 1; VkPhysicalDevice card; vkEnumeratePhysicalDevices(instance, &one, &card);
    VkPhysicalDevicePipelineExecutablePropertiesFeaturesKHR tells{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_EXECUTABLE_PROPERTIES_FEATURES_KHR, nullptr, VK_TRUE};
    VkPhysicalDeviceMultiviewFeatures views{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES, &tells, VK_TRUE, VK_FALSE, VK_FALSE};
    VkPhysicalDeviceFeatures2 all{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &views, {}}; vkGetPhysicalDeviceFeatures(card, &all.features); all.features.robustBufferAccess = VK_FALSE;
    const float p = 1; const VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, 0, 1, &p};
    const char* const names[] = {VK_KHR_PIPELINE_EXECUTABLE_PROPERTIES_EXTENSION_NAME};
    const VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &all, 0, 1, &q, 0, nullptr, 1, names, nullptr};
    VkDevice device; if (vkCreateDevice(card, &di, nullptr, &device)) return std::puts("no device"), 1;
    GET(vkGetPipelineExecutablePropertiesKHR); GET(vkGetPipelineExecutableStatisticsKHR);
    for (int k = 1; k + 1 < n; k += 2) {
        const Code code[2] = {read(v[k]), read(v[k + 1])}; const Shape of[2] = {shape_of(code[0]), shape_of(code[1])};
        std::map<std::uint32_t, std::vector<VkDescriptorSetLayoutBinding>> sets; std::uint32_t most = 0;
        for (const auto& s : of) for (const auto& [at, kind] : s.bound) sets[at.first].push_back({at.second, kind.first, kind.second, VK_SHADER_STAGE_ALL_GRAPHICS, nullptr}), most = std::max(most, at.first + 1);
        std::vector<VkDescriptorSetLayout> layouts(most);
        for (std::uint32_t s = 0; s < most; s++) { const VkDescriptorSetLayoutCreateInfo i{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, std::uint32_t(sets[s].size()), sets[s].data()}; vkCreateDescriptorSetLayout(device, &i, nullptr, &layouts[s]); }
        const VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, most, layouts.data(), 0, nullptr}; VkPipelineLayout layout; vkCreatePipelineLayout(device, &li, nullptr, &layout);
        const std::uint32_t colors = of[1].out.empty() ? 0 : of[1].out.rbegin()->first + 1;
        std::vector<VkAttachmentDescription> pictures; std::vector<VkAttachmentReference> refs;
        for (std::uint32_t c = 0; c < colors; c++) pictures.push_back({0, c ? VK_FORMAT_B10G11R11_UFLOAT_PACK32 : VK_FORMAT_R16G16B16A16_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL}), refs.push_back({c, VK_IMAGE_LAYOUT_GENERAL});
        pictures.push_back({0, VK_FORMAT_D32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL});
        const VkAttachmentReference depth{colors, VK_IMAGE_LAYOUT_GENERAL}; const std::uint32_t both = 3;
        const VkSubpassDescription sub{0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, nullptr, colors, refs.data(), nullptr, &depth, 0, nullptr};
        const VkRenderPassMultiviewCreateInfo mv{VK_STRUCTURE_TYPE_RENDER_PASS_MULTIVIEW_CREATE_INFO, nullptr, 1, &both, 0, nullptr, 1, &both};
        const VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, &mv, 0, std::uint32_t(pictures.size()), pictures.data(), 1, &sub, 0, nullptr}; VkRenderPass pass; vkCreateRenderPass(device, &ri, nullptr, &pass);
        VkPipelineShaderStageCreateInfo stages[2];
        for (int s = 0; s < 2; s++) { const VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, code[s].size() * 4, code[s].data()}; VkShaderModule m; vkCreateShaderModule(device, &mi, nullptr, &m); stages[s] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, s ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT, m, "main", nullptr}; }
        std::vector<VkVertexInputAttributeDescription> in; for (const auto& [at, format] : of[0].in) in.push_back({at, 0, format, 16 * std::uint32_t(in.size())});
        const VkVertexInputBindingDescription from{0, 16 * std::uint32_t(in.size()), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, in.empty() ? 0u : 1u, &from, std::uint32_t(in.size()), in.data()};
        const VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE};
        const VkViewport port{0, 0, 1008, 1056, 0, 1}; const VkRect2D part{{0, 0}, {1008, 1056}};
        const VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, &port, 1, &part};
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO}; rs.lineWidth = 1; rs.cullMode = VK_CULL_MODE_NONE;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO}; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO}; ds.depthTestEnable = ds.depthWriteEnable = VK_TRUE, ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
        std::vector<VkPipelineColorBlendAttachmentState> blends(colors); for (auto& b : blends) b.colorWriteMask = 15;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; cb.attachmentCount = colors, cb.pAttachments = blends.data();
        VkGraphicsPipelineCreateInfo g{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO}; g.flags = VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR; g.stageCount = 2, g.pStages = stages, g.pVertexInputState = &vi, g.pInputAssemblyState = &ia, g.pViewportState = &vp, g.pRasterizationState = &rs, g.pMultisampleState = &ms, g.pDepthStencilState = &ds, g.pColorBlendState = &cb, g.layout = layout, g.renderPass = pass;
        VkPipeline made; if (const VkResult r = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &g, nullptr, &made)) { std::printf("%s: %d\n", v[k + 1], r); continue; }
        const VkPipelineInfoKHR pi{VK_STRUCTURE_TYPE_PIPELINE_INFO_KHR, nullptr, made}; std::uint32_t parts = 0; vkGetPipelineExecutablePropertiesKHR(device, &pi, &parts, nullptr);
        std::vector<VkPipelineExecutablePropertiesKHR> what(parts, {VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_PROPERTIES_KHR}); vkGetPipelineExecutablePropertiesKHR(device, &pi, &parts, what.data());
        for (std::uint32_t e = 0; e < parts; e++) {
            const VkPipelineExecutableInfoKHR ei{VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_INFO_KHR, nullptr, made, e}; std::uint32_t m = 0; vkGetPipelineExecutableStatisticsKHR(device, &ei, &m, nullptr);
            std::vector<VkPipelineExecutableStatisticKHR> st(m, {VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_STATISTIC_KHR}); vkGetPipelineExecutableStatisticsKHR(device, &ei, &m, st.data());
            const char* const file = what[e].stages & VK_SHADER_STAGE_VERTEX_BIT ? v[k] : v[k + 1];
            std::printf("registers: %s size %u", file, what[e].subgroupSize);
            for (const auto& x : st) std::printf("; %s %lld", x.name, x.format == VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_FLOAT64_KHR ? static_cast<long long>(x.value.f64) : static_cast<long long>(x.value.u64));
            std::puts("");
        }
    }
}
