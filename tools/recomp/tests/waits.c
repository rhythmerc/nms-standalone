// Tests of runtime/waits.h: cc -O2 -pthread -o out/tmp/waits tools/recomp/tests/waits.c && out/tmp/waits
#define _GNU_SOURCE
#include "../runtime/waits.h"
#include <stdio.h>
#include <string.h>

static __thread uint32_t me;
static uint32_t numbers;
static int failures;
#define CHECK(x) ((x) ? (void)0 : (void)(__atomic_add_fetch(&failures, 1, __ATOMIC_RELAXED), fprintf(stderr, "  failed, line %d: %s\n", __LINE__, #x)))
static void* begin(void* f) { me = __atomic_add_fetch(&numbers, 1, __ATOMIC_SEQ_CST); ((void (*)(void))f)(); return NULL; }
static void all(int n, void (*f)(void)) {
    pthread_t t[64];
    for (int k = 0; k < n; k++) pthread_create(&t[k], NULL, begin, (void*)f);
    for (int k = 0; k < n; k++) pthread_join(t[k], NULL);
}
static uint32_t await(Object* o, uint32_t ms) { return wait_with(&o, 1, 0, ms, me); }
static int put(Object* o, int n) { // as ReleaseSemaphore, SetEvent
    pthread_mutex_lock(&objects);
    if (o->kind == SEMAPHORE) o->count += n; else if (o->kind == MUTEX) { if (!--o->count) o->owner = 0; } else o->count = 1;
    Waiter* const w = changed_to(o);
    pthread_mutex_unlock(&objects), let_go(w);
    return w != NULL;
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }

static Object *a, *b, *jobs, *idle, *stop, *lock;
static volatile int64_t given_out, taken, late, counted, waiting_all; // (volatile: seen to be nobody else's, a plain one is read before the lock is had)
static uint32_t slim[2], word[2];
enum { EACH = 40000 };
static void puts_jobs(void) { for (int k = 0; k < EACH; k++) { __atomic_add_fetch(&given_out, 1 + k % 3, __ATOMIC_SEQ_CST), put(jobs, 1 + k % 3); if (!(k % 64)) usleep(20); } }
static void takes_jobs(void) { // or the end, or too late at times: none may be lost or had twice
    for (;;) {
        Object* two[] = {jobs, stop};
        const uint32_t r = wait_with(two, 2, 0, me % 2 ? ~0u : 1, me);
        if (r == 0) __atomic_add_fetch(&taken, 1, __ATOMIC_SEQ_CST); else if (r == 1) return; else if (r == WAIT_LATE) __atomic_add_fetch(&late, 1, __ATOMIC_RELAXED); else CHECK(0);
    }
}
static void job_test(void) { static int32_t part; const int k = __atomic_fetch_add(&part, 1, __ATOMIC_SEQ_CST); if (k < 4) { puts_jobs(); static int32_t ended; if (__atomic_add_fetch(&ended, 1, __ATOMIC_SEQ_CST) == 4) { while (__atomic_load_n(&taken, __ATOMIC_SEQ_CST) < given_out) usleep(100); put(stop, 1); } } else takes_jobs(); }
static void ping(void) { static int32_t part; if (!__atomic_fetch_add(&part, 1, __ATOMIC_SEQ_CST)) for (int k = 0; k < 100000; k++) put(a, 1), CHECK(!await(b, ~0u)); else for (int k = 0; k < 100000; k++) CHECK(!await(a, ~0u)), put(b, 1); }
static void both(void) { // wait-all against single waits
    static int32_t part;
    const int k = __atomic_fetch_add(&part, 1, __ATOMIC_SEQ_CST);
    Object* two[] = {a, b};
    if (k < 2) for (int i = 0; i < 20000; i++) put(k ? a : b, 1);
    else for (int i = 0; i < 10000; i++) if (!wait_with(two, 2, 1, ~0u, me)) __atomic_add_fetch(&waiting_all, 1, __ATOMIC_SEQ_CST);
}
static void counts(void) {
    for (int k = 0; k < 30000; k++) {
        if (k % 4) { srw_read(slim); const int64_t c = counted; guest: __asm__ volatile("" ::: "memory"); if (c != counted) { CHECK(0); goto guest; } srw_unread(slim); }
        else srw_write(slim), counted++, srw_unwrite(slim);
    }
}
static volatile int64_t held;
static void holds(void) { for (int k = 0; k < 20000; k++) { CHECK(!await(lock, ~0u)); CHECK(!await(lock, ~0u)); held++; put(lock, 1), put(lock, 1); } }
static volatile int queue, passed;
static void condition(void) {
    static int32_t part;
    if (__atomic_fetch_add(&part, 1, __ATOMIC_SEQ_CST) % 2) for (int k = 0; k < 20000; k++) srw_write(slim), queue++, srw_unwrite(slim), condition_wake(word, 1);
    else for (int k = 0; k < 20000; k++) {
        srw_write(slim);
        while (!queue) { const uint32_t seen = condition_begin(word); srw_unwrite(slim); condition_wait(word, seen, ~0u); srw_write(slim); }
        queue--, passed++, srw_unwrite(slim);
    }
}
int main(void) {
    alarm(60);
    me = ++numbers;
    jobs = object(SEMAPHORE, 0, 1 << 30, 0), idle = object(EVENT, 0, 1, 0), stop = object(EVENT, 0, 1, 1);
    double t = now();
    all(12, job_test);
    CHECK(taken == given_out && !jobs->count && !jobs->first && jobs->refs == 1 && !stop->first);
    printf("jobs: %ld given, %ld taken, %ld times too late, %.2f s\n", (long)given_out, (long)taken, (long)late, now() - t);
    a = object(EVENT, 0, 1, 0), b = object(EVENT, 0, 1, 0), t = now();
    all(2, ping);
    printf("there and back: %.1f us\n", (now() - t) * 10);
    a = object(SEMAPHORE, 0, 1 << 30, 0), b = object(SEMAPHORE, 0, 1 << 30, 0), t = now();
    all(4, both);
    CHECK(waiting_all == 20000 && !a->count && !b->count && !a->first && !b->first);
    printf("both at once: %ld, %.2f s\n", (long)waiting_all, now() - t);
    t = now(); all(10, counts); CHECK(counted == 75000 && !slim[0]);
    printf("slim locks: %.2f s\n", now() - t);
    lock = object(MUTEX, 0, 0, 0), t = now(); all(8, holds); CHECK(held == 160000 && !lock->count && !lock->first);
    printf("mutex: %.2f s\n", now() - t);
    t = now(); all(8, condition); CHECK(passed == 80000 && !queue && !word[1]);
    printf("condition: %.2f s\n", now() - t);
    t = now(); CHECK(await(idle, 30) == WAIT_LATE && now() - t > 0.029 && now() - t < 0.2 && !idle->first && idle->refs == 1); CHECK(await(idle, 0) == WAIT_LATE);
    printf("%d failures\n", failures);
    return failures != 0;
}
