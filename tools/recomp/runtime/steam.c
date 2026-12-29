// Stands in for Steam's library where there is no Steam (the headset), as open-isolation's does. The game is not started without the record of a whole
// copy (tools/setup/owned.py), so it is owned. Whether it is the full
// game or the trial, and which DLC there is, is what Steam said when the record was made. Nothing else: offline, no friends, achievements or cloud. A call without an answer here
// gives 0 (no, nothing, none) and is named once. Also dialogs, which are printed, and the security library, which has nothing to offer.
#define _GNU_SOURCE
#include "windows.h"
#include <time.h>

typedef struct { const char* name; Import* does; } Slot;
static void s_zero(CPU* c) { GIVE(0); }
static void s_one(CPU* c) { GIVE(1); }
static void s_nothing(CPU* c) { (void)c; }
static void s_app(CPU* c) { GIVE(275850); }
uint32_t steam_has[64], steam_count;
static void s_has(CPU* c) { uint32_t i = 0; while (i < steam_count && steam_has[i] != U(1)) i++; GIVE(i < steam_count); }
int64_t clock_moved(void);
static void s_time(CPU* c) { GIVE((uint32_t)(time(NULL) + clock_moved())); }
static void s_build(CPU* c) { GIVE(27085133); }
static void s_id(CPU* c) { wr64(A(1), 0x0110000100000001ull); GIVE(A(1)); } // an account that is nobody's; objects with constructors come back through an address
static void s_language(CPU* c) { static char t[] = "english"; GIVE(PTR(t)); }
static void s_name(CPU* c) { static char t[] = "Player"; GIVE(PTR(t)); }
static void s_empty(CPU* c) { static char t[] = ""; GIVE(PTR(t)); }
static void s_country(CPU* c) { static char t[] = "US"; GIVE(PTR(t)); }
// By the place in the interface's table (Steamworks' public headers)
static const Slot known[] = {
    {"SteamUser021#0", s_one}, {"SteamUser021#1", s_zero}, {"SteamUser021#2", s_id},
    {"STEAMAPPS_INTERFACE_VERSION008#0", s_one}, {"STEAMAPPS_INTERFACE_VERSION008#4", s_language}, {"STEAMAPPS_INTERFACE_VERSION008#5", s_language},
    {"STEAMAPPS_INTERFACE_VERSION008#20", s_id}, {"STEAMAPPS_INTERFACE_VERSION008#21", s_empty}, {"STEAMAPPS_INTERFACE_VERSION008#23", s_build},
    {"SteamFriends017#0", s_name}, {"SteamUtils010#3", s_time}, {"SteamUtils010#4", s_country}, {"SteamUtils010#9", s_app},
    {"STEAMAPPS_INTERFACE_VERSION008#6", s_has}, {"STEAMAPPS_INTERFACE_VERSION008#7", s_has}, {0}};
static void slot(CPU* c) {
    static uint8_t told[4096];
    const int which = import_now();
    const char* name = import_name(which);
    for (const Slot* s = known; s->name; s++) if (!strcmp(s->name, name)) { s->does(c); return; }
    if (!__atomic_exchange_n(&told[which & 4095], 1, __ATOMIC_RELAXED)) fprintf(stderr, "(Steam: no answer to %s; %#lx, from %#lx)\n", name, A(1), rd64(c->rsp));
    GIVE(0);
}
Import* find_slot(const char* name) { return strchr(name, '#') && !strncasecmp(name, "steam", 5) ? slot : NULL; }

static void s_interface(CPU* c) { // (user, version): an object whose table holds a number of ours for each function
    enum { FUNCTIONS = 100 };
    static struct { char name[64]; uint64_t* table; } made[32];
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    const char* version = P(char, 1);
    pthread_mutex_lock(&lock);
    int i = 0;
    while (i < 31 && made[i].table && strcmp(made[i].name, version)) i++;
    if (!made[i].table) {
        uint64_t* t = calloc(FUNCTIONS, 8);
        for (int k = 0; k < FUNCTIONS; k++) { char n[96]; snprintf(n, sizeof n, "%s#%d", version, k); t[k] = import_named("steam", n, 0); }
        snprintf(made[i].name, sizeof made[i].name, "%s", version);
        made[i].table = t;
    }
    pthread_mutex_unlock(&lock);
    GIVE(PTR(&made[i].table));
}
static void s_context(CPU* c) { // {function that fills it, whether it was, the context}
    const uint64_t d = A(0);
    if (!rd64(d + 8)) { wr64(d + 8, 1); call_guest(c, rd64(d), d + 16, 0, 0, 0); }
    GIVE(d + 16);
}

static void show(const char* what, uint64_t wide) { if (wide > 0xffff) { char s[2048]; narrow(s, sizeof s, (uint16_t*)wide, ~0ull); fprintf(stderr, "dialog, %s: %s\n", what, s); } }
static void d_task(CPU* c) { // TaskDialogIndirect
    const uint64_t t = A(0);
    show("title", rd64(t + 28)), show("says", rd64(t + 44)), show("and", rd64(t + 52));
    if (A(1)) wr32(A(1), 2);
    GIVE(0);
}
static void d_message(CPU* c) { fprintf(stderr, "dialog, %s: %s\n", A(2) ? P(char, 2) : "", A(1) ? P(char, 1) : ""); GIVE(1); }
static void d_refuse(CPU* c) { GIVE(0x80090302u); } // "not supported"
static void d_security(CPU* c) {
    static uint64_t table[32];
    if (!table[0]) { for (int i = 1; i < 32; i++) table[i] = import_named("Secur32", "security: not here", 0); table[0] = 1; }
    GIVE(PTR(table));
}
const Entry steam_imports[] = {{"SteamAPI_Init", s_one}, {"SteamAPI_RestartAppIfNecessary", s_zero}, {"SteamAPI_Shutdown", s_nothing}, {"SteamAPI_RunCallbacks", s_nothing}, {"SteamAPI_GetHSteamUser", s_one},
    {"SteamAPI_RegisterCallback", s_nothing}, {"SteamAPI_UnregisterCallback", s_nothing}, {"SteamAPI_RegisterCallResult", s_nothing}, {"SteamAPI_UnregisterCallResult", s_nothing},
    {"SteamInternal_ContextInit", s_context}, {"SteamInternal_FindOrCreateUserInterface", s_interface}, {"#345", d_task}, {"MessageBoxA", d_message}, {"InitSecurityInterfaceA", d_security},
    {"security: not here", d_refuse}, {0}};
