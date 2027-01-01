// What Windows' threads wait with, for kernel.c (and tests/waits.c): slim locks, condition variables, and what a handle stands for. All sleep in the system by futex, and only
// those are woken that can go on: the game's jobs are handed out by semaphores and events to a thread for each core, many thousand times a second.
#pragma once
#include <errno.h>
#include <limits.h>
#include <linux/futex.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

static long futex(const void* at, int what, uint32_t value, const struct timespec* most) { return syscall(SYS_futex, at, what | FUTEX_PRIVATE_FLAG, value, most, NULL, 0); }
static struct timespec span(uint32_t ms) { return (struct timespec){ms / 1000, (long)(ms % 1000) * 1000000}; }

// ---- SRWLOCK: the low word is the number of readers, or ~0 for a writer; the high one counts changes in twos, to sleep on, and is odd while anyone may sleep.
static int srw_try(uint32_t* w, int writes) {
    uint32_t n = 0;
    if (writes) return __atomic_compare_exchange_n(w, &n, ~0u, 0, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED);
    n = __atomic_load_n(w, __ATOMIC_RELAXED);
    while (n != ~0u) if (__atomic_compare_exchange_n(w, &n, n + 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED)) return 1;
    return 0;
}
static void srw_enter(uint32_t* w, int writes) {
    while (!srw_try(w, writes)) {
        const uint32_t seen = __atomic_or_fetch(w + 1, 1, __ATOMIC_SEQ_CST);
        if (srw_try(w, writes)) return; // (whoever left before it was odd did not wake us; the bit may stay: a wake for nothing)
        futex(w + 1, FUTEX_WAIT, seen, NULL);
    }
}
static void srw_change(uint32_t* w) {
    uint32_t seen = __atomic_load_n(w + 1, __ATOMIC_SEQ_CST);
    while (seen & 1) if (__atomic_compare_exchange_n(w + 1, &seen, seen + 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) { futex(w + 1, FUTEX_WAKE, INT_MAX, NULL); return; }
}
static void srw_write(uint32_t* w) { srw_enter(w, 1); }
static void srw_read(uint32_t* w) { srw_enter(w, 0); }
static void srw_unwrite(uint32_t* w) { __atomic_store_n(w, 0, __ATOMIC_SEQ_CST); srw_change(w); }
static void srw_unread(uint32_t* w) { if (!__atomic_sub_fetch(w, 1, __ATOMIC_SEQ_CST)) srw_change(w); }

// ---- CONDITION_VARIABLE: a count of wakes, and how many sleep. (A sleeper may also wake for nothing, as on Windows.) begin: with the lock still held; then wait.
static uint32_t condition_begin(uint32_t* v) { __atomic_add_fetch(v + 1, 1, __ATOMIC_SEQ_CST); return __atomic_load_n(v, __ATOMIC_SEQ_CST); }
static int condition_wait(uint32_t* v, uint32_t seen, uint32_t ms) {
    const struct timespec t = span(ms);
    const int late = futex(v, FUTEX_WAIT, seen, ms == ~0u ? NULL : &t) < 0 && errno == ETIMEDOUT;
    __atomic_sub_fetch(v + 1, 1, __ATOMIC_SEQ_CST);
    return !late;
}
static void condition_wake(uint32_t* v, int most) {
    __atomic_add_fetch(v, 1, __ATOMIC_SEQ_CST);
    if (__atomic_load_n(v + 1, __ATOMIC_SEQ_CST)) futex(v, FUTEX_WAKE, (uint32_t)most, NULL);
}

// ---- What a handle stands for. One lock for what they hold, never slept with; who waits stands in line at each object he waits for, and who changes one gives it to those first in line
// for whom that is enough, and wakes them.
typedef struct Waiter Waiter;
typedef struct Link { Waiter* of; struct Link *next, **at; } Link; // at: where it is pointed to from
typedef struct {
    uint32_t magic;
    enum { EVENT, SEMAPHORE, MUTEX, THREAD } kind;
    int refs, manual;
    int64_t count, most;
    uint32_t owner, code;
    uint64_t entry, with;
    int suspended, system, priority; // the system's number of the thread; the priority it was given
    Link *first, **last;
} Object;
struct Waiter { uint32_t done, thread, n, got; int all; Object** objects; Link* links; Waiter* next; }; // links: null once out of line
enum { MAGIC = 0x4e4d5348, WAIT_LATE = 258 };
static pthread_mutex_t objects = PTHREAD_MUTEX_INITIALIZER;

static Object* object(int kind, int64_t count, int64_t most, int manual) {
    Object* o = calloc(1, sizeof *o);
    o->magic = MAGIC, o->kind = kind, o->refs = 1, o->count = count, o->most = most, o->manual = manual, o->last = &o->first;
    return o;
}
static Object* of(uint64_t handle) {
    Object* o = (Object*)handle;
    return handle > 0x10000 && handle < 1ull << 47 && !(handle & 7) && o->magic == MAGIC ? o : NULL;
}
// (All below with the lock held.)
static void drop(Object* o) { if (!--o->refs) o->magic = 0, free(o); }
static int ready(const Object* o, uint32_t thread) { // (also asked without the lock: wait_with)
    const int64_t count = __atomic_load_n(&o->count, __ATOMIC_ACQUIRE);
    return o->kind == MUTEX ? !count || __atomic_load_n(&o->owner, __ATOMIC_RELAXED) == thread : count > 0;
}
static void take(Object* o, uint32_t thread) {
    if (o->kind == MUTEX) o->owner = thread, o->count++;
    else if (o->kind == SEMAPHORE || (o->kind == EVENT && !o->manual)) o->count--;
}
static int given(Waiter* w) { // all it waits for, or the first that is to be had
    uint32_t k = 0;
    while (k < w->n && !ready(w->objects[k], w->thread) == !w->all) k++;
    if (w->all ? k < w->n : k == w->n) return 0;
    if (w->all) for (k = 0; k < w->n; k++) take(w->objects[k], w->thread);
    else take(w->objects[k], w->thread);
    w->got = w->all ? 0 : k;
    return 1;
}
static void out_of_line(Waiter* w) {
    for (uint32_t k = 0; k < w->n; k++) {
        Link* l = &w->links[k];
        *l->at = l->next;
        if (l->next) l->next->at = l->at; else w->objects[k]->last = l->at;
        drop(w->objects[k]);
    }
    w->links = NULL;
}
static Waiter* changed_to(Object* o) { // who is to be woken by it, once the lock is let go
    Waiter *all = NULL, **end = &all;
    o->refs++; // (what is given out may have been the last to hold it)
    for (Link* l = o->first; l && (o->kind == MUTEX ? !o->count : o->count > 0);) {
        Waiter* const w = l->of;
        if (!given(w)) { l = l->next; continue; }
        out_of_line(w), w->next = NULL, *end = w, end = &w->next;
        l = o->first; // (it may stand here more than once)
    }
    drop(o);
    return all;
}
static void let_go(Waiter* w) { // without the lock
    while (w) {
        Waiter* const next = w->next; // (it is on its thread's stack, and gone once that sees `done`; then the wake finds nobody)
        __atomic_store_n(&w->done, 1, __ATOMIC_RELEASE);
        futex(&w->done, FUTEX_WAKE, 1, NULL);
        w = next;
    }
}

static uint32_t wait_with(Object** all_of, uint32_t n, int all, uint32_t ms, uint32_t thread) {
    Waiter w = {.thread = thread, .n = n, .all = all, .objects = all_of};
    Link links[n];
    if (!ms && n == 1 && !ready(all_of[0], thread)) return WAIT_LATE; // (only a look, in loops: not at the cost of all the others' lock)
    pthread_mutex_lock(&objects);
    if (given(&w)) { pthread_mutex_unlock(&objects); return w.got; }
    if (!ms) { pthread_mutex_unlock(&objects); return WAIT_LATE; }
    w.links = links;
    for (uint32_t k = 0; k < n; k++) {
        Object* const o = all_of[k];
        links[k] = (Link){&w, NULL, o->last}, *o->last = &links[k], o->last = &links[k].next, o->refs++;
    }
    pthread_mutex_unlock(&objects);
    struct timespec until, left;
    if (ms != ~0u) {
        clock_gettime(CLOCK_MONOTONIC, &until);
        until.tv_sec += ms / 1000, until.tv_nsec += (long)(ms % 1000) * 1000000;
        if (until.tv_nsec >= 1000000000) until.tv_sec++, until.tv_nsec -= 1000000000;
    }
    while (!__atomic_load_n(&w.done, __ATOMIC_ACQUIRE)) {
        if (ms != ~0u) {
            clock_gettime(CLOCK_MONOTONIC, &left);
            const int64_t ns = (until.tv_sec - left.tv_sec) * 1000000000ll + until.tv_nsec - left.tv_nsec;
            if (ns <= 0) {
                pthread_mutex_lock(&objects);
                const int late = w.links != NULL;
                if (late) out_of_line(&w);
                pthread_mutex_unlock(&objects);
                if (late) return WAIT_LATE;
                ms = ~0u; // (just given: `done` is about to be set)
                continue;
            }
            left = (struct timespec){ns / 1000000000, ns % 1000000000};
        }
        futex(&w.done, FUTEX_WAIT, 0, ms == ~0u ? NULL : &left);
    }
    return w.got;
}
