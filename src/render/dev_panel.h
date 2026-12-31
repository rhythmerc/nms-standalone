#pragma once

// The developer's panel in the headset: Dear ImGui on the session's own layer in front of the seat, pointed at with the right hand. Both sticks pressed at once open and close it
// (NMS_DEV=1: open from the start; 120 or 100: also with that size shown).

#include <functional>

struct SDL_Renderer;
struct SDL_Texture;

namespace nms {

struct DevPointer { bool on = false, down = false; float u = 0, v = 0; }; // on the panel, 0..1 from its top left

// On the thread that draws: `inside` puts its widgets into the panel's window, over what is in `canvas`.
void dev_panel(SDL_Renderer* renderer, SDL_Texture* canvas, int width, int height, const DevPointer& pointer, const std::function<void()>& inside);

} // namespace nms
