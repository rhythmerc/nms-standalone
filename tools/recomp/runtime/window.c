// USER32 and GDI32, as far as the game's window code (GLFW) needs them: one window that nobody sees, on one screen. Input comes from a script:
//   NMS_SCREEN=<width>x<height>    the screen's size, and so the window's (1280x720)
//   NMS_MOUSE=<frame>:<x>,<y>,<frames the left button is held>;...    frames count from the first one shown
//   NMS_KEYS=<frame>:<key>,<frames it is held>;...    a letter, a digit, or space, shift, ctrl, tab, enter, escape, up, down, left, right
#define _GNU_SOURCE
#include "windows.h"
#include <unistd.h>

enum { MESSAGES = 256, CLASSES = 16, WINDOWS = 8, PROPERTIES = 32 };
int screen_size(int down) {
    static int size[2];
    if (!size[0]) { int w = 1280, h = 720; const char* s = getenv("NMS_SCREEN"); if (s && sscanf(s, "%dx%d", &w, &h) != 2) w = 1280, h = 720; size[1] = h, size[0] = w; }
    return size[down];
}
#define SCREEN 0x5c4ull
typedef struct { uint32_t which, _0; uint64_t w, l; uint64_t window; } Message;
static struct { char name[64]; uint64_t proc; } classes[CLASSES];
static struct { int used, shown, klass; uint64_t proc, data[2]; uint32_t style, extra; } windows[WINDOWS];
static struct { uint64_t window, value; char name[32]; } properties[PROPERTIES];
static Message queue[MESSAGES];
static uint32_t head, tail;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
#define HANDLE(i) (0x10100ull + 0x100 * (uint64_t)(i))
static int of(uint64_t h) { const uint64_t i = (h - 0x10100) / 0x100; return h >= 0x10100 && i < WINDOWS && windows[i].used ? (int)i : -1; }

static void w_zero(CPU* c) { GIVE(0); }
static void w_one(CPU* c) { GIVE(1); }
static void post(uint64_t window, uint32_t which, uint64_t w, uint64_t l) {
    pthread_mutex_lock(&lock);
    if (head - tail < MESSAGES) queue[head++ % MESSAGES] = (Message){which, 0, w, l, window};
    pthread_mutex_unlock(&lock);
}
static uint64_t call_window(CPU* c, uint64_t window, uint32_t which, uint64_t w, uint64_t l) { const int i = of(window); return i >= 0 && windows[i].proc ? call_guest(c, windows[i].proc, window, which, w, l) : 0; }
static void name_of(uint64_t p, char* s, size_t n) { if (p < 65536) snprintf(s, n, "#%lu", p); else narrow(s, n, (uint16_t*)p, ~0ull); }
static void w_RegisterClassExW(CPU* c) {
    for (int i = 0; i < CLASSES; i++) if (!classes[i].proc) { classes[i].proc = rd64(A(0) + 8); name_of(rd64(A(0) + 64), classes[i].name, 64); GIVE(0xc000 + i); }
    GIVE(0);
}
static void w_CreateWindowExW(CPU* c) { // (extra, class, title, style, x, y, w, h, parent, menu, instance, with)
    char name[64];
    name_of(A(1), name, 64);
    int k = 0;
    while (k < CLASSES && classes[k].proc && strcasecmp(classes[k].name, name) && A(1) != 0xc000ull + (uint64_t)k) k++;
    int i = 0;
    while (i < WINDOWS && windows[i].used) i++;
    if (i == WINDOWS || k == CLASSES || !classes[k].proc) GIVE(0);
    memset(&windows[i], 0, sizeof windows[i]);
    windows[i].used = 1, windows[i].klass = k, windows[i].proc = classes[k].proc, windows[i].style = U(3), windows[i].extra = U(0);
    // CREATESTRUCTW
    uint64_t s[10] = {A(11), A(10), A(9), A(8), (uint64_t)U(7) | (uint64_t)U(6) << 32, (uint64_t)U(5) | (uint64_t)U(4) << 32, U(3), A(2), A(1), U(0)};
    call_window(c, HANDLE(i), 0x81, 0, PTR(s)); // WM_NCCREATE
    call_window(c, HANDLE(i), 1, 0, PTR(s));    // WM_CREATE
    GIVE(HANDLE(i));
}
static void w_DestroyWindow(CPU* c) { const int i = of(A(0)); if (i >= 0) { call_window(c, A(0), 2, 0, 0); windows[i].used = 0; } GIVE(1); }
static void w_ShowWindow(CPU* c) {
    const int i = of(A(0));
    const uint64_t h = A(0);
    if (i < 0) GIVE(0);
    const int was = windows[i].shown;
    windows[i].shown = I(1) != 0;
    if (!was && windows[i].shown) post(h, 5, 0, WIDTH | HEIGHT << 16), post(h, 6, 1, 0), post(h, 7, 0, 0); // WM_SIZE, WM_ACTIVATE, WM_SETFOCUS
    GIVE(was);
}
static void w_IsWindowVisible(CPU* c) { const int i = of(A(0)); GIVE(i >= 0 && windows[i].shown); }
static void w_DefWindowProc(CPU* c) { GIVE(U(1) == 0x81); }
static void w_CallWindowProc(CPU* c) { const uint64_t f = A(0), l = A(4); GIVE(call_guest(c, f, A(1), A(2), A(3), l)); }
static void w_PeekMessageW(CPU* c) { // (message, window, first, last, whether to take it)
    pthread_mutex_lock(&lock);
    const int some = head != tail;
    if (some) {
        const Message m = queue[tail % MESSAGES];
        wr64(A(0), m.window), wr32(A(0) + 8, m.which), wr64(A(0) + 16, m.w), wr64(A(0) + 24, m.l), wr64(A(0) + 32, 0), wr64(A(0) + 40, 0);
        if (A(4) & 1) tail++;
    }
    pthread_mutex_unlock(&lock);
    GIVE(some);
}
static void w_DispatchMessageW(CPU* c) { const uint64_t m = A(0); GIVE(call_window(c, rd64(m), rd32(m + 8), rd64(m + 16), rd64(m + 24))); }
static void w_PostMessage(CPU* c) { post(A(0), U(1), A(2), A(3)); GIVE(1); }
static void w_SetPropW(CPU* c) {
    char n[32];
    name_of(A(1), n, 32);
    int free = -1;
    for (int i = 0; i < PROPERTIES; i++) if (!properties[i].window) free = i; else if (properties[i].window == A(0) && !strcmp(properties[i].name, n)) { properties[i].value = A(2); GIVE(1); }
    if (free < 0) GIVE(0);
    properties[free].window = A(0), properties[free].value = A(2), strcpy(properties[free].name, n);
    GIVE(1);
}
static uint64_t property(CPU* c, int drop) {
    char n[32];
    name_of(A(1), n, 32);
    for (int i = 0; i < PROPERTIES; i++) if (properties[i].window && properties[i].window == A(0) && !strcmp(properties[i].name, n)) { if (drop) properties[i].window = 0; return properties[i].value; }
    return 0;
}
static void w_GetPropW(CPU* c) { GIVE(property(c, 0)); }
static void w_RemovePropW(CPU* c) { GIVE(property(c, 1)); }
static uint64_t swap(CPU* c, int set) { // the style (-16), the wider style (-20), the function (-4), the game's own (-21)
    const int i = of(A(0));
    if (i < 0) return 0;
    uint64_t was = 0;
    if (I(1) == -16) { was = windows[i].style; if (set) windows[i].style = U(2); }
    else if (I(1) == -20) { was = windows[i].extra; if (set) windows[i].extra = U(2); }
    else if (I(1) == -4) { was = windows[i].proc; if (set) windows[i].proc = A(2); }
    else { was = windows[i].data[0]; if (set) windows[i].data[0] = A(2); }
    return was;
}
static void w_get(CPU* c) { GIVE(swap(c, 0)); }
static void w_set(CPU* c) { GIVE(swap(c, 1)); }
static void rect(uint64_t at) { wr32(at, 0), wr32(at + 4, 0), wr32(at + 8, WIDTH), wr32(at + 12, HEIGHT); }
static void w_rect(CPU* c) { rect(A(1)); GIVE(1); }
static void w_SetRect(CPU* c) { wr32(A(0), U(1)), wr32(A(0) + 4, U(2)), wr32(A(0) + 8, U(3)), wr32(A(0) + 12, U(4)); GIVE(1); }
static void w_PtInRect(CPU* c) { const int32_t *r = P(int32_t, 0), x = (int32_t)A(1), y = (int32_t)(A(1) >> 32); GIVE(x >= r[0] && x < r[2] && y >= r[1] && y < r[3]); }
static void w_first(CPU* c) { for (int i = 0; i < WINDOWS; i++) if (windows[i].used && windows[i].shown) GIVE(HANDLE(i)); GIVE(0); }
static uint32_t mouse_x, mouse_y, held_until;
static uint8_t keys_down[256]; // by Windows' number
static const struct { const char* name; uint8_t key; uint16_t scan; } keys[] = { // a PC keyboard's scan codes; 0x100: one of the extended keys
    {"space", 0x20, 0x39}, {"shift", 0x10, 0x2a}, {"ctrl", 0x11, 0x1d}, {"tab", 0x09, 0x0f}, {"enter", 0x0d, 0x1c}, {"escape", 0x1b, 0x01}, {"up", 0x26, 0x148}, {"down", 0x28, 0x150}, {"left", 0x25, 0x14b}, {"right", 0x27, 0x14d}};
static int key_named(const char* name, uint32_t* key, uint32_t* scan) {
    static const char row[] = "1234567890\0\0\0\0qwertyuiop\0\0\0\0asdfghjkl\0\0\0\0\0zxcvbnm"; // from scan code 2 on
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) if (!strcasecmp(name, keys[i].name)) return *key = keys[i].key, *scan = keys[i].scan, 1;
    if (name[0] && !name[1]) for (uint32_t i = 0; i < sizeof row - 1; i++) if (row[i] && row[i] == (name[0] | 0x20)) return *key = (uint8_t)(row[i] >= 'a' ? row[i] - 32 : row[i]), *scan = i + 2, 1;
    return 0;
}
static void keys_frame(uint64_t h, uint32_t frame) {
    for (const char* s = getenv("NMS_KEYS"); s && *s; s = strchr(s, ';') ? strchr(s, ';') + 1 : NULL) {
        unsigned at, hold;
        uint32_t key, scan;
        char name[16];
        if (sscanf(s, "%u:%15[^,],%u", &at, name, &hold) != 3 || !key_named(name, &key, &scan)) { static int said; if (!said++) fprintf(stderr, "input: NMS_KEYS is not understood from: %s\n", s); break; }
        if (at == frame) keys_down[key] = 1, post(h, 0x100, key, 1 | scan << 16), fprintf(stderr, "input: frame %u, key %s for %u\n", frame, name, hold); // WM_KEYDOWN
        if (at + hold == frame) keys_down[key] = 0, post(h, 0x101, key, 0xc0000001u | scan << 16); // WM_KEYUP
    }
}
static uint32_t aimed_x, aimed_y; // where the game's own cursor is: it goes by how far from the window's middle each move is, and adds that up
void window_frame(uint32_t frame) { // (when a frame is shown)
    uint64_t h = 0;
    for (int i = 0; i < WINDOWS && !h; i++) if (windows[i].used && windows[i].shown) h = HANDLE(i);
    if (!h) return;
    keys_frame(h, frame);
    if (held_until && frame >= held_until) held_until = 0, post(h, 0x202, 0, mouse_x | mouse_y << 16); // WM_LBUTTONUP
    for (const char* s = getenv("NMS_MOUSE"); s && *s; s = strchr(s, ';') ? strchr(s, ';') + 1 : NULL) {
        unsigned at, x, y, hold;
        if (sscanf(s, "%u:%u,%u,%u", &at, &x, &y, &hold) != 4) break;
        if (at == frame + 10) mouse_x = WIDTH / 2 + x - aimed_x, mouse_y = HEIGHT / 2 + y - aimed_y, aimed_x = x, aimed_y = y, post(h, 0x200, 0, (mouse_x & 0xffff) | (mouse_y & 0xffff) << 16); // WM_MOUSEMOVE
        if (at == frame && hold) held_until = frame + hold, post(h, 0x201, 1, x | y << 16), fprintf(stderr, "input: frame %u, the button at %u,%u for %u\n", frame, x, y, hold); // WM_LBUTTONDOWN
    }
}
__attribute__((constructor)) static void in_the_middle(void) { mouse_x = aimed_x = WIDTH / 2, mouse_y = aimed_y = HEIGHT / 2; }
static void w_GetCursorPos(CPU* c) { wr32(A(0), mouse_x), wr32(A(0) + 4, mouse_y); GIVE(1); }
static void w_GetAsyncKeyState(CPU* c) { GIVE((U(0) == 1 && held_until) || (U(0) < 256 && keys_down[U(0)]) ? 0x8000 : 0); }
static void w_GetSystemMetrics(CPU* c) { const int k = I(0); GIVE(k == 0 || k == 16 || k == 78 ? WIDTH : k == 1 || k == 17 || k == 79 ? HEIGHT : k == 80 ? 1 : k == 13 || k == 14 || k == 11 || k == 12 ? 32 : 0); }
static void w_SystemParametersInfoW(CPU* c) { if (A(2) && U(0) == 0x30) rect(A(2)); else if (A(2)) wr32(A(2), 0); GIVE(1); }
static void w_handle(CPU* c) { GIVE(0x10003); } // a cursor, an icon, a drawing context: none is used

static void w_EnumDisplayDevicesW(CPU* c) { // (adapter, which, out, flags): with no adapter, the adapters; else its screens
    if (U(1)) GIVE(0);
    const uint64_t o = A(2);
    memset((void*)(o + 4), 0, 836);
    widen((uint16_t*)(o + 4), 32, A(0) ? "\\\\.\\DISPLAY1\\Monitor0" : "\\\\.\\DISPLAY1", ~0ull);
    widen((uint16_t*)(o + 68), 128, "Screen", ~0ull);
    wr32(o + 324, A(0) ? 1 : 5);
    GIVE(1);
}
static void w_EnumDisplaySettingsW(CPU* c) { // (device, mode, out)
    if (U(1) != ~0u && U(1) != ~1u && U(1) != 0) GIVE(0);
    const uint64_t o = A(2);
    wr16(o + 68, 220), wr32(o + 72, 0x5c0020), wr64(o + 76, 0), wr32(o + 168, 32), wr32(o + 172, WIDTH), wr32(o + 176, HEIGHT), wr32(o + 180, 0), wr32(o + 184, 60);
    GIVE(1);
}
static void w_EnumDisplayMonitors(CPU* c) { uint32_t r[4] = {0, 0, WIDTH, HEIGHT}; const uint64_t f = A(2), with = A(3); call_guest(c, f, SCREEN, 0, PTR(r), with); GIVE(1); }
static void w_GetMonitorInfoW(CPU* c) { const uint64_t o = A(1); rect(o + 4), rect(o + 20), wr32(o + 36, 1); if (rd32(o) >= 104) widen((uint16_t*)(o + 40), 32, "\\\\.\\DISPLAY1", ~0ull); GIVE(1); }
static void w_MonitorFromWindow(CPU* c) { GIVE(SCREEN); }
static void w_GetDeviceCaps(CPU* c) { const int k = I(1); GIVE(k == 88 || k == 90 ? 96 : k == 8 ? WIDTH : k == 10 ? HEIGHT : k == 4 ? 600 : k == 6 ? 340 : k == 12 ? 32 : k == 116 ? 60 : 0); }
static void w_none_raw(CPU* c) { if (A(1)) wr32(A(1), 0); GIVE(0); }
static void w_no_config(CPU* c) { GIVE(50); } // "not supported"

static void w_dpi(CPU* c) { GIVE(96); }
static void w_GetDpiForMonitor(CPU* c) { wr32(A(2), 96), wr32(A(3), 96); GIVE(0); } // (screen, kind, x, y)
static void w_composition(CPU* c) { wr32(A(0), 1); GIVE(0); }
static void w_color(CPU* c) { wr32(A(0), 0xff202020), wr32(A(1), 1); GIVE(0); }

#define W(n) {#n, w_##n}
#define ONE(n) {#n, w_one}
#define ZERO(n) {#n, w_zero}
const Entry window_imports[] = {W(RegisterClassExW), ONE(UnregisterClassW), W(CreateWindowExW), W(DestroyWindow), W(ShowWindow), W(IsWindowVisible), {"DefWindowProcW", w_DefWindowProc}, {"DefWindowProcA", w_DefWindowProc},
    {"CallWindowProcA", w_CallWindowProc}, W(PeekMessageW), W(DispatchMessageW), {"PostMessageA", w_PostMessage}, ONE(TranslateMessage), W(SetPropW), W(GetPropW), W(RemovePropW), {"GetWindowLongW", w_get},
    {"GetWindowLongA", w_get}, {"GetWindowLongPtrA", w_get}, {"SetWindowLongW", w_set}, {"SetWindowLongA", w_set}, {"SetWindowLongPtrA", w_set}, {"GetClientRect", w_rect}, {"GetWindowRect", w_rect}, W(SetRect), W(PtInRect),
    {"GetActiveWindow", w_first}, {"GetForegroundWindow", w_first}, {"WindowFromPoint", w_first}, W(GetCursorPos), W(GetSystemMetrics), W(SystemParametersInfoW), W(EnumDisplayDevicesW), W(EnumDisplaySettingsW),
    {"EnumDisplaySettingsExW", w_EnumDisplaySettingsW}, W(EnumDisplayMonitors), W(GetMonitorInfoW), W(MonitorFromWindow), W(GetDeviceCaps), {"GetRawInputDeviceList", w_none_raw}, {"GetDisplayConfigBufferSizes", w_no_config},
    {"QueryDisplayConfig", w_no_config}, {"DisplayConfigGetDeviceInfo", w_no_config}, {"LoadCursorW", w_handle}, {"LoadImageW", w_handle}, {"GetDC", w_handle}, {"CreateDCW", w_handle}, {"CreateCompatibleDC", w_handle},
    {"CreateCompatibleBitmap", w_handle}, {"SelectObject", w_handle}, {"CreateRectRgn", w_handle}, {"RegisterDeviceNotificationW", w_handle}, {"SetCursor", w_handle}, {"SetFocus", w_handle}, {"SetActiveWindow", w_handle},
    ONE(ReleaseDC), ONE(DeleteDC), ONE(DeleteObject), ONE(UnregisterDeviceNotification), ONE(ClientToScreen), ONE(ScreenToClient), ONE(SetCursorPos), ONE(ReleaseCapture), ONE(SetCapture), ONE(ClipCursor), ONE(RegisterRawInputDevices),
    ONE(SetLayeredWindowAttributes), ONE(TrackMouseEvent), ONE(DestroyIcon), ONE(DestroyCursor), ONE(AdjustWindowRectEx), ONE(AdjustWindowRect), ONE(BringWindowToTop), ONE(SetWindowPos), ONE(FlashWindowEx), ONE(SetForegroundWindow),
    ONE(SetWindowTextA), ONE(RedrawWindow), ONE(CloseClipboard), ONE(EmptyClipboard), ONE(GetKeyboardState), ZERO(ChangeDisplaySettingsExW), ZERO(IsZoomed), ZERO(IsIconic), ZERO(GetMessageTime), ZERO(GetRawInputData), W(GetAsyncKeyState), {"GetKeyState", w_GetAsyncKeyState},
    ZERO(ToUnicode), ZERO(ToAscii), ZERO(MapVirtualKeyW), ZERO(GetRawInputDeviceInfoA), ZERO(IsClipboardFormatAvailable), ZERO(GetClipboardData), ZERO(SetClipboardData), ZERO(OpenClipboard), ZERO(VkKeyScanA),
    ZERO(keybd_event), ZERO(GetDlgItem), ZERO(EndDialog), ZERO(DialogBoxParamA), ZERO(PrintWindow), ZERO(SetDeviceGammaRamp), ZERO(DescribePixelFormat), ZERO(ChoosePixelFormat), ZERO(SwapBuffers), ZERO(SetPixelFormat),
    ZERO(DragAcceptFiles), ZERO(DragFinish), ZERO(DragQueryFileW), ZERO(DragQueryPoint), ZERO(ImmGetContext), ZERO(ImmReleaseContext), ZERO(ImmSetCompositionWindow),
    // Windows 8.1's and 10's: asked for by name
    ONE(SetProcessDPIAware), ONE(SetProcessDpiAwarenessContext), ONE(EnableNonClientDpiScaling), ONE(ChangeWindowMessageFilterEx), ONE(AdjustWindowRectExForDpi), {"GetDpiForWindow", w_dpi}, {"GetDpiForSystem", w_dpi},
    ZERO(SetProcessDpiAwareness), W(GetDpiForMonitor), {"DwmIsCompositionEnabled", w_composition}, {"DwmGetColorizationColor", w_color}, ZERO(DwmFlush), ZERO(IsTextUnicode), ZERO(DwmEnableBlurBehindWindow),
    ONE(RegisterTouchWindow), ONE(UnregisterTouchWindow), ONE(CloseTouchInputHandle), ZERO(GetTouchInputInfo), ZERO(GetPointerType), ZERO(GetPointerTouchInfo), {0}};
