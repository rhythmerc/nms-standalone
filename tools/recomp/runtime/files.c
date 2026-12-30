// Files, for the lifted game: Windows' calls and the C runtime's, on folders of this system.
//   C:\nms    the player's copy of the game: only ever read. What the game writes there goes to C:\user\nms instead, and is found there first
//   C:\user   what the game keeps (saves, settings): the folder NMS_HOME names, or nms-home here
// Names are looked for without regard to case, as Windows does. Nothing outside of these two is reached.
#define _GNU_SOURCE
#include "windows.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>

static char game[PATH_MAX], home[PATH_MAX], here[600] = "C:\\nms\\Binaries";
void quality_begin(const char* game); // quality.c
void files_begin(const char* program) {
    char at[PATH_MAX];
    if (!realpath(program, at)) abort();
    for (int i = 0; i < 2; i++) *strrchr(at, '/') = 0;
    strcpy(game, at);
    quality_begin(game);
    const char* h = getenv("NMS_HOME");
    mkdir(h ? h : "nms-home", 0755);
    if (!realpath(h ? h : "nms-home", home)) abort();
}

// NMS_READS=<file>: each part of the player's copy that is read, a line each (<from> <bytes> <name>), for tools/quest/parts.py.
static void note_read(int f, off_t from, size_t n) {
    static int to = -2;
    if (to == -2) { const char* s = getenv("NMS_READS"); to = s ? open(s, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0644) : -1; }
    if (to < 0 || !n) return;
    char link[64], at[PATH_MAX], line[PATH_MAX + 64];
    snprintf(link, sizeof link, "/proc/self/fd/%d", f);
    const ssize_t k = readlink(link, at, sizeof at - 1);
    const size_t g = strlen(game);
    if (k <= (ssize_t)g || memcmp(at, game, g) || at[g] != '/') return;
    at[k] = 0;
    const int l = snprintf(line, sizeof line, "%lld %zu %s\n", (long long)from, n, at + g + 1);
    if (write(to, line, (size_t)l) != l) perror("NMS_READS");
}

// The whole Windows path, without . and .. in it.
static void whole(const char* name, char* out, size_t room) {
    char s[1200];
    if (!strncmp(name, "\\\\?\\", 4)) name += 4;
    if (!strncasecmp(name, "Volume{", 7) && strchr(name, '}')) name = strchr(name, '}') + 1; // (there is one volume)
    if (!*name) name = "\\";
    if (name[0] && name[1] == ':') snprintf(s, sizeof s, "%s", name);
    else if (*name == '\\' || *name == '/') snprintf(s, sizeof s, "C:%s", name);
    else snprintf(s, sizeof s, "%s\\%s", here, name);
    char* parts[128];
    int n = 0;
    char* save;
    for (char* p = strtok_r(s, "\\/", &save); p; p = strtok_r(NULL, "\\/", &save)) {
        if (!strcmp(p, ".")) continue;
        if (!strcmp(p, "..")) { if (n > 1) n--; continue; }
        if (n < 128) parts[n++] = p;
    }
    size_t k = 0;
    out[0] = 0;
    for (int i = 0; i < n && k < room; i++) k += (size_t)snprintf(out + k, room - k, "%s%s", i ? "\\" : "", parts[i]);
    if (n == 1 && k + 1 < room) strcpy(out + k, "\\");
}
// This system's path for it, 0 if it is in neither folder. `writes`: one that may be changed.
static int find_in(const char* name, char* out, int ours) {
    char w[1200];
    whole(name, w, sizeof w);
    const char* rest;
    if (!strncasecmp(w, "C:\\nms", 6) && (!w[6] || w[6] == '\\')) { if (ours) snprintf(out, PATH_MAX, "%s/nms", home); else strcpy(out, game); rest = w + 6; }
    else if (!strncasecmp(w, "C:\\user", 7) && (!w[7] || w[7] == '\\')) strcpy(out, home), rest = w + 7;
    else { errno = ENOENT; return 0; }
    size_t n = strlen(out);
    while (*rest) {
        while (*rest == '\\') rest++;
        const size_t k = strcspn(rest, "\\");
        if (!k) break;
        if (n + k + 2 >= PATH_MAX) { errno = ENAMETOOLONG; return 0; }
        out[n] = '/', memcpy(out + n + 1, rest, k), out[n + 1 + k] = 0;
        if (access(out, F_OK)) {
            out[n] = 0;
            DIR* d = opendir(out);
            out[n] = '/';
            for (struct dirent* e; d && (e = readdir(d)); ) if (strlen(e->d_name) == k && !strncasecmp(e->d_name, rest, k)) { memcpy(out + n + 1, e->d_name, k); break; }
            if (d) closedir(d);
        }
        n += k + 1, rest += k;
    }
    return 1;
}
static int find(const char* name, char* out, int writes) {
    char w[1200], from[PATH_MAX];
    whole(name, w, sizeof w);
    const int inside = !strncasecmp(w, "C:\\nms", 6) && (!w[6] || w[6] == '\\');
    if (!find_in(name, out, inside)) return 0;
    if (!inside || !access(out, F_OK)) return 1;
    if (!writes) return find_in(name, out, 0);
    for (char* s = out + strlen(home) + 1; (s = strchr(s, '/')); s++) { *s = 0; mkdir(out, 0755); *s = '/'; }
    struct stat s;
    if (find_in(name, from, 0) && !stat(from, &s) && S_ISREG(s.st_mode)) { // (one that is there is copied first: it may be changed in part)
        FILE *a = fopen(from, "rb"), *b = fopen(out, "wb");
        char part[65536];
        for (size_t n; a && b && (n = fread(part, 1, sizeof part, a)); ) fwrite(part, 1, n, b);
        if (a) fclose(a);
        if (b) fclose(b);
    }
    return 1;
}
static void fail(void) {
    const int e = errno;
    *(uint32_t*)(thread_block + 0x68) = e == ENOENT ? 2 : e == ENOTDIR ? 3 : e == EACCES || e == EPERM || e == EISDIR ? 5 : e == EEXIST ? 183 : e == ENOTEMPTY ? 145 : e == ENOSPC ? 112 : 31;
}
static const char* text(const CPU* c, int n, char* s, int is_wide) { if (is_wide) narrow(s, 1200, P(uint16_t, n), ~0ull); else snprintf(s, 1200, "%s", P(char, n)); return s; }

// ---- Windows' own. A file's handle is its number here and a mark.
#define FILES 0x7ff900000000ull
static int file_of(uint64_t h) { return h - FILES < 65536 ? (int)(h - FILES) : -1; }
int file_close(uint64_t h) { const int f = file_of(h); return f >= 0 && !close(f); }
static void create(CPU* c, int is_wide) {
    char s[1200], at[PATH_MAX];
    const int writes = (U(1) & 0x40000000) || (U(1) & 0x10000000), how = I(4);
    text(c, 0, s, is_wide);
    int f = -1;
    if (find(s, at, writes || how == 1 || how == 2 || how == 5)) {
        const int flags = (writes ? U(1) & 0x80000000 || U(1) & 0x10000000 ? O_RDWR : O_WRONLY : O_RDONLY) | O_CLOEXEC;
        f = open(at, flags | (how == 1 ? O_CREAT | O_EXCL : how == 2 ? O_CREAT | O_TRUNC : how == 4 && writes ? O_CREAT : how == 5 ? O_TRUNC : 0), 0644);
    }
    if (getenv("NMS_FILES")) fprintf(stderr, "file %s: %s\n", s, f < 0 ? strerror(errno) : "open");
    if (f < 0) { fail(); GIVE(~0ull); }
    *(uint32_t*)(thread_block + 0x68) = 0;
    GIVE(FILES + (uint64_t)f);
}
static void f_CreateFileA(CPU* c) { create(c, 0); }
static void f_CreateFileW(CPU* c) { create(c, 1); }
static void transfer(CPU* c, int writes) { // (file, buffer, size, done, overlapped)
    const int f = file_of(A(0));
    if (f < 0) { *(uint32_t*)(thread_block + 0x68) = 6; GIVE(0); }
    uint64_t* o = A(4) ? P(uint64_t, 4) : NULL; // (done at once, even if it was to be waited for)
    size_t done = 0;
    while (done < U(2)) {
        uint8_t* at = P(uint8_t, 1) + done;
        const size_t left = U(2) - done;
        if (!writes) note_read(f, o ? (off_t)(o[2] + done) : lseek(f, 0, SEEK_CUR), left);
        const ssize_t n = o ? writes ? pwrite(f, at, left, (off_t)(o[2] + done)) : pread(f, at, left, (off_t)(o[2] + done)) : writes ? write(f, at, left) : read(f, at, left);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) { fail(); GIVE(0); }
        if (!n) break;
        done += (size_t)n;
    }
    if (A(3)) *P(uint32_t, 3) = (uint32_t)done;
    if (o) {
        o[0] = 0, o[1] = done;
        if (o[3] & ~1ull) { CPU e = *c; e.rcx = o[3] & ~1ull; Import* set = find_import("SetEvent"); if (set) set(&e); }
        if (!done && U(2) && !writes) { *(uint32_t*)(thread_block + 0x68) = 38; GIVE(0); }
    }
    GIVE(1);
}
static void f_ReadFile(CPU* c) { transfer(c, 0); }
static void f_WriteFile(CPU* c) { transfer(c, 1); }
static void f_GetOverlappedResult(CPU* c) { *P(uint32_t, 2) = (uint32_t)P(uint64_t, 1)[1]; GIVE(1); }
static void f_SetFilePointer(CPU* c) {
    int64_t to = I(1);
    if (A(2)) to = (int64_t)((uint64_t)*P(uint32_t, 2) << 32 | U(1));
    const off_t at = lseek(file_of(A(0)), to, U(3) == 0 ? SEEK_SET : U(3) == 1 ? SEEK_CUR : SEEK_END);
    if (at < 0) { fail(); GIVE(~0u); }
    if (A(2)) *P(uint32_t, 2) = (uint32_t)((uint64_t)at >> 32);
    *(uint32_t*)(thread_block + 0x68) = 0;
    GIVE((uint32_t)at);
}
static uint64_t filetime(struct timespec t) { return (uint64_t)t.tv_sec * 10000000 + (uint64_t)t.tv_nsec / 100 + 116444736000000000ull; }
static uint32_t kind_of(const struct stat* s) { return S_ISDIR(s->st_mode) ? 0x10 : 0x80; }
static void f_GetFileSizeEx(CPU* c) { struct stat s; if (fstat(file_of(A(0)), &s)) { fail(); GIVE(0); } wr64(A(1), (uint64_t)s.st_size); GIVE(1); }
static void f_GetFileType(CPU* c) { GIVE(file_of(A(0)) >= 0 ? 1 : 0); }
static void f_FlushFileBuffers(CPU* c) { GIVE(!fsync(file_of(A(0)))); }
static void f_GetFileTime(CPU* c) {
    struct stat s;
    if (fstat(file_of(A(0)), &s)) { fail(); GIVE(0); }
    if (A(1)) wr64(A(1), filetime(s.st_ctim));
    if (A(2)) wr64(A(2), filetime(s.st_atim));
    if (A(3)) wr64(A(3), filetime(s.st_mtim));
    GIVE(1);
}
static int look(CPU* c, struct stat* s) { char n[1200], at[PATH_MAX]; const int there = find(text(c, 0, n, 1), at, 0) && !stat(at, s); if (!there) fail(); return there; }
static void f_GetFileAttributesW(CPU* c) { struct stat s; GIVE(look(c, &s) ? kind_of(&s) : ~0u); }
static void f_GetFileAttributesExW(CPU* c) {
    struct stat s;
    if (!look(c, &s)) GIVE(0);
    uint32_t* d = P(uint32_t, 2);
    const uint64_t t[3] = {filetime(s.st_ctim), filetime(s.st_atim), filetime(s.st_mtim)};
    d[0] = kind_of(&s), memcpy(d + 1, t, 24), d[7] = (uint32_t)((uint64_t)s.st_size >> 32), d[8] = (uint32_t)s.st_size;
    GIVE(1);
}
static void make_folder(CPU* c, int w) { char s[1200], at[PATH_MAX]; const int ok = find(text(c, 0, s, w), at, 0) && (!access(at, F_OK) ? (errno = EEXIST, 0) : find(s, at, 1) && !mkdir(at, 0755)); if (!ok) fail(); GIVE(ok); }
static void f_CreateDirectoryA(CPU* c) { make_folder(c, 0); }
static void f_CreateDirectoryW(CPU* c) { make_folder(c, 1); }
static void f_DeleteFileW(CPU* c) { char s[1200], at[PATH_MAX]; const int ok = find(text(c, 0, s, 1), at, 1) && !unlink(at); if (!ok) fail(); GIVE(ok); }
static void f_RemoveDirectoryW(CPU* c) { char s[1200], at[PATH_MAX]; const int ok = find(text(c, 0, s, 1), at, 1) && !rmdir(at); if (!ok) fail(); GIVE(ok); }
static void move(CPU* c, int w) {
    char s[1200], from[PATH_MAX], to[PATH_MAX];
    int ok = find(text(c, 0, s, w), from, 1) && find(text(c, 1, s, w), to, 1);
    if (ok && !(U(2) & 1) && !access(to, F_OK)) errno = EEXIST, ok = 0;
    ok = ok && !rename(from, to);
    if (!ok) fail();
    GIVE(ok);
}
static void f_MoveFileExA(CPU* c) { move(c, 0); }
static void f_MoveFileExW(CPU* c) { move(c, 1); }

typedef struct { DIR* d; char folder[PATH_MAX], like[256]; } Search;
static int matches(const char* p, const char* s) {
    if (!strcmp(p, "*.*")) p = "*";
    for (; *p; p++, s++) {
        if (*p == '*') { do if (matches(p + 1, s)) return 1; while (*s++); return 0; }
        if (!*s || (*p != '?' && strncasecmp(p, s, 1))) return 0;
    }
    return !*s;
}
static int next(Search* f, uint64_t out, int w) {
    for (struct dirent* e; (e = readdir(f->d)); ) {
        if (!matches(f->like, e->d_name)) continue;
        struct stat s;
        if (fstatat(dirfd(f->d), e->d_name, &s, 0)) continue;
        const uint64_t t[3] = {filetime(s.st_ctim), filetime(s.st_atim), filetime(s.st_mtim)};
        memset((void*)out, 0, w ? 592 : 320);
        wr32(out, kind_of(&s)), memcpy((void*)(out + 4), t, 24), wr32(out + 28, (uint32_t)((uint64_t)s.st_size >> 32)), wr32(out + 32, (uint32_t)s.st_size);
        if (w) widen((uint16_t*)(out + 44), 260, e->d_name, ~0ull); else snprintf((char*)(out + 44), 260, "%s", e->d_name);
        return 1;
    }
    *(uint32_t*)(thread_block + 0x68) = 18;
    return 0;
}
static void first(CPU* c, int w, uint64_t out) {
    char s[1200], all[1200];
    whole(text(c, 0, s, w), all, sizeof all);
    char* cut = strrchr(all, '\\');
    Search* f = calloc(1, sizeof *f);
    snprintf(f->like, sizeof f->like, "%s", cut + 1);
    cut[cut == all + 2] = 0;
    if (!find(all, f->folder, 0) || !(f->d = opendir(f->folder))) { fail(); free(f); GIVE(~0ull); }
    if (!next(f, out, w)) { closedir(f->d), free(f); *(uint32_t*)(thread_block + 0x68) = 2; GIVE(~0ull); }
    GIVE(PTR(f));
}
static void f_FindFirstFileA(CPU* c) { first(c, 0, A(1)); }
static void f_FindFirstFileW(CPU* c) { first(c, 1, A(1)); }
static void f_FindFirstFileExW(CPU* c) { first(c, 1, A(2)); }
static void f_FindNextFileA(CPU* c) { GIVE(next(P(Search, 0), A(1), 0)); }
static void f_FindNextFileW(CPU* c) { GIVE(next(P(Search, 0), A(1), 1)); }
static void f_FindClose(CPU* c) { closedir(P(Search, 0)->d); free(P(void, 0)); GIVE(1); }
static void f_GetCurrentDirectoryA(CPU* c) { const size_t n = strlen(here); if (U(0) <= n) GIVE(n + 1); strcpy(P(char, 1), here); GIVE(n); }
static void f_SetCurrentDirectoryA(CPU* c) { char w[1200], at[PATH_MAX]; whole(P(char, 0), w, sizeof w); if (!find(w, at, 0) || access(at, F_OK)) { fail(); GIVE(0); } snprintf(here, sizeof here, "%s", w); GIVE(1); }
static void f_GetFullPathNameW(CPU* c) {
    char s[1200], w[1200];
    whole(text(c, 0, s, 1), w, sizeof w);
    const size_t n = widen(NULL, 0, w, ~0ull);
    if (U(1) <= n) GIVE(n + 1);
    widen(P(uint16_t, 2), U(1), w, ~0ull);
    if (A(3)) { const char* f = strrchr(w, '\\'); wr64(A(3), f && f[1] ? A(2) + 2 * widen(NULL, 0, w, (size_t)(f + 1 - w)) : 0); }
    GIVE(n);
}
static void f_GetTempPathA(CPU* c) { char at[PATH_MAX]; if (find("C:\\user\\temp", at, 1)) mkdir(at, 0755); GIVE(snprintf(P(char, 1), U(0), "C:\\user\\temp\\")); }
static void f_GetTempPathW(CPU* c) { char at[PATH_MAX]; if (find("C:\\user\\temp", at, 1)) mkdir(at, 0755); GIVE(widen(P(uint16_t, 1), U(0), "C:\\user\\temp\\", ~0ull)); }
static void f_SHGetKnownFolderPath(CPU* c) { // every one of them is the player's folder
    uint16_t* s = malloc(64);
    widen(s, 32, "C:\\user", ~0ull);
    wr64(A(3), PTR(s));
    GIVE(0);
}
static void f_CoTaskMemFree(CPU* c) { free(P(void, 0)); }
static void f_CoTaskMemAlloc(CPU* c) { GIVE(PTR(malloc(A(0) + 1))); }

// ---- The C runtime's: a FILE is the C library's own
FILE* open_file(const char* name, const char* how) {
    char at[PATH_MAX], m[8];
    size_t k = 0;
    const int writes = strpbrk(how, "wa+") != NULL;
    for (const char* p = how; *p && *p != ',' && k < 7; p++) if (strchr("rwab+x", *p)) m[k++] = *p;
    m[k] = 0;
    FILE* f = find(name, at, writes) ? fopen(at, m) : NULL;
    struct stat s;
    if (f && !writes && !fstat(fileno(f), &s) && s.st_size < 1 << 20) note_read(fileno(f), 0, (size_t)s.st_size); // (it may be read by lines)
    if (getenv("NMS_FILES")) fprintf(stderr, "file %s (%s): %s\n", name, how, f ? "open" : strerror(errno));
    return f;
}
static void f_fopen(CPU* c) { GIVE(PTR(open_file(P(char, 0), P(char, 1)))); }
static void f_wfopen(CPU* c) { char n[1200], m[32]; narrow(n, sizeof n, P(uint16_t, 0), ~0ull), narrow(m, sizeof m, P(uint16_t, 1), ~0ull); GIVE(PTR(open_file(n, m))); }
static void f_fclose(CPU* c) { GIVE((uint32_t)fclose(P(FILE, 0))); }
static void f_fread(CPU* c) { note_read(fileno(P(FILE, 3)), ftello(P(FILE, 3)), A(1) * A(2)); GIVE(fread(P(void, 0), A(1), A(2), P(FILE, 3))); }
static void f_fwrite(CPU* c) { GIVE(fwrite(P(void, 0), A(1), A(2), P(FILE, 3))); }
static void f_fseek(CPU* c) { GIVE((uint32_t)fseeko(P(FILE, 0), I(1), I(2))); }
static void f_fseeki64(CPU* c) { GIVE((uint32_t)fseeko(P(FILE, 0), (off_t)A(1), I(2))); }
static void f_ftell(CPU* c) { GIVE((uint32_t)ftello(P(FILE, 0))); }
static void f_rewind(CPU* c) { rewind(P(FILE, 0)); }
static void f_feof(CPU* c) { GIVE((uint32_t)feof(P(FILE, 0))); }
static void f_ferror(CPU* c) { GIVE((uint32_t)ferror(P(FILE, 0))); }
static void f_fgetc(CPU* c) { GIVE((uint32_t)fgetc(P(FILE, 0))); }
static void f_ungetc(CPU* c) { GIVE((uint32_t)ungetc(I(0), P(FILE, 1))); }
static void f_fputc(CPU* c) { GIVE((uint32_t)fputc(I(0), P(FILE, 1))); }
static void f_fputs(CPU* c) { GIVE((uint32_t)fputs(P(char, 0), P(FILE, 1))); }
static void f_fgets(CPU* c) { GIVE(PTR(fgets(P(char, 0), I(1), P(FILE, 2)))); }
static void f_setvbuf(CPU* c) { GIVE(0); }
static void f_fgetpos(CPU* c) { wr64(A(1), (uint64_t)ftello(P(FILE, 0))); GIVE(0); }
static void f_fsetpos(CPU* c) { GIVE((uint32_t)fseeko(P(FILE, 0), (off_t)rd64(A(1)), SEEK_SET)); }
static void f_unlink(CPU* c) { char at[PATH_MAX]; GIVE((uint32_t)(find(P(char, 0), at, 1) ? unlink(at) : -1)); }
static void f_stat64(CPU* c) {
    char at[PATH_MAX];
    struct stat s;
    if (!find(P(char, 0), at, 0) || stat(at, &s)) GIVE(~0u);
    uint8_t* o = P(uint8_t, 1); // struct _stat64
    memset(o, 0, 56);
    *(uint16_t*)(o + 6) = S_ISDIR(s.st_mode) ? 0x41ff : 0x81b6, *(uint16_t*)(o + 8) = 1, *(int64_t*)(o + 24) = s.st_size;
    *(int64_t*)(o + 32) = s.st_atime, *(int64_t*)(o + 40) = s.st_mtime, *(int64_t*)(o + 48) = s.st_ctime;
    GIVE(0);
}
static void f_fullpath(CPU* c) { char w[1200]; whole(P(char, 1), w, sizeof w); if (A(0)) { if (strlen(w) >= A(2)) GIVE(0); strcpy(P(char, 0), w); GIVE(A(0)); } GIVE(PTR(strdup(w))); }

// ---- The shell's paths
static size_t wide_length(const uint16_t* s) { size_t n = 0; while (s[n]) n++; return n; }
static void f_PathFileExistsW(CPU* c) { struct stat s; GIVE(look(c, &s)); }
static void f_PathAppendW(CPU* c) { // (to, 260 long; more): `more` may have .. in it, and a separator at its start is not the root
    char a[1200], b[1200], all[2500], w[1200];
    text(c, 0, a, 1), text(c, 1, b, 1);
    const char* m = b;
    while (*m == '\\') m++;
    snprintf(all, sizeof all, "%s%s%s", a, *a && a[strlen(a) - 1] != '\\' ? "\\" : "", m);
    if (*a && a[1] == ':') whole(all, w, sizeof w); else snprintf(w, sizeof w, "%s", all);
    if (all[strlen(all) - 1] == '\\' && w[strlen(w) - 1] != '\\') strcat(w, "\\"); // (one at the end stays: the game adds names to it)
    if (widen(NULL, 0, w, ~0ull) >= 260) { wr16(A(0), 0); GIVE(0); }
    widen(P(uint16_t, 0), 260, w, ~0ull);
    GIVE(1);
}
static void f_PathFindExtensionW(CPU* c) { // the last dot of the last part, else the end
    const uint16_t *s = P(uint16_t, 0), *got = NULL;
    for (; *s; s++) if (*s == '.') got = s; else if (*s == '\\' || *s == ' ') got = NULL;
    GIVE(PTR(got ? got : s));
}
static void f_PathMakePrettyW(CPU* c) { // all capitals: to small ones, but for the first
    uint16_t* s = P(uint16_t, 0);
    for (size_t i = 0; s[i]; i++) if (s[i] >= 'a' && s[i] <= 'z') GIVE(0);
    for (size_t i = 1; i < wide_length(s); i++) if (s[i] >= 'A' && s[i] <= 'Z') s[i] += 32;
    GIVE(1);
}
static void make_all(CPU* c, int w) { // SHCreateDirectoryEx(window, path, security)
    char s[1200], at[PATH_MAX];
    if (!find(text(c, 1, s, w), at, 0)) GIVE(3);
    if (!access(at, F_OK)) GIVE(183);
    if (!find(s, at, 1)) GIVE(5);
    for (char* p = at + strlen(home) + 1; (p = strchr(p, '/')); p++) { *p = 0; mkdir(at, 0755); *p = '/'; }
    GIVE(mkdir(at, 0755) ? 5 : 0);
}
static void f_SHCreateDirectoryExA(CPU* c) { make_all(c, 0); }
static void f_SHCreateDirectoryExW(CPU* c) { make_all(c, 1); }

#define F(n) {#n, f_##n}
#define F_(n) {"_" #n, f_##n}
const Entry file_imports[] = {F(CreateFileA), F(CreateFileW), F(ReadFile), F(WriteFile), F(GetOverlappedResult), F(SetFilePointer), F(GetFileSizeEx), F(GetFileType), F(FlushFileBuffers), F(GetFileTime),
    F(GetFileAttributesW), F(GetFileAttributesExW), F(CreateDirectoryA), F(CreateDirectoryW), F(DeleteFileW), F(RemoveDirectoryW), F(MoveFileExA), F(MoveFileExW), F(FindFirstFileA), F(FindFirstFileW),
    F(FindFirstFileExW), F(FindNextFileA), F(FindNextFileW), F(FindClose), F(GetCurrentDirectoryA), F(SetCurrentDirectoryA), F(GetFullPathNameW), F(GetTempPathA), F(GetTempPathW),
    F(SHGetKnownFolderPath), F(CoTaskMemFree), F(CoTaskMemAlloc), F(fopen), F_(wfopen), {"_fsopen", f_fopen}, F(fclose), F(fread), F(fwrite), F(fseek), F_(fseeki64), F(ftell), F(rewind), F(feof), F(ferror),
    F(fgetc), F(ungetc), F(fputc), F(fputs), F(fgets), F(setvbuf), F(fgetpos), F(fsetpos), F_(unlink), F_(stat64), F_(fullpath), F(PathFileExistsW), F(PathAppendW), F(PathFindExtensionW),
    F(PathMakePrettyW), F(SHCreateDirectoryExA), F(SHCreateDirectoryExW), {0}};
