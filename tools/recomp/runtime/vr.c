// OpenVR for the lifted game: the five interfaces it asks for (SDK 2.15.6), answered here. What it draws for the headset is not used: our renderer draws the eyes.
//   NMS_VR=sim   a headset and controllers made up here; NMS_VR=xr: those of an OpenXR runtime, by way of our renderer (NMS_RENDER=1)
//   NMS_HANDS=<frame>:<left|right>.<trigger|grip|lower|upper|stick|x|y|up|left|roll|px|py|pz>=<value>,<frames>;...    the made-up controllers' input (up, left, roll: turned by degrees, roll to the left; px, py, pz: moved right, up and back by meters); frames as of NMS_MOUSE
//       <head>.<up|left>=<degrees>: how the head is turned. NMS_HANDS=@<file>: from a file, read again whenever it changes, its frames counted from then: to steer a running game
//   NMS_HEAD=<degrees a frame>[@<frame>[,<frame>]]   the made-up head turns, from that frame on, to that
//   NMS_SLOW=<frames a second>@<frame>   the made-up headset is so slow, from that frame on
#define _GNU_SOURCE
#include "windows.h"
#include "headset.h"
#include "vr_methods.h"
#include <math.h>
#include <sys/stat.h>
#include <stdbool.h>
#include <time.h>
// (The structures as Windows has them: the header packs some of them otherwise on Linux.)
#pragma push_macro("__linux__")
#undef __linux__
#include "../../../third_party/openvr/openvr_capi.h"
#pragma pop_macro("__linux__")
#include "../../../src/render/render.h"
_Static_assert(sizeof(VRControllerState_t) == 64 && sizeof(TrackedDevicePose_t) == 80 && sizeof(InputAnalogActionData_t) == 48 && sizeof(InputDigitalActionData_t) == 24, "as on Windows");

extern const NmsRender* vulkan_render(void); // vulkan.c
extern uint32_t vulkan_frame(void);
static int which_vr(void) { static int k = -1; if (k < 0) { const char* s = getenv("NMS_VR"); k = !s ? 0 : !strcmp(s, "xr") ? 2 : 1; } return k; }
int vr_wanted(void) { return which_vr(); }
static float number(const CPU* c, int n) { if (n < 4) return c->xmm[n].f32[0]; float f; const uint32_t u = U(n); memcpy(&f, &u, 4); return f; }
static void say(CPU* c) {
    static uint8_t told[4096];
    if (!__atomic_exchange_n(&told[import_now() & 4095], 1, __ATOMIC_RELAXED)) fprintf(stderr, "vr: %s(%#lx, %#lx, %#lx) from %#lx\n", import_name(import_now()), A(1), A(2), A(3), rd64(c->rsp));
}

// ---- The headset
static NmsHeadset now;
static TrackedDevicePose_t poses[3];
static pthread_mutex_t posing = PTHREAD_MUTEX_INITIALIZER;
static const float kWhole[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
// What NMS_HANDS says; of a file (@<name>) as it is now, its frames counted from when that was first seen.
static const char* script(uint32_t frame, uint32_t* from) {
    static char text[4096]; static struct timespec at; static uint32_t since, looked;
    const char* s = getenv("NMS_HANDS");
    *from = 0;
    if (!s || *s != '@') return s;
    if (frame >= looked) {
        struct stat is;
        looked = frame + 10;
        if (!stat(s + 1, &is) && (is.st_mtim.tv_sec != at.tv_sec || is.st_mtim.tv_nsec != at.tv_nsec)) {
            FILE* f = fopen(s + 1, "r");
            if (f) { text[fread(text, 1, sizeof text - 1, f)] = 0, fclose(f), at = is.st_mtim, since = frame; fprintf(stderr, "vr: frame %u: new hands\n", frame); }
        }
    }
    *from = since;
    return text;
}
static int handed_over(void) { uint32_t begins; const char* const s = script(vulkan_frame(), &begins); return s && !strncmp(s, "live", 4); } // (the script is that one word: whoever wears the headset has the controls)
static void made_up(NmsHeadset* h) {
    static const struct { const char* name; int at; } all[] = {{"trigger", 0}, {"grip", 1}, {"x", 2}, {"y", 3}, {"lower", 4}, {"upper", 5}, {"stick", 6}, {"up", 7}, {"left", 8}, {"roll", 9}, {"px", 10}, {"py", 11}, {"pz", 12}};
    const uint32_t frame = vulkan_frame();
    float turns[2][3];
    static const struct { float x, y, z; } kShoulders = {0.2f, 1.3f, -0.35f}; // (a little below them, ahead)
    float places[2][3] = {{-kShoulders.x, kShoulders.y, kShoulders.z}, {kShoulders.x, kShoulders.y, kShoulders.z}};
    const char* turn = getenv("NMS_HEAD");
    const char* const from = turn ? strchr(turn, '@') : NULL;
    const uint32_t since = from ? (uint32_t)atoi(from + 1) : 0;
    const char* const to = from ? strchr(from, ',') : NULL;
    const uint32_t till = to ? (uint32_t)atoi(to + 1) : 0;
    float a = turn && frame > since ? (float)(atof(turn) * ((till && frame > till ? till : frame) - since) * M_PI / 180) : 0;
    h->on = 1;
    for (int k = 0; k < 2; k++) {
        NmsHand* d = &h->hand[k];
        memset(d, 0, sizeof *d);
        d->here = 1;
        turns[k][0] = turns[k][1] = turns[k][2] = 0;
    }
    uint32_t begins;
    float up = 0, aside = 0; // the head's
    for (const char* s = script(frame, &begins); s && *s; s = strchr(s, ';') ? strchr(s, ';') + 1 : NULL) {
        unsigned at, hold; char side[8], name[12]; float v;
        if (sscanf(s, "%u:%7[a-z].%11[a-z]=%f,%u", &at, side, name, &v, &hold) != 5) break;
        if (frame < begins + at || frame >= begins + at + hold) continue;
        if (side[0] == 'p' || side[0] == 'd') continue; // (vr_pad, dev_script)
        if (side[0] == 'h') { if (name[0] == 'u') up = v * (float)M_PI / 180; else aside = v * (float)M_PI / 180; continue; }
        NmsHand* d = &h->hand[side[0] == 'r'];
        for (size_t k = 0; k < sizeof all / sizeof *all; k++) if (!strcmp(all[k].name, name)) {
            if (all[k].at < 2) (&d->trigger)[all[k].at] = v;
            else if (all[k].at < 4) d->stick[all[k].at - 2] = v;
            else if (all[k].at < 7) { if (v > 0) d->pressed |= 1u << (all[k].at - 4); }
            else if (all[k].at < 10) turns[side[0] == 'r'][all[k].at - 7] = v * (float)M_PI / 180;
            else places[side[0] == 'r'][all[k].at - 10] += v;
        }
    }
    a += aside;
    const float cu = cosf(up), su = sinf(up);
    memcpy(h->head, (float[12]){cosf(a), sinf(a) * su, sinf(a) * cu, 0, 0, cu, -su, 1.7f, -sinf(a), cosf(a) * su, cosf(a) * cu, 0}, sizeof h->head);
    for (int k = 0; k < 2; k++) {
        const float u = turns[k][0], l = turns[k][1] - a, su = sinf(u), cu = cosf(u), sl = sinf(l), cl = cosf(l), *p = places[k];
        for (float* m = h->hand[k].hold; m; m = m == h->hand[k].hold ? h->hand[k].aim : NULL) {
            m[0] = cl, m[1] = sl * su, m[2] = sl * cu, m[4] = 0, m[5] = cu, m[6] = -su, m[8] = -sl, m[9] = cl * su, m[10] = cl * cu, m[3] = cosf(a) * p[0] + sinf(a) * p[2], m[7] = p[1], m[11] = -sinf(a) * p[0] + cosf(a) * p[2];
            for (int y = 0; y < 12; y += 4) { const float x = m[y], up = m[y + 1]; m[y] = x * cosf(turns[k][2]) + up * sinf(turns[k][2]), m[y + 1] = up * cosf(turns[k][2]) - x * sinf(turns[k][2]); }
        }
    }
}
// dev.<setting>=<value>: the developer's panel's (src/render/live.cpp: apply), once. dev.clock: kernel.c.
void clock_hold(float seconds);
static void dev_script(void) {
    static uint32_t of, done;
    uint32_t begins, n = 0;
    const uint32_t frame = vulkan_frame();
    const NmsRender* const r = vulkan_render();
    const char* s = script(frame, &begins);
    if (!r || !s) return;
    if (begins != of) of = begins, done = 0;
    for (; *s; s = strchr(s, ';') ? strchr(s, ';') + 1 : "") {
        unsigned at; char name[12]; float v;
        if (sscanf(s, "%u:dev.%11[a-z]=%f", &at, name, &v) == 3 && n++ >= done && frame >= begins + at) done++, strcmp(name, "clock") ? r->dev(name, v) : clock_hold(v);
    }
}
// A gamepad for tests, by NMS_HANDS as well: <frame>:pad.<what>=<how much>,<frames>. None unless something there is one's.
int vr_pad(uint64_t state) { // XInputGetState's, of the first
    static const struct { const char* name; int at; } all[] = {{"up", 0}, {"down", 1}, {"left", 2}, {"right", 3}, {"start", 4}, {"back", 5}, {"ls", 6}, {"rs", 7}, {"lb", 8}, {"rb", 9}, {"a", 12}, {"b", 13}, {"x", 14}, {"y", 15}, {"lt", 16}, {"rt", 17}, {"lx", 18}, {"ly", 19}, {"rx", 20}, {"ry", 21}};
    const uint32_t frame = vulkan_frame();
    uint32_t begins;
    const char* s = script(frame, &begins);
    if (!s || !strstr(s, ":pad.")) return 1167; // (not connected)
    struct { uint32_t packet; uint16_t buttons; uint8_t trigger[2]; int16_t stick[4]; } p = {frame, 0, {0}, {0}};
    for (; s && *s; s = strchr(s, ';') ? strchr(s, ';') + 1 : NULL) {
        unsigned at, hold; char side[8], name[12]; float v;
        if (sscanf(s, "%u:%7[a-z].%11[a-z]=%f,%u", &at, side, name, &v, &hold) != 5) break;
        if (strcmp(side, "pad") || frame < begins + at || frame >= begins + at + hold) continue;
        for (size_t k = 0; k < sizeof all / sizeof *all; k++) if (!strcmp(all[k].name, name)) {
            if (all[k].at < 16) p.buttons |= (uint16_t)((v > 0) << all[k].at);
            else if (all[k].at < 18) p.trigger[all[k].at - 16] = (uint8_t)(v * 255);
            else p.stick[all[k].at - 18] = (int16_t)(v * 32767);
        }
    }
    memcpy((void*)(uintptr_t)state, &p, sizeof p);
    return 0;
}
static void quest(NmsHeadset* h) { // (until a real one says otherwise: about what a Quest 3 has)
    h->width = 1680, h->height = 1760, h->hz = getenv("NMS_HZ") ? (float)atof(getenv("NMS_HZ")) : 72;
    memcpy(h->tangents, (float[2][4]){{-1.376f, 0.839f, 0.966f, -1.428f}, {-0.839f, 1.376f, 0.966f, -1.428f}}, sizeof h->tangents);
    for (int k = 0; k < 2; k++) memcpy(h->eye[k], kWhole, sizeof kWhole), h->eye[k][3] = k ? 0.0315f : -0.0315f;
}
static void to_pose(TrackedDevicePose_t* p, const float m[12], int here) {
    memset(p, 0, sizeof *p);
    memcpy(p->mDeviceToAbsoluteTracking.m, m, 48);
    p->eTrackingResult = here ? ETrackingResult_TrackingResult_Running_OK : ETrackingResult_TrackingResult_Running_OutOfRange, p->bPoseIsValid = here != 0, p->bDeviceIsConnected = 1;
}
extern void moment(int which); // vulkan.c
enum { M_PRESENT, M_SHOWN, M_ASKS, M_POSES };
static void next_frame(void) { // waits for it
    NmsHeadset h;
    moment(M_ASKS);
    pthread_mutex_lock(&posing);
    h = now;
    pthread_mutex_unlock(&posing);
    const NmsRender* r = which_vr() == 2 ? vulkan_render() : NULL;
    const int32_t on = h.on;
    if (handed_over()) h.on = 2;
    if (!(r && r->headset && r->headset(&h))) {
        h.on = on;
        if (which_vr() == 1) made_up(&h);
        static struct timespec due;
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        static float slow; static uint32_t slow_from;
        if (!slow) slow = -1, getenv("NMS_SLOW") && sscanf(getenv("NMS_SLOW"), "%f@%u", &slow, &slow_from) != 2 ? slow = -1 : 0;
        const int64_t step = slow > 0 && vulkan_frame() >= slow_from ? (int64_t)(1e9 / (double)slow) : (int64_t)(2e9 / (double)h.hz); // (every second refresh, as with space warp)
        int64_t next = due.tv_sec * 1000000000ll + due.tv_nsec + step, is = t.tv_sec * 1000000000ll + t.tv_nsec;
        if (next < is) next = is;
        due.tv_sec = next / 1000000000, due.tv_nsec = next % 1000000000;
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &due, NULL);
    }
    else if (getenv("NMS_HANDS") && !handed_over()) { NmsHeadset m = h; made_up(&m); memcpy(h.hand, m.hand, sizeof h.hand); if (getenv("NMS_HANDS")[0] == '@') { const float x = h.head[3], y = h.head[7], z = h.head[11]; memcpy(h.head, m.head, sizeof h.head), h.head[3] = x, h.head[7] = y > 1 ? y : 1.7f, h.head[11] = z; } } // (a headset, and scripted hands)
    dev_script();
    pthread_mutex_lock(&posing);
    now = h;
    moment(M_POSES);
    to_pose(&poses[0], h.head, 1), to_pose(&poses[1], h.hand[0].hold, h.hand[0].here), to_pose(&poses[2], h.hand[1].hold, h.hand[1].here);
    pthread_mutex_unlock(&posing);
}
static void give_poses(uint64_t to, uint32_t n) {
    if (!to) return;
    pthread_mutex_lock(&posing);
    TrackedDevicePose_t* p = (TrackedDevicePose_t*)to;
    for (uint32_t k = 0; k < n; k++) if (k < 3) p[k] = poses[k]; else memset(&p[k], 0, sizeof *p);
    pthread_mutex_unlock(&posing);
}
#define NOW(field) ({ pthread_mutex_lock(&posing); const typeof(now.field) v_ = now.field; pthread_mutex_unlock(&posing); v_; })

// ---- IVRSystem
// How large the game is to draw an eye itself. With our renderer small: none of those pictures is shown, and at a headset's size they take over a gigabyte.
// NMS_GAME_EYE=<width>x<height>: this instead (0x0: the headset's), as for comparing its picture with ours.
static uint32_t game_eye[2];
void vr_game_eye(uint32_t* w, uint32_t* h) { *w = game_eye[0], *h = game_eye[1]; }
static void s_size(CPU* c) {
    unsigned w = vulkan_render() ? 420 : 0, h = vulkan_render() ? 440 : 0;
    const char* s = getenv("NMS_GAME_EYE");
    if (s) sscanf(s, "%ux%u", &w, &h);
    if (!w || !h) w = NOW(width), h = NOW(height);
    *P(uint32_t, 1) = game_eye[0] = w, *P(uint32_t, 2) = game_eye[1] = h;
}
static void s_raw(CPU* c) { // (its up and down are the other way around)
    pthread_mutex_lock(&posing);
    const float* t = now.tangents[A(1) == 1];
    *P(float, 2) = t[0], *P(float, 3) = t[1], *P(float, 4) = -t[2], *P(float, 5) = -t[3];
    pthread_mutex_unlock(&posing);
}
static void s_projection(CPU* c) { // (where the result goes, eye, near, far)
    const float near = number(c, 3), far = number(c, 4);
    pthread_mutex_lock(&posing);
    const float *t = now.tangents[U(2) == 1], l = t[0], r = t[1], u = t[2], d = t[3];
    const float m[16] = {2 / (r - l), 0, (r + l) / (r - l), 0, 0, 2 / (u - d), (u + d) / (u - d), 0, 0, 0, far / (near - far), far * near / (near - far), 0, 0, -1, 0};
    pthread_mutex_unlock(&posing);
    memcpy(P(void, 1), m, sizeof m);
    GIVE(A(1));
}
static void s_eye(CPU* c) { pthread_mutex_lock(&posing); memcpy(P(void, 1), now.eye[U(2) == 1], 48); pthread_mutex_unlock(&posing); GIVE(A(1)); }
static void s_whole(CPU* c) { memcpy(P(void, 1), kWhole, 48); GIVE(A(1)); }
static void s_vsync(CPU* c) { if (A(1)) *P(float, 1) = 0; if (A(2)) *P(uint64_t, 2) = vulkan_frame(); GIVE(1); }
static void s_device(CPU* c) { *P(uint64_t, 1) = 0; } // (which card: whichever; the renderer's is the headset's)
static void s_poses(CPU* c) { give_poses(A(3), U(4)); }
static void s_level(CPU* c) { GIVE(U(1) < 3 ? 1 : 0xffffffffu); } // in use
static void s_sorted(CPU* c) { // (class, out, room, from)
    const uint32_t k = U(1), n = k == 1 ? 1 : k == 2 ? 2 : 0;
    for (uint32_t i = 0; A(2) && i < n && i < U(3); i++) P(uint32_t, 2)[i] = k == 1 ? 0 : i + 1;
    GIVE(n);
}
static void s_of_role(CPU* c) { GIVE(U(1) == 1 ? 1 : U(1) == 2 ? 2 : ~0u); }
static void s_role(CPU* c) { GIVE(U(1) == 1 ? 1 : U(1) == 2 ? 2 : 0); }
static void s_class(CPU* c) { GIVE(U(1) == 0 ? 1 : U(1) < 3 ? 2 : 0); }
static void s_there(CPU* c) { GIVE(U(1) < 3); }
static void error(CPU* c, int n, uint32_t which) { if (A(n)) *P(uint32_t, n) = which; }
static void s_bool(CPU* c) { error(c, 3, U(1) < 3 ? 0 : 9); GIVE(0); }
static void s_float(CPU* c) {
    const uint32_t k = U(2);
    const float v = k == ETrackedDeviceProperty_Prop_DisplayFrequency_Float ? NOW(hz) : k == ETrackedDeviceProperty_Prop_DeviceBatteryPercentage_Float ? 1 : k == ETrackedDeviceProperty_Prop_UserIpdMeters_Float ? 0.063f : 0;
    error(c, 3, v ? 0 : 1), memset(&c->xmm[0], 0, 16), c->xmm[0].f32[0] = v;
}
static void s_int(CPU* c) { const uint32_t k = U(2); error(c, 3, 0); GIVE(k == ETrackedDeviceProperty_Prop_DeviceClass_Int32 ? (U(1) == 0 ? 1 : 2) : k == ETrackedDeviceProperty_Prop_ControllerRoleHint_Int32 && U(1) ? U(1) : 0); }
static void s_uint(CPU* c) { error(c, 3, 1); GIVE(0); }
static void s_string(CPU* c) { // (device, property, out, room, error)
    const uint32_t d = U(1), k = U(2);
    const char* s = k == ETrackedDeviceProperty_Prop_TrackingSystemName_String ? "oculus" : k == ETrackedDeviceProperty_Prop_ManufacturerName_String ? "Oculus" : k == ETrackedDeviceProperty_Prop_SerialNumber_String ? (d ? d == 1 ? "LEFT" : "RIGHT" : "HEAD")
        : k == ETrackedDeviceProperty_Prop_ModelNumber_String ? (d ? d == 1 ? "Meta Quest 3 (Left Controller)" : "Meta Quest 3 (Right Controller)" : "Meta Quest 3") : k == ETrackedDeviceProperty_Prop_ControllerType_String && d ? "oculus_touch"
        : k == ETrackedDeviceProperty_Prop_InputProfilePath_String && d ? "{oculus}/input/touch_profile.json"
        : k == ETrackedDeviceProperty_Prop_RenderModelName_String && d ? (d == 1 ? "oculus_quest_plus_controller_left" : "oculus_quest_plus_controller_right") : NULL;
    if (d > 2 || !s) { error(c, 5, d > 2 ? 9 : 1); if (A(3) && U(4)) *P(char, 3) = 0; GIVE(0); }
    const uint32_t n = (uint32_t)strlen(s) + 1;
    error(c, 5, U(4) < n ? 3 : 0);
    if (U(4) >= n) memcpy(P(void, 3), s, n);
    GIVE(n);
}
static uint64_t text(const char* s) { return PTR(s); } // (the lifted code reads our memory as its own)
static void s_error_name(CPU* c) { GIVE(text(U(1) ? "TrackedProp_UnknownProperty" : "TrackedProp_Success")); }
static void s_no_mesh(CPU* c) { memset(P(void, 1), 0, 16); GIVE(A(1)); }
static void s_state(CPU* c) { if (A(2)) memset(P(void, 2), 0, U(3)); GIVE(0); } // (it goes by IVRInput)
static void s_version(CPU* c) { GIVE(text("2.15.6")); }
static void nothing(CPU* c) { say(c); GIVE(0); }
static void quiet(CPU* c) { GIVE(0); }
static void yes(CPU* c) { GIVE(1); }

// ---- IVRCompositor
static uint32_t space = 1; // standing
static void c_space(CPU* c) { space = U(1); }
static void c_which_space(CPU* c) { GIVE(space); }
static void c_wait(CPU* c) { next_frame(); give_poses(A(1), U(2)), give_poses(A(3), U(4)); GIVE(0); }
static void c_last(CPU* c) { give_poses(A(1), U(2)), give_poses(A(3), U(4)); GIVE(0); }
static void c_last_of(CPU* c) { if (U(1) > 2) GIVE(100); pthread_mutex_lock(&posing); for (int n = 2; n < 4; n++) if (A(n)) *P(TrackedDevicePose_t, n) = poses[U(1)]; pthread_mutex_unlock(&posing); GIVE(0); }
static void c_submit(CPU* c) {
    static uint8_t told[2];
    const Texture_t* t = P(Texture_t, 2);
    const NmsRender* r = vulkan_render();
    if (r && t && t->eType == ETextureType_TextureType_Vulkan) { const VRVulkanTextureData_t* v = t->handle; r->submitted(U(1), v->m_nImage, v->m_nWidth, v->m_nHeight, P(float, 3)); }
    if (U(1) < 2 && !told[U(1)] && t && t->eType == ETextureType_TextureType_Vulkan) {
        const VRVulkanTextureData_t* v = t->handle;
        told[U(1)] = 1;
        fprintf(stderr, "vr: eye %u comes as %u x %u, format %u, flags %#x\n", U(1), v->m_nWidth, v->m_nHeight, v->m_nFormat, U(4));
    }
    GIVE(0);
}
static void c_empty(CPU* c) { const int at = !strcmp(import_name(import_now()), "Compositor.GetVulkanInstanceExtensionsRequired") ? 1 : 2; if (A(at) && U(at + 1)) *P(char, at) = 0; GIVE(0); }
static void c_left(CPU* c) { memset(&c->xmm[0], 0, 16), c->xmm[0].f32[0] = 0.01f; }

// ---- IVRInput: the game's own list of actions, and its own bindings for these controllers (GAMEDATA/INPUT/TOUCH.JSON)
enum { SETS = 64, ACTIONS = 2048, BINDS = 1024, TEXT = 96 };
enum { TRIGGER, GRIP, STICK, LOWER, UPPER, SYSTEM, PARTS };
enum { CLICK, PULL, POSITION, NORTH, SOUTH, EAST, WEST, CENTER };
static struct { char name[TEXT]; int active; } sets[SETS];
static struct { char name[TEXT]; int set, bind; uint8_t state[3], was[3]; float at[3][2], before[3][2]; } actions[ACTIONS];
static struct { char action[TEXT]; uint8_t hand, part, how; int next; } binds[BINDS];
static int set_count, action_count, bind_count;
static pthread_mutex_t acting = PTHREAD_MUTEX_INITIALIZER;

typedef struct Json { char* key; char* text; struct Json *first, *next; } Json;
static const char* skip(const char* p) { while (*p && strchr(" \t\r\n,:", *p)) p++; return p; }
static const char* string(const char* p, char** to) { // (at its opening quote)
    const char* e = ++p;
    while (*e && *e != '"') e += *e == '\\' && e[1] ? 2 : 1;
    *to = strndup(p, (size_t)(e - p));
    return *e ? e + 1 : e;
}
static const char* json(const char* p, Json* to) {
    p = skip(p);
    if (*p == '{' || *p == '[') {
        const char open = *p++;
        for (Json** at = &to->first; *(p = skip(p)) && *p != '}' && *p != ']'; at = &(*at)->next) {
            *at = calloc(1, sizeof **at);
            if (open == '{') { if (*p != '"') return p + strlen(p); p = string(p, &(*at)->key); }
            p = json(p, *at);
        }
        return *p ? p + 1 : p;
    }
    if (*p == '"') return string(p, &to->text);
    while (*p && !strchr(",]} \t\r\n", *p)) p++;
    return p;
}
static void json_gone(Json* j) { while (j) { Json* n = j->next; json_gone(j->first); free(j->key), free(j->text), free(j); j = n; } }
static const Json* of(const Json* j, const char* key) { for (j = j ? j->first : NULL; j; j = j->next) if (j->key && !strcmp(j->key, key)) return j; return NULL; }
static int one_of(const char* s, const char* const* all) { for (int k = 0; all[k]; k++) if (!strcmp(s, all[k])) return k; return -1; }
static void read_bindings(void) {
    static int done;
    if (done++) return;
    FILE* f = open_file("C:\\nms\\GAMEDATA\\INPUT\\TOUCH.JSON", "rb");
    char* all = f ? calloc(1, 1 << 20) : NULL;
    if (f) { if (!fread(all, 1, (1 << 20) - 1, f)) all[0] = 0; fclose(f); }
    if (!all) { fprintf(stderr, "vr: no bindings\n"); return; }
    Json* top = calloc(1, sizeof *top);
    json(strncmp(all, "\xef\xbb\xbf", 3) ? all : all + 3, top);
    static const char* const parts[] = {"trigger", "grip", "joystick", "lower", "upper", "system", NULL};
    static const char* const hows[] = {"click", "pull", "position", "north", "south", "east", "west", "center", NULL};
    for (const Json* s = of(top, "bindings") ? of(top, "bindings")->first : NULL; s; s = s->next)
        for (const Json* b = of(s, "sources") ? of(s, "sources")->first : NULL; b; b = b->next) {
            const Json *path = of(b, "path"), *in = of(b, "inputs");
            const int right = path && path->text && strstr(path->text, "/hand/right/") != NULL;
            const char* last = path && path->text ? strrchr(path->text, '/') + 1 : "";
            if (!strcmp(last, "a") || !strcmp(last, "x")) last = "lower";
            if (!strcmp(last, "b") || !strcmp(last, "y")) last = "upper";
            const int part = one_of(last, parts);
            for (const Json* k = in ? in->first : NULL; k && part >= 0; k = k->next) {
                const Json* to = of(k, "output");
                const int how = one_of(k->key, hows);
                if (how < 0 || !to || !to->text || bind_count == BINDS) { fprintf(stderr, "vr: %s of %s is not known\n", k->key, last); continue; }
                snprintf(binds[bind_count].action, TEXT, "%s", to->text), binds[bind_count].hand = (uint8_t)right, binds[bind_count].part = (uint8_t)part, binds[bind_count].how = (uint8_t)how, bind_count++;
            }
        }
    json_gone(top), free(all);
    fprintf(stderr, "vr: %d bindings of the game's own\n", bind_count);
}
static int set_named(const char* name) {
    int k = 0;
    while (k < set_count && strcasecmp(sets[k].name, name)) k++;
    if (k == set_count) { if (k == SETS) return -1; snprintf(sets[k].name, TEXT, "%s", name), set_count++; }
    return k;
}
static void i_ready(CPU* c) { say(c); pthread_mutex_lock(&acting); read_bindings(); pthread_mutex_unlock(&acting); GIVE(0); }
static void i_set(CPU* c) { pthread_mutex_lock(&acting); const int k = set_named(P(char, 1)); pthread_mutex_unlock(&acting); *P(uint64_t, 2) = (uint64_t)(k + 1); GIVE(k < 0 ? 1 : 0); }
static void i_action(CPU* c) {
    const char* name = P(char, 1);
    if (getenv("NMS_VR_SAY")) fprintf(stderr, "vr: action %s, from %#lx\n", name, rd64(c->rsp));
    pthread_mutex_lock(&acting);
    read_bindings();
    int k = 0;
    while (k < action_count && strcasecmp(actions[k].name, name)) k++;
    if (k == action_count && k < ACTIONS) {
        char set[TEXT];
        snprintf(set, TEXT, "%s", name);
        char* end = strchr(set + 9 < set + strlen(set) ? set + 9 : set, '/'); // (after "/actions/")
        if (end) *end = 0;
        snprintf(actions[k].name, TEXT, "%s", name), actions[k].set = set_named(set), actions[k].bind = -1;
        for (int b = 0; b < bind_count; b++) if (!strcasecmp(binds[b].action, name)) binds[b].next = actions[k].bind, actions[k].bind = b;
        action_count++;
    }
    pthread_mutex_unlock(&acting);
    if (k >= ACTIONS) fprintf(stderr, "vr: no room for %s\n", name);
    *P(uint64_t, 2) = k < ACTIONS ? 0x1000 + (uint64_t)k : 0;
    GIVE(k < ACTIONS ? 0 : 1);
}
// Where input comes from: 1 and 2 the hands, 3 the head; 0x100 + hand * 16 + part one part of a controller.
static void i_source(CPU* c) { const char* s = P(char, 1); *P(uint64_t, 2) = strstr(s, "/hand/left") ? 1 : strstr(s, "/hand/right") ? 2 : strstr(s, "/head") ? 3 : 0; GIVE(0); }
static float held(const NmsHand* h, int part) {
    return part == TRIGGER ? h->trigger : part == GRIP ? h->grip : (float)((h->pressed & (part == STICK ? NMS_STICK : part == LOWER ? NMS_LOWER : part == UPPER ? NMS_UPPER : NMS_SYSTEM)) != 0);
}
static void i_update(CPU* c) { // (sets, a set's size, how many)
    pthread_mutex_lock(&posing);
    const NmsHand hands[2] = {now.hand[0], now.hand[1]};
    pthread_mutex_unlock(&posing);
    pthread_mutex_lock(&acting);
    for (int k = 0; k < set_count; k++) sets[k].active = 0;
    for (uint32_t k = 0; k < U(3); k++) {
        const VRActiveActionSet_t* s = (const VRActiveActionSet_t*)(A(1) + (uint64_t)k * U(2));
        if (s->ulActionSet - 1 < (uint64_t)set_count) sets[s->ulActionSet - 1].active = 1;
        if (s->ulSecondaryActionSet - 1 < (uint64_t)set_count) sets[s->ulSecondaryActionSet - 1].active = 1;
    }
    for (int k = 0; k < action_count; k++) {
        typeof(actions[k])* a = &actions[k];
        memcpy(a->was, a->state, sizeof a->was), memcpy(a->before, a->at, sizeof a->at);
        memset(a->state, 0, sizeof a->state), memset(a->at, 0, sizeof a->at);
        if (a->set < 0 || !sets[a->set].active) continue;
        for (int b = a->bind; b >= 0; b = binds[b].next) {
            const NmsHand* h = &hands[binds[b].hand];
            const int side = binds[b].hand + 1, how = binds[b].how, was = a->was[side];
            const float x = h->stick[0], y = h->stick[1], far = hypotf(x, y), least = was ? 0.4f : 0.5f; // (pressed later than let go)
            if (how == POSITION || how == PULL) {
                const float v[2] = {how == PULL ? held(h, binds[b].part) : x, how == PULL ? 0 : y};
                if (hypotf(v[0], v[1]) > hypotf(a->at[side][0], a->at[side][1])) memcpy(a->at[side], v, sizeof v);
                if (hypotf(v[0], v[1]) > hypotf(a->at[0][0], a->at[0][1])) memcpy(a->at[0], v, sizeof v);
                continue;
            }
            const int on = how == CLICK ? held(h, binds[b].part) > least : how == CENTER ? far < 0.3f && h->pressed & NMS_STICK
                : far > least && (how == NORTH ? y > fabsf(x) : how == SOUTH ? -y > fabsf(x) : how == EAST ? x > fabsf(y) : -x > fabsf(y));
            a->state[side] |= (uint8_t)on, a->state[0] |= (uint8_t)on;
        }
    }
    if (getenv("NMS_VR_SAY")) {
        static int last[SETS];
        for (int k = 0; k < set_count; k++) if (sets[k].active != last[k]) last[k] = sets[k].active, fprintf(stderr, "vr: frame %u, set %s %s\n", vulkan_frame(), sets[k].name, last[k] ? "on" : "off");
        for (int k = 0; k < action_count; k++) if (actions[k].state[0] && !actions[k].was[0]) fprintf(stderr, "vr: frame %u, %s\n", vulkan_frame(), actions[k].name);
    }
    pthread_mutex_unlock(&acting);
    GIVE(0);
}
#define ACTION(n) (A(n) - 0x1000 < (uint64_t)action_count ? &actions[A(n) - 0x1000] : NULL)
static uint64_t origin(int bind) { return bind < 0 ? 0 : 0x100 + (uint64_t)binds[bind].hand * 16 + binds[bind].part; }
static void i_digital(CPU* c) { // (action, out, size, only from)
    InputDigitalActionData_t* d = P(InputDigitalActionData_t, 2);
    memset(d, 0, sizeof *d);
    const typeof(actions[0])* a = ACTION(1);
    if (!a) GIVE(8);
    const int side = A(4) == 1 || A(4) == 2 ? (int)A(4) : 0;
    d->bActive = a->bind >= 0 && a->set >= 0 && sets[a->set].active, d->bState = a->state[side], d->bChanged = a->state[side] != a->was[side], d->activeOrigin = origin(a->bind);
    GIVE(0);
}
static void i_analog(CPU* c) {
    InputAnalogActionData_t* d = P(InputAnalogActionData_t, 2);
    memset(d, 0, sizeof *d);
    const typeof(actions[0])* a = ACTION(1);
    if (!a) GIVE(8);
    const int side = A(4) == 1 || A(4) == 2 ? (int)A(4) : 0;
    d->bActive = a->bind >= 0 && a->set >= 0 && sets[a->set].active, d->x = a->at[side][0], d->y = a->at[side][1], d->deltaX = d->x - a->before[side][0], d->deltaY = d->y - a->before[side][1], d->activeOrigin = origin(a->bind);
    GIVE(0);
}
static void i_origins(CPU* c) { // (set, action, out, how many)
    const typeof(actions[0])* a = ACTION(2);
    memset(P(void, 3), 0, 8 * (uint64_t)U(4));
    uint32_t n = 0;
    for (int b = a ? a->bind : -1; b >= 0 && n < U(4); b = binds[b].next) P(uint64_t, 3)[n++] = origin(b);
    GIVE(0);
}
static void i_origin_name(CPU* c) { // (origin, out, room, which parts of the name)
    static const char* const parts[] = {"Trigger", "Grip", "Joystick", "A Button", "B Button", "Menu Button"};
    const uint64_t o = A(1), hand = o >= 0x100 ? (o >> 4) & 1 : o - 1, part = o >= 0x100 ? o & 15 : PARTS;
    char s[96] = "";
    if (U(4) & 1) strcat(s, hand ? "Right Hand " : "Left Hand ");
    if (U(4) & 2) strcat(s, "Oculus Touch ");
    if (U(4) & 4 && part < PARTS) strcat(s, !hand && part == LOWER ? "X Button" : !hand && part == UPPER ? "Y Button" : parts[part]);
    size_t n = strlen(s);
    if (n && s[n - 1] == ' ') s[n - 1] = 0;
    if (A(2) && U(3)) snprintf(P(char, 2), U(3), "%s", s);
    GIVE(0);
}
static void i_origin_device(CPU* c) { // (origin, out, size)
    static const char* const names[] = {"trigger", "trigger_grip", "thumbstick", "button", "button", "button_enter"};
    const uint64_t o = A(1);
    InputOriginInfo_t* i = P(InputOriginInfo_t, 2);
    memset(i, 0, sizeof *i);
    if (!o) GIVE(8);
    const uint32_t hand = o >= 0x100 ? (uint32_t)(o >> 4) & 1 : (uint32_t)(o == 2), part = (uint32_t)(o & 15);
    i->devicePath = o == 3 ? 3 : hand + 1, i->trackedDeviceIndex = o == 3 ? 0 : hand + 1;
    if (o >= 0x100 && part < PARTS) snprintf(i->rchRenderModelComponentName, 128, "%s", part == LOWER ? hand ? "a_button" : "x_button" : part == UPPER ? hand ? "b_button" : "y_button" : names[part]);
    GIVE(0);
}
static void i_binding(CPU* c) { // (action, out, one's size, room, how many)
    static const char* const paths[2][PARTS] = {{"/input/trigger", "/input/grip", "/input/joystick", "/input/x", "/input/y", "/input/system"}, {"/input/trigger", "/input/grip", "/input/joystick", "/input/a", "/input/b", "/input/system"}};
    static const char* const slots[] = {"click", "pull", "position", "north", "south", "east", "west", "center"};
    typedef struct { char device[128], input[128], mode[128], slot[128], source[32]; } Info;
    const typeof(actions[0])* a = ACTION(1);
    uint32_t n = 0;
    if (!a || U(3) != sizeof(Info)) { static int told; if (told++ < 3) fprintf(stderr, "vr: binding info of %#lx, %u bytes, from %#lx\n", A(1), U(3), rd64(c->rsp)); GIVE(a ? 4 : 8); }
    for (int b = a->bind; b >= 0; b = binds[b].next) {
        if (n < U(4)) {
            Info* i = P(Info, 2) + n;
            const int part = binds[b].part, how = binds[b].how;
            memset(i, 0, sizeof *i);
            snprintf(i->device, 128, "/user/hand/%s", binds[b].hand ? "right" : "left"), snprintf(i->input, 128, "%s", paths[binds[b].hand][part]), snprintf(i->slot, 128, "%s", slots[how]);
            snprintf(i->mode, 128, "%s", how >= NORTH ? "dpad" : part == STICK ? "joystick" : part < STICK ? "trigger" : "button"), snprintf(i->source, 32, "%s", part == STICK ? "joystick" : part < STICK ? "trigger" : "button");
        }
        n++;
    }
    if (A(5)) *P(uint32_t, 5) = n;
    GIVE(n > U(4) ? 5 : 0);
}
static void i_dominant(CPU* c) { *P(uint32_t, 1) = 2; GIVE(0); }
static void i_haptic(CPU* c) { // (action, start, seconds, hz, amplitude, only on)
    const typeof(actions[0])* a = ACTION(1);
    const NmsRender* r = vulkan_render();
    const int hand = A(6) == 1 ? 0 : A(6) == 2 ? 1 : a && strcasestr(a->name, "left_vib") ? 0 : 1;
    if (r && r->shake) r->shake(hand, number(c, 5), number(c, 4), number(c, 3));
    GIVE(0);
}

// ---- IVROverlay, IVRChaperone
static void h_size(CPU* c) { *P(float, 1) = 2, *P(float, 2) = 2; GIVE(1); }
static void h_rect(CPU* c) { static const float r[12] = {-1, 0, 1, 1, 0, 1, 1, 0, -1, -1, 0, -1}; memcpy(P(void, 1), r, sizeof r); GIVE(1); }

static const Entry all[] = {
    {"System.GetRecommendedRenderTargetSize", s_size}, {"System.GetProjectionMatrix", s_projection}, {"System.GetProjectionRaw", s_raw}, {"System.GetEyeToHeadTransform", s_eye}, {"System.GetTimeSinceLastVsync", s_vsync},
    {"System.GetOutputDevice", s_device}, {"System.GetDeviceToAbsoluteTrackingPose", s_poses}, {"System.GetSeatedZeroPoseToStandingAbsoluteTrackingPose", s_whole}, {"System.GetRawZeroPoseToStandingAbsoluteTrackingPose", s_whole},
    {"System.GetSortedTrackedDeviceIndicesOfClass", s_sorted}, {"System.GetTrackedDeviceActivityLevel", s_level}, {"System.GetTrackedDeviceIndexForControllerRole", s_of_role}, {"System.GetControllerRoleForTrackedDeviceIndex", s_role},
    {"System.GetTrackedDeviceClass", s_class}, {"System.IsTrackedDeviceConnected", s_there}, {"System.GetBoolTrackedDeviceProperty", s_bool}, {"System.GetFloatTrackedDeviceProperty", s_float}, {"System.GetInt32TrackedDeviceProperty", s_int},
    {"System.GetUint64TrackedDeviceProperty", s_uint}, {"System.GetStringTrackedDeviceProperty", s_string}, {"System.GetPropErrorNameFromEnum", s_error_name}, {"System.PollNextEvent", quiet}, {"System.PollNextEventWithPose", quiet},
    {"System.GetHiddenAreaMesh", s_no_mesh}, {"System.GetControllerState", s_state}, {"System.GetControllerStateWithPose", s_state}, {"System.IsInputAvailable", yes}, {"System.IsSteamVRDrawingControllers", quiet},
    {"System.ShouldApplicationPause", quiet}, {"System.ShouldApplicationReduceRenderingWork", quiet}, {"System.GetRuntimeVersion", s_version},
    {"Compositor.SetTrackingSpace", c_space}, {"Compositor.GetTrackingSpace", c_which_space}, {"Compositor.WaitGetPoses", c_wait}, {"Compositor.GetLastPoses", c_last}, {"Compositor.GetLastPoseForTrackedDeviceIndex", c_last_of},
    {"Compositor.Submit", c_submit}, {"Compositor.GetVulkanInstanceExtensionsRequired", c_empty}, {"Compositor.GetVulkanDeviceExtensionsRequired", c_empty}, {"Compositor.CanRenderScene", yes}, {"Compositor.IsFullscreen", yes},
    {"Compositor.GetFrameTimeRemaining", c_left}, {"Compositor.PostPresentHandoff", quiet}, {"Compositor.ShouldAppRenderWithLowResources", quiet},
    {"Input.SetActionManifestPath", i_ready}, {"Input.GetActionSetHandle", i_set}, {"Input.GetActionHandle", i_action}, {"Input.GetInputSourceHandle", i_source}, {"Input.UpdateActionState", i_update}, {"Input.GetDigitalActionData", i_digital},
    {"Input.GetAnalogActionData", i_analog}, {"Input.GetActionOrigins", i_origins}, {"Input.GetOriginLocalizedName", i_origin_name}, {"Input.GetOriginTrackedDeviceInfo", i_origin_device}, {"Input.GetActionBindingInfo", i_binding}, {"Input.GetDominantHand", i_dominant},
    {"Input.TriggerHapticVibrationAction", i_haptic}, {"Chaperone.GetCalibrationState", yes}, {"Chaperone.GetPlayAreaSize", h_size}, {"Chaperone.GetPlayAreaRect", h_rect}, {0}};
Import* find_vr(const char* name) { for (const Entry* e = all; e->name; e++) if (!strcmp(e->name, name)) return e->does; return nothing; }

// ---- openvr_api.dll
static void v_init(CPU* c) { // (error, kind of app, what it says of itself)
    quest(&now);
    to_pose(&poses[0], (const float[12]){1, 0, 0, 0, 0, 1, 0, 1.7f, 0, 0, 1, 0}, 1), to_pose(&poses[1], kWhole, 0), to_pose(&poses[2], kWhole, 0);
    if (A(0)) *P(uint32_t, 0) = 0;
    GIVE(1);
}
static void v_valid(CPU* c) { const char* s = P(char, 0); GIVE(strstr("IVRSystem_026 IVRCompositor_029 IVRInput_011 IVROverlay_028 IVRChaperone_004", s) != NULL); }
static void v_interface(CPU* c) { // (name, error)
    static const struct { const char* name; const char* const* methods; } kinds[] = {{"IVRSystem_026", System_methods}, {"IVRCompositor_029", Compositor_methods}, {"IVRInput_011", Input_methods}, {"IVROverlay_028", Overlay_methods}, {"IVRChaperone_004", Chaperone_methods}};
    static uint64_t tables[5][100], objects[5];
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    const char* s = P(char, 0);
    if (!strncmp(s, "FnTable:", 8)) s += 8;
    for (int k = 0; k < 5; k++) if (!strcmp(s, kinds[k].name)) {
        pthread_mutex_lock(&lock);
        for (int m = 0; !objects[k] && kinds[k].methods[m]; m++) tables[k][m] = import_named("vr", kinds[k].methods[m], 1);
        objects[k] = PTR(tables[k]);
        pthread_mutex_unlock(&lock);
        if (A(1)) *P(uint32_t, 1) = 0;
        GIVE(PTR(&objects[k]));
    }
    fprintf(stderr, "vr: no interface %s\n", s);
    if (A(1)) *P(uint32_t, 1) = 105;
    GIVE(0);
}
Import* find_openvr(const char* name) {
    if (!strcmp(name, "VR_InitInternal2")) return v_init;
    if (!strcmp(name, "VR_GetGenericInterface")) return v_interface;
    if (!strcmp(name, "VR_IsInterfaceVersionValid")) return v_valid;
    return !strcmp(name, "VR_GetInitToken") ? yes : quiet;
}
