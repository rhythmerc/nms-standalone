// NMS_CARD_LIKE=<file of tools/quest/card.py>: for tests, the game is told that the PC's card is another: what both have, the lower of both limits, the other's name and
// extensions. What the game asks for beyond the other's is said ("card: ..."), and so is everything its shaders need. Not the other's memory: kinds go by the PC's numbers.
#define _GNU_SOURCE
#include "windows.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include "card.h"
typedef struct { uint32_t of, at; char type, how; double limit; uint64_t whole; char name[64]; } Value;
typedef struct { uint32_t format; VkFormatProperties has; } Format;
static Value values[512];
static Format formats[256];
static char extensions[256][VK_MAX_EXTENSION_NAME_SIZE], called[256];
static int value_count, format_count, extension_count, queue_count;
static uint32_t about[5];
static int read_card(void) {
    const char* file = getenv("NMS_CARD_LIKE");
    FILE* f = file && *file ? fopen(file, "r") : NULL;
    if (!f) { if (file && *file) perror(file); return 0; }
    char line[400], type[8], how[8], number[64];
    while (fgets(line, sizeof line, f)) {
        Value* v = &values[value_count];
        Format* m = &formats[format_count];
        if (value_count < 512 && sscanf(line, "value %u %u %7s %7s %63s %63s", &v->of, &v->at, type, how, number, v->name) == 6)
            v->type = type[0] == 'u' && type[1] == '6' ? 'l' : type[0], v->how = how[1], v->limit = strtod(number, NULL), v->whole = strtoull(number, NULL, 10), value_count++;
        else if (format_count < 256 && sscanf(line, "format %u %u %u %u", &m->format, &m->has.linearTilingFeatures, &m->has.optimalTilingFeatures, &m->has.bufferFeatures) == 4) format_count++;
        else if (extension_count < 256 && sscanf(line, "extension %255s", extensions[extension_count]) == 1) extension_count++;
        else if (sscanf(line, "card %u %u %u %u %u %255[^\n]", about, about + 1, about + 2, about + 3, about + 4, called) == 6 || sscanf(line, "queues %d", &queue_count) == 1) continue;
    }
    fclose(f);
    fprintf(stderr, "card: said to be %s: %d extensions, %d values, %d formats\n", called, extension_count, value_count, format_count);
    return 1;
}
int card_like(void) { static int on = -1; if (on < 0) on = read_card(); return on; }
int card_has(const char* extension) { if (!card_like()) return 1; for (int k = 0; k < extension_count; k++) if (!strcmp(extensions[k], extension)) return 1; return 0; }

enum { LOWER, REPORT };
static void each(void* structure, uint32_t of, int what) { // of: as in the file
    for (const Value* v = values; v < values + value_count; v++) if (v->of == of) {
        uint8_t* at = (uint8_t*)structure + v->at;
        if (what == REPORT) { if (v->how == 'n' && *(uint32_t*)at && !v->whole) fprintf(stderr, "card: the game asks for %s, which it was told is not there\n", v->name); continue; }
        // ('n' and, 'i' min, 'a' max: the second letters)
        if (v->type == 'f') { float x = *(float*)at; if (v->how == 'i' ? x > v->limit : x < v->limit) *(float*)at = (float)v->limit; }
        else if (v->type == 'l') { uint64_t x; memcpy(&x, at, 8); if (v->how == 'n') x &= v->whole; else if (v->how == 'i' ? x > v->whole : x < v->whole) x = v->whole; memcpy(at, &x, 8); }
        else { uint32_t x = *(uint32_t*)at; if (v->how == 'n') x &= (uint32_t)v->whole; else if (v->how == 'i' ? x > v->whole : x < v->whole) x = (uint32_t)v->whole; *(uint32_t*)at = x; }
    }
}
static void chain(void* first) {
    for (VkBaseOutStructure* s = first; s; s = s->pNext) if ((uint32_t)s->sType > 1) each(s, (uint32_t)s->sType, LOWER);
}
static void general(VkPhysicalDeviceProperties* p) {
    p->apiVersion = p->apiVersion < about[0] ? p->apiVersion : about[0], p->driverVersion = about[1], p->vendorID = about[2], p->deviceID = about[3], p->deviceType = (VkPhysicalDeviceType)about[4];
    snprintf(p->deviceName, sizeof p->deviceName, "%s", called);
    each(&p->limits, 1, LOWER);
}
#define REAL(name) ((PFN_##name)vulkan_host(#name))
static void c_features(CPU* c) { REAL(vkGetPhysicalDeviceFeatures)(P(void, 0), P(void, 1)); each(P(void, 1), 0, LOWER); }
static void lacks(const void* chained) { // structures of extensions it does not have, by what the game uses
    for (const VkBaseInStructure* s = chained; s; s = s->pNext) {
        const char* of = s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR ? "VK_KHR_cooperative_matrix" : s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR ? "VK_KHR_compute_shader_derivatives" : NULL;
        if (of && !card_has(of)) memset((uint8_t*)(uintptr_t)s + 16, 0, 8); // (two switches each)
    }
}
static void c_features2(CPU* c) {
    VkPhysicalDeviceFeatures2* f = P(VkPhysicalDeviceFeatures2, 1);
    REAL(vkGetPhysicalDeviceFeatures2)(P(void, 0), f);
    each(&f->features, 0, LOWER), chain(f->pNext), lacks(f->pNext);
}
static void c_properties(CPU* c) { REAL(vkGetPhysicalDeviceProperties)(P(void, 0), P(void, 1)); general(P(void, 1)); }
static void c_properties2(CPU* c) {
    VkPhysicalDeviceProperties2* p = P(VkPhysicalDeviceProperties2, 1);
    REAL(vkGetPhysicalDeviceProperties2)(P(void, 0), p);
    general(&p->properties), chain(p->pNext);
}
static void c_format(CPU* c) {
    VkFormatProperties* p = P(VkFormatProperties, 2);
    REAL(vkGetPhysicalDeviceFormatProperties)(P(void, 0), (VkFormat)U(1), p);
    if (!format_count) return;
    for (int k = 0; k < format_count; k++) if (formats[k].format == U(1)) { p->linearTilingFeatures &= formats[k].has.linearTilingFeatures, p->optimalTilingFeatures &= formats[k].has.optimalTilingFeatures, p->bufferFeatures &= formats[k].has.bufferFeatures; return; }
    memset(p, 0, sizeof *p);
}
static void c_queues(CPU* c) {
    uint32_t* n = P(uint32_t, 1);
    VkQueueFamilyProperties all[32];
    uint32_t have = 32;
    REAL(vkGetPhysicalDeviceQueueFamilyProperties)(P(void, 0), &have, all);
    if (queue_count && have > (uint32_t)queue_count) have = (uint32_t)queue_count;
    if (A(2)) { if (*n > have) *n = have; memcpy(P(void, 2), all, *n * sizeof *all); } else *n = have;
}
static void c_extensions(CPU* c) {
    static VkExtensionProperties all[1024];
    uint32_t have = 1024, kept = 0, *n = P(uint32_t, 2);
    REAL(vkEnumerateDeviceExtensionProperties)(P(void, 0), P(char, 1), &have, all);
    for (uint32_t k = 0; k < have; k++) if (card_has(all[k].extensionName)) all[kept++] = all[k];
    VkResult r = VK_SUCCESS;
    if (A(3)) { if (*n < kept) r = VK_INCOMPLETE; else *n = kept; memcpy(P(void, 3), all, *n * sizeof *all); } else *n = kept;
    GIVE((uint32_t)r);
}
void card_asked(const VkDeviceCreateInfo* i) {
    if (!card_like()) return;
    for (uint32_t k = 0; k < i->enabledExtensionCount; k++) if (!card_has(i->ppEnabledExtensionNames[k])) fprintf(stderr, "card: the game asks for %s, which it was told is not there\n", i->ppEnabledExtensionNames[k]);
    if (i->pEnabledFeatures) each((void*)(uintptr_t)i->pEnabledFeatures, 0, REPORT);
    for (const VkBaseInStructure* s = i->pNext; s; s = s->pNext) if ((uint32_t)s->sType > 1) each((void*)(uintptr_t)s, (uint32_t)s->sType, REPORT);
}
// What each shader declares: OpExtension (10), OpExtInstImport (11), OpCapability (17), said once; and the largest group.
static void c_shader(CPU* c) {
    static uint8_t said[8192];
    const VkShaderModuleCreateInfo* i = P(VkShaderModuleCreateInfo, 1);
    for (size_t k = 5, n = i->codeSize / 4; k < n && i->pCode[k] >> 16; k += i->pCode[k] >> 16) {
        const uint32_t op = i->pCode[k] & 0xffff;
        if (op == 17 && !__atomic_exchange_n(&said[i->pCode[k + 1] & 8191], 1, __ATOMIC_RELAXED)) fprintf(stderr, "card: a shader needs capability %u\n", i->pCode[k + 1]);
        if (op == 10) { const char* e = (const char*)&i->pCode[k + 1]; uint32_t h = 5381; for (const char* s = e; *s; s++) h = h * 33 + (uint8_t)*s; if (!__atomic_exchange_n(&said[4096 + 1024 + h % 1024], 1, __ATOMIC_RELAXED)) fprintf(stderr, "card: a shader needs %s\n", e); }
        if (op == 54) break; // (the first function: no more of them)
    }
    GIVE((uint32_t)REAL(vkCreateShaderModule)(P(void, 0), i, NULL, P(VkShaderModule, 3)));
}
static const Entry own[] = {{"vkGetPhysicalDeviceFeatures", c_features}, {"vkGetPhysicalDeviceFeatures2", c_features2}, {"vkGetPhysicalDeviceProperties", c_properties}, {"vkGetPhysicalDeviceProperties2", c_properties2},
    {"vkGetPhysicalDeviceFormatProperties", c_format}, {"vkGetPhysicalDeviceQueueFamilyProperties", c_queues}, {"vkEnumerateDeviceExtensionProperties", c_extensions}, {"vkCreateShaderModule", c_shader}, {0}};
Import* card_import(const char* name) { if (!card_like()) return NULL; for (const Entry* e = own; e->name; e++) if (!strcmp(e->name, name)) return e->does; return NULL; }
