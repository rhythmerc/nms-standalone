// What differs between a PC and the headset, for pc.c, frame.c and more.c: the way up the stack, the processor's own registers, another stack.
#pragma once
#include "nms.h"
#include <signal.h>
#include <stdint.h>
#include <ucontext.h>
int stack_up(void** at, int most);  // the return addresses this thread is in, the innermost first
int stack_from(const void* context, void** at, int most); // from where a signal came, itself not among them
uint64_t code_start(void);          // where this program or library lies: what the addresses it says are counted from
#ifdef __x86_64__
#include <cpuid.h>
static inline uint64_t fault_at(const void* context) { return (uint64_t)((const ucontext_t*)context)->uc_mcontext.gregs[REG_RIP]; }
typedef ucontext_t Stack;
static inline void stack_make(Stack* s, void* memory, size_t size, void (*first)(uint64_t), uint64_t with) {
    getcontext(s);
    s->uc_stack.ss_sp = memory, s->uc_stack.ss_size = size, s->uc_link = NULL;
    makecontext(s, (void (*)(void))first, 1, with); // (its arguments are whole registers here)
}
static inline void stack_switch(Stack* from, Stack* to) { swapcontext(from, to); }
#else
static inline uint64_t fault_at(const void* context) { return ((const ucontext_t*)context)->uc_mcontext.pc; }
typedef struct Stack { uint64_t kept[21]; } Stack; // x19 to x30, d8 to d15, sp
void stack_make(Stack* s, void* memory, size_t size, void (*first)(uint64_t), uint64_t with);
void stack_switch(Stack* from, Stack* to);
#endif
void pauses_said(uint32_t frames); // machine.c
