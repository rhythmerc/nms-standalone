#pragma once

#include <cstdint>

// What the game's mixer (tools/recomp/runtime/sound.c) writes, played by SDL on the default device: 32-bit floats, its channels beside each other.
namespace nms {

int sound_open(int hz, int channels); // 0: there is no device
void sound_put(const float* samples, std::uint32_t frames);
std::uint32_t sound_waiting(); // frames not yet taken by the device

} // namespace nms
