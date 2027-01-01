// What needs the network or a maker's own library: not here. Each function says so in its own way, once by name.
#define _GNU_SOURCE
#include "windows.h"
#include <unistd.h>

static void say(void) {
    static uint8_t told[4096];
    if (!__atomic_exchange_n(&told[import_now() & 4095], 1, __ATOMIC_RELAXED)) fprintf(stderr, "(not here: %s)\n", import_name(import_now()));
}
static void o_failed(CPU* c) { say(); GIVE(0x80004005u); }   // a HRESULT
static void o_error(CPU* c) { say(); GIVE(1); }             // an error number
static void o_nothing(CPU* c) { say(); GIVE(0); }           // no handle, not found
static void o_minus(CPU* c) { say(); GIVE(0xffffffffu); }   // SOCKET_ERROR; xess: an error
static void o_socket(CPU* c) { say(); GIVE(~0ull); }
static void o_start(CPU* c) { memset(P(void, 1), 0, 408); wr16(A(1), 0x202), wr16(A(1) + 2, 0x202); GIVE(0); }
static void o_zero(CPU* c) { GIVE(0); }
static void o_last(CPU* c) { GIVE(10050); } // "the network is down"
static void o_swap16(CPU* c) { GIVE(__builtin_bswap16((uint16_t)A(0))); }
static void o_swap32(CPU* c) { GIVE(__builtin_bswap32(U(0))); }
static void o_not_found(CPU* c) { say(); GIVE(11001); }
int vr_pad(uint64_t state); // vr.c
static void o_pad(CPU* c) { GIVE(1167); } // no controller
static void o_pad_state(CPU* c) { GIVE(!U(0) && A(1) ? vr_pad(A(1)) : 1167); }
static void o_pad_has(CPU* c) { // what it can do: all
    uint8_t none[16];
    if (U(0) || vr_pad((uint64_t)(uintptr_t)none)) { GIVE(1167); return; }
    if (A(2)) memset((void*)(uintptr_t)A(2), 0xff, 20), wr32(A(2), 0x00000101);
    GIVE(0);
}
static void o_headset(CPU* c) { if (A(0)) wr32(A(0), 108); GIVE(0); } // VR: "no headset was found"
static const struct { const char *library, *name; Import* does; } all[] = {
    {"WS2_32.dll", "#115", o_start}, {"WS2_32.dll", "#116", o_zero}, {"WS2_32.dll", "#111", o_last}, {"WS2_32.dll", "#112", o_zero}, {"WS2_32.dll", "#23", o_socket}, {"WS2_32.dll", "WSASocketW", o_socket},
    {"WS2_32.dll", "#1", o_socket}, {"WS2_32.dll", "#9", o_swap16}, {"WS2_32.dll", "#15", o_swap16}, {"WS2_32.dll", "#8", o_swap32}, {"WS2_32.dll", "#14", o_swap32}, {"WS2_32.dll", "#151", o_zero}, {"WS2_32.dll", "getaddrinfo", o_not_found},
    {"WS2_32.dll", "WSACreateEvent", o_nothing}, {"WS2_32.dll", "freeaddrinfo", o_zero}, {"WS2_32.dll", "inet_pton", o_nothing}, {"WS2_32.dll", "inet_ntop", o_nothing}, {"WS2_32.dll", NULL, o_minus},
    {"WLDAP32.dll", NULL, o_error}, {"CRYPT32.dll", NULL, o_nothing}, {"PartyWin.dll", NULL, o_error}, {"PlayFabMultiplayerWin.dll", NULL, o_failed}, {"PlayFabServices.Win32.dll", NULL, o_failed}, {"PlayFabCore.Win32.dll", NULL, o_failed},
    {"libHttpClient.Win32.dll", NULL, o_failed}, {"XINPUT9_1_0.dll", "XInputGetState", o_pad_state}, {"XINPUT9_1_0.dll", "XInputGetCapabilities", o_pad_has}, {"XINPUT9_1_0.dll", NULL, o_pad}, {"openvr_api.dll", "VR_InitInternal2", o_headset}, {"openvr_api.dll", NULL, o_nothing}, {"libxess.dll", NULL, o_minus}, {"sl.interposer.dll", "CreateDXGIFactory1", o_failed}, {"sl.interposer.dll", NULL, o_error},
    {"ProfanityFilter_x64_v120.dll", NULL, o_nothing}, {"IPHLPAPI.DLL", NULL, o_nothing}, {"WINHTTP.dll", NULL, o_nothing}, {"COMDLG32.dll", NULL, o_nothing}, {"dbghelp.dll", NULL, o_nothing}, {0}};
Import* find_offline(const char* library, const char* name) {
    if (!strcmp(library, "vr")) return find_vr(name);
    if (!strcmp(library, "sound")) return find_sound(name);
    if (vr_wanted() && !strcasecmp(library, "openvr_api.dll")) return find_openvr(name);
    for (int i = 0; all[i].library; i++) if (!strcasecmp(all[i].library, library) && (!all[i].name || !strcmp(all[i].name, name))) return all[i].does;
    return NULL;
}
