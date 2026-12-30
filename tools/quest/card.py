"""What a headset's graphics card says of itself, for the PC to say the same to the game (NMS_CARD_LIKE, tools/recomp/runtime/card.c):
    adb shell cmd gpu vkjson > out/quest-vk.json
    python tools/quest/card.py out/quest-vk.json out/quest-card.txt
Lines: `extension NAME`, `format N linear optimal buffer`, `card api driver vendor device type NAME`, `queues N`, and for each value the game can ask for:
`value STRUCTURE(its sType; 0 features, 1 limits) OFFSET TYPE(u32 i32 f32 u64) HOW(and min max) VALUE NAME`."""
import ctypes as C, json, os, re, sys
here = os.path.dirname(os.path.abspath(__file__))
header = open(os.path.join(here, '../../third_party/vulkan/vulkan/vulkan_core.h')).read()
names = {m[1]: int(m[2], 0) for m in re.finditer(r'#define (VK_\w+)\s+(\d+)U?\b', header)}
number = {m[1]: int(m[2]) for m in re.finditer(r'(VK_STRUCTURE_TYPE_\w+) = (\d+)', header)}
WIDE = {'VkDeviceSize': C.c_uint64, 'size_t': C.c_uint64, 'uint64_t': C.c_uint64, 'float': C.c_float, 'int32_t': C.c_int32, 'char': C.c_char, 'uint8_t': C.c_uint8, 'VkConformanceVersion': C.c_uint32}

def layout(name):
    fields = []
    for kind, field, many in re.findall(r'^\s+(\w+\*?)\s+(\w+)(?:\[(\w+)\])?;', re.search(r'typedef struct %s \{(.*?)\n\}' % name, header, re.S)[1], re.M):
        t = C.c_void_p if kind.endswith('*') else WIDE.get(kind, C.c_uint32)
        fields.append((field, t * (names[many] if many in names else int(many)) if many else t))
    return type(name, (C.Structure,), {'_fields_': fields})

def how(field, feature):
    if feature: return 'and'
    if re.match(r'min\w*Alignment|optimal|nonCoherent|bufferImageGranularity|\w+OffsetAlignmentBytes', field): return 'max'
    if re.match(r'max|\w+SampleCounts$|framebuffer', field): return 'and' if field.endswith('Counts') else 'min'

def values(structure, name, given, feature):
    s = layout(name)
    for field, t in s._fields_:
        way, v = how(field, feature), given.get(field)
        if v is None or not way or isinstance(v, dict): continue
        many = v if isinstance(v, list) else [v]
        one = t._type_ if hasattr(t, '_length_') else t
        kind = {C.c_uint32: 'u32', C.c_int32: 'i32', C.c_float: 'f32', C.c_uint64: 'u64'}.get(one)
        if kind is None: continue
        for k, x in enumerate(many):
            x = int(x, 0) if isinstance(x, str) else x
            yield 'value %d %d %s %s %s %s' % (structure, getattr(s, field).offset + k * C.sizeof(one), kind, way, repr(float(x)) if kind == 'f32' else int(x), field)

def main():
    d = json.load(open(sys.argv[1]))['devices'][0]
    p, out = d['properties'], []
    out.append('card %d %d %d %d %d %s' % (p['apiVersion'], p['driverVersion'], p['vendorID'], p['deviceID'], p['deviceType'], p['deviceName']))
    out.append('queues %d' % sum(1 for q in d['queues'] if int(q['queueFlags']) & 7))
    out += ['extension ' + e['extensionName'] for e in d['extensions']]
    out += ['format %d %d %d %d' % (n, f['linearTilingFeatures'], f['optimalTilingFeatures'], f['bufferFeatures']) for n, f in d['formats']]
    out += values(0, 'VkPhysicalDeviceFeatures', d['features'], True)
    out += values(1, 'VkPhysicalDeviceLimits', p['limits'], False)
    v11 = {}
    for part in ('16bitStorageFeatures', 'multiviewFeatures', 'variablePointerFeatures', 'protectedMemoryFeatures', 'samplerYcbcrConversionFeatures', 'shaderDrawParameterFeatures'): v11.update(d[part])
    out += values(number['VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES'], 'VkPhysicalDeviceVulkan11Features', v11, True)
    for v in '12', '13':
        out += values(number['VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_%s_FEATURES' % v[1]], 'VkPhysicalDeviceVulkan%sFeatures' % v, d['core' + v]['features'], True)
        out += values(number['VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_%s_PROPERTIES' % v[1]], 'VkPhysicalDeviceVulkan%sProperties' % v, d['core' + v]['properties'], False)
    open(sys.argv[2], 'w').write('\n'.join(out) + '\n')
    print(len(out), 'lines,', sum(l.startswith('value') for l in out), 'values')
main()
