// The most the game may load of its textures, where the copy it runs from has them without their largest levels (tools/setup/slim.py leaves a note, "slim": `most <texels>`).
// 142C58D30(settings, which) is where the game asks for each of its quality settings; 12 is how many levels of a texture to leave out: Low 2, Medium 1, High 0, Ultra -10.
// So whatever the menu or the settings' file says, none is asked for that is not there.
#include "windows.h"
#include <stdio.h>
#define PASSING __attribute__((swiftcall)) // (as the lifter writes functions that pass registers)
typedef struct { uint64_t rax, rdx; VF x0, x1; } Vectors;
static int least = -10; // levels left out
void quality_begin(const char* game) {
    char at[4200];
    int most = 0;
    snprintf(at, sizeof at, "%s/slim", game);
    FILE* f = fopen(at, "r");
    if (!f) return;
    if (fscanf(f, "most %d", &most) == 1) for (least = 0; most << least < 4096 && least < 12;) least++; // (none of them is larger than 4096)
    fclose(f);
    fprintf(stderr, "textures: %d texels at most in this copy: %d levels left out at least\n", most, least);
}
PASSING Vectors __real_N_142C58D30(CPU*, uint64_t rsp, uint64_t rcx, uint64_t rdx, VF, VF, VF, VF);
PASSING Vectors __wrap_N_142C58D30(CPU* c, uint64_t rsp, uint64_t rcx, uint64_t rdx, VF a, VF b, VF d, VF e) {
    Vectors r = __real_N_142C58D30(c, rsp, rcx, rdx, a, b, d, e);
    if ((uint32_t)rdx == 12 && (int32_t)r.rax < least) r.rax = (uint32_t)least;
    return r;
}
