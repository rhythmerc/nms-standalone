// The most the game may load of its textures, where the copy it runs from has them without their largest levels (tools/setup/slim.py leaves a note, "slim": `most <texels>`).
// 142C58D30(settings, which) is where the game asks for each of its quality settings; 12 is how many levels of a texture to leave out: Low 2, Medium 1, High 0, Ultra -10.
// So whatever the menu or the settings' file says, none is asked for that is not there.
//   NMS_TEXELS=<n>    for tests: by the size of each texture in place of the same number of levels for all: what High would load, but none larger than n (and than the copy has)
// A texture's file says how many levels to leave out beside the setting's (0 to 3, in the header's dwCaps3); the game keeps it with the texture and adds it wherever it asks for the setting.
// The loader, 1418D8960, copies the header to 147220780; between that and its reading of the number it asks for another setting, where ours is put in.
// It reads the number without its sign in places, so none may be below 0: with ours the setting itself is 0.
#include "windows.h"
#include <stdio.h>
#include <stdlib.h>
#define PASSING __attribute__((swiftcall)) // (as the lifter writes functions that pass registers)
#define PAINTS 0x140648702ull // where the game asks for it to choose the size of a texture it paints from others: as the setting says, always
typedef struct { uint64_t rax, rdx; VF x0, x1; } Vectors;
static int least = -10; // levels left out
static uint32_t texels;
int quality_left_out; // what the setting was last said to be, to which each texture's own number is added
void quality_begin(const char* game) {
    char at[4200];
    int most = 0;
    if (getenv("NMS_TEXELS")) texels = (uint32_t)atoi(getenv("NMS_TEXELS"));
    snprintf(at, sizeof at, "%s/slim", game);
    FILE* f = fopen(at, "r");
    if (f && fscanf(f, "most %d", &most) == 1) for (least = 0; most << least < 4096 && least < 12;) least++; // (none of them is larger than 4096)
    if (most > 0 && texels > (uint32_t)most) texels = (uint32_t)most;
    if (f) fclose(f), fprintf(stderr, "textures: %d texels at most in this copy: %d levels left out at least\n", most, least);
    if (texels) fprintf(stderr, "textures: by the size of each, %u texels at most\n", texels);
}
PASSING Vectors __real_N_142C58D30(CPU*, uint64_t rsp, uint64_t rcx, uint64_t rdx, VF, VF, VF, VF);
PASSING Vectors __wrap_N_142C58D30(CPU* c, uint64_t rsp, uint64_t rcx, uint64_t rdx, VF a, VF b, VF d, VF e) {
    Vectors r = __real_N_142C58D30(c, rsp, rcx, rdx, a, b, d, e);
    if ((uint32_t)rdx == 12 && (int32_t)r.rax < least) r.rax = (uint32_t)least;
    if ((uint32_t)rdx == 12 && texels && rd64(rsp) != PAINTS) r.rax = 0; // (then all of it is in the textures' own numbers)
    if ((uint32_t)rdx == 12 && rd64(rsp) != PAINTS) quality_left_out = (int32_t)r.rax;
    return r;
}
static int left_out(uint32_t wide, uint32_t high, int out) { // out: what its file says
    const uint32_t size = high > wide ? high : wide;
    if (out < 0) out = 0;
    while (out < 15 && size >> out > texels) out++;
    return out;
}
PASSING Vectors __real_N_142C585D0(CPU*, uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9, VF, VF, VF, VF);
PASSING Vectors __wrap_N_142C585D0(CPU* c, uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9, VF a, VF b, VF d, VF e) {
    if (texels && (uint32_t)rdx == 0x2b && rd64(rsp) == 0x1418D90FC) {
        const uint64_t header = 0x147220780;
        wr32(header + 0x74, (uint32_t)left_out(rd32(header + 16), rd32(header + 12), (int32_t)rd32(header + 0x74)));
    }
    return __real_N_142C585D0(c, rsp, rcx, rdx, r8, r9, a, b, d, e);
}
// A painted one has no file: 140648500 sets its number to 0, and then hands it to 141884DC0.
PASSING Vectors __real_N_141884DC0(CPU*, uint64_t rsp, uint64_t rcx, VF, VF, VF, VF);
PASSING Vectors __wrap_N_141884DC0(CPU* c, uint64_t rsp, uint64_t rcx, VF a, VF b, VF d, VF e) {
    const uint32_t which = (uint32_t)rcx;
    if (texels && which && rd64(rsp) == 0x140648956) {
        const uint64_t all = rd64(0x146f08f20), t = which - 1 < rd32(all + 0x5c) ? rd64(rd64(all + 0x60) + 8 * (uint64_t)(which - 1)) : 0;
        if (t && rd32(t + 8) == 7 && !rd16(t + 0x3e8)) wr16(t + 0x3e8, (uint16_t)left_out(rd32(t + 0x208), rd32(t + 0x20c), 0));
    }
    return __real_N_141884DC0(c, rsp, rcx, a, b, d, e);
}
