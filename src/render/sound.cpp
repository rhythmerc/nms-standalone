#include "render/sound.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <cstdio>

namespace nms {
namespace {

std::atomic<SDL_AudioStream*> stream = nullptr;
std::atomic<int> frame_bytes = 8;

} // namespace

int sound_open(int hz, int channels) {
    if (SDL_AudioStream* const was = stream.exchange(nullptr)) SDL_DestroyAudioStream(was);
    // (Small pieces: the game mixes some 10 to 20 ms ahead.)
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "480");
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_STREAM_ROLE, "game");
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return std::fprintf(stderr, "render: no sound: %s\n", SDL_GetError()), 0;
    const SDL_AudioSpec spec{SDL_AUDIO_F32LE, channels, hz};
    SDL_AudioStream* const s = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!s || !SDL_ResumeAudioStreamDevice(s)) return std::fprintf(stderr, "render: no sound: %s\n", SDL_GetError()), SDL_DestroyAudioStream(s), 0;
    SDL_AudioSpec is{};
    int frames = 0;
    SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(s), &is, &frames);
    std::fprintf(stderr, "render: sound by %s: %d Hz, %d channels, %d frames at a time\n", SDL_GetCurrentAudioDriver(), is.freq, is.channels, frames);
    frame_bytes = channels * int(sizeof(float));
    stream = s;
    return 1;
}
void sound_put(const float* samples, std::uint32_t frames) { if (SDL_AudioStream* const s = stream) SDL_PutAudioStreamData(s, samples, int(frames) * frame_bytes); }
std::uint32_t sound_waiting() { SDL_AudioStream* const s = stream; return s ? std::uint32_t(SDL_max(SDL_GetAudioStreamQueued(s), 0) / frame_bytes) : 0; }

} // namespace nms
