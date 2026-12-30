// What a run says of itself where nobody can look inside. NMS_WATCH=<seconds>, 0 for not at all; on the headset 30 unless it is given, on the PC not at all:
//   - no new frame for that long (three times that before the first): where every thread is, twice at most; names.sh puts the game's addresses to it
//   - every 30 seconds: how much memory the process has, and the most so far
#define _GNU_SOURCE
#include "windows.h"
#include "machine.h"
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>
uint32_t vulkan_frame(void);
void where_from(const void* context); // pc.c
static uint32_t said;
static void say_where(int number, siginfo_t* info, void* context) {
    (void)number, (void)info;
    const int was = errno;
    where_from(context);
    __atomic_add_fetch(&said, 1, __ATOMIC_RELEASE);
    errno = was;
}
static void everyone(void) {
    DIR* d = opendir("/proc/self/task");
    const int own = (int)syscall(SYS_gettid);
    for (struct dirent* e; d && (e = readdir(d)); ) {
        const int t = atoi(e->d_name);
        if (!t || t == own) continue;
        char at[64], name[32] = "";
        snprintf(at, sizeof at, "/proc/self/task/%d/comm", t);
        FILE* f = fopen(at, "r");
        if (f) { if (!fgets(name, sizeof name, f)) name[0] = 0; fclose(f); }
        name[strcspn(name, "\n")] = 0;
        fprintf(stderr, "watch: thread %d, %s\n", t, name);
        const uint32_t before = __atomic_load_n(&said, __ATOMIC_ACQUIRE);
        if (syscall(SYS_tgkill, getpid(), t, SIGUSR2)) continue;
        for (int i = 0; i < 100 && __atomic_load_n(&said, __ATOMIC_ACQUIRE) == before; i++) usleep(5000); // (one that takes no signals does not hold up the others)
    }
    if (d) closedir(d);
}
static void memory(void) {
    FILE* f = fopen("/proc/self/status", "r");
    char line[200];
    long rss = 0, most = 0, swap = 0, anon = 0;
    while (f && fgets(line, sizeof line, f)) sscanf(line, "VmRSS: %ld", &rss), sscanf(line, "VmHWM: %ld", &most), sscanf(line, "VmSwap: %ld", &swap), sscanf(line, "RssAnon: %ld", &anon);
    if (f) fclose(f);
    long left = 0;
    f = fopen("/proc/meminfo", "r");
    while (f && fgets(line, sizeof line, f)) if (sscanf(line, "MemAvailable: %ld", &left) == 1) break;
    if (f) fclose(f);
    fprintf(stderr, "watch: frame %u: %ld MB of memory (%ld of its own, %ld at most so far), %ld swapped; %ld MB left in the system\n", vulkan_frame(), rss >> 10, anon >> 10, most >> 10, swap >> 10, left >> 10);
}
static void* watching(void* with) {
    const uint32_t most = (uint32_t)(uintptr_t)with;
    uint32_t frame = 0, still = 0;
    int told = 0;
    pthread_setname_np(pthread_self(), "nms watch");
    for (uint32_t s = 1;; s++) {
        sleep(1);
        const uint32_t now = vulkan_frame();
        if (now != frame) frame = now, still = 0; else still++;
        if (still && still % (frame ? most : 3 * most) == 0 && told++ < 2) fprintf(stderr, "watch: no new frame for %u s, after %u\n", still, frame), everyone();
        if (s % 30 == 0) memory();
    }
    return NULL;
}
void watch_begin(void) {
#ifdef __ANDROID__
    int most = 30;
#else
    int most = 0;
#endif
    if (getenv("NMS_WATCH")) most = atoi(getenv("NMS_WATCH"));
    if (most <= 0) return;
    struct sigaction a = {0};
    a.sa_sigaction = say_where, a.sa_flags = SA_SIGINFO | SA_RESTART | SA_ONSTACK;
    sigaction(SIGUSR2, &a, NULL);
    pthread_t t;
    if (!pthread_create(&t, NULL, watching, (void*)(uintptr_t)most)) pthread_detach(t);
}
