// What stands in for Windows under the lifted game: the imports it asks for, written as they are needed. Used by pc.c.
#pragma once
#include "nms.h"
#include <pthread.h>
#include <stdio.h>
#include <strings.h>
#define IMAGE 0x140000000ull
typedef void Import(CPU*);
extern __thread uint8_t* thread_block;   // Windows' own block of this thread (TEB), behind gs
extern __thread uint32_t thread_number;
Import* find_import(const char* name);
uint64_t import_data(const char* name);  // the address of an import that is a variable; 0: it is a function
uint64_t import_named(const char* library, const char* name, int known);
void windows_begin(const char* program, uint32_t pe);
uint8_t* thread_begin(size_t stack);     // gives this thread its block and a stack for the game's code
__attribute__((noreturn)) void stop(const CPU* c, const char* what, uint64_t at);
uint64_t call_guest(CPU* c, uint64_t to, uint64_t a, uint64_t b, uint64_t d, uint64_t e); // from an import back into the game

// An import's arguments and result, as Windows passes them.
static inline uint64_t arg(const CPU* c, int n) { return n == 0 ? c->rcx : n == 1 ? c->rdx : n == 2 ? c->r8 : n == 3 ? c->r9 : rd64(c->rsp + 8 + 8 * (uint64_t)n); }
#define A(n) arg(c, n)
#define P(T, n) ((T*)(uintptr_t)arg(c, n))
#define I(n) ((int32_t)arg(c, n))
#define U(n) ((uint32_t)arg(c, n))
#define GIVE(v) do { c->rax = (uint64_t)(v); return; } while (0)
#define PTR(p) ((uint64_t)(uintptr_t)(p))

typedef struct { const char* name; Import* does; } Entry;
extern const Entry kernel_imports[], runtime_imports[], file_imports[], cpp_imports[], more_imports[], steam_imports[], window_imports[];
Import* find_vulkan(const char* name);
void window_frame(uint32_t frame);
int frame_recording(void);            // frame.c: a frame's commands written down
void frame_note(CPU* c, const char* name);
void frame_shown(uint32_t frame);
Import* find_offline(const char* library, const char* name);
Import* find_slot(const char* name);
Import* find_vr(const char* name);     // vr.c: a method of an OpenVR interface; a function of its library
Import* find_openvr(const char* name);
Import* find_sound(const char* name);  // sound.c: a method of an interface of Windows' audio
int vr_wanted(void);
extern uint32_t steam_has[64], steam_count; // the apps Steam said yes to, from the record
int import_now(void);               // the import that is being answered, and its name
const char* import_name(int which);
uint64_t cpp_data(const char* name);
void cpp_begin(void);
FILE* open_file(const char* name, const char* how); // by a Windows path
void files_begin(const char* program);
int file_close(uint64_t handle);
int format(CPU* c, char* out, size_t room, const char* f, const uint64_t* args);              // printf, with Windows' sizes; gives the whole length
int format_wide(CPU* c, uint16_t* out, size_t room, const uint16_t* f, const uint64_t* args);
size_t narrow(char* out, size_t room, const uint16_t* in, size_t length);  // UTF-16 to UTF-8, and back; gives the whole length, without the end
size_t widen(uint16_t* out, size_t room, const char* in, size_t length);
void lock_enter(uint64_t section); int lock_try(uint64_t section); void lock_leave(uint64_t section); // a CRITICAL_SECTION
uint64_t start_thread(uint64_t entry, uint64_t with, uint32_t flags, uint32_t* number);
extern char command_line[], program_path[]; // as Windows spells them
int screen_size(int down); // the screen's, in pixels (window.c)
#define WIDTH screen_size(0)
#define HEIGHT screen_size(1)
void memory_taken(CPU* c, void* p, uint64_t size); // NMS_MEMORY (kernel.c)
void memory_back(void* p, int whole);
void memory_said(FILE* f);
