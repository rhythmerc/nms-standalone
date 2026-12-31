#include "tools/game_host.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <pthread.h>
#include <unistd.h>

namespace nms {
namespace {
int (*run)(int, char**);
std::string given[4];
std::atomic<bool> ended;
} // namespace

int host_game(const std::filesystem::path& files, const std::vector<std::string>& args) {
    setenv("NMS_RENDER", "1", 1), setenv("NMS_VR", "xr", 1), setenv("NMS_HOME", (files / "home").c_str(), 1), setenv("NMS_CUTS", "quest", 1), setenv("NMS_LOOSE", "1", 1);
    for (size_t k = 1; k < args.size(); k++) if (const size_t at = args[k].find('='); at != std::string::npos) setenv(args[k].substr(0, at).c_str(), args[k].substr(at + 1).c_str(), 1);

    // NMS_BENCH=<folder in the app's files>: play with a new copy of it (home-test) in place of `home`, so that each measurement starts from the same save, and the player's is left alone.
    if (const char* const bench = getenv("NMS_BENCH")) {
        std::error_code wrong;
        const std::filesystem::path test = files / "home-test";
        std::filesystem::remove_all(test, wrong);
        if (!wrong) std::filesystem::copy(files / bench, test, std::filesystem::copy_options::recursive, wrong);
        if (wrong) return std::printf("host: %s: %s\n", bench, wrong.message().c_str()), 1;
        setenv("NMS_HOME", test.c_str(), 1);
    }

    // Code runs only from the app's own storage, which nothing but the app writes to.
    const std::filesystem::path from = files / "libnms.so", to = std::filesystem::path(SDL_GetAndroidInternalStoragePath()) / "libnms.so";
    std::error_code e;
    const auto newer = [&] { return !std::filesystem::exists(to, e) || std::filesystem::file_size(from, e) != std::filesystem::file_size(to, e) || std::filesystem::last_write_time(from, e) > std::filesystem::last_write_time(to, e); };
    if (std::filesystem::exists(from, e) && newer()) {
        std::filesystem::path part = to;
        part += ".part";
        if (!std::filesystem::copy_file(from, part, std::filesystem::copy_options::overwrite_existing, e)) return std::printf("host: libnms.so: %s\n", e.message().c_str()), 1;
        std::filesystem::rename(part, to, e);
        std::printf("host: a new libnms.so\n");
    }
    // (Before the game's threads: SDL takes the first that asks for its main one, and Android's events come to it.)
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return std::printf("host: %s\n", SDL_GetError()), 1;
    void* const library = dlopen(to.c_str(), RTLD_NOW);
    run = library ? reinterpret_cast<decltype(run)>(dlsym(library, "nms_run")) : nullptr;
    if (!run) return std::printf("host: %s\n", dlerror()), 1;
    given[0] = "nms", given[1] = files / "game/Binaries/NMS.exe", given[2] = "--start", given[3] = files / "record";
    pthread_attr_t a;
    pthread_attr_init(&a), pthread_attr_setstacksize(&a, size_t(16) << 20);
    pthread_t t;
    const int failed = pthread_create(&t, &a, [](void*) -> void* {
        char* all[5] = {given[0].data(), given[1].data(), given[2].data(), given[3].data(), nullptr};
        std::printf("host: the game ended, %d\n", run(4, all));
        ended = true;
        return nullptr;
    }, nullptr);
    pthread_attr_destroy(&a);
    if (failed) return std::printf("host: no thread for the game\n"), 1;
    while (!ended) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) if (event.type == SDL_EVENT_QUIT) std::printf("host: closed\n"), std::fflush(nullptr), _exit(0); // (the game has its own way to end; it saves when it wants to)
        SDL_Delay(10); // (not SDL_WaitEventTimeout(): on Android it looks again and again without a pause, and took a whole core from the game)
    }
    return 0;
}

} // namespace nms
